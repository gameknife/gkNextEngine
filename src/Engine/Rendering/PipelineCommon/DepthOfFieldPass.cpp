#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Rendering/PipelineCommon/DepthOfFieldPass.hpp"

#include "Engine/Assets/GPU/Texture.hpp"
#include "Engine/Assets/GPU/UniformBuffer.hpp"
#include "Engine/Rendering/PipelineCommon/CommonComputePipeline.hpp"
#include "Engine/Vulkan/GpuResources.hpp"
#include "Engine/Vulkan/SwapChain.hpp"
#include "Engine/Vulkan/SyncAndTiming.hpp"

#include <algorithm>
#include <cmath>

namespace Vulkan
{
    namespace
    {
        // Matches the mode constants in Process.DepthOfField.comp.slang.
        enum class DepthOfFieldMode : uint32_t
        {
            Prefilter,
            ForegroundDilation,
            Composite,
            HalfGather,
            HalfComposite,
        };

        // Matches Process.DepthOfField.comp.slang after the 16-byte view header.
        struct FDepthOfFieldConstants
        {
            uint32_t sourceIndex;
            uint32_t sourceWidth;
            uint32_t sourceHeight;
            uint32_t renderWidth;
            uint32_t renderHeight;
            uint32_t outputWidth;
            uint32_t outputHeight;
            uint32_t halfWidth;
            uint32_t halfHeight;
            DepthOfFieldMode mode;
            float focusDistance;
            float aperture;
            float projY;
            float maxCoC;
            float anamorphicSqueeze;
            float guideJitterX;
            float guideJitterY;
            float depthZScale;
            float depthZBias;
            float depthWScale;
            float depthWBias;
        };
        static_assert(sizeof(FDepthOfFieldConstants) == 84);
    }

    DepthOfFieldPass::DepthOfFieldPass(const SwapChain& swapChain, Assets::GlobalTexturePool& texturePool)
        : renderExtent_(swapChain.RenderExtent()),
          outputExtent_(swapChain.OutputExtent()),
          halfExtent_{(outputExtent_.width + 1u) / 2u, (outputExtent_.height + 1u) / 2u},
          pipeline_(std::make_unique<PipelineCommon::ZeroBindCustomPushConstantPipeline>(
              swapChain, "assets/shaders/Process.DepthOfField.comp.slang.spv",
              static_cast<uint32_t>(sizeof(FDepthOfFieldConstants)))),
          halfCoC_(std::make_unique<RenderImage>(
              swapChain.Device(), halfExtent_, VK_FORMAT_R16G16B16A16_SFLOAT,
              VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_STORAGE_BIT, false, "DoF half-res CoC")),
          blurScratch_(std::make_unique<RenderImage>(
              swapChain.Device(), halfExtent_, VK_FORMAT_R16G16B16A16_SFLOAT,
              VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_STORAGE_BIT, false, "DoF half-res scratch")),
          output_(std::make_unique<RenderImage>(
              swapChain.Device(), outputExtent_, VK_FORMAT_R16G16B16A16_SFLOAT,
              VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
              false, "DoF output"))
    {
        texturePool.BindStorageTexture(Assets::Bindless::RT_DOF_HALF_COC, halfCoC_->GetImageView());
        // Half-resolution gather uses the foreground-dilation slot for its half-resolution blur.
        texturePool.BindStorageTexture(Assets::Bindless::RT_DOF_NEAR_DILATE, blurScratch_->GetImageView());
        texturePool.BindStorageTexture(Assets::Bindless::RT_DOF_OUTPUT, output_->GetImageView());
    }

    DepthOfFieldPass::~DepthOfFieldPass() = default;

    void DepthOfFieldPass::Execute(VkCommandBuffer commandBuffer, uint32_t sourceIndex, VkExtent2D sourceExtent,
                                   const Assets::UniformBufferObject& camera, bool sourceIsUpscaled,
                                   float maxCoCPixels, float anamorphicSqueeze, bool lowQuality)
    {
        SCOPED_GPU_TIMER("depth of field");
        constexpr VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        const VkImage halfImage = halfCoC_->GetImage().Handle();
        const VkImage scratchImage = blurScratch_->GetImage().Handle();
        const VkImage outputImage = output_->GetImage().Handle();

        const auto transitionWrite = [&](VkImage image)
        {
            ImageMemoryBarrier::Insert(
                commandBuffer,
                initialized_ ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                image, range,
                initialized_ ? (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT) : 0u,
                VK_ACCESS_SHADER_WRITE_BIT,
                initialized_ ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_GENERAL);
        };
        const auto transitionRead = [&](VkImage image)
        {
            ImageMemoryBarrier::Insert(
                commandBuffer,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                image, range,
                VK_ACCESS_SHADER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                VK_IMAGE_LAYOUT_GENERAL,
                VK_IMAGE_LAYOUT_GENERAL);
        };

        const glm::mat4& invProjection = camera.ProjectionInverse;
        const float projY = std::max(std::abs(camera.Projection[1][1]), 0.1f);
        FDepthOfFieldConstants constants{
            sourceIndex, sourceExtent.width, sourceExtent.height,
            renderExtent_.width, renderExtent_.height, outputExtent_.width, outputExtent_.height,
            halfExtent_.width, halfExtent_.height, DepthOfFieldMode::Prefilter,
            std::max(camera.FocusDistance, 0.05f),
            std::max(camera.Aperture, 0.0f),
            projY,
            std::max(maxCoCPixels, 1.0f),
            std::clamp(anamorphicSqueeze, 0.5f, 3.0f),
            sourceIsUpscaled ? camera.Jitter.x : 0.0f,
            sourceIsUpscaled ? camera.Jitter.y : 0.0f,
            invProjection[2][2], invProjection[3][2], invProjection[2][3], invProjection[3][3],
        };

        // Pass 0: Half-res HDR + signed CoC prefilter.
        {
            SCOPED_GPU_TIMER("DoF CoC prefilter");
            transitionWrite(halfImage);
            pipeline_->BindPipeline(commandBuffer, &constants);
            vkCmdDispatch(commandBuffer, (halfExtent_.width + 7u) / 8u, (halfExtent_.height + 7u) / 8u, 1u);
            transitionRead(halfImage);
        }

        {
            SCOPED_GPU_TIMER(lowQuality ? "DoF half-resolution gather" : "DoF foreground dilation");
            constants.mode = lowQuality ? DepthOfFieldMode::HalfGather : DepthOfFieldMode::ForegroundDilation;
            transitionWrite(scratchImage);
            pipeline_->BindPipeline(commandBuffer, &constants);
            vkCmdDispatch(commandBuffer, (halfExtent_.width + 7u) / 8u, (halfExtent_.height + 7u) / 8u, 1u);
            transitionRead(scratchImage);
        }

        {
            SCOPED_GPU_TIMER(lowQuality ? "DoF composite" : "DoF full-resolution gather and composite");
            constants.mode = lowQuality ? DepthOfFieldMode::HalfComposite : DepthOfFieldMode::Composite;
            transitionWrite(outputImage);
            pipeline_->BindPipeline(commandBuffer, &constants);
            vkCmdDispatch(commandBuffer, (outputExtent_.width + 7u) / 8u, (outputExtent_.height + 7u) / 8u, 1u);
            transitionRead(outputImage);
        }

        initialized_ = true;
    }
}
