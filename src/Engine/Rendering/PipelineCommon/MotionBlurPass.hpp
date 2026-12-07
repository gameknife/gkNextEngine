#pragma once

#include "Engine/Assets/AssetsFwd.hpp"
#include "Engine/Vulkan/VulkanFwd.hpp"

#include <memory>
#include <vulkan/vulkan.h>

namespace Vulkan
{
    namespace PipelineCommon
    {
        class ZeroBindCustomPushConstantPipeline;
    }

    // Display-resolution HDR filter for the main view, with its own output to keep taps race-free.
    class MotionBlurPass final
    {
    public:
        MotionBlurPass(const SwapChain& swapChain, Assets::GlobalTexturePool& texturePool);
        ~MotionBlurPass();

        void Execute(VkCommandBuffer commandBuffer, uint32_t sourceIndex, VkExtent2D sourceExtent,
                     const Assets::UniformBufferObject& camera, bool sourceIsUpscaled,
                     float shutterScale, float maxPixels);
        const RenderImage& Output() const { return *output_; }

    private:
        const VkExtent2D renderExtent_;
        const VkExtent2D outputExtent_;
        std::unique_ptr<PipelineCommon::ZeroBindCustomPushConstantPipeline> pipeline_;
        std::unique_ptr<RenderImage> output_;
        bool initialized_ = false;
    };
}
