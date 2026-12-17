#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Rendering/SoftwareModern/SoftwareModernRenderer.hpp"

#include "Engine/Assets/GPU/UniformBuffer.hpp"
#include "Engine/Rendering/PipelineCommon/CommonComputePipeline.hpp"
#include "Engine/Utilities/Math.hpp"
#include "Engine/Vulkan/GpuResources.hpp"

#include <bit>

namespace Vulkan::SoftwareModern
{
    SoftwareModernRenderer::SoftwareModernRenderer(Vulkan::VulkanBaseRenderer& baseRender,
                                                   const EIndirectLighting indirect) :
        LogicRendererBase(baseRender),
        indirect_(indirect)
    {
    }

    SoftwareModernRenderer::~SoftwareModernRenderer()
    {
        DeleteSwapChain();
    }

    void SoftwareModernRenderer::CreateSwapChain(const VkExtent2D& extent)
    {
        (void)extent;
        const char* standardShader = indirect_ == EIndirectLighting::AmbientCube
            ? "assets/shaders/Core.SwModernStandard.comp.slang.spv"
            : "assets/shaders/Core.SwModernNoAmbientStandard.comp.slang.spv";
        surfaceBuild_.CreateSwapChain(SwapChain(), GetScene());
        scheduler_.CreateSwapChain(SwapChain(), GetScene());
        standardBucketPipeline_ = std::make_unique<PipelineCommon::ZeroBindPipeline>(
            SwapChain(), standardShader, GetScene());
        backgroundBucketPipeline_ = std::make_unique<PipelineCommon::ZeroBindPipeline>(
            SwapChain(), "assets/shaders/Core.SwModernBackground.comp.slang.spv", GetScene());
        emissiveBucketPipeline_ = std::make_unique<PipelineCommon::ZeroBindPipeline>(
            SwapChain(), "assets/shaders/Core.SwModernEmissive.comp.slang.spv", GetScene());
        gtaoPipeline_ = std::make_unique<PipelineCommon::ZeroBindPipeline>(
            SwapChain(), "assets/shaders/Core.GTAO.comp.slang.spv", GetScene());
        reflectionPipeline_ = std::make_unique<PipelineCommon::ZeroBindPipeline>(
            SwapChain(), "assets/shaders/Core.SwModernReflection.comp.slang.spv", GetScene());
        reflectionResolvePipeline_ = std::make_unique<PipelineCommon::ZeroBindPipeline>(
            SwapChain(), "assets/shaders/Core.SwModernReflectionResolve.comp.slang.spv", GetScene());
        composePipeline_ = std::make_unique<PipelineCommon::ZeroBindPipeline>(
            SwapChain(), "assets/shaders/Process.GTAOCompose.comp.slang.spv", GetScene());
    }

    void SoftwareModernRenderer::DeleteSwapChain()
    {
        surfaceBuild_.DeleteSwapChain();
        scheduler_.DeleteSwapChain();
        standardBucketPipeline_.reset();
        backgroundBucketPipeline_.reset();
        emissiveBucketPipeline_.reset();
        gtaoPipeline_.reset();
        reflectionPipeline_.reset();
        reflectionResolvePipeline_.reset();
        composePipeline_.reset();
    }

    void SoftwareModernRenderer::Render(VkCommandBuffer commandBuffer, const uint32_t imageIndex)
    {
        Assets::GPUScene gpuScene =
            GetScene().FetchGPUScene(imageIndex, baseRender_.ActiveViewBankBase());
        baseRender_.ConfigureCheckerboardShading(gpuScene);

        // Build resolves the visibility buffer once, at full rate, for every consumer below.
        // Nothing in this family reads RT_SPECULAR_ALBEDO, so it does not pay for it.
        surfaceBuild_.Run(baseRender_, commandBuffer, gpuScene, false);

        // Classification reads only depth + the material word, so it runs right after Build and
        // before anything that could serialize on the shading kernels.
        scheduler_.Classify(baseRender_, commandBuffer, gpuScene);

        // GTAO runs on the dense depth/normal buffer Build produced, before shading, so the
        // standard kernel can fold it into the indirect diffuse it writes.
        DispatchGTAO(commandBuffer, gpuScene);

        ShadeSurface(commandBuffer, gpuScene);

        baseRender_.ResolveCheckerboardShading(
            commandBuffer, gpuScene, PipelineCommon::ECheckerboardResolveSet::SoftwareModern);

        // After the resolve: rays land on either parity, and both have to hold lighting.
        DispatchReflections(commandBuffer, gpuScene);

        Compose(commandBuffer, gpuScene);
    }

