#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/VehicleAo.hpp"

#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Engine/Rendering/ExternalPassRegistry.hpp"
#include "Engine/Rendering/PipelineCommon/CommonComputePipeline.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Utilities/Math.hpp"
#include "Engine/Vulkan/BufferUtil.hpp"
#include "Engine/Vulkan/GpuResources.hpp"
#include "Engine/Vulkan/MemoryAndShader.hpp"
#include "Engine/Vulkan/SyncAndTiming.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

namespace NextWandering
{
    namespace
    {
        constexpr uint32_t kFlagNoAmbient = 1u << 0u;

        struct alignas(16) FVehicleAoPushConstants
        {
            uint64_t CameraAddress;
            uint64_t OccluderAddress;
            uint32_t OccluderCount;
            float Strength;
            float DirectStrength;
            uint32_t Flags;
        };
        // Follows the 16-byte view header inside the 128-byte push constant budget.
        static_assert(sizeof(FVehicleAoPushConstants) == 32);

        float ConservativeBoundingRadius(float halfLength, float halfWidth, float bellyClearance)
        {
            const float padX = halfLength + bellyClearance * 1.9f + 1.2f;
            const float padZ = halfWidth + bellyClearance * 1.9f + 1.2f;
            const float padY = bellyClearance + 2.2f;
            return std::sqrt(padX * padX + padY * padY + padZ * padZ);
        }

        class FVehicleAoPass final : public Vulkan::IExternalRenderPass
        {
        public:
            explicit FVehicleAoPass(Vulkan::VulkanBaseRenderer& renderer) : renderer_(renderer) {}

            Vulkan::FExternalPassContract Contract() const override
            {
                return {
                    .name = "NextWandering vehicle underbody AO",
                    .insertionPoint = Vulkan::EExternalPassInsertionPoint::AfterPrimaryView,
                    .scope = Vulkan::EExternalPassScope::PrimaryView,
                    .requiredOutputs = static_cast<uint32_t>(
                        Vulkan::ERenderOutput::Color | Vulkan::ERenderOutput::Depth | Vulkan::ERenderOutput::Normal),
                    .producedOutputs = static_cast<uint32_t>(Vulkan::ERenderOutput::Color),
                    .supportsSparseShadingRate = true,
                };
            }

            void CreateResources() override
            {
                const auto outputs = Vulkan::GetRendererContract(renderer_.CurrentLogicRendererType()).outputs;
                if (!Vulkan::AreExternalPassInputsAvailable(Contract(), static_cast<uint32_t>(outputs)))
                {
                    return;
                }
                pipeline_ = std::make_unique<Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline>(
                    renderer_.SwapChain(), "assets/shaders/Process.NextWanderingVehicleAo.comp.slang.spv",
                    static_cast<uint32_t>(sizeof(FVehicleAoPushConstants)));
                Vulkan::BufferUtil::CreateDeviceBufferLocal(
                    renderer_.CommandPool(), "NWVehicleAoOccluders",
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                    static_cast<size_t>(FVehicleAoState::kMaxOccluders) * sizeof(FVehicleOccluder),
                    occluderBuffer_, occluderMemory_);
            }

            bool PaintsWholeSceneThisFrame() const override
            {
                return false;
            }

