#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Assets/GPU/HdrTextureCache.hpp"
#include "Engine/Assets/GPU/TextureImage.hpp"
#include "Engine/Utilities/FileHelper.hpp"

#define M_NEXT_PI 3.14159265358979323846f

namespace Assets
{
    std::array<float, 9> ShBasis(const glm::vec3& direction)
    {
        constexpr float shC0 = 0.282095f;
        constexpr float shC1 = 0.488603f;
        constexpr float shC2 = 1.092548f;
        constexpr float shC3 = 0.315392f;
        constexpr float shC4 = 0.546274f;
        const float x = direction.x;
        const float y = direction.y;
        const float z = direction.z;
        return {
            shC0,
            -shC1 * y,
            shC1 * z,
            -shC1 * x,
            shC2 * x * y,
            -shC2 * y * z,
            shC3 * (3.0f * y * y - 1.0f),
            -shC2 * x * z,
            shC4 * (x * x - z * z),
        };
    }

    glm::vec3 EvaluateSh(const SphericalHarmonics& sh, const glm::vec3& direction)
    {
        const auto basis = ShBasis(direction);
        glm::vec3 result(0.0f);
        for (uint32_t coefficient = 0; coefficient < basis.size(); ++coefficient)
        {
            for (uint32_t channel = 0; channel < 3; ++channel)
            {
                result[channel] += sh.coefficients[channel][coefficient] * basis[coefficient];
            }
        }
        return result;
    }

    SphericalHarmonics ProjectHdrToSh(const float* hdrPixels, int width, int height)
    {
        SphericalHarmonics result{};

        for (int y = 0; y < height; ++y)
        {
            const float v = (y + 0.5f) / height;
            const float theta = v * M_NEXT_PI;
            const float sinTheta = std::sin(theta);
            const float cosTheta = std::cos(theta);
            const float weight = sinTheta * (M_NEXT_PI / height) * (2.0f * M_NEXT_PI / width);

            for (int x = 0; x < width; ++x)
            {
                const float u = (x + 0.5f) / width;
                const float phi = u * 2.0f * M_NEXT_PI;

                // Match Common.SampleIBL's atan2(direction.x, direction.z) mapping.
                const auto basis = ShBasis(glm::vec3(sinTheta * std::sin(phi), cosTheta, sinTheta * std::cos(phi)));

                const int pixelIndex = (y * width + x) * 4;
                for (int channel = 0; channel < 3; ++channel)
                {
                    const float radiance = hdrPixels[pixelIndex + channel];
                    for (int i = 0; i < 9; ++i)
                    {
                        result.coefficients[channel][i] += radiance * basis[i] * weight;
                    }
                }
            }
        }

        return result;
    }

    const char* HDRResidencyName(GlobalTexturePool::EHDRTextureResidency residency)
    {
        return residency == GlobalTexturePool::EHDRTextureResidency::FullMip ? "full" : "lowest-mip";
    }

    std::string HDRCacheFileName(const std::string& textureName)
    {
        std::hash<std::string> hasher;
        return Utilities::CookHelper::GetCookedFileName(fmt::format("{:016x}", hasher(textureName)), "texhdr");
    }

    std::unique_ptr<TextureImage> CreateHDRTextureImage(
        Vulkan::CommandPool& commandPool, const FHDRTexturePayload& payload,
        GlobalTexturePool::EHDRTextureResidency residency)
    {
        // A missing or undecodable HDR yields a default-constructed payload. Creating a
        // 0x0 VK_FORMAT_UNDEFINED image from it fails inside VMA and throws off a worker
        // thread, so report the failure and let the caller install its placeholder.
        if (payload.Width <= 0 || payload.Height <= 0
            || payload.Format == VK_FORMAT_UNDEFINED
            || payload.BasePixels.empty())
        {
            return nullptr;
        }

        const uint32_t baseSize = static_cast<uint32_t>(payload.BasePixels.size() * sizeof(float));
        if (residency == GlobalTexturePool::EHDRTextureResidency::FullMip
            && payload.MipLevelData.size() > 1
            && payload.MipDimensions.size() == payload.MipLevelData.size())
        {
            return std::make_unique<TextureImage>(
                commandPool, payload.Width, payload.Height, static_cast<uint32_t>(payload.MipLevelData.size()),
                payload.Format, reinterpret_cast<const unsigned char*>(payload.BasePixels.data()), baseSize,
                payload.MipLevelData, payload.MipDimensions);
        }

        if (residency == GlobalTexturePool::EHDRTextureResidency::LowestMip
            && payload.MipLevelData.size() > 1
            && payload.MipDimensions.size() == payload.MipLevelData.size()
            && !payload.MipLevelData.back().empty())
        {
            const auto& dim = payload.MipDimensions.back();
            const auto& mipData = payload.MipLevelData.back();
            const uint32_t mipSize = static_cast<uint32_t>(mipData.size() * sizeof(float));
            return std::make_unique<TextureImage>(
                commandPool, dim.first, dim.second, 1, payload.Format,
                reinterpret_cast<const unsigned char*>(mipData.data()), mipSize);
        }

        return std::make_unique<TextureImage>(
            commandPool, payload.Width, payload.Height, 1, payload.Format,
            reinterpret_cast<const unsigned char*>(payload.BasePixels.data()), baseSize);
    }
}