    void SoftwareModernRenderer::ShadeSurface(
        VkCommandBuffer commandBuffer, const Assets::GPUScene& gpuScene)
    {
        SCOPED_GPU_TIMER("shadingpass");
        baseRender_.TransitionActiveViewImages(commandBuffer, {
            {Assets::Bindless::RT_PREV_DEPTHBUFFER, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_NORMAL, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_ALBEDO, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_BSDF_DATA, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            // GTAO ran before shading on this path, so the kernel consumes occlusion directly and
            // Process.GTAOCompose no longer upsamples it.
            {Assets::Bindless::RT_GTAO, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_SINGLE_DIFFUSE, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderWrite},
            {Assets::Bindless::RT_AMBIENT, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderWrite},
            {Assets::Bindless::RT_SINGLE_SPECULAR, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderWrite},
            {Assets::Bindless::RT_SPECULAR_ALBEDO, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderWrite},
        }, "software modern surface shading");

        // One indirect dispatch per shading bucket over its own tile list. The three buckets write
        // disjoint pixels, so they need no barrier between them.
        using EBucket = PipelineCommon::ShadingSchedulerPass::EBucket;
        scheduler_.DispatchBucket(commandBuffer, *standardBucketPipeline_, gpuScene, EBucket::Standard);
        scheduler_.DispatchBucket(commandBuffer, *backgroundBucketPipeline_, gpuScene, EBucket::Background);
        scheduler_.DispatchBucket(commandBuffer, *emissiveBucketPipeline_, gpuScene, EBucket::Emissive);
    }

    void SoftwareModernRenderer::DispatchGTAO(
        VkCommandBuffer commandBuffer, const Assets::GPUScene& gpuScene)
    {
        const auto& settings = baseRender_.FrameSettings().userSettings;
        if (!settings.GTAOEnable)
        {
            return;
        }

        SCOPED_GPU_TIMER("gtao pass");
        baseRender_.TransitionActiveViewImages(commandBuffer, {
            {Assets::Bindless::RT_PREV_DEPTHBUFFER, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_NORMAL, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_GTAO, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderWrite},
        }, "gtao");
        gtaoPipeline_->BindPipeline(commandBuffer, gpuScene);
        const VkExtent2D extent = baseRender_.ActiveViewRenderExtent();
        vkCmdDispatch(commandBuffer,
                      Utilities::Math::GetSafeDispatchCount((extent.width + 1u) / 2u, 8),
                      Utilities::Math::GetSafeDispatchCount((extent.height + 1u) / 2u, 8), 1);
    }

    void SoftwareModernRenderer::DispatchReflections(
        VkCommandBuffer commandBuffer, const Assets::GPUScene& gpuScene)
    {
        const auto& settings = baseRender_.FrameSettings().userSettings;
        if (!settings.ScreenSpaceReflections || settings.ScreenSpaceReflectionMaxRoughness <= 0.0f)
        {
            return;
        }

        SCOPED_GPU_TIMER("reflection pass");
        constexpr auto compute = PipelineCommon::ERenderStage::Compute;
        constexpr auto read = PipelineCommon::EResourceAccess::ShaderRead;
        constexpr auto write = PipelineCommon::EResourceAccess::ShaderWrite;
        constexpr auto readWrite = read | write;
        const VkExtent2D extent = baseRender_.ActiveViewRenderExtent();
        const uint32_t maxRoughnessBits = std::bit_cast<uint32_t>(settings.ScreenSpaceReflectionMaxRoughness);

        // One ray per 2x2 block. RT_DISOCCLUSION_PING belongs to the tracing renderers'
        // disocclusion filter, which never runs here; its top-left quarter holds the rays.
        baseRender_.TransitionActiveViewImages(commandBuffer, {
            {Assets::Bindless::RT_PREV_DEPTHBUFFER, compute, read},
            {Assets::Bindless::RT_NORMAL, compute, read},
            {Assets::Bindless::RT_SINGLE_DIFFUSE, compute, read},
            {Assets::Bindless::RT_AMBIENT, compute, read},
            {Assets::Bindless::RT_SPECULAR_ALBEDO, compute, read},
            {Assets::Bindless::RT_DISOCCLUSION_PING, compute, write},
        }, "software modern reflection trace");
        reflectionPipeline_->BindPipeline(commandBuffer, gpuScene, baseRender_.ActiveViewBankBase(),
                                          settings.ScreenSpaceReflectionSteps, maxRoughnessBits);
        vkCmdDispatch(commandBuffer,
                      Utilities::Math::GetSafeDispatchCount((extent.width + 1u) / 2u, 8),
                      Utilities::Math::GetSafeDispatchCount((extent.height + 1u) / 2u, 8), 1);

        baseRender_.TransitionActiveViewImages(commandBuffer, {
            {Assets::Bindless::RT_DISOCCLUSION_PING, compute, read},
            {Assets::Bindless::RT_SINGLE_SPECULAR, compute, readWrite},
        }, "software modern reflection resolve");
        reflectionResolvePipeline_->BindPipeline(commandBuffer, gpuScene, baseRender_.ActiveViewBankBase(),
                                                 0u, maxRoughnessBits);
        vkCmdDispatch(commandBuffer,
                      Utilities::Math::GetSafeDispatchCount(extent.width, 8),
                      Utilities::Math::GetSafeDispatchCount(extent.height, 8), 1);
    }

    void SoftwareModernRenderer::Compose(
        VkCommandBuffer commandBuffer, const Assets::GPUScene& gpuScene)
    {
        const VkExtent2D activeExtent = baseRender_.ActiveViewRenderExtent();

        SCOPED_GPU_TIMER("simplecompose pass");
        baseRender_.TransitionActiveViewImages(commandBuffer, {
            {Assets::Bindless::RT_SINGLE_DIFFUSE, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_AMBIENT, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_SINGLE_SPECULAR, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_OBJECTID_0, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_PREV_DEPTHBUFFER, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_NORMAL, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_GTAO, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderRead},
            {Assets::Bindless::RT_SCENE_COLOR, PipelineCommon::ERenderStage::Compute, PipelineCommon::EResourceAccess::ShaderWrite},
        }, "gtao compose");
        // Occlusion is already folded into RT_AMBIENT by Core Shading; compose only adds the
        // channels together. The shading-rate skip it needs rides the camera UBO, not CustomData2.
        composePipeline_->BindPipeline(commandBuffer, gpuScene, baseRender_.ActiveViewBankBase(),
                                       0u, gpuScene.CustomData2);
        vkCmdDispatch(commandBuffer,
                      Utilities::Math::GetSafeDispatchCount(activeExtent.width, 8),
                      Utilities::Math::GetSafeDispatchCount(activeExtent.height, 8), 1);
    }
}
