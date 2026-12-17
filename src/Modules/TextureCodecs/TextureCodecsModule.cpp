#include "Modules/TextureCodecs/TextureCodecsModule.hpp"

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Assets/GPU/HdrTextureCache.hpp"
#include "Engine/Assets/GPU/Texture.hpp"
#include "Engine/Utilities/Exception.hpp"
#include "Engine/Utilities/FileHelper.hpp"
#include "Engine/Utilities/StbImage.hpp"
#include "Engine/Runtime/Platform/PlatformCommon.hpp"
#include "Engine/Vulkan/WindowSurface.hpp"
#include "ThirdParty/lzav/lzav.h"

#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>
#include <ktx.h>
#include <nlohmann/json.hpp>
#include <webp/decode.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <system_error>
#include <thread>

#define M_NEXT_PI 3.14159265358979323846f

namespace
{
    constexpr uint32_t kHdrCacheMagic = 0x48445243; // 'HDRC'
    // 3: mips are NoL-weighted, filtered-importance-sampled GGX (was 8-16 point samples).
    constexpr uint32_t kHdrCacheVersion = 3;

    struct HdrCacheHeader
    {
        uint32_t magic;
        uint32_t version;
        uint64_t originalSize;
        uint64_t compressedSize;
        uint64_t dataHash;
    };

    uint64_t HashBuffer(const uint8_t* data, size_t size)
    {
        constexpr uint64_t fnvOffset = 1469598103934665603ull;
        constexpr uint64_t fnvPrime = 1099511628211ull;

        uint64_t hash = fnvOffset;
        for (size_t i = 0; i < size; ++i)
        {
            hash ^= static_cast<uint64_t>(data[i]);
            hash *= fnvPrime;
        }

        return hash;
    }

    // Box-filtered copies of the source equirect, finest first. Filtered importance sampling reads
    // the level whose texel matches each GGX sample's solid angle instead of point-sampling the
    // full-resolution source, so a handful of samples per texel stays free of speckle.
    struct FEquirectPyramid
    {
        std::vector<std::vector<float>> Levels;
        std::vector<std::pair<int, int>> Sizes;
    };

    FEquirectPyramid BuildEquirectPyramid(const float* pixels, int width, int height)
    {
        FEquirectPyramid pyramid;
        pyramid.Levels.emplace_back(pixels, pixels + static_cast<size_t>(width) * height * 4);
        pyramid.Sizes.push_back({width, height});
        while (width > 1 || height > 1)
        {
            const int nextWidth = std::max(1, width / 2);
            const int nextHeight = std::max(1, height / 2);
            const std::vector<float>& source = pyramid.Levels.back();
            std::vector<float> next(static_cast<size_t>(nextWidth) * nextHeight * 4, 0.0f);
            for (int y = 0; y < nextHeight; ++y)
            {
                for (int x = 0; x < nextWidth; ++x)
                {
                    for (int dy = 0; dy < 2; ++dy)
                    {
                        for (int dx = 0; dx < 2; ++dx)
                        {
                            const int sx = std::min(x * 2 + dx, width - 1);
                            const int sy = std::min(y * 2 + dy, height - 1);
                            const size_t sourceIndex = (static_cast<size_t>(sy) * width + sx) * 4;
                            const size_t targetIndex = (static_cast<size_t>(y) * nextWidth + x) * 4;
                            for (int channel = 0; channel < 4; ++channel)
                            {
                                next[targetIndex + channel] += source[sourceIndex + channel] * 0.25f;
                            }
                        }
                    }
                }
            }
            pyramid.Levels.push_back(std::move(next));
            pyramid.Sizes.push_back({nextWidth, nextHeight});
            width = nextWidth;
            height = nextHeight;
        }
        return pyramid;
    }

    // Bilinear lookup that wraps in u (longitude) and clamps in v (latitude).
    glm::vec3 SampleEquirectBilinear(const FEquirectPyramid& pyramid, int level, float u, float v)
    {
        const auto [width, height] = pyramid.Sizes[level];
        const std::vector<float>& pixels = pyramid.Levels[level];
        const float x = u * width - 0.5f;
        const float y = v * height - 0.5f;
        const float x0f = std::floor(x);
        const float y0f = std::floor(y);
        const float fx = x - x0f;
        const float fy = y - y0f;
        const int x0 = ((static_cast<int>(x0f) % width) + width) % width;
        const int x1 = (x0 + 1) % width;
        const int y0 = std::clamp(static_cast<int>(y0f), 0, height - 1);
        const int y1 = std::clamp(static_cast<int>(y0f) + 1, 0, height - 1);
        const auto fetch = [&](int px, int py)
        {
            const size_t index = (static_cast<size_t>(py) * width + px) * 4;
            return glm::vec3(pixels[index + 0], pixels[index + 1], pixels[index + 2]);
        };
        return glm::mix(glm::mix(fetch(x0, y0), fetch(x1, y0), fx),
                        glm::mix(fetch(x0, y1), fetch(x1, y1), fx), fy);
    }

