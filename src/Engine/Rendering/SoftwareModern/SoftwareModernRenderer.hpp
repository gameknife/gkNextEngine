#pragma once

// Core renderer implementation owned by gkNextEngine.

#include "Engine/Rendering/PipelineCommon/ShadingSchedulerPass.hpp"
#include "Engine/Rendering/PipelineCommon/SurfaceBuildPass.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include <memory>

namespace Vulkan
{
    namespace PipelineCommon
    {
        class ZeroBindPipeline;
    }
}

namespace Vulkan::SoftwareModern
{
    // Where the standard shading bucket takes its indirect light from. Direct lighting, GTAO and
    // compose are identical for both; this is the only difference between the two renderers.
    enum class EIndirectLighting
    {
        Sky,         // ERT_SoftwareModernNoAmbient: sky IBL, GTAO-occluded
        AmbientCube, // ERT_SoftwareModern: ambient-cube bounce and sky visibility
    };

    // Deferred raster renderer for the SoftwareModern family: surface build, tile classification,
    // GTAO, one deterministic shading kernel per bucket, screen-space reflections, then a plain
    // compose. Nothing is sampled stochastically beyond what temporal upscaling integrates (the
    // reflection ray's lobe sample), so there is no denoiser or history.
    class SoftwareModernRenderer final : public Vulkan::LogicRendererBase
    {
    public:
        VULKAN_NON_COPIABLE(SoftwareModernRenderer)

        SoftwareModernRenderer(Vulkan::VulkanBaseRenderer& baseRender, EIndirectLighting indirect);
        ~SoftwareModernRenderer();

        void CreateSwapChain(const VkExtent2D& extent) override;
        void DeleteSwapChain() override;
        void Render(VkCommandBuffer commandBuffer, uint32_t imageIndex) override;

    private:
        void ShadeSurface(VkCommandBuffer commandBuffer, const Assets::GPUScene& gpuScene);
        void Compose(VkCommandBuffer commandBuffer, const Assets::GPUScene& gpuScene);
        void DispatchGTAO(VkCommandBuffer commandBuffer, const Assets::GPUScene& gpuScene);
        void DispatchReflections(VkCommandBuffer commandBuffer, const Assets::GPUScene& gpuScene);

        const EIndirectLighting indirect_;
        // Primary Surface path: build once, then lighting-only kernels.
        PipelineCommon::SurfaceBuildPass surfaceBuild_;
        // Tile classification + one indirect dispatch per shading bucket.
        PipelineCommon::ShadingSchedulerPass scheduler_;
        std::unique_ptr<PipelineCommon::ZeroBindPipeline> standardBucketPipeline_;
        std::unique_ptr<PipelineCommon::ZeroBindPipeline> backgroundBucketPipeline_;
        std::unique_ptr<PipelineCommon::ZeroBindPipeline> emissiveBucketPipeline_;
        std::unique_ptr<PipelineCommon::ZeroBindPipeline> gtaoPipeline_;
        std::unique_ptr<PipelineCommon::ZeroBindPipeline> reflectionPipeline_;
        std::unique_ptr<PipelineCommon::ZeroBindPipeline> reflectionResolvePipeline_;
        std::unique_ptr<PipelineCommon::ZeroBindPipeline> composePipeline_;
    };
}
