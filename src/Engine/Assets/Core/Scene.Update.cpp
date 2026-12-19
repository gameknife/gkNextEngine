// Scene per-frame update: tick, node/material updates, GPU-driven culling
// buffers and HDR SH refresh. Split from Scene.cpp; same class, separate TU.
#include "Engine/Assets/Core/Scene.hpp"
#include <glm/detail/type_half.hpp>
#include <glm/gtc/packing.hpp>
#include <meshoptimizer.h>
#include "Engine/Assets/GPU/TextureImage.hpp"
#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Assets/Core/Model.hpp"
#include "Engine/Assets/Core/LightObject.hpp"
#include "Engine/Options.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Engine/Vulkan/BufferUtil.hpp"
#include "Engine/Vulkan/Device.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Runtime/Components/PhysicsComponent.hpp"
#include "Engine/Runtime/Components/EnvironmentComponent.hpp"
#include "Engine/Runtime/Components/LightComponent.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Components/SkinnedMeshComponent.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Utilities/NextEngineHelper.hpp"
#include "Engine/Vulkan/CommandExecution.hpp"
#include "Engine/Runtime/Profiling/ProfilerMacros.hpp"
#include "Engine/Runtime/Subsystems/TaskCoordinator.hpp"
#include "Engine/Utilities/Exception.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <entt/meta/factory.hpp>
#include <limits>

namespace Assets
{
    void Scene::BindNode(Node& node)
    {
        node.scene_ = this;

        for (const auto& component : node.GetComponents())
        {
            if (component)
            {
                OnNodeComponentChanged(node, component->GetTypeId(), component.get());
            }
        }
    }

    void Scene::UnbindNode(Node& node)
    {
        for (const auto& component : node.GetComponents())
        {
            if (component)
            {
                UnregisterComponent(node, component->GetTypeId());
            }
        }
        node.scene_ = nullptr;
    }

    void Scene::OnNodeComponentChanged(Node& node, entt::id_type componentTypeId, Component* component)
    {
        if (component)
        {
            RegisterComponent(node, *component);
        }
        else
        {
            UnregisterComponent(node, componentTypeId);
        }

        if (componentTypeId == ComponentTypeId<Runtime::SkinnedMeshComponent>() && component)
        {
            // A replacement needs a fresh joint-matrix range just like a newly attached skin.
            RegisterSkinComponent(static_cast<Runtime::SkinnedMeshComponent&>(*component));
        }

        if (componentTypeId == ComponentTypeId<Runtime::EnvironmentComponent>())
        {
            if (component)
            {
                if (environmentComponent_ == nullptr || environmentComponent_->GetOwner() == &node)
                {
                    environmentComponent_ = static_cast<Runtime::EnvironmentComponent*>(component);
                }
            }
            else if (environmentComponent_ && environmentComponent_->GetOwner() == &node)
            {
                RefreshEnvironmentComponentCache();
            }
        }
    }

    void Scene::RegisterComponent(Node& node, Component& component)
    {
        const entt::id_type componentTypeId = component.GetTypeId();
        const std::string typeName(component.GetTypeName());
        auto& bucket = componentBuckets_[componentTypeId];
        if (!bucket.typeName.empty() && bucket.typeName != typeName)
        {
            Throw(std::logic_error(fmt::format(
                "Component type id collision between '{}' and '{}'", bucket.typeName, typeName)));
        }
        bucket.typeName = typeName;

        const auto [nameIt, nameInserted] = componentTypeByName_.try_emplace(typeName, componentTypeId);
        if (!nameInserted && nameIt->second != componentTypeId)
        {
            Throw(std::logic_error(fmt::format(
                "Component type name '{}' is registered with multiple type ids", typeName)));
        }

        const auto [slotIt, inserted] = bucket.slotByOwner.try_emplace(&node, bucket.components.size());
        if (inserted)
        {
            bucket.components.push_back(&component);
        }
        else
        {
            bucket.components[slotIt->second] = &component;
        }
    }

    void Scene::UnregisterComponent(Node& node, entt::id_type componentTypeId)
    {
        const auto bucketIt = componentBuckets_.find(componentTypeId);
        if (bucketIt == componentBuckets_.end())
        {
            return;
        }

        ComponentBucket& bucket = bucketIt->second;
        const auto slotIt = bucket.slotByOwner.find(&node);
        if (slotIt == bucket.slotByOwner.end())
        {
            return;
        }

        const size_t removedSlot = slotIt->second;
        const size_t lastSlot = bucket.components.size() - 1;
        if (removedSlot != lastSlot)
        {
            Component* movedComponent = bucket.components[lastSlot];
            bucket.components[removedSlot] = movedComponent;
            bucket.slotByOwner[movedComponent->GetOwner()] = removedSlot;
        }
        bucket.components.pop_back();
        bucket.slotByOwner.erase(slotIt);
    }

    std::span<Component* const> Scene::GetComponentsByType(entt::id_type componentTypeId) const
    {
        const auto bucketIt = componentBuckets_.find(componentTypeId);
        if (bucketIt == componentBuckets_.end())
        {
            return {};
        }
        return bucketIt->second.components;
    }

    void Scene::RegisterSkinComponent(Runtime::SkinnedMeshComponent& component)
    {
        const uint32_t jointCount = static_cast<uint32_t>(component.GetJointMatrices().size());
        component.SetJointMatrixOffset(allocatedJointCount_);
        allocatedJointCount_ += jointCount;
        jointMatrixUploadDirty_ = true;
        sceneDirty_ = true;

        EnsureJointMatrixCapacity();

        if (const Node* owner = component.GetOwner())
        {
            if (const auto* render = owner->GetComponent<Runtime::RenderComponent>();
                render && render->GetModelId() != -1)
            {
                RequestSkinUpdate(render->GetModelId());
            }
        }
    }

