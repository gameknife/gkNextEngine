#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/Snowfall.hpp"

#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Engine/Assets/GPU/Texture.hpp"
#include "Engine/Rendering/ExternalPassRegistry.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Vulkan/GpuResources.hpp"
#include "Engine/Vulkan/GraphicsPipelineBuilder.hpp"
#include "Engine/Vulkan/RenderingPipeline.hpp"

#include <unordered_map>

namespace NextWandering
{
    namespace
    {
        constexpr uint32_t nearGridSize = 15;
        constexpr uint32_t middleGridSize = 21;
        constexpr uint32_t farGridSize = 25;
        constexpr uint32_t flakeCount = nearGridSize * nearGridSize * nearGridSize +
            middleGridSize * middleGridSize * middleGridSize + farGridSize * farGridSize * farGridSize;
        // Eight wheel emitters with up to 64 particles each; the look picks how many are live.
        constexpr uint32_t wheelSprayCount = 8u * 64u;
        constexpr VkShaderStageFlags shaderStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

        struct alignas(16) FSnowPushConstants
        {
            VkDeviceAddress CameraAddress;
            float Time;
            float FrameSeconds;
            glm::vec4 ColorAndDepthExtent;
            glm::vec4 Weather;
            glm::vec4 TruckGround;
            glm::vec4 TruckRotation;
            glm::vec4 WheelSpray; // strength, forward speed (m/s), avg wheel slip, brake light boost
            std::array<glm::uvec4, 2> WheelEmitters;
        };
        // The guaranteed Vulkan push constant budget.
        static_assert(sizeof(FSnowPushConstants) == 128);

        class FSnowfallPass final : public Vulkan::IExternalRenderPass
        {
        public:
            explicit FSnowfallPass(Vulkan::VulkanBaseRenderer& renderer) : renderer_(renderer) {}

            ~FSnowfallPass() override
            {
                if (pipeline_ != VK_NULL_HANDLE)
                {
                    vkDestroyPipeline(renderer_.Device().Handle(), pipeline_, nullptr);
                }
            }

            Vulkan::FExternalPassContract Contract() const override
            {
                return {
                    .name = "NextWandering snowfall",
                    .insertionPoint = Vulkan::EExternalPassInsertionPoint::BeforeBloom,
                    .requiredOutputs = static_cast<uint32_t>(Vulkan::ERenderOutput::Color | Vulkan::ERenderOutput::Depth),
                    .producedOutputs = static_cast<uint32_t>(Vulkan::ERenderOutput::Color),
                };
            }