    glm::vec3 SampleEquirectTrilinear(const FEquirectPyramid& pyramid, float u, float v, float lod)
    {
        const float maxLevel = static_cast<float>(pyramid.Levels.size() - 1);
        lod = std::clamp(lod, 0.0f, maxLevel);
        const int level0 = static_cast<int>(lod);
        const int level1 = std::min(level0 + 1, static_cast<int>(maxLevel));
        const float t = lod - static_cast<float>(level0);
        const glm::vec3 a = SampleEquirectBilinear(pyramid, level0, u, v);
        return t > 0.0f ? glm::mix(a, SampleEquirectBilinear(pyramid, level1, u, v), t) : a;
    }

    template <typename TRowFn>
    void ForEachRowParallel(int rows, TRowFn&& rowFn)
    {
        const unsigned workerCount =
            std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
        std::atomic<int> nextRow{0};
        const auto worker = [&]()
        {
            for (int row = nextRow.fetch_add(1); row < rows; row = nextRow.fetch_add(1))
            {
                rowFn(row);
            }
        };
        std::vector<std::thread> threads;
        threads.reserve(workerCount - 1);
        for (unsigned i = 1; i < workerCount; ++i)
        {
            threads.emplace_back(worker);
        }
        worker();
        for (std::thread& thread : threads)
        {
            thread.join();
        }
    }

    // One prefiltered level of the split-sum specular environment (Karis 2013): GGX with N = V = R,
    // NoL-weighted, at perceptual roughness `roughness` (alpha = roughness^2, as BSDF.slang). Each
    // sample reads the source level whose texel solid angle matches the sample's (Colbert & Krivanek,
    // "GPU-based importance sampling"), with the usual +1 bias.
    void PrefilterEnvironmentMapLevel(const FEquirectPyramid& source, float* targetPixels,
                                      int targetWidth, int targetHeight, float roughness)
    {
        struct FLobeSample
        {
            glm::vec3 Direction; // L in the frame where N = V = +z
            float NoL;
            float SampleSolidAngle;
        };

        const int sampleCount = roughness < 0.3f ? 32 : 64;
        const float alpha = std::max(roughness * roughness, 1.0e-4f);
        const float alpha2 = alpha * alpha;
        std::vector<FLobeSample> lobe;
        lobe.reserve(sampleCount);
        for (int i = 0; i < sampleCount; ++i)
        {
            // Hammersley point set.
            uint32_t bits = static_cast<uint32_t>(i);
            bits = (bits << 16u) | (bits >> 16u);
            bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
            bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
            bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
            bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
            const float xi1 = (static_cast<float>(i) + 0.5f) / static_cast<float>(sampleCount);
            const float xi2 = static_cast<float>(bits) * 2.3283064365386963e-10f;

            const float cosThetaH = std::sqrt((1.0f - xi1) / (1.0f + (alpha2 - 1.0f) * xi1));
            const float sinThetaH = std::sqrt(std::max(1.0f - cosThetaH * cosThetaH, 0.0f));
            const float phi = 2.0f * M_NEXT_PI * xi2;
            const glm::vec3 h(sinThetaH * std::cos(phi), sinThetaH * std::sin(phi), cosThetaH);
            // V = +z, so VoH = NoH = cosThetaH and L = 2 VoH H - V.
            const glm::vec3 l = 2.0f * cosThetaH * h - glm::vec3(0.0f, 0.0f, 1.0f);
            if (l.z <= 0.0f)
            {
                continue;
            }
            const float denominator = cosThetaH * cosThetaH * (alpha2 - 1.0f) + 1.0f;
            const float distribution = alpha2 / (M_NEXT_PI * denominator * denominator);
            // pdf(L) = D NoH / (4 VoH) = D / 4 when N = V.
            const float pdf = distribution * 0.25f;
            lobe.push_back({l, l.z, 1.0f / (static_cast<float>(sampleCount) * std::max(pdf, 1.0e-8f))});
        }

        const auto [sourceWidth, sourceHeight] = source.Sizes[0];
        const float sourceTexelSolidAngle =
            (2.0f * M_NEXT_PI / sourceWidth) * (M_NEXT_PI / sourceHeight);

        ForEachRowParallel(targetHeight, [&](int y)
        {
            const float v = (y + 0.5f) / targetHeight;
            const float theta = v * M_NEXT_PI;
            const float sinTheta = std::sin(theta);
            const float cosTheta = std::cos(theta);
            for (int x = 0; x < targetWidth; ++x)
            {
                const float u = (x + 0.5f) / targetWidth;
                const float phi = u * 2.0f * M_NEXT_PI;
                const glm::vec3 normal(sinTheta * std::cos(phi), cosTheta, sinTheta * std::sin(phi));
                const glm::vec3 up = std::abs(normal.y) > 0.999f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
                const glm::vec3 tangent = glm::normalize(glm::cross(up, normal));
                const glm::vec3 bitangent = glm::cross(normal, tangent);

                glm::vec3 color(0.0f);
                float totalWeight = 0.0f;
                for (const FLobeSample& sample : lobe)
                {
                    const glm::vec3 direction = sample.Direction.x * tangent +
                                                sample.Direction.y * bitangent +
                                                sample.Direction.z * normal;
                    const float sampleSinTheta =
                        std::sqrt(std::max(1.0f - direction.y * direction.y, 0.0f));
                    float samplePhi = std::atan2(direction.z, direction.x);
                    if (samplePhi < 0.0f)
                    {
                        samplePhi += 2.0f * M_NEXT_PI;
                    }
                    const float sampleU = samplePhi / (2.0f * M_NEXT_PI);
                    const float sampleV = std::acos(std::clamp(direction.y, -1.0f, 1.0f)) / M_NEXT_PI;
                    const float texelSolidAngle =
                        sourceTexelSolidAngle * std::max(sampleSinTheta, 1.0e-4f);
                    const float lod =
                        0.5f * std::log2(sample.SampleSolidAngle / texelSolidAngle) + 1.0f;
                    color += SampleEquirectTrilinear(source, sampleU, sampleV, lod) * sample.NoL;
                    totalWeight += sample.NoL;
                }
                if (totalWeight > 0.0f)
                {
                    color /= totalWeight;
                }

                const size_t targetIndex = (static_cast<size_t>(y) * targetWidth + x) * 4;
                targetPixels[targetIndex + 0] = color.r;
                targetPixels[targetIndex + 1] = color.g;
                targetPixels[targetIndex + 2] = color.b;
                targetPixels[targetIndex + 3] = 1.0f;
            }
        });
    }

