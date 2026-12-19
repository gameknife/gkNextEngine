#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Rendering/Exposure/BloomPass.hpp"

#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Assets/GPU/TextureImage.hpp"
#include "Engine/Rendering/PipelineCommon/CommonComputePipeline.hpp"
#include "Engine/Runtime/Config/UserSettings.hpp"
#include "Engine/Runtime/Profiling/ProfilerMacros.hpp"
#include "Engine/Vulkan/GpuResources.hpp"
#include "Engine/Vulkan/RenderingPipeline.hpp"
#include "Engine/Vulkan/SyncAndTiming.hpp"

#include <algorithm>
#include <fmt/format.h>

namespace Vulkan
{
    BloomPass::BloomPass(const Device& device) : device_(device)
    {
    }

    BloomPass::~BloomPass()
    {
        DestroyPipeline();
    }

    void BloomPass::CreatePipeline(const SwapChain& swapChain)
    {
        DestroyPipeline();
        const VkExtent2D swapExtent = swapChain.Extent();
        const VkExtent2D outExtent = swapChain.OutputExtent();
        const VkExtent2D renderExtent = swapChain.RenderExtent();
        maxSwapChainExtent_.width = std::max({swapExtent.width, outExtent.width, renderExtent.width, 2u});
        maxSwapChainExtent_.height = std::max({swapExtent.height, outExtent.height, renderExtent.height, 2u});

        pipeline_ = std::make_unique<PipelineCommon::ZeroBindCustomPushConstantPipeline>(
            swapChain,
            "assets/shaders/Process.Bloom.comp.slang.spv",
            static_cast<uint32_t>(sizeof(FBloomPushConstants)));
    }

    void BloomPass::DestroyPipeline()
    {
        pipeline_.reset();
        for (FMipLevel& mip : mips_)
        {
            mip.image.reset();
            mip.allocatedExtent = {0, 0};
            mip.initialized = false;
        }
        for (FMipLevel& mip : anamorphicMips_)
        {
            mip.image.reset();
            mip.allocatedExtent = {0, 0};
            mip.initialized = false;
        }
        mipsAllocated_ = false;
        anamorphicAllocated_ = false;
    }

    void BloomPass::EnsureMipImages(Assets::GlobalTexturePool& texturePool)
    {
        if (mipsAllocated_ || maxSwapChainExtent_.width < 2u || maxSwapChainExtent_.height < 2u)
        {
            return;
        }

        uint32_t w = std::max(1u, maxSwapChainExtent_.width / 2u);
        uint32_t h = std::max(1u, maxSwapChainExtent_.height / 2u);
        for (uint32_t i = 0; i < kMipCount; ++i)
        {
            const std::string debugName = fmt::format("HDR Bloom Mip {}", i);
            mips_[i].allocatedExtent = {w, h};
            mips_[i].initialized = false;
            mips_[i].image = std::make_unique<RenderImage>(
                device_,
                mips_[i].allocatedExtent,
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_STORAGE_BIT,
                false,
                debugName.c_str());
            texturePool.BindStorageTexture(
                Assets::Bindless::RT_BLOOM_MIP_BASE + i,
                mips_[i].image->GetImageView());
            w = std::max(1u, w / 2u);
            h = std::max(1u, h / 2u);
        }
        mipsAllocated_ = true;
    }

    void BloomPass::EnsureAnamorphicImages(Assets::GlobalTexturePool& texturePool)
    {
        if (anamorphicAllocated_ || maxSwapChainExtent_.width < 4u || maxSwapChainExtent_.height < 4u)
        {
            return;
        }

        uint32_t w = std::max(1u, maxSwapChainExtent_.width / 4u);
        const uint32_t h = std::max(1u, maxSwapChainExtent_.height / 4u);
        for (uint32_t i = 0; i < kAnamorphicMipCount; ++i)
        {
            const std::string debugName = fmt::format("HDR Anamorphic Streak Mip {}", i);
            anamorphicMips_[i].allocatedExtent = {w, h};
            anamorphicMips_[i].initialized = false;
            anamorphicMips_[i].image = std::make_unique<RenderImage>(
                device_,
                anamorphicMips_[i].allocatedExtent,
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_STORAGE_BIT,
                false,
                debugName.c_str());
            texturePool.BindStorageTexture(
                Assets::Bindless::RT_BLOOM_ANAMORPHIC_BASE + i,
                anamorphicMips_[i].image->GetImageView());
            w = std::max(1u, w / 4u);
        }
        anamorphicAllocated_ = true;
    }