            void Execute(VkCommandBuffer commandBuffer, uint32_t imageIndex) override
            {
                if (!pipeline_ || !occluderBuffer_)
                {
                    return;
                }
                const auto rendererType = renderer_.CurrentLogicRendererType();
                if (rendererType != Vulkan::ERT_SoftwareModern &&
                    rendererType != Vulkan::ERT_SoftwareModernNoAmbient)
                {
                    return;
                }
                const auto* game = static_cast<const NextWanderingGameInstance*>(NextEngine::GetInstance()->GetGameInstance());
                if (!game)
                {
                    return;
                }
                const FVehicleAoState& state = game->VehicleAo();
                if (state.Strength <= 0.001f || state.Occluders.empty())
                {
                    return;
                }

                const uint32_t count = static_cast<uint32_t>(
                    std::min<size_t>(state.Occluders.size(), FVehicleAoState::kMaxOccluders));
                const VkDeviceSize uploadBytes = static_cast<VkDeviceSize>(count) * sizeof(FVehicleOccluder);

                Vulkan::BufferMemoryBarrier::Insert(
                    commandBuffer,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    occluderBuffer_->Handle(),
                    VK_ACCESS_SHADER_READ_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT);
                vkCmdUpdateBuffer(commandBuffer, occluderBuffer_->Handle(), 0, uploadBytes, state.Occluders.data());
                Vulkan::BufferMemoryBarrier::Insert(
                    commandBuffer,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    occluderBuffer_->Handle(),
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_ACCESS_SHADER_READ_BIT);

                const bool isNoAmbient = rendererType == Vulkan::ERT_SoftwareModernNoAmbient;
                const FVehicleAoPushConstants params{
                    .CameraAddress = renderer_.ActiveViewCameraAddress(imageIndex),
                    .OccluderAddress = occluderBuffer_->GetDeviceAddress(),
                    .OccluderCount = count,
                    .Strength = state.Strength,
                    .DirectStrength = isNoAmbient ? 0.78f : 0.72f,
                    .Flags = isNoAmbient ? kFlagNoAmbient : 0u,
                };

                renderer_.TransitionActiveViewImages(commandBuffer, {
                    {Assets::Bindless::RT_SCENE_COLOR, Vulkan::PipelineCommon::ERenderStage::Compute,
                     Vulkan::PipelineCommon::EResourceAccess::ShaderRead | Vulkan::PipelineCommon::EResourceAccess::ShaderWrite,
                     VK_IMAGE_LAYOUT_GENERAL},
                    {Assets::Bindless::RT_PREV_DEPTHBUFFER, Vulkan::PipelineCommon::ERenderStage::Compute,
                     Vulkan::PipelineCommon::EResourceAccess::ShaderRead, VK_IMAGE_LAYOUT_GENERAL},
                    {Assets::Bindless::RT_NORMAL, Vulkan::PipelineCommon::ERenderStage::Compute,
                     Vulkan::PipelineCommon::EResourceAccess::ShaderRead, VK_IMAGE_LAYOUT_GENERAL},
                    {Assets::Bindless::RT_AMBIENT, Vulkan::PipelineCommon::ERenderStage::Compute,
                     Vulkan::PipelineCommon::EResourceAccess::ShaderRead, VK_IMAGE_LAYOUT_GENERAL},
                    {Assets::Bindless::RT_SINGLE_SPECULAR, Vulkan::PipelineCommon::ERenderStage::Compute,
                     Vulkan::PipelineCommon::EResourceAccess::ShaderRead, VK_IMAGE_LAYOUT_GENERAL},
                    {Assets::Bindless::RT_SINGLE_DIFFUSE, Vulkan::PipelineCommon::ERenderStage::Compute,
                     Vulkan::PipelineCommon::EResourceAccess::ShaderRead, VK_IMAGE_LAYOUT_GENERAL},
                }, "NextWandering vehicle underbody AO");

                pipeline_->BindPipeline(commandBuffer, &params, renderer_.ActiveViewBankBase());
                const VkExtent2D extent = renderer_.ActiveViewRenderExtent();
                vkCmdDispatch(commandBuffer,
                              Utilities::Math::GetSafeDispatchCount(extent.width, 16),
                              Utilities::Math::GetSafeDispatchCount(extent.height, 16), 1);
            }

        private:
            Vulkan::VulkanBaseRenderer& renderer_;
            std::unique_ptr<Vulkan::PipelineCommon::ZeroBindCustomPushConstantPipeline> pipeline_;
            std::unique_ptr<Vulkan::Buffer> occluderBuffer_;
            std::unique_ptr<Vulkan::DeviceMemory> occluderMemory_;
        };
    }

