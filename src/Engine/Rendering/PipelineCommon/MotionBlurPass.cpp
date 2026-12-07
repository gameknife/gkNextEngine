#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Rendering/PipelineCommon/MotionBlurPass.hpp"

#include "Engine/Assets/GPU/Texture.hpp"
#include "Engine/Assets/GPU/UniformBuffer.hpp"
#include "Engine/Rendering/PipelineCommon/CommonComputePipeline.hpp"
#include "Engine/Vulkan/GpuResources.hpp"
#include "Engine/Vulkan/SwapChain.hpp"
#include "Engine/Vulkan/SyncAndTiming.hpp"

namespace Vulkan
{
    namespace
    {
        // Matches Process.MotionBlur.comp.slang after the 16-byte view header.
        struct FMotionBlurConstants
        {
            uint32_t sourceIndex;
            uint32_t sourceWidth;
            uint32_t sourceHeight;
            uint32_t renderWidth;
            uint32_t renderHeight;
            uint32_t outputWidth;
            uint32_t outputHeight;
            float shutterScale;
            float maxPixels;
            float guideJitterX;
            float guideJitterY;
            float depthZScale;
            float depthZBias;
            float depthWScale;
            float depthWBias;
        };
        static_assert(sizeof(FMotionBlurConstants) == 60);
    }

    MotionBlurPass::MotionBlurPass(const SwapChain& swapChain, Assets::GlobalTexturePool& texturePool)
        : renderExtent_(swapChain.RenderExtent()), outputExtent_(swapChain.OutputExtent()),
          pipeline_(std::make_unique<PipelineCommon::ZeroBindCustomPushConstantPipeline>(
              swapChain, "assets/shaders/Process.MotionBlur.comp.slang.spv",
              static_cast<uint32_t>(sizeof(FMotionBlurConstants)))),
          output_(std::make_unique<RenderImage>(
              swapChain.Device(), outputExtent_, VK_FORMAT_R16G16B16A16_SFLOAT,
              VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
              false, "Motion blur output"))
    {
        texturePool.BindStorageTexture(Assets::Bindless::RT_MOTION_BLUR_OUTPUT, output_->GetImageView());
    }

    MotionBlurPass::~MotionBlurPass() = default;

    void MotionBlurPass::Execute(VkCommandBuffer commandBuffer, uint32_t sourceIndex, VkExtent2D sourceExtent,
                                 const Assets::UniformBufferObject& camera, bool sourceIsUpscaled,
                                 float shutterScale, float maxPixels)
    {
        SCOPED_GPU_TIMER("motion blur");
        constexpr VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        const VkImage outputImage = output_->GetImage().Handle();
        ImageMemoryBarrier::Insert(
            commandBuffer,
            initialized_ ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            outputImage, range, initialized_ ? VK_ACCESS_SHADER_READ_BIT : 0u, VK_ACCESS_SHADER_WRITE_BIT,
            initialized_ ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
        initialized_ = true;

        // The guides live on the jittered render grid. A resolved color uses the unjittered grid.
        const glm::mat4& invProjection = camera.ProjectionInverse;
        const FMotionBlurConstants constants{
            sourceIndex, sourceExtent.width, sourceExtent.height,
            renderExtent_.width, renderExtent_.height, outputExtent_.width, outputExtent_.height,
            shutterScale, maxPixels,
            sourceIsUpscaled ? camera.Jitter.x : 0.0f, sourceIsUpscaled ? camera.Jitter.y : 0.0f,
            invProjection[2][2], invProjection[3][2], invProjection[2][3], invProjection[3][3],
        };
        pipeline_->BindPipeline(commandBuffer, &constants);
        vkCmdDispatch(commandBuffer, (outputExtent_.width + 7u) / 8u, (outputExtent_.height + 7u) / 8u, 1);
        ImageMemoryBarrier::Insert(
            commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            outputImage, range, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
    }
}