    FBloomResult BloomPass::Execute(
        VkCommandBuffer commandBuffer,
        Assets::GlobalTexturePool& texturePool,
        uint32_t sourceIndex,
        VkExtent2D sourceExtent,
        VkDeviceAddress exposureAddress,
        float paperWhiteNit,
        bool hdr,
        const Runtime::Config::UserSettings& settings,
        bool allowBloom,
        bool allowAnamorphic)
    {
        FBloomResult result{};
        if (!allowBloom || !settings.BloomEnable || settings.BloomIntensity <= 0.0f ||
            !pipeline_ || sourceExtent.width < 4u || sourceExtent.height < 4u)
        {
            return result;
        }

        EnsureMipImages(texturePool);
        if (!mipsAllocated_)
        {
            return result;
        }

        SCOPED_GPU_TIMER("hdr bloom");
        constexpr VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        std::array<VkExtent2D, kMipCount> activeExtents{};
        uint32_t activeMips = 0;
        uint32_t curW = settings.BloomLowQuality ? std::max(1u, sourceExtent.width / 2u) : sourceExtent.width;
        uint32_t curH = settings.BloomLowQuality ? std::max(1u, sourceExtent.height / 2u) : sourceExtent.height;
        for (uint32_t i = 0; i < kMipCount; ++i)
        {
            curW = std::max(1u, curW / 2u);
            curH = std::max(1u, curH / 2u);
            activeExtents[i] = {
                std::min(curW, mips_[i].allocatedExtent.width),
                std::min(curH, mips_[i].allocatedExtent.height),
            };
            ++activeMips;
            if (activeExtents[i].width <= 2u || activeExtents[i].height <= 2u)
            {
                break;
            }
        }
        if (activeMips == 0)
        {
            return result;
        }

        // Convert threshold relative to display white into exposed linear scene space,
        // matching AutoExposurePass and Process.TonemapAfterUpscaler for both SDR and HDR10.
        const float whiteLevel = hdr
            ? 230.0f * std::max(paperWhiteNit / 40000.0f, 1.0e-6f)
            : 1.0f;
        const float threshold = std::max(0.0f, settings.BloomThreshold) * whiteLevel;
        const float knee = std::max(threshold * 0.5f, 1.0e-4f);
        const float maxRadiance = 64.0f * whiteLevel;

        const auto barrierMip = [&](uint32_t mipIdx, VkAccessFlags dstAccess)
        {
            FMipLevel& mip = mips_[mipIdx];
            const bool init = mip.initialized;
            ImageMemoryBarrier::Insert(
                commandBuffer,
                init ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                mip.image->GetImage().Handle(),
                range,
                init ? (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT) : 0u,
                dstAccess,
                init ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_GENERAL);
            mip.initialized = true;
        };

        // 1. Prefilter + Downsample chain: source -> mip 0 -> mip 1 -> ... -> mip (activeMips - 1)
        for (uint32_t i = 0; i < activeMips; ++i)
        {
            barrierMip(i, VK_ACCESS_SHADER_WRITE_BIT);

            const uint32_t srcSlot = (i == 0) ? sourceIndex : (Assets::Bindless::RT_BLOOM_MIP_BASE + i - 1u);
            const VkExtent2D srcExt = (i == 0) ? sourceExtent : activeExtents[i - 1u];
            const VkExtent2D dstExt = activeExtents[i];
            const FBloomPushConstants push{
                srcSlot,
                Assets::Bindless::RT_BLOOM_MIP_BASE + i,
                srcExt.width,
                srcExt.height,
                dstExt.width,
                dstExt.height,
                i == 0 ? 0u : 1u,
                threshold,
                knee,
                maxRadiance,
                exposureAddress,
            };
            pipeline_->BindPipeline(commandBuffer, &push);
            vkCmdDispatch(commandBuffer, (dstExt.width + 7u) / 8u, (dstExt.height + 7u) / 8u, 1u);

            barrierMip(i, VK_ACCESS_SHADER_READ_BIT);
        }

        // 1b. Optional horizontal-only anamorphic streak chain fed from prefiltered mip 0
        // (before tent upsample blends broad bloom back into mip 0).
        if (allowAnamorphic && !settings.BloomLowQuality && settings.BloomAnamorphicIntensity > 0.0f)
        {
            EnsureAnamorphicImages(texturePool);
            if (anamorphicAllocated_)
            {
                const auto barrierAnamorphic = [&](uint32_t levelIdx, VkAccessFlags dstAccess)
                {
                    FMipLevel& mip = anamorphicMips_[levelIdx];
                    const bool init = mip.initialized;
                    ImageMemoryBarrier::Insert(
                        commandBuffer,
                        init ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        mip.image->GetImage().Handle(),
                        range,
                        init ? (VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT) : 0u,
                        dstAccess,
                        init ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_GENERAL);
                    mip.initialized = true;
                };

                std::array<VkExtent2D, kAnamorphicMipCount> streakExtents{};
                uint32_t sw = std::max(1u, sourceExtent.width / 4u);
                const uint32_t sh = std::max(1u, sourceExtent.height / 4u);
                uint32_t activeStreaks = 0;
                for (uint32_t i = 0; i < kAnamorphicMipCount; ++i)
                {
                    streakExtents[i] = {
                        std::min(sw, anamorphicMips_[i].allocatedExtent.width),
                        std::min(sh, anamorphicMips_[i].allocatedExtent.height),
                    };
                    ++activeStreaks;
                    if (streakExtents[i].width <= 4u)
                    {
                        break;
                    }
                    sw = std::max(1u, sw / 4u);
                }

                for (uint32_t i = 0; i < activeStreaks; ++i)
                {
                    barrierAnamorphic(i, VK_ACCESS_SHADER_WRITE_BIT);
                    const uint32_t srcSlot = (i == 0)
                        ? Assets::Bindless::RT_BLOOM_MIP_BASE
                        : (Assets::Bindless::RT_BLOOM_ANAMORPHIC_BASE + i - 1u);
                    const VkExtent2D srcExt = (i == 0) ? activeExtents[0] : streakExtents[i - 1u];
                    const VkExtent2D dstExt = streakExtents[i];
                    const FBloomPushConstants push{
                        srcSlot,
                        Assets::Bindless::RT_BLOOM_ANAMORPHIC_BASE + i,
                        srcExt.width,
                        srcExt.height,
                        dstExt.width,
                        dstExt.height,
                        3u,
                        i == 0 ? threshold : 0.0f,
                        0.0f,
                        maxRadiance,
                        0,
                    };
                    pipeline_->BindPipeline(commandBuffer, &push);
                    vkCmdDispatch(commandBuffer, (dstExt.width + 7u) / 8u, (dstExt.height + 7u) / 8u, 1u);
                    barrierAnamorphic(i, VK_ACCESS_SHADER_READ_BIT);
                }

                for (uint32_t i = activeStreaks - 1u; i > 0u; --i)
                {
                    const uint32_t srcLvl = i;
                    const uint32_t dstLvl = i - 1u;
                    barrierAnamorphic(dstLvl, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
                    const VkExtent2D srcExt = streakExtents[srcLvl];
                    const VkExtent2D dstExt = streakExtents[dstLvl];
                    const FBloomPushConstants push{
                        Assets::Bindless::RT_BLOOM_ANAMORPHIC_BASE + srcLvl,
                        Assets::Bindless::RT_BLOOM_ANAMORPHIC_BASE + dstLvl,
                        srcExt.width,
                        srcExt.height,
                        dstExt.width,
                        dstExt.height,
                        4u,
                        0.0f,
                        0.0f,
                        maxRadiance,
                        0,
                    };
                    pipeline_->BindPipeline(commandBuffer, &push);
                    vkCmdDispatch(commandBuffer, (dstExt.width + 7u) / 8u, (dstExt.height + 7u) / 8u, 1u);
                    barrierAnamorphic(dstLvl, VK_ACCESS_SHADER_READ_BIT);
                }

                if (activeStreaks > 0u)
                {
                    result.anamorphicIndex = Assets::Bindless::RT_BLOOM_ANAMORPHIC_BASE;
                    result.anamorphicWidth = streakExtents[0].width;
                    result.anamorphicHeight = streakExtents[0].height;
                    result.anamorphicIntensity = settings.BloomAnamorphicIntensity;
                }
            }
        }

        // 2. Tent Upsample + additive accumulate chain: mip (activeMips - 1) -> ... -> mip 0
        for (uint32_t i = activeMips - 1u; i > 0u; --i)
        {
            const uint32_t srcMip = i;
            const uint32_t dstMip = i - 1u;
            barrierMip(dstMip, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);

            const VkExtent2D srcExt = activeExtents[srcMip];
            const VkExtent2D dstExt = activeExtents[dstMip];
            const FBloomPushConstants push{
                Assets::Bindless::RT_BLOOM_MIP_BASE + srcMip,
                Assets::Bindless::RT_BLOOM_MIP_BASE + dstMip,
                srcExt.width,
                srcExt.height,
                dstExt.width,
                dstExt.height,
                2u,
                0.0f,
                0.0f,
                maxRadiance,
                0,
            };
            pipeline_->BindPipeline(commandBuffer, &push);
            vkCmdDispatch(commandBuffer, (dstExt.width + 7u) / 8u, (dstExt.height + 7u) / 8u, 1u);

            barrierMip(dstMip, VK_ACCESS_SHADER_READ_BIT);
        }

        result.mip0Index = Assets::Bindless::RT_BLOOM_MIP_BASE;
        result.width = activeExtents[0].width;
        result.height = activeExtents[0].height;
        result.intensity = settings.BloomIntensity;
        const uint32_t wideMip = std::min(3u, activeMips - 1u);
        result.wideMipIndex = Assets::Bindless::RT_BLOOM_MIP_BASE + wideMip;
        result.wideMipWidth = activeExtents[wideMip].width;
        result.wideMipHeight = activeExtents[wideMip].height;
        return result;
    }
}