    // Mip m holds roughness m / (kHdrPrefilterMipLevels - 1). Common.SampleIBL reads it back with
    // lod = roughness * HDR_PREFILTER_MAX_LOD; the two constants must stay equal.
    constexpr int kHdrPrefilterMipLevels = 8;

    void PrefilterHdrEnvironmentMap(const float* hdrPixels, int width, int height,
                                    std::vector<std::vector<float>>& mipLevels,
                                    std::vector<std::pair<int, int>>& mipDimensions)
    {
        mipLevels.clear();
        mipDimensions.clear();
        const FEquirectPyramid source = BuildEquirectPyramid(hdrPixels, width, height);

        int currentWidth = width;
        int currentHeight = height;

        for (int mipLevel = 0; mipLevel < kHdrPrefilterMipLevels; ++mipLevel)
        {
            if (currentWidth < 4 || currentHeight < 4)
            {
                break;
            }

            mipDimensions.push_back({currentWidth, currentHeight});
            mipLevels.emplace_back(static_cast<size_t>(currentWidth) * currentHeight * 4);

            if (mipLevel > 0)
            {
                const float roughness = static_cast<float>(mipLevel) / (kHdrPrefilterMipLevels - 1);
                PrefilterEnvironmentMapLevel(source, mipLevels[mipLevel].data(),
                                             currentWidth, currentHeight, roughness);
            }

            currentWidth = std::max(1, currentWidth / 2);
            currentHeight = std::max(1, currentHeight / 2);
        }
    }

