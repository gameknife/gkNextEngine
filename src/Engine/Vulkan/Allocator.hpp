#pragma once

#include "Engine/Vulkan/DebugUtilities.hpp"
#include "Engine/Vulkan/VulkanFwd.hpp"

#include <mutex>
#include <string>
#include <vector>

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace Vulkan
{
    struct MemoryHeapStats final
    {
        uint32_t heapIndex{};
        bool deviceLocal{};
        VkDeviceSize heapSizeBytes{};
        VkDeviceSize budgetBytes{};
        VkDeviceSize usageBytes{};
        VkDeviceSize blockBytes{};
        VkDeviceSize allocationBytes{};
        uint32_t blockCount{};
        uint32_t allocationCount{};
    };

    struct MemoryAllocationStats final
    {
        std::string name;
        std::string type;
        VkDeviceSize offsetBytes{};
        VkDeviceSize sizeBytes{};
        VkDeviceSize usageFlags{};
        bool free{};
    };

    struct MemoryBlockStats final
    {
        uint32_t heapIndex{};
        uint32_t memoryTypeIndex{};
        uint32_t blockId{};
        VkDeviceSize blockBytes{};
        VkDeviceSize unusedBytes{};
        uint32_t allocationCount{};
        uint32_t unusedRangeCount{};
        bool dedicated{};
        std::vector<MemoryAllocationStats> allocations;
    };

    struct MemoryStatsSnapshot final
    {
        std::vector<MemoryHeapStats> heaps;
        std::vector<MemoryBlockStats> blocks;

        VkDeviceSize totalHeapSizeBytes{};
        VkDeviceSize totalBudgetBytes{};
        VkDeviceSize totalUsageBytes{};
        VkDeviceSize totalBlockBytes{};
        VkDeviceSize totalAllocationBytes{};

        VkDeviceSize deviceLocalHeapSizeBytes{};
        VkDeviceSize deviceLocalBudgetBytes{};
        VkDeviceSize deviceLocalUsageBytes{};
        VkDeviceSize deviceLocalBlockBytes{};
        VkDeviceSize deviceLocalAllocationBytes{};
    };

    struct MemoryAllocationRequest final
    {
        VkMemoryAllocateFlags allocateFlags{};
        VkMemoryPropertyFlags propertyFlags{};
        bool dedicated = false;
        bool preferRandomAccess = false;
        // Buffers only: place the allocation at a multiple of this as well as of the buffer's own
        // alignment, for consumers that need more than the memory requirements state (cooperative-vector
        // matrix conversion wants 64-byte aligned addresses). 0 keeps the buffer's alignment.
        VkDeviceSize minAlignment = 0;
    };

    using VmaAllocatorHandle = ::VmaAllocator_T*;
    using VmaAllocationHandle = ::VmaAllocation_T*;

    struct MemoryAllocationHandle final
    {
        VmaAllocationHandle allocation{};
        VkDeviceMemory deviceMemory{};
    };

    class MemoryAllocator final
    {
    public:

        VULKAN_NON_COPIABLE(MemoryAllocator)

        explicit MemoryAllocator(const Device& device);
        ~MemoryAllocator();

        MemoryAllocationHandle AllocateForBuffer(VkBuffer buffer, const MemoryAllocationRequest& request) const;
        MemoryAllocationHandle AllocateForImage(VkImage image, const MemoryAllocationRequest& request) const;

        void Free(VmaAllocationHandle allocation) const;
        void* Map(VmaAllocationHandle allocation) const;
        void Unmap(VmaAllocationHandle allocation) const;
        void SetAllocationName(VmaAllocationHandle allocation, const char* name) const;

        MemoryStatsSnapshot CaptureStats() const;
        std::string BuildStatsJsonString() const;

    private:

        const Device& device_;
        VmaAllocatorHandle allocator_{};
        // VMA leaves access to one VmaAllocation unsynchronized: its map count is a plain integer,
        // so two threads mapping a dedicated allocation at once can both see it unmapped and call
        // vkMapMemory twice (VK_ERROR_MEMORY_MAP_FAILED), or one can unmap it under the other.
        // Background tasks map the same allocation as the game thread, so map/unmap go through here.
        mutable std::mutex mapMutex_;
    };
}
