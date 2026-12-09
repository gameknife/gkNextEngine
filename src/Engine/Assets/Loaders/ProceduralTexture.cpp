#include "Engine/Common/CoreMinimal.hpp"

#include "Engine/Assets/Loaders/ProceduralTexture.hpp"

#include "Engine/Assets/GPU/Texture.hpp"
#include "Engine/Assets/GPU/TextureImage.hpp"
#include "Engine/Utilities/FileHelper.hpp"

#include <xxhash.h>

#include <array>
#include <fstream>
#include <mutex>
#include <unordered_map>

namespace Assets
{
    // Named (not anonymous) so unity builds cannot collide these helpers with
    // another translation unit's statics in the same batch.
    namespace ProceduralTextureDetail
    {
        constexpr uint64_t mapCacheMagic = 0x014d415054584b47ULL;
        constexpr size_t mapBytes = static_cast<size_t>(ProceduralTexture::kDefaultSize) *
                                    ProceduralTexture::kDefaultSize * 4;
        // Magic, content key, optional-map flags, then one checksum per map.
        using MapCacheHeader = std::array<uint64_t, 6>;
        constexpr uint64_t mraFlag = 1;
        constexpr uint64_t normalFlag = 2;

        std::filesystem::path MapCachePath(uint64_t key)
        {
            return Utilities::FileHelper::ResolveWritablePath(
                fmt::format("cache/procedural-textures/{}-{:016x}.bin", ProceduralTexture::kDefaultSize, key));
        }

        bool ReadMap(std::istream& input, std::vector<uint8_t>& pixels, uint64_t checksum)
        {
            pixels.resize(mapBytes);
            input.read(reinterpret_cast<char*>(pixels.data()), pixels.size());
            return input && XXH64(pixels.data(), pixels.size(), 0) == checksum;
        }

        bool LoadCachedMaps(const std::filesystem::path& path, uint64_t key, FProceduralMaps& maps)
        {
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            if (!input)
            {
                return false;
            }
            const auto fileSize = input.tellg();
            input.seekg(0);
            MapCacheHeader header{};
            input.read(reinterpret_cast<char*>(header.data()), sizeof(header));
            const uint64_t flags = header[2];
            const bool hasMra = (flags & mraFlag) != 0;
            const bool hasNormal = (flags & normalFlag) != 0;
            const auto expectedSize = static_cast<std::streamoff>(sizeof(header) + mapBytes * (1 + hasMra + hasNormal));
            if (!input || header[0] != mapCacheMagic || header[1] != key ||
                (flags & ~(mraFlag | normalFlag)) != 0 || fileSize != expectedSize)
            {
                return false;
            }

            FProceduralMaps cached;
            cached.hasMra = hasMra;
            cached.hasNormal = hasNormal;
            if (!ReadMap(input, cached.albedo, header[3]) ||
                (hasMra && !ReadMap(input, cached.mra, header[4])) ||
                (hasNormal && !ReadMap(input, cached.normal, header[5])))
            {
                return false;
            }
            maps = std::move(cached);
            return true;
        }

        void SaveCachedMaps(const std::filesystem::path& path, uint64_t key, const FProceduralMaps& maps)
        {
            std::error_code error;
            std::filesystem::create_directories(path.parent_path(), error);
            if (error)
            {
                return;
            }

            const uint64_t flags = (maps.hasMra ? mraFlag : 0) | (maps.hasNormal ? normalFlag : 0);
            const auto checksum = [](const std::vector<uint8_t>& pixels)
            {
                return pixels.empty() ? 0 : XXH64(pixels.data(), pixels.size(), 0);
            };
            const MapCacheHeader header{
                mapCacheMagic, key, flags, checksum(maps.albedo), checksum(maps.mra), checksum(maps.normal)};

            // Each process writes its own temporary file, then publishes the complete entry.
            auto temporary = path;
            temporary += "." + Utilities::NameHelper::RandomName(16) + ".tmp";
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            if (!output)
            {
                return;
            }
            output.write(reinterpret_cast<const char*>(header.data()), sizeof(header));
            for (const auto* pixels : {&maps.albedo, &maps.mra, &maps.normal})
            {
                if (!pixels->empty())
                {
                    output.write(reinterpret_cast<const char*>(pixels->data()), pixels->size());
                }
            }
            output.close();
            if (output)
            {
                std::filesystem::rename(temporary, path, error);
                if (!error)
                {
                    return;
                }
            }
            std::filesystem::remove(temporary, error);
        }