    bool LoadHDRTexturePayloadFromCache(const std::string& textureName, Assets::FHDRTexturePayload& payload)
    {
        const std::string cacheFileName = Assets::HDRCacheFileName(textureName);
        std::filesystem::path cacheFilePath(cacheFileName);
        if (!std::filesystem::exists(cacheFilePath))
        {
            return false;
        }

        bool validCache = false;
        std::ifstream cacheFile(cacheFileName, std::ios::binary);
        if (cacheFile.is_open())
        {
            HdrCacheHeader header{};
            cacheFile.read(reinterpret_cast<char*>(&header), sizeof(header));

            validCache = cacheFile.gcount() == sizeof(header)
                && header.magic == kHdrCacheMagic
                && header.version == kHdrCacheVersion
                && header.originalSize > 0
                && header.compressedSize > 0
                && header.originalSize <= static_cast<uint64_t>(std::numeric_limits<size_t>::max())
                && header.compressedSize <= static_cast<uint64_t>(std::numeric_limits<size_t>::max())
                && header.originalSize <= static_cast<uint64_t>(std::numeric_limits<int>::max())
                && header.compressedSize <= static_cast<uint64_t>(std::numeric_limits<int>::max());

            if (validCache)
            {
                const size_t compressedSize = static_cast<size_t>(header.compressedSize);
                const size_t originalSize = static_cast<size_t>(header.originalSize);

                std::vector<uint8_t> compressedData(compressedSize);
                cacheFile.read(reinterpret_cast<char*>(compressedData.data()), compressedSize);
                if (!cacheFile)
                {
                    validCache = false;
                }
                else
                {
                    std::vector<uint8_t> uncompressedData(originalSize);
                    const size_t decompressedSize = lzav_decompress(
                        compressedData.data(), uncompressedData.data(),
                        static_cast<int>(compressedSize), static_cast<int>(originalSize));

                    if (decompressedSize != originalSize
                        || HashBuffer(uncompressedData.data(), uncompressedData.size()) != header.dataHash)
                    {
                        validCache = false;
                    }
                    else
                    {
                        size_t offset = 0;
                        auto readFromBuffer = [&](void* dst, size_t readSize) -> bool
                        {
                            if (offset + readSize > uncompressedData.size())
                            {
                                return false;
                            }
                            std::memcpy(dst, uncompressedData.data() + offset, readSize);
                            offset += readSize;
                            return true;
                        };

                        size_t mipCount = 0;
                        if (!readFromBuffer(&payload.Width, sizeof(int))
                            || !readFromBuffer(&payload.Height, sizeof(int))
                            || !readFromBuffer(&payload.MipLevels, sizeof(uint32_t))
                            || !readFromBuffer(&payload.SH, sizeof(Assets::SphericalHarmonics))
                            || !readFromBuffer(&mipCount, sizeof(size_t))
                            || payload.Width <= 0
                            || payload.Height <= 0
                            || mipCount == 0)
                        {
                            validCache = false;
                        }
                        else
                        {
                            payload.Format = VK_FORMAT_R32G32B32A32_SFLOAT;
                            payload.MipDimensions.resize(mipCount);
                            for (auto& dim : payload.MipDimensions)
                            {
                                if (!readFromBuffer(&dim.first, sizeof(int))
                                    || !readFromBuffer(&dim.second, sizeof(int))
                                    || dim.first <= 0
                                    || dim.second <= 0)
                                {
                                    validCache = false;
                                    break;
                                }
                            }
                        }

                        if (validCache)
                        {
                            const size_t baseFloats = static_cast<size_t>(payload.Width) * payload.Height * 4;
                            payload.BasePixels.resize(baseFloats);
                            if (!readFromBuffer(payload.BasePixels.data(), baseFloats * sizeof(float)))
                            {
                                validCache = false;
                            }
                        }

                        if (validCache)
                        {
                            payload.MipLevelData.clear();
                            payload.MipLevelData.resize(mipCount);
                            for (auto& mipData : payload.MipLevelData)
                            {
                                size_t mipSize = 0;
                                if (!readFromBuffer(&mipSize, sizeof(size_t)))
                                {
                                    validCache = false;
                                    break;
                                }
                                mipData.resize(mipSize);
                                if (mipSize > 0 && !readFromBuffer(mipData.data(), mipSize * sizeof(float)))
                                {
                                    validCache = false;
                                    break;
                                }
                            }
                        }
                    }
                }
            }

            cacheFile.close();
        }

        if (!validCache)
        {
            std::error_code removeError;
            std::filesystem::remove(cacheFilePath, removeError);
        }
        return validCache;
    }

    void SaveHDRTexturePayloadToCache(const std::string& textureName, const Assets::FHDRTexturePayload& payload)
    {
        std::vector<uint8_t> uncompressedData;
        auto writeToBuffer = [&](const void* src, size_t writeSize)
        {
            const uint8_t* bytes = static_cast<const uint8_t*>(src);
            uncompressedData.insert(uncompressedData.end(), bytes, bytes + writeSize);
        };

        writeToBuffer(&payload.Width, sizeof(int));
        writeToBuffer(&payload.Height, sizeof(int));
        writeToBuffer(&payload.MipLevels, sizeof(uint32_t));
        writeToBuffer(&payload.SH, sizeof(Assets::SphericalHarmonics));

        const size_t mipCount = payload.MipDimensions.size();
        writeToBuffer(&mipCount, sizeof(size_t));
        for (const auto& dim : payload.MipDimensions)
        {
            writeToBuffer(&dim.first, sizeof(int));
            writeToBuffer(&dim.second, sizeof(int));
        }

        writeToBuffer(payload.BasePixels.data(), payload.BasePixels.size() * sizeof(float));

        for (const auto& mipData : payload.MipLevelData)
        {
            const size_t mipSize = mipData.size();
            writeToBuffer(&mipSize, sizeof(size_t));
            writeToBuffer(mipData.data(), mipSize * sizeof(float));
        }

        const size_t uncompressedSize = uncompressedData.size();
        if (uncompressedSize > static_cast<size_t>(std::numeric_limits<int>::max()))
        {
            return;
        }

        const size_t compressedBound = lzav_compress_bound_hi(static_cast<int>(uncompressedSize));
        std::vector<uint8_t> compressedData(compressedBound);
        const size_t actualCompressedSize = lzav_compress_hi(
            uncompressedData.data(), compressedData.data(),
            static_cast<int>(uncompressedSize), static_cast<int>(compressedBound));
        if (actualCompressedSize == 0)
        {
            return;
        }

        HdrCacheHeader header{};
        header.magic = kHdrCacheMagic;
        header.version = kHdrCacheVersion;
        header.originalSize = static_cast<uint64_t>(uncompressedSize);
        header.compressedSize = static_cast<uint64_t>(actualCompressedSize);
        header.dataHash = HashBuffer(uncompressedData.data(), uncompressedData.size());

        const std::string cacheFileName = Assets::HDRCacheFileName(textureName);
        std::filesystem::path cacheFilePath(cacheFileName);
        std::filesystem::path tempCachePath = cacheFilePath;
        tempCachePath += ".tmp";

        std::ofstream cacheFile(tempCachePath, std::ios::binary | std::ios::trunc);
        if (!cacheFile.is_open())
        {
            std::error_code removeTempError;
            std::filesystem::remove(tempCachePath, removeTempError);
            return;
        }

        cacheFile.write(reinterpret_cast<const char*>(&header), sizeof(header));
        cacheFile.write(reinterpret_cast<const char*>(compressedData.data()), actualCompressedSize);
        cacheFile.flush();
        cacheFile.close();

        std::error_code removeError;
        std::filesystem::remove(cacheFilePath, removeError);

        std::error_code renameError;
        std::filesystem::rename(tempCachePath, cacheFilePath, renameError);
        if (renameError)
        {
            std::filesystem::remove(tempCachePath);
        }
    }

