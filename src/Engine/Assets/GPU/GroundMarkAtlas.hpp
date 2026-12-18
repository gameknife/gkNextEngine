#pragma once

#include "Engine/Assets/GPU/UniformBuffer.hpp"
#include "Engine/Vulkan/VulkanFwd.hpp"

#include <array>
#include <memory>
#include <vector>

namespace Assets
{
    // World-space compaction for tagged ground surfaces. The layer keeps overlapping surfaces
    // independent. Pages are stable for the life of the scene and allocated as ground is marked.
    // A texel is one byte: the kind in the top two bits, the strength in the low six; the
    // strongest stamp owns the texel. Shading per kind is in SceneSampling.slang.
    class FGroundMarkAtlas final
    {
    public:
        // Snow: compressed, polished tread. Mud: dark wet soil. Wet: damp tyre lanes cleared
        // through frost on a hard surface. Scuff: dry ground turned over (gravel, dirt).
        enum class EKind : uint8_t { Snow, Mud, Wet, Scuff };

        FGroundMarkAtlas();
        ~FGroundMarkAtlas();

        void Clear();
        void Stamp(uint32_t layer, glm::vec2 start, glm::vec2 end, float width, float strength, EKind kind);
        float Sample(uint32_t layer, glm::vec2 position) const;
        size_t TileCount() const { return tiles_.size(); }
        uint64_t GetCpuMemoryBytes() const
        {
            return sizeof(pages_) +
                   static_cast<uint64_t>(tiles_.size()) * sizeof(FTile) +
                   static_cast<uint64_t>(tiles_.capacity()) * sizeof(std::unique_ptr<FTile>) +
                   static_cast<uint64_t>(dirtyTiles_.capacity()) * sizeof(uint32_t);
        }
        uint64_t Address() const;

        // Called after the graphics fence, before consumers read the camera UBO.
        void Upload(const Vulkan::Device& device);

    private:
        static constexpr uint32_t tilePixels = GROUND_MARK_TILE_PIXELS;
        static constexpr size_t tableSize = GROUND_MARK_TABLE_SIZE;
        static constexpr size_t maxTiles = GROUND_MARK_MAX_TILES;

        struct FPage
        {
            int32_t X = 0;
            int32_t Z = 0;
            uint32_t Layer = 0;
            uint32_t Tile = 0; // one-based, zero is an empty hash entry
        };
        static_assert(sizeof(FPage) == 16);

        struct FTile
        {
            std::array<uint8_t, tilePixels * tilePixels> Pixels{};
            bool Dirty = false;
        };

        size_t FindPage(uint32_t layer, glm::ivec2 tile) const;
        float SamplePixel(uint32_t layer, glm::ivec2 pixel) const;

        std::array<FPage, tableSize> pages_{};
        std::vector<std::unique_ptr<FTile>> tiles_;
        std::vector<uint32_t> dirtyTiles_;
        bool tableDirty_ = false;
        std::unique_ptr<Vulkan::DeviceMemory> memory_;
        std::unique_ptr<Vulkan::Buffer> buffer_;
    };
}
