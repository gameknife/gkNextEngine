#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Vulkan/VulkanFwd.hpp"

#include <vulkan/vulkan.h>
#include <array>
#include <memory>

namespace Assets
{
    class GlobalTexturePool;
}

namespace Runtime::Config
{
    struct UserSettings;
}

namespace Vulkan
{
    namespace PipelineCommon
    {
        class ZeroBindCustomPushConstantPipeline;
    }

    // Shared with Process.Bloom.comp.slang, after the 16-byte view header.
    struct FBloomPushConstants
    {
        uint32_t srcIndex;
        uint32_t dstIndex;
        uint32_t srcWidth;
        uint32_t srcHeight;
        uint32_t dstWidth;
        uint32_t dstHeight;
        uint32_t mode;
        float threshold;
        float knee;
        float maxRadiance;
        VkDeviceAddress exposureAddress;
    };
    static_assert(sizeof(FBloomPushConstants) == 48);

    struct FBloomResult
    {
        uint32_t mip0Index = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        float intensity = 0.0f;
        uint32_t wideMipIndex = 0;
        uint32_t wideMipWidth = 0;
        uint32_t wideMipHeight = 0;
        uint32_t anamorphicIndex = 0;
        uint32_t anamorphicWidth = 0;
        uint32_t anamorphicHeight = 0;
        float anamorphicIntensity = 0.0f;
    };

    // Multi-mip Jimenez / Dual-Filter linear HDR bloom run before display tone mapping.
    // Mip images are allocated lazily only when r.bloom is enabled and destroyed cleanly
    // on swapchain teardown.
    class BloomPass final
    {
    public:
        static constexpr uint32_t kMipCount = 6;
        static constexpr uint32_t kAnamorphicMipCount = 3;

        explicit BloomPass(const Device& device);
        ~BloomPass();

        void CreatePipeline(const SwapChain& swapChain);
        void DestroyPipeline();

        FBloomResult Execute(VkCommandBuffer commandBuffer,
                             Assets::GlobalTexturePool& texturePool,
                             uint32_t sourceIndex,
                             VkExtent2D sourceExtent,
                             VkDeviceAddress exposureAddress,
                             float paperWhiteNit,
                             bool hdr,
                             const Runtime::Config::UserSettings& settings,
                             bool allowBloom,
                             bool allowAnamorphic = true);

    private:
        struct FMipLevel
        {
            std::unique_ptr<RenderImage> image;
            VkExtent2D allocatedExtent{0, 0};
            bool initialized = false;
        };

        void EnsureMipImages(Assets::GlobalTexturePool& texturePool);
        void EnsureAnamorphicImages(Assets::GlobalTexturePool& texturePool);

        const Device& device_;
        std::unique_ptr<PipelineCommon::ZeroBindCustomPushConstantPipeline> pipeline_;
        std::array<FMipLevel, kMipCount> mips_{};
        std::array<FMipLevel, kAnamorphicMipCount> anamorphicMips_{};
        VkExtent2D maxSwapChainExtent_{0, 0};
        bool mipsAllocated_ = false;
        bool anamorphicAllocated_ = false;
    };
}
