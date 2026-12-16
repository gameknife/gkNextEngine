#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/EnginePlume.hpp"

#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Rendering/ExternalPassRegistry.hpp"
#include "Engine/Rendering/PipelineCommon/CommonComputePipeline.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Utilities/Math.hpp"

#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    namespace
    {
        struct alignas(16) FPlasmaPushConstants
        {
            uint64_t CameraAddress;
            EPlasmaField Field;
            float Time;
            glm::vec4 OriginRadius;
            float Ignition;
            float Padding[3];
            glm::vec4 AxisAurora;   // xyz pole axis, w aurora
            glm::vec4 IgniteWave;   // xyz wave origin direction, w wave start time
            glm::vec4 PolarParams;  // surface glow, beam length, city lights, wave seconds
        };

        // The pass's parameters follow a 16-byte header inside the 128-byte GPUScene push range.
        static_assert(sizeof(FPlasmaPushConstants) == 96);

        class FShotPlasmaPass final : public Vulkan::IExternalRenderPass
        {
        public:
            explicit FShotPlasmaPass(Vulkan::VulkanBaseRenderer& renderer) : renderer_(renderer) {}

            Vulkan::FExternalPassContract Contract() const override
            {
                return {
                    .name = "NextWandering plasma",
                    .requiredOutputs = static_cast<uint32_t>(Vulkan::ERenderOutput::Color | Vulkan::ERenderOutput::Depth),
                    .producedOutputs = static_cast<uint32_t>(Vulkan::ERenderOutput::Color),
                };
            }

            void CreateResources() override
            {
                const auto outputs = Vulkan::GetRendererContract(renderer_.CurrentLogicRendererType()).outputs;
                if (outputs != Vulkan::ERenderOutput::None)
                {
                    pipeline_ = std::make_unique<Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline>(
                        renderer_.SwapChain(), "assets/shaders/Process.NextWanderingPlasma.comp.slang.spv",
                        static_cast<uint32_t>(sizeof(FPlasmaPushConstants)));
                }
            }

            bool PaintsWholeSceneThisFrame() const override
            {
                return pipeline_ && Plasma().Field != EPlasmaField::None;
            }

            void Execute(VkCommandBuffer commandBuffer, uint32_t imageIndex) override
            {
                if (!PaintsWholeSceneThisFrame())
                {
                    return;
                }
                const FShotPlasma& plasma = Plasma();
                const FPlasmaPushConstants params{
                    .CameraAddress = renderer_.ActiveViewCameraAddress(imageIndex),
                    .Field = plasma.Field,
                    .Time = plasma.Time,
                    .OriginRadius = glm::vec4(plasma.Origin, plasma.PlanetRadius),
                    .Ignition = plasma.Ignition,
                    .Padding = {},
                    .AxisAurora = glm::vec4(plasma.Axis, plasma.Aurora),
                    .IgniteWave = glm::vec4(plasma.IgniteDir, plasma.IgniteStart),
                    .PolarParams = glm::vec4(plasma.SurfaceGlow, plasma.BeamLength, plasma.CityLights,
                                             plasma.WaveSeconds),
                };
                renderer_.TransitionActiveViewImages(commandBuffer, {
                    {Assets::Bindless::RT_SCENE_COLOR, Vulkan::PipelineCommon::ERenderStage::Compute,
                     Vulkan::PipelineCommon::EResourceAccess::ShaderRead | Vulkan::PipelineCommon::EResourceAccess::ShaderWrite,
                     VK_IMAGE_LAYOUT_GENERAL},
                    {Assets::Bindless::RT_UPSCALER_REACTIVE, Vulkan::PipelineCommon::ERenderStage::Compute,
                     Vulkan::PipelineCommon::EResourceAccess::ShaderRead | Vulkan::PipelineCommon::EResourceAccess::ShaderWrite,
                     VK_IMAGE_LAYOUT_GENERAL},
                    {Assets::Bindless::RT_PREV_DEPTHBUFFER, Vulkan::PipelineCommon::ERenderStage::Compute,
                     Vulkan::PipelineCommon::EResourceAccess::ShaderRead, VK_IMAGE_LAYOUT_GENERAL},
                }, "NextWandering plasma");
                pipeline_->BindPipeline(commandBuffer, &params, renderer_.ActiveViewBankBase());
                const VkExtent2D extent = renderer_.ActiveViewRenderExtent();
                vkCmdDispatch(commandBuffer, Utilities::Math::GetSafeDispatchCount(extent.width, 16),
                              Utilities::Math::GetSafeDispatchCount(extent.height, 16), 1);
            }

        private:
            static const FShotPlasma& Plasma()
            {
                return static_cast<const NextWanderingGameInstance*>(NextEngine::GetInstance()->GetGameInstance())
                    ->ShotPlasma();
            }

            Vulkan::VulkanBaseRenderer& renderer_;
            std::unique_ptr<Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline> pipeline_;
        };
    }

    void RegisterShotPlasmaPass()
    {
        static const bool registered = []
        {
            Vulkan::RegisterExternalPassFactory(1, [](Vulkan::VulkanBaseRenderer& renderer)
                { return std::make_unique<FShotPlasmaPass>(renderer); });
            return true;
        }();
        (void)registered;
    }

    void FEnginePlume::Bind(const std::vector<FPlumeNode>& plumes)
    {
        plumes_ = plumes;
    }

    void FEnginePlume::Clear()
    {
        plumes_.clear();
    }

    void FEnginePlume::Update(float decorTimeSeconds, float radiusScale)
    {
        for (const FPlumeNode& plume : plumes_)
        {
            if (!plume.Node)
            {
                continue;
            }
            const float p = decorTimeSeconds * 3.1f + plume.Phase;
            const float radialPulse = 1.0f + 0.045f * std::sin(p) + 0.025f * std::sin(p * 2.37f);
            const float heightPulse = 1.0f + 0.02f * std::cos(p * 1.41f);
            const float twist = 0.08f * std::sin(decorTimeSeconds * 1.7f + plume.Phase);

            // Engine Y-up corresponds to SCAD Z-up plume axis.
            plume.Node->SetScale(glm::vec3(
                plume.BaseScale.x * radialPulse * radiusScale,
                plume.BaseScale.y * heightPulse,
                plume.BaseScale.z * radialPulse * radiusScale));
            plume.Node->SetRotation(plume.BaseRotation * glm::angleAxis(twist, glm::vec3(0.0f, 1.0f, 0.0f)));
            plume.Node->RecalcTransform(true);
        }
    }
}