    void Scene::EnsureJointMatrixCapacity()
    {
        if (allocatedJointCount_ == 0 || allocatedJointCount_ <= jointMatrixCapacity_)
        {
            return;
        }

        uint32_t newCapacity = std::max(allocatedJointCount_, std::max(64u, jointMatrixCapacity_ * 2u));
        if (jointMatrixBuffer_)
        {
            commandPool_->Device().WaitIdle();
        }

        const VkBufferUsageFlags flags =
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        Vulkan::BufferUtil::CreateDeviceBufferLocal(
            *commandPool_, "JointMatrices", flags,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            static_cast<size_t>(newCapacity) * sizeof(glm::mat4),
            jointMatrixBuffer_, jointMatrixBufferMemory_);
        jointMatrixCapacity_ = newCapacity;
        jointMatrixUploadDirty_ = true;
    }

    void Scene::RequestSkinUpdate(uint32_t modelId)
    {
        if (GetModel(modelId) == nullptr)
        {
            SPDLOG_WARN("Ignoring skin update for invalid model {}", modelId);
            return;
        }
        if (std::find(skinUpdateRequests_.begin(), skinUpdateRequests_.end(), modelId) ==
            skinUpdateRequests_.end())
        {
            skinUpdateRequests_.push_back(modelId);
        }
        jointMatrixUploadDirty_ = true;
    }

    void Scene::ClearSkinUpdateRequests()
    {
        skinUpdateRequests_.clear();
    }

    std::vector<LightObject> Scene::ResolveActiveLights() const
    {
        std::vector<LightObject> resolvedLights;
        resolvedLights.reserve(std::min<size_t>(lights_.size(), kMaxLightCount));
        for (const LightObject& light : lights_)
        {
            resolvedLights.push_back(light);
            if (resolvedLights.size() == kMaxLightCount)
            {
                return resolvedLights;
            }
        }

        for (const auto* lightComponent : Components<Runtime::LightComponent>())
        {
            const Node* node = lightComponent->GetOwner();
            if (!node || !lightComponent->GetEnabled())
            {
                continue;
            }
            if (const auto* render = node->GetComponent<Runtime::RenderComponent>();
                render && !render->GetVisible())
            {
                continue;
            }
            for (const LightObject& localLight : lightComponent->Lights())
            {
                resolvedLights.push_back(LightObjects::Transform(localLight, node->WorldTransform()));
                if (resolvedLights.size() == kMaxLightCount)
                {
                    return resolvedLights;
                }
            }
        }
        return resolvedLights;
    }

    namespace
    {
        // How deep each edge of an area light's emitter is recessed: the housing of a troffer or a
        // downlight, and the ribs and louvres inside it. Seen from a receiver at angle theta past
        // an edge, a wall of height d on that edge hides a band of the emitter d * tan(theta) wide,
        // and so does a rib of height d across the emitter. The probe casts short rays from a grid
        // on the emitter toward that side at a few angles, takes the blocked fraction of the
        // emitter, and fits the one wall height that hides as much. Rays reach at most maxHeight
        // in front of the emitter and only a little past its edge, so the room's walls and beams
        // beyond do not count: a wall a metre away read as a housing would darken that very wall.
        // An emitter hidden from straight in front is behind a lens or diffuser the probe cannot
        // see through; it is left whole. Order: the u = 0 edge (p0-p3), u = 1, v = 0 (p0-p1),
        // v = 1, as Common.GetAreaLightVisibleUV reads them.
        //
        // The walls only hide the emitter from a receiver past its edges. The louvres inside it
        // hide part of it from every receiver, the ones right below too: a rib of width w and height
        // d across the u axis hides (w + d * |tan theta_u|) / length_u of it. outGrille holds that
        // model, measured first with rays that stay over the emitter so that the walls do not count:
        // the fraction hidden straight in front and, per axis, its growth with the tangent of the
        // view up to 50 degrees, packed as 10-bit fractions (Common.GetAreaLightGrilleTransmission).
        // The walls are then fitted to what the louvres leave, so that the two together reproduce
        // the measured views past each edge.
        glm::vec4 MeasureLightHousing(const CPU::FCPUTLASSnapshot& snapshot, const LightObject& light,
                                      uint32_t& outGrille)
        {
            outGrille = 0u;
            // Strata along the side's axis resolve a band a few centimetres wide on a metre-long
            // emitter; across it two rows are enough.
            constexpr int alongCount = 16;
            constexpr int acrossCount = 2;
            constexpr float angles[] = {glm::radians(45.0f), glm::radians(60.0f), glm::radians(72.0f)};
            constexpr float maxHeight = 0.2f;
            constexpr float startOffset = 0.001f;
            const glm::vec3 p0(light.p0);
            const glm::vec3 edges[2] = {glm::vec3(light.p1) - p0, glm::vec3(light.p3) - p0};
            const float normalLength = glm::length(glm::vec3(light.normal_area));
            if (!(normalLength > 0.0f))
            {
                return glm::vec4(0.0f);
            }
            const glm::vec3 normal = glm::vec3(light.normal_area) / normalLength;
            const auto gridPoint = [&](int i, int j)
            {
                return p0 + edges[0] * ((i + 0.5f) / alongCount) + edges[1] * ((j + 0.5f) / alongCount) +
                       normal * startOffset;
            };
            int covered = 0;
            for (int i = 0; i < alongCount; i += 4)
            {
                for (int j = 0; j < alongCount; j += 4)
                {
                    covered += CPU::FCPUAccelerationStructure::RayCastInSnapshot(
                                   snapshot, gridPoint(i, j), normal, true, maxHeight).Hit ? 1 : 0;
                }
            }
            if (covered * 2 > (alongCount / 4) * (alongCount / 4))
            {
                return glm::vec4(0.0f);
            }

            // Louvres: rays from a grid over the emitter, reaching grilleHeight in front of it and
            // counted only where they stay over the emitter up to there.
            constexpr float grilleHeight = 0.1f;
            constexpr float grilleAngles[] = {glm::radians(30.0f), glm::radians(50.0f)};
            int frontBlocked = 0;
            for (int i = 0; i < alongCount; ++i)
            {
                for (int j = 0; j < alongCount; ++j)
                {
                    frontBlocked += CPU::FCPUAccelerationStructure::RayCastInSnapshot(
                                        snapshot, gridPoint(i, j), normal, true, grilleHeight).Hit ? 1 : 0;
                }
            }
            const float grilleFront = float(frontBlocked) / float(alongCount * alongCount);
            float grilleSlope[2] = {0.0f, 0.0f};
            for (int axis = 0; axis < 2; ++axis)
            {
                const float length = glm::length(edges[axis]);
                if (!std::isfinite(length) || length < 1.0e-3f)
                {
                    continue;
                }
                const glm::vec3 axisDirection = edges[axis] / length;
                float numerator = 0.0f;
                float denominator = 0.0f;
                for (const float angle : grilleAngles)
                {
                    const float tangent = std::tan(angle);
                    const float run = grilleHeight * tangent;
                    int blocked = 0;
                    int counted = 0;
                    for (int sign = -1; sign <= 1; sign += 2)
                    {
                        const glm::vec3 direction =
                            normal * std::cos(angle) + axisDirection * (float(sign) * std::sin(angle));
                        // Every stratum across the axis, four along the other.
                        for (int i = 0; i < alongCount; ++i)
                        {
                            const float s = (i + 0.5f) / alongCount;
                            if ((sign > 0 ? 1.0f - s : s) * length < run)
                            {
                                continue;
                            }
                            for (int j = 0; j < alongCount; j += 4)
                            {
                                const glm::vec3 origin = axis == 0 ? gridPoint(i, j) : gridPoint(j, i);
                                blocked += CPU::FCPUAccelerationStructure::RayCastInSnapshot(
                                               snapshot, origin, direction, true, grilleHeight / std::cos(angle))
                                               .Hit ? 1 : 0;
                                ++counted;
                            }
                        }
                    }
                    if (counted == 0)
                    {
                        continue;
                    }
                    numerator += (float(blocked) / float(counted) - grilleFront) * tangent;
                    denominator += tangent * tangent;
                }
                grilleSlope[axis] = denominator > 0.0f ? std::max(numerator / denominator, 0.0f) : 0.0f;
            }
            const auto quantize = [](float value)
            {
                return static_cast<uint32_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 1023.0f));
            };
            outGrille = quantize(grilleFront) | (quantize(grilleSlope[0]) << 10u) | (quantize(grilleSlope[1]) << 20u);
            // Beyond the steepest view measured the model is not extrapolated; shading clamps the
            // tangent the same way (kGrilleMaxTangent in Common.GetAreaLightGrilleTransmission).
            const float grilleMaxTangent = std::tan(grilleAngles[1]);
            const auto grilleHidden = [&](int axis, float tangent)
            {
                return std::min(grilleFront + grilleSlope[axis] * std::min(tangent, grilleMaxTangent), 0.99f);
            };