    SDL_Window* startupSplashWindow = nullptr;
    uint32_t startupSplashStage = 0;

    void BlendStartupLightPixel(SDL_Surface* surface, int x, int y, float coverage)
    {
        Uint8 red = 0, green = 0, blue = 0, alpha = 0;
        if (coverage <= 0 || !SDL_ReadSurfacePixel(surface, x, y, &red, &green, &blue, &alpha)) return;
        auto blend = [coverage](Uint8 channel) { return static_cast<Uint8>(std::lround(channel + (255 - channel) * coverage)); };
        SDL_WriteSurfacePixel(surface, x, y, blend(red), blend(green), blend(blue), alpha);
    }

    void DrawStartupLight(SDL_Surface* surface, int centerX, int centerY, int radius, bool filled)
    {
        constexpr int grid = 4, samples = grid * grid;
        const float outer = radius + .5f, inner = radius - 2.5f, outer2 = outer * outer, inner2 = inner * inner;
        for (int y = -radius - 1; y <= radius + 1; ++y)
        {
            for (int x = -radius - 1; x <= radius + 1; ++x)
            {
                int covered = 0;
                for (int i = 0; i < samples; ++i)
                {
                    const float sampleX = x + (i % grid + .5f) / grid;
                    const float sampleY = y + (i / grid + .5f) / grid;
                    const float distance2 = sampleX * sampleX + sampleY * sampleY;
                    covered += distance2 <= outer2 && (filled || distance2 >= inner2);
                }
                BlendStartupLightPixel(surface, centerX + x, centerY + y, static_cast<float>(covered) / samples);
            }
        }
    }

    void DrawStartupLights(SDL_Surface* surface, uint32_t completedStages)
    {
        constexpr int count = 3, radius = 8, gap = 18;
        const int width = count * radius * 2 + (count - 1) * gap;
        const int firstX = (surface->w - width) / 2 + radius;
        const int centerY = surface->h - 42;
        const SDL_Rect lightArea{firstX - radius - 1, centerY - radius - 1, width + 2, radius * 2 + 2};
        SDL_FillSurfaceRect(surface, &lightArea, SDL_MapSurfaceRGB(surface, 19, 22, 29));
        for (int i = 0; i < count; ++i)
        {
            DrawStartupLight(surface, firstX + i * (radius * 2 + gap), centerY, radius, i < completedStages);
        }
    }

    void CloseStartupSplashImpl()
    {
        if (startupSplashWindow != nullptr)
        {
            SDL_DestroyWindow(startupSplashWindow);
            startupSplashWindow = nullptr;
        }
        startupSplashStage = 0;
    }