            void CreateResources() override
            {
                const auto outputs = static_cast<uint32_t>(Vulkan::GetRendererContract(renderer_.CurrentLogicRendererType()).outputs);
                if (!Vulkan::AreExternalPassInputsAvailable(Contract(), outputs))
                {
                    return;
                }

                const auto& device = renderer_.Device();
                const auto* depth = renderer_.GetViewStorageImage(Assets::Bindless::RT_PREV_DEPTHBUFFER);
                if (depth == nullptr)
                {
                    return;
                }
                renderPass_ = std::make_unique<Vulkan::RenderPass>(renderer_.SwapChain(),
                    VK_FORMAT_R16G16B16A16_SFLOAT, VK_ATTACHMENT_LOAD_OP_LOAD,
                    VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
                const std::vector<Vulkan::DescriptorBinding> bindings{
                    {0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_SHADER_STAGE_FRAGMENT_BIT},
                };
                depthDescriptors_ = std::make_unique<Vulkan::DescriptorSetManager>(device, bindings, 1);
                auto& descriptorSets = depthDescriptors_->DescriptorSets();
                const VkDescriptorImageInfo depthInfo{VK_NULL_HANDLE, depth->GetImageView().Handle(), VK_IMAGE_LAYOUT_GENERAL};
                descriptorSets.UpdateDescriptors(0, {descriptorSets.Bind(0, 0, depthInfo)});
                const VkPushConstantRange range{shaderStages, 0, sizeof(FSnowPushConstants)};
                layout_ = std::make_unique<Vulkan::PipelineLayout>(device,
                    std::vector<Vulkan::DescriptorSetManager*>{depthDescriptors_.get()}, 1, &range, 1);
                const Vulkan::ShaderModule vertex(device, "assets/shaders/NextWandering.Snowfall.vert.slang.spv");
                const Vulkan::ShaderModule fragment(device, "assets/shaders/NextWandering.Snowfall.frag.slang.spv");
                pipeline_ = Vulkan::GraphicsPipelineBuilder(device)
                    .SetShaders(vertex, fragment)
                    .SetDynamicViewportAndScissor()
                    .SetPremultipliedAlphaBlend()
                    .Build(layout_->Handle(), renderPass_->Handle(), "create snowfall pipeline");
            }

            void Execute(VkCommandBuffer, uint32_t) override {}

            bool HasLateHdrContent() const override
            {
                const FSnowfall& snow = State();
                return pipeline_ != VK_NULL_HANDLE &&
                    (snow.Strength > 0.001f || (snow.HasTruck && snow.WheelSprayStrength > 0.001f));
            }

            void ExecuteLateHdr(VkCommandBuffer commandBuffer, uint32_t imageIndex,
                                const Vulkan::RenderImage& color, VkExtent2D extent, bool resolved) override
            {
                auto& framebuffer = framebuffers_[color.GetImageView().Handle()];
                if (!framebuffer)
                {
                    framebuffer = std::make_unique<Vulkan::FrameBuffer>(color.GetImage().Extent(),
                        color.GetImageView(), *renderPass_, false);
                }

                const FSnowfall& snow = State();
                const VkExtent2D depthExtent = renderer_.SwapChain().RenderExtent();
                const float shutterScale = renderer_.PrimaryView().State().hasTemporalHistory ? snow.ShutterScale : 0.0f;
                const FSnowPushConstants push{
                    .CameraAddress = renderer_.ActiveViewCameraAddress(imageIndex),
                    .Time = snow.Time,
                    .FrameSeconds = snow.FrameSeconds,
                    .ColorAndDepthExtent = {extent.width, extent.height, depthExtent.width, depthExtent.height},
                    .Weather = {snow.Strength, shutterScale, resolved ? 1.0f : 0.0f, snow.Blizzard},
                    .TruckGround = glm::vec4(snow.TruckGround, snow.HasTruck ? 1.0f : 0.0f),
                    .TruckRotation = {snow.TruckRotation.x, snow.TruckRotation.y, snow.TruckRotation.z, snow.TruckRotation.w},
                    .WheelSpray = {snow.WheelSprayStrength, snow.TruckSpeedMs, snow.WheelSlip, snow.BrakeLight},
                    .WheelEmitters = {glm::uvec4(snow.WheelEmitters[0], snow.WheelEmitters[1], snow.WheelEmitters[2], snow.WheelEmitters[3]),
                                      glm::uvec4(snow.WheelEmitters[4], snow.WheelEmitters[5], snow.WheelEmitters[6], snow.WheelEmitters[7])},
                };
                const VkRect2D rect{{0, 0}, extent};
                const VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
                VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
                begin.renderPass = renderPass_->Handle();
                begin.framebuffer = framebuffer->Handle();
                begin.renderArea = rect;

                SCOPED_GPU_TIMER("NextWandering snowfall");
                vkCmdBeginRenderPass(commandBuffer, &begin, VK_SUBPASS_CONTENTS_INLINE);
                vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
                layout_->BindDescriptorSets(commandBuffer, 0, VK_PIPELINE_BIND_POINT_GRAPHICS);
                vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
                vkCmdSetScissor(commandBuffer, 0, 1, &rect);
                vkCmdPushConstants(commandBuffer, layout_->Handle(), shaderStages, 0, sizeof(push), &push);
                const uint32_t instanceCount = flakeCount +
                    (snow.HasTruck && snow.WheelSprayStrength > 0.001f ? wheelSprayCount : 0u);
                vkCmdDraw(commandBuffer, 6, instanceCount, 0, 0);
                vkCmdEndRenderPass(commandBuffer);
            }

        private:
            static const FSnowfall& State()
            {
                return static_cast<const NextWanderingGameInstance*>(NextEngine::GetInstance()->GetGameInstance())->Snowfall();
            }

            Vulkan::VulkanBaseRenderer& renderer_;
            std::unique_ptr<Vulkan::RenderPass> renderPass_;
            std::unique_ptr<Vulkan::DescriptorSetManager> depthDescriptors_;
            std::unique_ptr<Vulkan::PipelineLayout> layout_;
            std::unordered_map<VkImageView, std::unique_ptr<Vulkan::FrameBuffer>> framebuffers_;
            VkPipeline pipeline_ = VK_NULL_HANDLE;
        };
    }

    void RegisterSnowfallPass()
    {
        static const bool registered = []
        {
            Vulkan::RegisterExternalPassFactory(2, [](Vulkan::VulkanBaseRenderer& renderer)
                { return std::make_unique<FSnowfallPass>(renderer); });
            return true;
        }();
        (void)registered;
    }
}