            glm::vec4 walls(0.0f);
            for (int side = 0; side < 4; ++side)
            {
                const glm::vec3& edge = edges[side / 2];
                const float length = glm::length(edge);
                if (!std::isfinite(length) || length < 1.0e-3f)
                {
                    continue;
                }
                const glm::vec3& across = edges[1 - side / 2];
                const glm::vec3 outward = edge * ((side % 2 == 0 ? -1.0f : 1.0f) / length);
                // A wall stands on the edge: a ray that passes the edge by more than this has left
                // the housing, and what it meets is the room.
                const float margin = std::max(0.02f, 0.05f * length);
                float fitNumerator = 0.0f;
                float fitDenominator = 0.0f;
                float hiddenFrom = 0.0f;
                for (const float angle : angles)
                {
                    const float tangent = std::tan(angle);
                    const glm::vec3 direction = normal * std::cos(angle) + outward * std::sin(angle);
                    int blocked = 0;
                    for (int i = 0; i < alongCount; ++i)
                    {
                        const float along = (i + 0.5f) / alongCount;
                        const float toEdge = (side % 2 == 0 ? along : 1.0f - along) * length;
                        const float reach = std::min(maxHeight / std::cos(angle), (toEdge + margin) / std::sin(angle));
                        for (int j = 0; j < acrossCount; ++j)
                        {
                            const glm::vec3 origin = p0 + edge * along + across * ((j + 0.5f) / acrossCount) +
                                                     normal * startOffset;
                            blocked += CPU::FCPUAccelerationStructure::RayCastInSnapshot(
                                           snapshot, origin, direction, true, reach).Hit ? 1 : 0;
                        }
                    }
                    // What the walls hide of the part the louvres leave.
                    const float measured = float(blocked) / float(alongCount * acrossCount);
                    const float hidden =
                        measured >= 1.0f
                            ? 1.0f
                            : std::max(1.0f - (1.0f - measured) / (1.0f - grilleHidden(side / 2, tangent)), 0.0f);
                    if (hidden >= 1.0f)
                    {
                        // Fully hidden: the wall is at least this high; steeper views still count.
                        hiddenFrom = std::max(hiddenFrom, length / tangent);
                        break;
                    }
                    fitNumerator += hidden * length * tangent;
                    fitDenominator += tangent * tangent;
                }
                const float fitted = fitDenominator > 0.0f ? fitNumerator / fitDenominator : 0.0f;
                walls[side] = std::min(std::max(fitted, hiddenFrom), maxHeight);
            }
            return walls;
        }

        uint64_t HashLightCorners(const LightObject& light)
        {
            uint64_t hash = 1469598103934665603ull;
            for (const glm::vec4* corner : {&light.p0, &light.p1, &light.p3})
            {
                for (int axis = 0; axis < 3; ++axis)
                {
                    hash ^= std::bit_cast<uint32_t>((*corner)[axis]);
                    hash *= 1099511628211ull;
                }
            }
            return hash;
        }
    }

    // Writes each area light's housing into the uploaded record (the walls as two halves each in
    // p1.w and p3.w, the louvres in p0.w; nothing else reads them for an area light). The cache is keyed by a light's corners, so a light that
    // moves is a new light every frame: it is measured only after it has held still for
    // kSettleFrames, and is lit whole until then. A light is measured again on the next few BVH
    // builds after it appears, which brings in a housing instanced with it but not yet built, and
    // afterwards only when the meshes change: the BVH rebuilds every half second while anything
    // moves, and housings move with their lights. Measuring stops for the frame after
    // kMeasureBudget; the rest wait. Without a BVH every light is lit whole.
    void Scene::ApplyLightHousings(std::vector<LightObject>& lights)
    {
        constexpr uint64_t kSettleFrames = 4;
        constexpr uint32_t kMeasurementsPerLight = 3;
        constexpr auto kMeasureBudget = std::chrono::microseconds(1000);
        const uint64_t frame = ++lightHousingFrame_;
        const CPU::FCPUAccelerationStructure::SnapshotPtr snapshot =
            cpuAccelerationStructure_ ? cpuAccelerationStructure_->AcquireSnapshot() : nullptr;
        const auto start = std::chrono::steady_clock::now();
        bool budgetLeft = true;
        for (LightObject& light : lights)
        {
            if (light.lightType != LightTypeArea)
            {
                continue;
            }
            FLightHousing& housing = lightHousings_[HashLightCorners(light)];
            if (housing.lastSeen + 1 != frame)
            {
                housing.firstSeen = frame;
            }
            housing.lastSeen = frame;
            if (snapshot && budgetLeft && frame - housing.firstSeen >= kSettleFrames)
            {
                const std::weak_ptr<const CPU::FCPUBLASSet>& blasSet = snapshot->blasSet;
                const bool sameMeshes =
                    !housing.blasSet.owner_before(blasSet) && !blasSet.owner_before(housing.blasSet);
                const bool newBuild = housing.snapshotRevision != snapshot->sceneRevision;
                if (housing.measurements == 0 || !sameMeshes ||
                    (newBuild && housing.measurements < kMeasurementsPerLight))
                {
                    housing.walls = MeasureLightHousing(*snapshot, light, housing.grille);
                    housing.measurements = sameMeshes ? housing.measurements + 1 : 1;
                    housing.blasSet = blasSet;
                    housing.snapshotRevision = snapshot->sceneRevision;
                    budgetLeft = std::chrono::steady_clock::now() - start < kMeasureBudget;
                }
            }
            light.p1.w = std::bit_cast<float>(glm::packHalf2x16(glm::vec2(housing.walls.x, housing.walls.y)));
            light.p3.w = std::bit_cast<float>(glm::packHalf2x16(glm::vec2(housing.walls.z, housing.walls.w)));
            light.p0.w = std::bit_cast<float>(housing.grille);
        }
        if (lightHousings_.size() > 2 * lights.size() + 64)
        {
            std::erase_if(lightHousings_, [frame](const auto& entry) { return entry.second.lastSeen != frame; });
        }
    }

    void Scene::UpdateLights()
    {
        std::vector<LightObject> uploadLights = ResolveActiveLights();
        lightCount_ = static_cast<uint32_t>(uploadLights.size());

        // Light-set signature (count + type/material sequence, FNV-1a): a change means stored
        // light indices change meaning, so index-holding consumers must drop history.
        uint64_t signature = 1469598103934665603ull;
        const auto mix = [&signature](uint64_t v)
        {
            signature ^= v;
            signature *= 1099511628211ull;
        };
        mix(uploadLights.size());
        for (const LightObject& light : uploadLights)
        {
            mix(light.lightType);
            mix(light.lightMatIdx);
        }
        if (signature != lightsSignature_)
        {
            lightsSignature_ = signature;
            ++lightsGeneration_;
        }

        if (!lightBufferMemory_ || lightCount_ == 0)
        {
            return;
        }
        std::vector<float> weights(lightCount_, 0.0f);
        float totalWeight = 0.0f;
        for (uint32_t i = 0; i < lightCount_; ++i)
        {
            const LightObject& light = uploadLights[i];
            if (light.lightMatIdx >= materials_.size())
            {
                continue;
            }
            const Material& material = materials_[light.lightMatIdx].gpuMaterial_;
            if (material.MaterialModel != Material::Enum::DiffuseLight)
            {
                continue;
            }
            const glm::vec3 radiance = glm::max(glm::vec3(material.Diffuse), glm::vec3(0.0f));
            const float luminance = glm::dot(radiance, glm::vec3(0.2126f, 0.7152f, 0.0722f));
            const float sampleMeasure = light.lightType == LightTypePoint
                ? 1.0f
                : (light.lightType == LightTypeArea ? std::max(light.normal_area.w, 0.0f) : 0.0f);
            weights[i] = luminance * sampleMeasure;
            totalWeight += weights[i];
        }

        float cdf = 0.0f;
        for (uint32_t i = 0; i < lightCount_; ++i)
        {
            const float pdf = totalWeight > 0.0f ? weights[i] / totalWeight : 1.0f / float(lightCount_);
            cdf += pdf;
            uploadLights[i].reserved1 = std::bit_cast<uint32_t>(i + 1 == lightCount_ ? 1.0f : cdf);
            uploadLights[i].reserved2 = std::bit_cast<uint32_t>(pdf);
        }
        ApplyLightHousings(uploadLights);

        void* data = lightBufferMemory_->Map(0, sizeof(LightObject) * lightCount_);
        std::memcpy(data, uploadLights.data(), sizeof(LightObject) * lightCount_);
        lightBufferMemory_->Unmap();
    }

    void Scene::DrawAreaLights() const
    {
        constexpr glm::vec4 activeColor(1.0f, 0.72f, 0.08f, 1.0f);
        constexpr glm::vec4 inactiveColor(1.0f, 0.18f, 0.12f, 1.0f);
        constexpr glm::vec4 normalColor(0.08f, 0.9f, 1.0f, 1.0f);

        for (const LightObject& light : ResolveActiveLights())
        {
            const bool isPoint = light.lightType == LightTypePoint;
            const glm::vec3 p0(light.p0);
            const glm::vec3 p1(light.p1);
            const glm::vec3 p3(light.p3);
            const glm::vec3 p2 = p1 + p3 - p0;
            const bool active = light.lightMatIdx < materials_.size() &&
                materials_[light.lightMatIdx].gpuMaterial_.MaterialModel == Material::Enum::DiffuseLight &&
                glm::any(glm::greaterThan(glm::vec3(materials_[light.lightMatIdx].gpuMaterial_.Diffuse),
                                          glm::vec3(0.0f))) &&
                (isPoint || light.normal_area.w > 0.0f);
            const glm::vec4 outlineColor = active ? activeColor : inactiveColor;

            if (isPoint)
            {
                Runtime::EngineHelper::DrawAuxPoint(p0, outlineColor, 7.0f, 0, false);
                continue;
            }

            Runtime::EngineHelper::DrawAuxLine(p0, p1, outlineColor, 2.5f, false);
            Runtime::EngineHelper::DrawAuxLine(p1, p2, outlineColor, 2.5f, false);
            Runtime::EngineHelper::DrawAuxLine(p2, p3, outlineColor, 2.5f, false);
            Runtime::EngineHelper::DrawAuxLine(p3, p0, outlineColor, 2.5f, false);

            const glm::vec3 center = (p0 + p1 + p2 + p3) * 0.25f;
            Runtime::EngineHelper::DrawAuxPoint(center, outlineColor, 4.0f, 0, false);

            const glm::vec3 normal(light.normal_area);
            const float normalLengthSquared = glm::dot(normal, normal);
            if (normalLengthSquared > 1.0e-8f)
            {
                const float markerLength = std::clamp(std::sqrt(std::max(light.normal_area.w, 0.0f)) * 0.5f,
                                                      0.2f, 2.0f);
                const glm::vec3 normalEnd = center + normal * glm::inversesqrt(normalLengthSquared) * markerLength;
                Runtime::EngineHelper::DrawAuxLine(center, normalEnd, normalColor, 2.0f, false);
                Runtime::EngineHelper::DrawAuxPoint(normalEnd, normalColor, 3.0f, 0, false);
            }
        }
    }

    void Scene::Tick(float deltaSeconds)
    {
        if (enableCpuAcceleration_)
        {
            cpuAccelerationStructure_->PollBVHBuild();
        }

        if (NextEngine::GetInstance()->GetUserSettings().TickAnimation)
        {
            {
                SCOPED_CPU_TIMER("skinned mesh");

                for (auto* skinnedMesh : Components<Runtime::SkinnedMeshComponent>())
                {
                    Node* node = skinnedMesh->GetOwner();
                    if (node)
                    {
                        skinnedMesh->Update(deltaSeconds);
                        if (NextEngine::GetInstance()->GetShowFlags().ShowDebugSkeleton)
                        {
                            skinnedMesh->DrawDebugSkeleton(node->WorldTransform());
                        }

                        if (skinnedMesh->IsPlaying())
                        {
                            MarkDirty();
                            if (auto* renderComponent = node->GetComponent<Runtime::RenderComponent>())
                            {
                                if (renderComponent->GetModelId() != -1)
                                {
                                    RequestSkinUpdate(renderComponent->GetModelId());
                                }
                            }
                        }
                    }
                }
            }

            {
                SCOPED_CPU_TIMER("track anims");

                float durationMax = 0;

                for (auto& track : tracks_)
                {
                    if (!track.Playing())
                        continue;
                    durationMax = glm::max(durationMax, track.Duration_);
                }

                for (auto& track : tracks_)
                {
                    if (!track.Playing())
                        continue;
                    track.Time_ += deltaSeconds * track.PlaySpeed_;
                    if (track.Time_ > durationMax)
                    {
                        track.PlaySpeed_ = -1.0f;
                    }
                    if (track.Time_ < 0.0f)
                    {
                        track.PlaySpeed_ = 1.0f;
                    }
                    if (track.Target_ == AnimationTrack::Target::Environment)
                    {
                        track.Sample(track.Time_, GetEnvSettings());
                        MarkDirty();
                        continue;
                    }
                    Node* node = GetNode(track.NodeName_);
                    if (node)
                    {
                        glm::vec3 translation = node->Translation();
                        glm::quat rotation = node->Rotation();
                        glm::vec3 scaling = node->Scale();

                        track.Sample(track.Time_, translation, rotation, scaling);

                        node->SetTranslation(translation);
                        node->SetRotation(rotation);
                        node->SetScale(scaling);
                        node->RecalcTransform(true);
                        MarkDirty();

                        // to physicSys
                        std::function<void(Node*)> UpdatePhysicsBodyRecursive = [&](Node* n)
                        {
                            if (!n)
                                return;
                            auto* phys = n->GetComponent<Runtime::PhysicsComponent>();
                            // Only kinematic bodies are valid MoveKinematic targets. Skipping other
                            // mobilities here also avoids a blocking CompleteTick per animated node,
                            // which would serialize the async physics tick.
                            if (phys && phys->GetMobility() == Runtime::ENodeMobility::Kinematic)
                            {
                                NextBodyID bodyID = phys->GetPhysicsBody();
                                if (!bodyID.IsInvalid())
                                {
                                    if (NextPhysics* physics = NextEngine::GetInstance()->GetPhysicsEngine())
                                    {
                                        physics->MoveKinematicBody(
                                            bodyID, n->WorldTranslation(), n->WorldRotation(), 1.0f / 60.0f);
                                    }
                                }
                            }

                            for (auto& child : n->Children())
                            {
                                UpdatePhysicsBodyRecursive(child.get());
                            }
                        };
                        UpdatePhysicsBodyRecursive(node);

                    }
                }

                if (HasCameraAnimation())
                {
                    if (Node* cameraNode = GetNode(renderCamera_.NodeName_))
                    {
                        const glm::vec3 translation = cameraNode->WorldTranslation();
                        const glm::quat rotation = cameraNode->WorldRotation();
                        overrideModelView = glm::lookAtRH(
                            translation,
                            translation + rotation * glm::vec3(0.0f, 0.0f, -1.0f),
                            rotation * glm::vec3(0.0f, 1.0f, 0.0f));
                        renderCamera_.ModelView = overrideModelView;
                        requestOverrideModelView = true;
                    }
                }
            }
        }

        if (NextEngine::GetInstance()->GetShowFlags().DebugDraw_BoundingBox)
        {
            for (auto* render : Components<Runtime::RenderComponent>())
            {
                Node* node = render->GetOwner();
                if (!node || !render->GetVisible() || !render->IsDrawable())
                {
                    continue;
                }

                const Model* model = GetModel(render->GetModelId());
                if (!model)
                {
                    continue;
                }

                glm::vec3 localaabbMin = model->GetLocalAABBMin();
                glm::vec3 localaabbMax = model->GetLocalAABBMax();

                const auto& worldMtx = node->WorldTransform();
                glm::vec3 corners[8];
                corners[0] = glm::vec3(worldMtx * glm::vec4(localaabbMin.x, localaabbMin.y, localaabbMin.z, 1.0f));
                corners[1] = glm::vec3(worldMtx * glm::vec4(localaabbMax.x, localaabbMin.y, localaabbMin.z, 1.0f));
                corners[2] = glm::vec3(worldMtx * glm::vec4(localaabbMin.x, localaabbMax.y, localaabbMin.z, 1.0f));
                corners[3] = glm::vec3(worldMtx * glm::vec4(localaabbMax.x, localaabbMax.y, localaabbMin.z, 1.0f));
                corners[4] = glm::vec3(worldMtx * glm::vec4(localaabbMin.x, localaabbMin.y, localaabbMax.z, 1.0f));
                corners[5] = glm::vec3(worldMtx * glm::vec4(localaabbMax.x, localaabbMin.y, localaabbMax.z, 1.0f));
                corners[6] = glm::vec3(worldMtx * glm::vec4(localaabbMin.x, localaabbMax.y, localaabbMax.z, 1.0f));
                corners[7] = glm::vec3(worldMtx * glm::vec4(localaabbMax.x, localaabbMax.y, localaabbMax.z, 1.0f));

                glm::vec3 worldAABBMin = corners[0];
                glm::vec3 worldAABBMax = corners[0];
                for (int i = 1; i < 8; ++i)
                {
                    worldAABBMin = glm::min(worldAABBMin, corners[i]);
                    worldAABBMax = glm::max(worldAABBMax, corners[i]);
                }

                Runtime::EngineHelper::DrawAuxBox(worldAABBMin, worldAABBMax, glm::vec4(0.2f, 0.8f, 1.0f, 1.0f), 1.5f);
            }
        }

        if (NextEngine::GetInstance()->GetShowFlags().DebugDraw_PhysicsBodies)
        {
            if (NextPhysics* physicsEngine = NextEngine::GetInstance()->GetPhysicsEngine())
            {
                physicsEngine->DrawDebugBodies();
            }
        }

        if (enableCpuAcceleration_)
        {
            auto& renderer = NextEngine::GetInstance()->GetRenderer();
            // Voxelize whenever any renderer needs the voxel SDF, decoupled from ambient-cube baking.
            // The voxel pipeline is checked every frame; with no job in flight the call does nothing.
            const bool shouldUpdateVoxel =
                renderer.ActiveRendererRequirements().NeedsVoxelGeometry() && !renderer.ShouldSkipAmbientCubeUpdates();

            if (shouldUpdateVoxel && ambientArenaBufferMemory_)
            {
                cpuAccelerationStructure_->Tick(*this, ambientArenaBufferMemory_.get());
            }
        }

        if (enableCpuAcceleration_ && NextEngine::GetInstance()->GetTotalFrames() % 30 == 0)
        {
            if (cpuBvhDirty_)
            {
                cpuAccelerationStructure_->RebuildBVHOnly(*this);
                cpuBvhDirty_ = false;
            }
        }
    }

    void Scene::UpdateAllMaterials()
    {
        if (materials_.empty())
            return;

        gpuMaterials_.clear();
        for (auto& material : materials_)
        {
            gpuMaterials_.push_back(material.gpuMaterial_);
        }

        Material* data = reinterpret_cast<Material*>(sceneDynamicBufferMemory_->Map(
            Assets::GPU_SCENE_DYNAMIC_MATERIALS_OFFSET, sizeof(Material) * gpuMaterials_.size()));
        std::memcpy(data, gpuMaterials_.data(), gpuMaterials_.size() * sizeof(Material));
        sceneDynamicBufferMemory_->Unmap();

        NextEngine::GetInstance()->SetProgressiveRendering(false);
    }

    void Scene::SyncPhysics()
    {
        for (auto* physics : Components<Runtime::PhysicsComponent>())
        {
            if (Node* node = physics->GetOwner())
            {
                node->SyncPhysics();
            }
        }
    }

    void Scene::UpdateSmoothedGpuDrivenStats()
    {
        // A first-order IIR filter over the per-frame counters. 0.15 settles in roughly 20 frames,
        // which is fast enough that the overlay tracks a camera cut without the reader noticing a
        // lag, and slow enough that single-frame sampling noise stops being legible.
        constexpr float smoothing = 0.15f;
        if (!smoothedGpuDrivenStatValid_)
        {
            smoothedGpuDrivenStat_ = gpuDrivenStat_;
            smoothedGpuDrivenStatValid_ = true;
            return;
        }

        const auto blend = [](uint32_t previous, uint32_t current)
        {
            const float value = static_cast<float>(previous) +
                (static_cast<float>(current) - static_cast<float>(previous)) * smoothing;
            // Round rather than truncate: repeatedly truncating a converging value stalls it one
            // short of the target and the display never reaches the real count.
            return static_cast<uint32_t>(value + 0.5f);
        };
        smoothedGpuDrivenStat_.ProcessedCount = blend(smoothedGpuDrivenStat_.ProcessedCount, gpuDrivenStat_.ProcessedCount);
        smoothedGpuDrivenStat_.VisibleCount = blend(smoothedGpuDrivenStat_.VisibleCount, gpuDrivenStat_.VisibleCount);
        smoothedGpuDrivenStat_.CulledCount = blend(smoothedGpuDrivenStat_.CulledCount, gpuDrivenStat_.CulledCount);
        smoothedGpuDrivenStat_.TriangleCount = blend(smoothedGpuDrivenStat_.TriangleCount, gpuDrivenStat_.TriangleCount);
        smoothedGpuDrivenStat_.CulledTriangleCount =
            blend(smoothedGpuDrivenStat_.CulledTriangleCount, gpuDrivenStat_.CulledTriangleCount);
        smoothedGpuDrivenStat_.Lod0TriangleCount =
            blend(smoothedGpuDrivenStat_.Lod0TriangleCount, gpuDrivenStat_.Lod0TriangleCount);
        // Not smoothed: a high-water mark, where an average is meaningless.
        smoothedGpuDrivenStat_.MaxVisibleProxyIndex = gpuDrivenStat_.MaxVisibleProxyIndex;
    }

    void Scene::StartUpdateNodes()
    {
        UpdateLights();
        if (NextEngine::GetInstance()->GetShowFlags().DebugDraw_AreaLights)
        {
            DrawAreaLights();
        }
        GPUDrivenStat zero{};
        // Read back GPU-driven stats. This is a plain map of host-visible memory with no fence, so
        // it is a snapshot of whatever the GPU has accumulated so far -- deliberately cheap. The
        // zeroing that pairs with it happens on the GPU timeline immediately before the cull pass
        // (VulkanBaseRenderer.GpuDriven.cpp), not here: clearing from the CPU raced the cull and
        // produced readings that were sometimes exactly two frames' worth, which showed up in the
        // overlay as values flipping between N and 2N.
        const auto data = sceneDynamicBufferMemory_->Map(
            Assets::GPU_SCENE_DYNAMIC_GPU_DRIVEN_STATS_OFFSET,
            sizeof(Assets::GPUDrivenStat) * (1 + Assets::Scene::kSunShadowCascadeCount));
        // download
        GPUDrivenStat* gpuData = static_cast<GPUDrivenStat*>(data);
        // FrameStamp is zero only while the block sits between its GPU-side reset and the cull pass
        // that refills it. Adopting such a sample would report an empty frame, which is what made
        // the overlay blink to zero after the reset moved onto the GPU timeline.
        if (gpuData[0].FrameStamp != 0)
        {
            std::memcpy(&gpuDrivenStat_, gpuData, sizeof(GPUDrivenStat));
        }
        for (uint32_t cascade = 0; cascade < Assets::Scene::kSunShadowCascadeCount; ++cascade)
        {
            if (gpuData[1 + cascade].FrameStamp != 0)
            {
                shadowGpuDrivenStats_[cascade] = gpuData[1 + cascade];
            }
        }
        if (!GetEnvSettings().HasSun)
        {
            std::fill(shadowGpuDrivenStats_.begin(), shadowGpuDrivenStats_.end(), zero);
        }
        sceneDynamicBufferMemory_->Unmap();

        UpdateSmoothedGpuDrivenStats();


        // if mat dirty, update
        if (materialDirty_)
        {
            materialDirty_ = false;
            UpdateAllMaterials();
        }
        
        UpdateNodesGpuDriven();
    }

    bool Scene::EndUpdateNodes()
    {
        if (!nodeProxyUpdatePending_)
        {
            return false;
        }

        while (nodeProxyTasksRemaining_.load(std::memory_order_acquire) != 0)
        {
            // Scene-update tasks run immediately on their dedicated worker group. Do not tick the
            // coordinator here, because that can dispatch or complete unrelated shared-pool work.
            std::this_thread::yield();
        }

        const uint64_t expandedTriangleCount =
            nodeProxyExpandedTriangleCount_.load(std::memory_order_acquire);
        if (expandedTriangleCount > std::numeric_limits<uint32_t>::max())
        {
            throw std::overflow_error("GPU-driven scene triangle capacity exceeds uint32_t");
        }
        requiredGpuDrivenTriangleCapacity_ =
            std::max<uint32_t>(1u, static_cast<uint32_t>(expandedTriangleCount));
        if (nodeProxyMovingNodeDetected_.load(std::memory_order_acquire))
        {
            sceneDirty_ = true;
        }

        nodeProxyWorkItems_.clear();
        nodeProxyUpdatePending_ = false;
        nodeProxies.swap(nodeProxiesBackup);
        std::swap(indirectDrawBatchCount_, indirectDrawBatchCountBackup_);
        needUpdateTLAS = true;
        return true;
    }

    bool Scene::GPUUpdateNodes()
    {
        const bool updateNodeProxies = needUpdateTLAS;
        if (!updateNodeProxies && !jointMatrixUploadDirty_)
        {
            return false;
        }

        if (updateNodeProxies && !nodeProxiesBackup.empty())
        {
            SCOPED_CPU_TIMER("upload nodeproxy");
            if (nodeProxiesBackup.size() > kRenderProxyCapacity)
            {
                throw std::length_error(fmt::format(
                    "Scene contains {} render proxies, exceeding capacity {}",
                    nodeProxiesBackup.size(), kRenderProxyCapacity));
            }
            NodeProxy* data = reinterpret_cast<NodeProxy*>(
                sceneDynamicBufferMemory_->Map(
                    Assets::GPU_SCENE_DYNAMIC_NODES_OFFSET, sizeof(NodeProxy) * nodeProxiesBackup.size()));
            std::memcpy(data, nodeProxiesBackup.data(), nodeProxiesBackup.size() * sizeof(NodeProxy));
            sceneDynamicBufferMemory_->Unmap();
        }

        if (jointMatrixUploadDirty_ && jointMatrixBufferMemory_ && allocatedJointCount_ > 0)
        {
            SCOPED_CPU_TIMER("upload joint matrices");
            glm::mat4* data = static_cast<glm::mat4*>(jointMatrixBufferMemory_->Map(
                0, static_cast<size_t>(allocatedJointCount_) * sizeof(glm::mat4)));
            for (const auto* skinnedMesh : Components<Runtime::SkinnedMeshComponent>())
            {
                const auto& matrices = skinnedMesh->GetJointMatrices();
                std::memcpy(data + skinnedMesh->GetJointMatrixOffset(), matrices.data(),
                            matrices.size() * sizeof(glm::mat4));
            }
            jointMatrixBufferMemory_->Unmap();
            jointMatrixUploadDirty_ = false;
        }

        needUpdateTLAS = false;
        return updateNodeProxies;
    }

    void Scene::RequestGpuNodeProxyUpload()
    {
        needUpdateTLAS = true;
    }
    
    void Scene::SyncUpdateScene()
    {
        StartUpdateNodes();
        EndUpdateNodes();
        GPUUpdateNodes();
    }

    void Scene::UpdateHDRSH()
    {
        auto& shData = GlobalTexturePool::GetInstance()->GetHDRSphericalHarmonics();
        if (shData.size() > 0)
        {
            SphericalHarmonics* data = reinterpret_cast<SphericalHarmonics*>(
                sceneDynamicBufferMemory_->Map(
                    Assets::GPU_SCENE_DYNAMIC_HDRSHS_OFFSET, sizeof(SphericalHarmonics) * shData.size()));
            std::memcpy(data, shData.data(), shData.size() * sizeof(SphericalHarmonics));
            sceneDynamicBufferMemory_->Unmap();
        }
    }

    bool Scene::UpdateNodesGpuDriven()
    {
        // do always, no flicker now
        if (sceneDirty_)
        {
            sceneDirty_ = false;
            {
                SCOPED_CPU_TIMER("update nodeproxy");

                nodeProxyWorkItems_.clear();
                indirectDrawBatchCount_ = 0;

                // First pass stays on the main thread: determine the exact output range owned by
                // every node. Workers can then write directly into a resized vector without locks.
                uint64_t proxyCount = 0;
                const auto renderComponents = Components<Runtime::RenderComponent>();
                nodeProxyWorkItems_.reserve(renderComponents.size());
                for (auto* render : renderComponents)
                {
                    Node* node = render->GetOwner();
                    if (!node || !render->IsDrawable())
                    {
                        continue;
                    }

                    const uint32_t modelId = render->GetModelId();
                    const auto sections = GetModelSectionRange(modelId);
                    if (sections.sectionCount == 0)
                    {
                        continue;
                    }

                    const uint64_t nextProxyCount = proxyCount + sections.sectionCount;
                    if (nextProxyCount > kRenderProxyCapacity)
                    {
                        throw std::length_error(fmt::format(
                            "Scene render proxy count exceeds capacity {} while expanding {} render components",
                            kRenderProxyCapacity, renderComponents.size()));
                    }
                    nodeProxyWorkItems_.push_back({node, sections, static_cast<uint32_t>(proxyCount)});
                    proxyCount = nextProxyCount;
                }

                nodeProxies.clear();
                nodeProxies.resize(static_cast<size_t>(proxyCount));
                indirectDrawBatchCount_ = static_cast<uint32_t>(proxyCount);
                nodeProxyExpandedTriangleCount_.store(0, std::memory_order_relaxed);
                nodeProxyMovingNodeDetected_.store(false, std::memory_order_relaxed);

                const uint32_t availableCores = std::max(1u, std::thread::hardware_concurrency());
                const uint32_t requestedWorkerCount = std::max(1u, availableCores / 2u);
                const uint32_t taskCount = std::min<uint32_t>(
                    requestedWorkerCount, static_cast<uint32_t>(nodeProxyWorkItems_.size()));
                nodeProxyTasksRemaining_.store(taskCount, std::memory_order_release);
                nodeProxyUpdatePending_ = true;

                if (taskCount == 0)
                {
                    return true;
                }

                auto* taskCoordinator = Tasks::TaskCoordinator::GetInstance();
                for (uint32_t taskIndex = 0; taskIndex < taskCount; ++taskIndex)
                {
                    const uint32_t begin =
                        static_cast<uint32_t>(nodeProxyWorkItems_.size()) * taskIndex / taskCount;
                    const uint32_t end =
                        static_cast<uint32_t>(nodeProxyWorkItems_.size()) * (taskIndex + 1u) / taskCount;
                    taskCoordinator->AddNamedTask(
                        Tasks::ENamedTaskThread::SCENE_UPDATE,
                        [this, begin, end](Tasks::ResTask&)
                        {
                            uint64_t localExpandedTriangleCount = 0;
                            bool localMovingNodeDetected = false;

                            for (uint32_t itemIndex = begin; itemIndex < end; ++itemIndex)
                            {
                                const NodeProxyUpdateWorkItem& item = nodeProxyWorkItems_[itemIndex];
                                Node* node = item.node;

                                localMovingNodeDetected |= node->TickVelocity();

                                const auto* render = node->GetComponent<Runtime::RenderComponent>();
                                const uint32_t instanceId = node->GetInstanceId();
                                const uint32_t editableInstanceId = node->IsSceneReferenceInternal()
                                    ? node->GetSceneReferenceOwnerProxyId()
                                    : instanceId;
                                const uint32_t outlineFlags = render->GetOutlineFlags();
                                const uint32_t selectedBit =
                                    (selectionState_.IsSelected(editableInstanceId) ||
                                     (outlineFlags & Runtime::RenderOutlineFlags::selected) != 0u) ? 1u : 0u;
                                const uint32_t hoveredBit =
                                    (hoveredId_ == editableInstanceId ||
                                     (outlineFlags & Runtime::RenderOutlineFlags::hovered) != 0u) ? 1u : 0u;
                                const uint32_t lockedBit =
                                    (lockedIds_.find(editableInstanceId) != lockedIds_.end() ||
                                     (outlineFlags & Runtime::RenderOutlineFlags::locked) != 0u) ? 1u : 0u;
                                const uint32_t dangerBit =
                                    (outlineFlags & Runtime::RenderOutlineFlags::danger) != 0u ? 1u : 0u;
                                const uint32_t stateBits =
                                    hoveredBit | (lockedBit << 1u) | (dangerBit << 2u);

                                uint32_t nodeJointOffset = 0;
                                if (const auto* skinnedMesh =
                                        node->GetComponent<Runtime::SkinnedMeshComponent>())
                                {
                                    nodeJointOffset = skinnedMesh->GetJointMatrixOffset();
                                }

                                NodeProxy baseProxy;
                                node->GetNodeProxy(baseProxy);
                                for (uint32_t section = 0; section < item.sections.sectionCount; ++section)
                                {
                                    const uint32_t sectionId = item.sections.firstSection + section;
                                    NodeProxy proxy = baseProxy;
                                    proxy.modelId = sectionId;
                                    proxy.reserved1 = selectedBit;
                                    proxy.reserved2 |= stateBits;
                                    proxy.jointMatrixOffset = nodeJointOffset;
                                    nodeProxies[item.outputOffset + section] = proxy;
                                    localExpandedTriangleCount += offsets_[sectionId].indexCount / 3u;
                                }
                            }

                            nodeProxyExpandedTriangleCount_.fetch_add(
                                localExpandedTriangleCount, std::memory_order_relaxed);
                            if (localMovingNodeDetected)
                            {
                                nodeProxyMovingNodeDetected_.store(true, std::memory_order_relaxed);
                            }
                            nodeProxyTasksRemaining_.fetch_sub(1, std::memory_order_acq_rel);
                        },
                        {},
                        "Scene node proxy update");
                }
            }
            return true;
        }
        return false;
    }
}