    std::filesystem::path ResolveApplicationIconPath(const std::string& explicitIconPath)
    {
        if (!explicitIconPath.empty())
        {
            const std::filesystem::path explicitPath = Utilities::FileHelper::GetRuntimeFilePath(explicitIconPath);
            if (std::filesystem::exists(explicitPath))
            {
                return explicitPath;
            }
        }

        const std::string appIdentity = NextRenderer::GetApplicationIdentity();
        if (!appIdentity.empty())
        {
            const std::filesystem::path appIconPath = Utilities::FileHelper::GetRuntimeFilePath(
                "assets/icons/" + appIdentity + ".png");
            if (std::filesystem::exists(appIconPath))
            {
                return appIconPath;
            }

            const std::filesystem::path manifestPath = Utilities::FileHelper::GetRuntimeFilePath(
                "assets/icons/manifest.json");
            if (std::filesystem::exists(manifestPath))
            {
                try
                {
                    std::ifstream manifestFile(manifestPath);
                    if (manifestFile.is_open())
                    {
                        nlohmann::json manifestJson;
                        manifestFile >> manifestJson;
                        if (manifestJson.contains("icons") && manifestJson["icons"].is_array())
                        {
                            for (const auto& item : manifestJson["icons"])
                            {
                                if (item.value("target", "") == appIdentity)
                                {
                                    const std::string fileStr = item.value("file", "");
                                    if (!fileStr.empty())
                                    {
                                        const std::filesystem::path resolved =
                                            Utilities::FileHelper::GetRuntimeFilePath("assets/icons/" + fileStr);
                                        if (std::filesystem::exists(resolved))
                                        {
                                            return resolved;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                catch (...)
                {
                }
            }
        }

        const std::filesystem::path fallbackEnginePath = Utilities::FileHelper::GetRuntimeFilePath(
            "assets/icons/gkNextEngine.png");
        if (std::filesystem::exists(fallbackEnginePath))
        {
            return fallbackEnginePath;
        }

        const std::filesystem::path fallbackRendererPath = Utilities::FileHelper::GetRuntimeFilePath(
            "assets/icons/gkNextRenderer.png");
        if (std::filesystem::exists(fallbackRendererPath))
        {
            return fallbackRendererPath;
        }

        return Utilities::FileHelper::GetRuntimeFilePath("assets/brand/gknext_logo_icon_200.png");
    }

    void ApplyWindowIconImpl(SDL_Window* window, const std::string& explicitIconPath)
    {
        if (window == nullptr)
        {
            return;
        }

        const std::filesystem::path iconPath = ResolveApplicationIconPath(explicitIconPath);
        if (!std::filesystem::exists(iconPath))
        {
            return;
        }

        int iconWidth = 0;
        int iconHeight = 0;
        if (stbi_uc* pixels = stbi_load(iconPath.string().c_str(), &iconWidth, &iconHeight, nullptr, STBI_rgb_alpha);
            pixels != nullptr)
        {
            if (SDL_Surface* surface = SDL_CreateSurfaceFrom(
                    iconWidth, iconHeight, SDL_PIXELFORMAT_RGBA32, pixels, iconWidth * 4);
                surface != nullptr)
            {
                if (!SDL_SetWindowIcon(window, surface))
                {
                    SPDLOG_WARN("Failed to set window icon: {}", SDL_GetError());
                }
                else
                {
                    SPDLOG_INFO("Set window icon for {} from {}",
                                NextRenderer::GetApplicationIdentity(), iconPath.string());
                }
                SDL_DestroySurface(surface);
            }
            stbi_image_free(pixels);
        }
    }

    void CreateStartupSplashImpl()
    {
#if ANDROID || IOS
        return;
#else
        constexpr int splashWidth = 480;
        constexpr int splashHeight = 270;
        const SDL_WindowFlags flags = SDL_WINDOW_HIDDEN |
                                      SDL_WINDOW_BORDERLESS |
                                      SDL_WINDOW_ALWAYS_ON_TOP |
                                      SDL_WINDOW_UTILITY |
                                      SDL_WINDOW_NOT_FOCUSABLE;

        startupSplashWindow = SDL_CreateWindow("gkNext", splashWidth, splashHeight, flags);
        if (startupSplashWindow == nullptr)
        {
            SPDLOG_WARN("Failed to create startup splash window: {}", SDL_GetError());
            return;
        }

        SDL_SetWindowPosition(startupSplashWindow, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        SDL_Surface* windowSurface = SDL_GetWindowSurface(startupSplashWindow);
        if (windowSurface == nullptr)
        {
            SPDLOG_WARN("Failed to create startup splash surface: {}", SDL_GetError());
            SDL_ShowWindow(startupSplashWindow);
            return;
        }

        SDL_FillSurfaceRect(windowSurface, nullptr, SDL_MapSurfaceRGB(windowSurface, 19, 22, 29));

        const std::filesystem::path logoPath = ResolveApplicationIconPath("");
        int logoWidth = 0;
        int logoHeight = 0;
        if (std::filesystem::exists(logoPath))
        {
            if (stbi_uc* pixels = stbi_load(logoPath.string().c_str(), &logoWidth, &logoHeight, nullptr, STBI_rgb_alpha);
                pixels != nullptr)
            {
                SDL_Surface* surface = SDL_CreateSurfaceFrom(
                    logoWidth, logoHeight, SDL_PIXELFORMAT_RGBA32, pixels, logoWidth * 4);
                if (surface != nullptr)
                {
                    SDL_SetSurfaceBlendMode(surface, SDL_BLENDMODE_BLEND);
                    const int iconSize = static_cast<int>(std::min(windowSurface->w, windowSurface->h) * 0.42f);
                    const SDL_Rect destination{
                        (windowSurface->w - iconSize) / 2,
                        (windowSurface->h - iconSize) / 2,
                        iconSize,
                        iconSize};
                    SDL_BlitSurfaceScaled(surface, nullptr, windowSurface, &destination, SDL_SCALEMODE_LINEAR);
                    SDL_DestroySurface(surface);
                }
                stbi_image_free(pixels);
            }
        }

        DrawStartupLights(windowSurface, startupSplashStage);
        SDL_ShowWindow(startupSplashWindow);
        SDL_UpdateWindowSurface(startupSplashWindow);
#endif
    }

    void AdvanceStartupSplashStageImpl()
    {
        if (startupSplashWindow == nullptr || startupSplashStage >= 3)
        {
            return;
        }

        SDL_Surface* windowSurface = SDL_GetWindowSurface(startupSplashWindow);
        if (windowSurface == nullptr)
        {
            return;
        }

        ++startupSplashStage;
        DrawStartupLights(windowSurface, startupSplashStage);
        SDL_UpdateWindowSurface(startupSplashWindow);
    }

    class FTextureDecodeProvider final : public Assets::ITextureDecodeProvider
    {
    public:
        bool DecodeLdrTexture(const std::string& texname,
                              const std::string& mime,
                              const uint8_t* data,
                              size_t byteLength,
                              bool srgb,
                              bool supportsBCTextures,
                              Assets::FDecodedLdrTexture& outDecoded) override
        {
            int width = 0;
            int height = 0;
            int channels = 4;
            uint8_t* stbdata = nullptr;
            uint8_t* pixels = nullptr;
            uint32_t size = 0;
            VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
            ktxTexture2* kTexture = nullptr;
            ktx_error_code_e result = KTX_SUCCESS;
            bool useWebPFree = false;

            if (mime.find("image/ktx") != std::string::npos)
            {
                auto loadKtxFromMemory = [&]() -> bool
                {
                    result = ktxTexture2_CreateFromMemory(data, byteLength, KTX_TEXTURE_CREATE_CHECK_GLTF_BASISU_BIT, &kTexture);
                    if (KTX_SUCCESS != result) return false;
                    result = ktxTexture2_TranscodeBasis(
                        kTexture, supportsBCTextures ? KTX_TTF_BC7_RGBA : KTX_TTF_RGBA32, 0);
                    if (KTX_SUCCESS != result) return false;
                    pixels = ktxTexture_GetData(ktxTexture(kTexture));

                    ktx_size_t offset = 0;
                    ktxTexture_GetImageOffset(ktxTexture(kTexture), 0, 0, 0, &offset);
                    pixels += offset;
                    size = static_cast<uint32_t>(ktxTexture_GetImageSize(ktxTexture(kTexture), 0));

                    format = static_cast<VkFormat>(kTexture->vkFormat);
                    width = static_cast<int>(kTexture->baseWidth);
                    height = static_cast<int>(kTexture->baseHeight);
                    return true;
                };

                if (!loadKtxFromMemory())
                {
                    SPDLOG_ERROR("load texture {} failed.", texname);
                }
            }
            else if (mime.find("image/webp") != std::string::npos)
            {
                stbdata = WebPDecodeRGBA(data, byteLength, &width, &height);
                if (stbdata)
                {
                    size = static_cast<uint32_t>(width * height * 4);
                    pixels = stbdata;
                    format = srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
                    useWebPFree = true;
                }
                else
                {
                    SPDLOG_ERROR("Failed to decode WebP image: {}", texname);
                }
            }
            else
            {
                std::hash<std::string> hasher;
                std::string cacheFileName = Utilities::CookHelper::GetCookedFileName(
                    fmt::format("{:016x}", hasher(texname)), "texktx");
#if ANDROID
                constexpr bool useKtxDiskCache = false;
#else
                constexpr bool useKtxDiskCache = true;
#endif
                if (!useKtxDiskCache || !std::filesystem::exists(cacheFileName))
                {
                    stbdata = stbi_load_from_memory(
                        data, static_cast<int>(byteLength), &width, &height, &channels, STBI_rgb_alpha);
                    if (stbdata != nullptr && width > 0 && height > 0)
                    {
                        format = srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
                        size = static_cast<uint32_t>(width) * static_cast<uint32_t>(height) * 4u;

                        ktxTextureCreateInfo createInfo = {
                            0,
                            static_cast<uint32_t>(format),
                            0,
                            static_cast<uint32_t>(width),
                            static_cast<uint32_t>(height),
                            1, 2, 1, 1, 1, KTX_FALSE, KTX_FALSE
                        };

                        result = ktxTexture2_Create(&createInfo, KTX_TEXTURE_CREATE_ALLOC_STORAGE, &kTexture);
                        if (result != KTX_SUCCESS) Throw(std::runtime_error("failed to create ktx2 image "));

                        std::memcpy(ktxTexture_GetData(ktxTexture(kTexture)), stbdata, size);

                        ktxBasisParams params = {};
                        params.structSize = sizeof(params);
                        params.uastc = KTX_TRUE;
                        params.compressionLevel = 2;
                        params.qualityLevel = 128;
                        params.threadCount = 12;
                        result = ktxTexture2_CompressBasisEx(kTexture, &params);
                        if (KTX_SUCCESS != result) Throw(std::runtime_error("failed to compress ktx2 image "));

                        if (useKtxDiskCache)
                        {
                            result = ktxTexture_WriteToNamedFile(ktxTexture(kTexture), cacheFileName.c_str());
                            if (result != KTX_SUCCESS)
                            {
                                SPDLOG_WARN("Failed to cache KTX2 texture '{}': {}", texname, static_cast<int>(result));
                            }
                        }
                    }
                    else
                    {
                        SPDLOG_ERROR("Failed to decode image: {}", texname);
                    }
                }
                else
                {
                    result = ktxTexture2_CreateFromNamedFile(
                        cacheFileName.c_str(), KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT, &kTexture);
                    if (result != KTX_SUCCESS) Throw(std::runtime_error("failed to load ktx2 image "));
                }

                if (kTexture != nullptr)
                {
                    result = ktxTexture2_TranscodeBasis(
                        kTexture, supportsBCTextures ? KTX_TTF_BC7_RGBA : KTX_TTF_RGBA32, 0);
                    if (result != KTX_SUCCESS) Throw(std::runtime_error("failed to transcode ktx2 image "));

                    pixels = ktxTexture_GetData(ktxTexture(kTexture));
                    ktx_size_t offset = 0;
                    ktxTexture_GetImageOffset(ktxTexture(kTexture), 0, 0, 0, &offset);
                    pixels += offset;
                    size = static_cast<uint32_t>(ktxTexture_GetImageSize(ktxTexture(kTexture), 0));

                    format = supportsBCTextures
                        ? (srgb ? VK_FORMAT_BC7_SRGB_BLOCK : VK_FORMAT_BC7_UNORM_BLOCK)
                        : (srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM);
                    width = static_cast<int>(kTexture->baseWidth);
                    height = static_cast<int>(kTexture->baseHeight);
                }
            }

            const bool ok = pixels != nullptr && size > 0 && width > 0 && height > 0;
            if (ok)
            {
                outDecoded.Pixels.assign(pixels, pixels + size);
                outDecoded.Width = width;
                outDecoded.Height = height;
                outDecoded.MipLevels = 1;
                outDecoded.Format = format;
            }

            if (stbdata != nullptr)
            {
                if (useWebPFree) WebPFree(stbdata);
                else stbi_image_free(stbdata);
            }
            if (kTexture != nullptr)
            {
                ktxTexture_Destroy(ktxTexture(kTexture));
            }
            return ok;
        }

        Assets::FHDRTexturePayload LoadHdrTexture(const std::string& texname,
                                                  const uint8_t* data,
                                                  size_t byteLength) override
        {
            Assets::FHDRTexturePayload payload{};
            if (LoadHDRTexturePayloadFromCache(texname, payload))
            {
                return payload;
            }

            if (data == nullptr || byteLength == 0)
            {
                return payload;
            }

            int channels = 4;
            float* pixels = stbi_loadf_from_memory(
                data, static_cast<int>(byteLength), &payload.Width, &payload.Height, &channels, STBI_rgb_alpha);
            if (pixels == nullptr)
            {
                return payload;
            }

            payload.Format = VK_FORMAT_R32G32B32A32_SFLOAT;
            const size_t baseFloats = static_cast<size_t>(payload.Width) * static_cast<size_t>(payload.Height) * 4u;
            payload.BasePixels.assign(pixels, pixels + baseFloats);
            payload.SH = Assets::ProjectHdrToSh(payload.BasePixels.data(), payload.Width, payload.Height);
            PrefilterHdrEnvironmentMap(payload.BasePixels.data(), payload.Width, payload.Height,
                                       payload.MipLevelData, payload.MipDimensions);
            payload.MipLevels = static_cast<uint32_t>(payload.MipLevelData.size());
            stbi_image_free(pixels);

            SaveHDRTexturePayloadToCache(texname, payload);
            return payload;
        }
    };
}

namespace Modules::TextureCodecs
{
    void Install()
    {
        static FTextureDecodeProvider provider;
        Assets::GlobalTexturePool::SetDecodeProvider(&provider);
        Vulkan::Window::SetBrandingHooks({
            .ApplyWindowIcon = &ApplyWindowIconImpl,
            .CreateStartupSplash = &CreateStartupSplashImpl,
            .AdvanceStartupSplashStage = &AdvanceStartupSplashStageImpl,
            .CloseStartupSplash = &CloseStartupSplashImpl,
        });
    }
}
