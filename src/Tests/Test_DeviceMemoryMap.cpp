#include "Engine/Common/CoreMinimal.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <thread>
#include <vector>

#include "TestCommon.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Vulkan/GpuResources.hpp"
#include "Engine/Vulkan/MemoryAndShader.hpp"

// Background tasks (the ambient brick capture, the bake cache write) map the same host-visible
// allocation as the game thread. VMA does not synchronize access to one allocation, so unguarded,
// two threads can both find a dedicated allocation unmapped and call vkMapMemory on it twice.
TEST_CASE_METHOD(EngineTestFixture, "DeviceMemory maps one allocation from many threads at once",
                 "[GPU][Integration][Vulkan]")
{
    const auto& device = engine_->GetRenderer().Device();
    constexpr size_t bufferSize = 64 * 1024;
    Vulkan::Buffer buffer(device, bufferSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    Vulkan::DeviceMemory memory = buffer.AllocateMemory(
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, {.Dedicated = true});

    constexpr uint32_t threadCount = 8;
    constexpr uint32_t mapsPerThread = 20000;
    std::atomic<uint32_t> failures{0};
    std::atomic<bool> go{false};
    std::vector<std::thread> threads;
    threads.reserve(threadCount);
    for (uint32_t t = 0; t < threadCount; ++t)
    {
        threads.emplace_back([&]
        {
            while (!go.load(std::memory_order_acquire))
            {
                std::this_thread::yield();
            }
            for (uint32_t i = 0; i < mapsPerThread; ++i)
            {
                try
                {
                    if (memory.Map(0, bufferSize) == nullptr)
                    {
                        failures.fetch_add(1, std::memory_order_relaxed);
                        continue;
                    }
                    memory.Unmap();
                }
                catch (const std::exception&)
                {
                    failures.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });
    }
    go.store(true, std::memory_order_release);
    for (std::thread& thread : threads)
    {
        thread.join();
    }

    CHECK(failures.load() == 0u);
    // Every map was matched by an unmap, so the allocation is unmapped again and maps cleanly.
    void* mapped = memory.Map(0, bufferSize);
    REQUIRE(mapped != nullptr);
    memory.Unmap();
}