    FVehicleOccluder MakeVehicleOccluder(EVehicleOccluderKind kind, const glm::vec3& worldPos,
                                         const glm::quat& worldRot, float wheelbaseOverride)
    {
        const glm::quat q = glm::normalize(worldRot);
        glm::vec3 localBellyOffset{0.0f};
        float halfLength = 5.55f;
        float halfWidth = 1.66f;
        float bellyClearance = 0.85f;
        float strengthScale = 1.0f;
        glm::vec4 wheelGeom{1.55f, 0.85f, 0.58f, 4.0f};
        glm::vec4 axleX{3.80f, 1.55f, -1.55f, -3.80f};

        switch (kind)
        {
        case EVehicleOccluderKind::HeavyTransporter:
            localBellyOffset = {0.10f, 0.86f, 0.0f};
            halfLength = 5.55f;
            halfWidth = 1.66f;
            bellyClearance = 0.86f;
            strengthScale = 1.0f;
            wheelGeom = {1.55f, 0.85f, 0.58f, 4.0f};
            axleX = {3.70f, 1.45f, -1.65f, -3.90f};
            break;

        case EVehicleOccluderKind::LightTruck:
            localBellyOffset = {0.15f, 0.82f, 0.0f};
            halfLength = 5.15f;
            halfWidth = 1.58f;
            bellyClearance = 0.82f;
            strengthScale = 0.98f;
            wheelGeom = {1.55f, 0.85f, 0.58f, 3.0f};
            axleX = {3.65f, -1.70f, -3.95f, 0.0f};
            break;

        case EVehicleOccluderKind::Scout:
            localBellyOffset = {0.0f, 0.58f, 0.0f};
            halfLength = 2.68f;
            halfWidth = 1.18f;
            bellyClearance = 0.58f;
            strengthScale = 1.0f;
            wheelGeom = {1.04f, 0.578f, 0.40f, 2.0f};
            axleX = {1.76f, -1.76f, 0.0f, 0.0f};
            break;

        case EVehicleOccluderKind::SemiS04:
            // Semi root sits at deckHeight (1.84 m) above the rear bogie; chassis underside sits at local y = -0.46 m.
            localBellyOffset = {2.05f, -0.46f, 0.0f};
            halfLength = 5.35f;
            halfWidth = 1.55f;
            bellyClearance = 1.38f;
            strengthScale = 0.94f;
            wheelGeom = {1.31f, 0.78f, 0.54f, 2.0f};
            axleX = {-2.50f, -4.30f, 0.0f, 0.0f};
            break;

        case EVehicleOccluderKind::SemiS05:
            localBellyOffset = {3.40f, -0.46f, 0.0f};
            halfLength = 6.70f;
            halfWidth = 1.55f;
            bellyClearance = 1.38f;
            strengthScale = 0.94f;
            wheelGeom = {1.31f, 0.78f, 0.54f, 2.0f};
            axleX = {-3.85f, -5.65f, 0.0f, 0.0f};
            break;

        case EVehicleOccluderKind::SceneVehicle:
        {
            const float wb = wheelbaseOverride > 1.5f ? wheelbaseOverride : 7.6f;
            halfLength = std::clamp(wb * 0.72f, 2.6f, 6.2f);
            halfWidth = halfLength < 3.5f ? 1.25f : 1.62f;
            bellyClearance = halfLength < 3.5f ? 0.62f : 0.85f;
            localBellyOffset = {0.0f, bellyClearance, 0.0f};
            strengthScale = 0.95f;
            wheelGeom = {halfWidth * 0.92f, bellyClearance, 0.54f, 2.0f};
            axleX = {wb * 0.5f, -wb * 0.5f, 0.0f, 0.0f};
            break;
        }
        }

        const glm::vec3 bellyCenter = worldPos + q * localBellyOffset;
        FVehicleOccluder out{};
        out.BellyCenterAndRadius = glm::vec4(bellyCenter, ConservativeBoundingRadius(halfLength, halfWidth, bellyClearance));
        out.Rotation = {q.x, q.y, q.z, q.w};
        out.HalfExtentsAndHeight = {halfLength, halfWidth, bellyClearance, strengthScale};
        out.WheelGeom = wheelGeom;
        out.AxleX = axleX;
        return out;
    }

    void RegisterVehicleAoPass()
    {
        static const bool registered = []
        {
            Vulkan::RegisterExternalPassFactory(0, [](Vulkan::VulkanBaseRenderer& renderer)
                { return std::make_unique<FVehicleAoPass>(renderer); });
            return true;
        }();
        (void)registered;
    }
}