        std::mutex& AcquireMutex()
        {
            static std::mutex mutex;
            return mutex;
        }

        std::unordered_map<int32_t, uint64_t>& HashByTexture()
        {
            static std::unordered_map<int32_t, uint64_t> hashes;
            return hashes;
        }

        std::unordered_map<uint64_t, FProceduralTextureIds>& IdsByHash()
        {
            static std::unordered_map<uint64_t, FProceduralTextureIds> ids;
            return ids;
        }

        // Registers one bake, or finds it. sRGB for colour only: the normal and
        // MRA maps hold linear data. The name carries a hash of the pixels so a
        // bake that changes with the code (not with its parameters) changes its
        // pool key too.
        int32_t Register(GlobalTexturePool& pool, const std::string& baseName, const std::vector<uint8_t>& pixels,
                         uint32_t size, bool srgb)
        {
            const std::string name = fmt::format("{}-{:016x}", baseName, XXH64(pixels.data(), pixels.size(), 0));
            if (const uint32_t existing = pool.TryGetTextureIndex(name); existing != static_cast<uint32_t>(-1))
            {
                return static_cast<int32_t>(existing);
            }
            uint32_t index = static_cast<uint32_t>(-1);
            if (pool.IsOwnerThread())
            {
                Vulkan::CommandPool& commandPool = pool.GetMainThreadCommandPool();
                auto image = std::make_unique<TextureImage>(commandPool, size, size, 1,
                                                            srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM,
                                                            pixels.data(), static_cast<uint32_t>(pixels.size()));
                image->MainThreadPostLoading(commandPool);
                index = pool.RegisterTexture(name, std::move(image), ETextureLifetime::ETL_Persistent);
            }
            else
            {
                index = pool.RequestNewRawTextureAsync(name, size, size, srgb, pixels.data(), pixels.size(),
                                                       ETextureLifetime::ETL_Persistent);
            }
            return index == static_cast<uint32_t>(-1) ? -1 : static_cast<int32_t>(index);
        }
    }

    namespace ProceduralTexture
    {
        using namespace ProceduralTextureDetail;

        FProceduralTextureIds AcquireMaps(const FProceduralTexture& texture)
        {
            FProceduralTextureIds ids;
            GlobalTexturePool* pool = GlobalTexturePool::GetInstance();
            if (!pool || !texture.graph)
            {
                return ids;
            }
            std::scoped_lock lock(AcquireMutex());
            const uint64_t hash = texture.Hash();
            const std::string base = fmt::format("procedural/{}-{:016x}", texture.pattern, hash);
            // The pool owns the images (persistent lifetime); the id cache only
            // skips re-baking a print this process has already registered.
            if (const auto found = IdsByHash().find(hash); found != IdsByHash().end())
            {
                if (found->second.albedo >= 0 &&
                    static_cast<uint32_t>(found->second.albedo) < pool->TotalTextures())
                {
                    return found->second;
                }
                IdsByHash().erase(found);
            }

            FProceduralMaps maps;
            const auto path = MapCachePath(hash);
            if (!LoadCachedMaps(path, hash, maps))
            {
                maps = BakeMaps(texture, kDefaultSize);
                SaveCachedMaps(path, hash, maps);
            }
            ids.albedo = Register(*pool, base, maps.albedo, kDefaultSize, true);
            if (ids.albedo < 0)
            {
                return ids;
            }
            if (maps.hasMra) ids.mra = Register(*pool, base + "-mra", maps.mra, kDefaultSize, false);
            if (maps.hasNormal) ids.normal = Register(*pool, base + "-normal", maps.normal, kDefaultSize, false);
            HashByTexture()[ids.albedo] = hash;
            IdsByHash()[hash] = ids;
            return ids;
        }

        int32_t Acquire(const FProceduralTexture& texture)
        {
            return AcquireMaps(texture).albedo;
        }

        uint64_t ContentHashOfTexture(int32_t textureId)
        {
            std::scoped_lock lock(AcquireMutex());
            const auto found = HashByTexture().find(textureId);
            return found == HashByTexture().end() ? 0 : found->second;
        }
    }
}
