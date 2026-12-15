#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Assets/GPU/GroundMarkAtlas.hpp"

#include "Engine/Vulkan/GpuResources.hpp"

namespace Assets
{
    namespace
    {
        // Mirrors LoadGroundMark in SceneSampling.slang.
        constexpr uint32_t strengthBits = 6;
        constexpr uint8_t strengthMask = (1u << strengthBits) - 1u;
        constexpr float strengthMax = static_cast<float>(strengthMask);

        glm::ivec2 GroundMarkTileOf(glm::ivec2 pixel)
        {
            return glm::ivec2(glm::floor(glm::vec2(pixel) / static_cast<float>(GROUND_MARK_TILE_PIXELS)));
        }
    }

    FGroundMarkAtlas::FGroundMarkAtlas() = default;
    FGroundMarkAtlas::~FGroundMarkAtlas() = default;

    void FGroundMarkAtlas::Clear()
    {
        pages_.fill({});
        tiles_.clear();
        dirtyTiles_.clear();
        tableDirty_ = true;
    }

    size_t FGroundMarkAtlas::FindPage(uint32_t layer, glm::ivec2 tile) const
    {
        uint32_t hash = (static_cast<uint32_t>(tile.x) * 0x8da6b343u) ^
                        (static_cast<uint32_t>(tile.y) * 0xd8163841u) ^ (layer * 0xcb1ab31fu);
        hash ^= hash >> 16u;
        size_t slot = hash & (tableSize - 1);
        while (pages_[slot].Tile != 0)
        {
            const FPage& page = pages_[slot];
            if (page.X == tile.x && page.Z == tile.y && page.Layer == layer)
            {
                break;
            }
            slot = (slot + 1) & (tableSize - 1);
        }
        return slot;
    }

    void FGroundMarkAtlas::Stamp(uint32_t layer, glm::vec2 start, glm::vec2 end,
                                 float width, float strength, EKind kind)
    {
        if (layer == 0 || width <= 0.0f || strength <= 0.0f)
        {
            return;
        }

        const float radius = width * 0.5f;
        const float feather = 0.14f;
        const float extent = radius + feather * 0.5f;
        const glm::ivec2 minPixel(glm::floor((glm::min(start, end) - extent) * GROUND_MARK_TEXELS_PER_METER));
        const glm::ivec2 maxPixel(glm::floor((glm::max(start, end) + extent) * GROUND_MARK_TEXELS_PER_METER));
        const glm::ivec2 minTile = GroundMarkTileOf(minPixel);
        const glm::ivec2 maxTile = GroundMarkTileOf(maxPixel);
        const glm::vec2 segment = end - start;
        const float lengthSquared = std::max(glm::dot(segment, segment), 1e-8f);
        const uint8_t kindBits = static_cast<uint8_t>(static_cast<uint8_t>(kind) << strengthBits);
        for (int z = minTile.y; z <= maxTile.y; ++z)
        {
            for (int x = minTile.x; x <= maxTile.x; ++x)
            {
                const glm::ivec2 tileCoord(x, z);
                const glm::ivec2 origin = tileCoord * static_cast<int>(tilePixels);
                const glm::ivec2 lo = glm::max(minPixel, origin);
                const glm::ivec2 hi = glm::min(maxPixel, origin + static_cast<int>(tilePixels) - 1);
                FPage& page = pages_[FindPage(layer, tileCoord)];
                if (page.Tile == 0 && tiles_.size() == maxTiles)
                {
                    continue;
                }
                for (int v = lo.y; v <= hi.y; ++v)
                {
                    for (int u = lo.x; u <= hi.x; ++u)
                    {
                        const glm::vec2 p = (glm::vec2(u, v) + 0.5f) / GROUND_MARK_TEXELS_PER_METER;
                        const float t = glm::clamp(glm::dot(p - start, segment) / lengthSquared, 0.0f, 1.0f);
                        const float distance = glm::distance(p, start + t * segment);
                        const float coverage = glm::smoothstep(0.0f, feather, extent - distance);
                        const uint8_t value = static_cast<uint8_t>(strengthMax * glm::clamp(strength * coverage, 0.0f, 1.0f) + 0.5f);
                        if (value == 0)
                        {
                            continue;
                        }
                        if (page.Tile == 0)
                        {
                            tiles_.push_back(std::make_unique<FTile>());
                            page = {x, z, layer, static_cast<uint32_t>(tiles_.size())};
                            tableDirty_ = true;
                        }
                        FTile& tile = *tiles_[page.Tile - 1];
                        uint8_t& pixel = tile.Pixels[(v - origin.y) * tilePixels + u - origin.x];
                        if (value <= (pixel & strengthMask))
                        {
                            continue;
                        }
                        pixel = value | kindBits;
                        if (!tile.Dirty)
                        {
                            dirtyTiles_.push_back(page.Tile - 1);
                            tile.Dirty = true;
                        }
                    }
                }
            }
        }
    }

    float FGroundMarkAtlas::SamplePixel(uint32_t layer, glm::ivec2 pixel) const
    {
        const glm::ivec2 tile = GroundMarkTileOf(pixel);
        const FPage& page = pages_[FindPage(layer, tile)];
        if (page.Tile == 0)
        {
            return 0.0f;
        }
        const glm::ivec2 local = pixel - tile * static_cast<int>(tilePixels);
        return (tiles_[page.Tile - 1]->Pixels[local.y * tilePixels + local.x] & strengthMask) / strengthMax;
    }

    float FGroundMarkAtlas::Sample(uint32_t layer, glm::vec2 position) const
    {
        const glm::vec2 grid = position * GROUND_MARK_TEXELS_PER_METER - 0.5f;
        const glm::ivec2 p(glm::floor(grid));
        const glm::vec2 f = glm::fract(grid);
        return glm::mix(glm::mix(SamplePixel(layer, p), SamplePixel(layer, p + glm::ivec2(1, 0)), f.x),
                        glm::mix(SamplePixel(layer, p + glm::ivec2(0, 1)), SamplePixel(layer, p + glm::ivec2(1)), f.x), f.y);
    }

    uint64_t FGroundMarkAtlas::Address() const
    {
        return buffer_ && !tiles_.empty() ? buffer_->GetDeviceAddress() : 0;
    }

    void FGroundMarkAtlas::Upload(const Vulkan::Device& device)
    {
        if (dirtyTiles_.empty())
        {
            return;
        }

        constexpr size_t pixelCount = tilePixels * tilePixels;
        constexpr size_t byteCount = sizeof(pages_) + maxTiles * pixelCount;
        if (!buffer_)
        {
            buffer_ = std::make_unique<Vulkan::Buffer>(device, byteCount,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
            memory_ = std::make_unique<Vulkan::DeviceMemory>(buffer_->AllocateMemory(
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                {.AllocateFlags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT}));
        }
        auto* data = static_cast<uint8_t*>(memory_->Map(0, byteCount));
        if (tableDirty_)
        {
            std::memcpy(data, pages_.data(), sizeof(pages_));
            tableDirty_ = false;
        }
        for (const uint32_t index : dirtyTiles_)
        {
            FTile& tile = *tiles_[index];
            std::memcpy(data + sizeof(pages_) + index * pixelCount, tile.Pixels.data(), pixelCount);
            tile.Dirty = false;
        }
        memory_->Unmap();
        dirtyTiles_.clear();
    }
}
