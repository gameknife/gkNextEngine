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

    // Post-upscale anamorphic oval bokeh Depth of Field for the primary view.
    // Allocates intermediate targets lazily on first use and runs zero dispatches when disabled.
    class DepthOfFieldPass final
    {
    public:
        DepthOfFieldPass(const SwapChain& swapChain, Assets::GlobalTexturePool& texturePool);
        ~DepthOfFieldPass();

        void Execute(VkCommandBuffer commandBuffer, uint32_t sourceIndex, VkExtent2D sourceExtent,
                     const Assets::UniformBufferObject& camera, bool sourceIsUpscaled,
                     float maxCoCPixels, float anamorphicSqueeze, bool lowQuality);
        const RenderImage& Output() const { return *output_; }

    private:
        const VkExtent2D renderExtent_;
        const VkExtent2D outputExtent_;
        const VkExtent2D halfExtent_;
        std::unique_ptr<PipelineCommon::ZeroBindCustomPushConstantPipeline> pipeline_;
        std::unique_ptr<RenderImage> halfCoC_;
        std::unique_ptr<RenderImage> blurScratch_;
        std::unique_ptr<RenderImage> output_;
        bool initialized_ = false;
    };
}
