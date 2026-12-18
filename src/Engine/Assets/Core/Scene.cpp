#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Assets/Core/AmbientArenaBudget.hpp"
#include <glm/detail/type_half.hpp>
#include <meshoptimizer.h>
#include "Engine/Assets/GPU/TextureImage.hpp"
#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Assets/GPU/GroundMarkAtlas.hpp"
#include "Engine/Assets/Core/Model.hpp"
#include "Engine/Options.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Engine/Vulkan/BufferUtil.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Runtime/Components/PhysicsComponent.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Components/EnvironmentComponent.hpp"
#include "Engine/Runtime/Components/SceneReferenceComponent.hpp"
#include "Engine/Runtime/Components/SkinnedMeshComponent.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Utilities/NextEngineHelper.hpp"
#include "Engine/Vulkan/CommandExecution.hpp"
#include "Engine/Runtime/Profiling/ProfilerMacros.hpp"
#include "Engine/Utilities/Exception.hpp"

#include <algorithm>
#include <cmath>

namespace Assets
{
    FGroundMarkAtlas& Scene::EditGroundMarks()
    {
        if (!groundMarks_)
        {
            groundMarks_ = std::make_unique<FGroundMarkAtlas>();
        }
        return *groundMarks_;
    }

    uint64_t Scene::GroundMarkAddress() const
    {
        return groundMarks_ ? groundMarks_->Address() : 0;
    }

    void Scene::UploadGroundMarks(const Vulkan::Device& device)
    {
        if (groundMarks_)
        {
            groundMarks_->Upload(device);
        }
    }
    namespace
    {
        const Assets::EnvironmentSetting& DefaultEnvironmentSettings()
        {
            static const Assets::EnvironmentSetting defaultSettings;
            return defaultSettings;
        }

        static_assert(sizeof(Assets::NodeProxy) == Assets::GPU_SCENE_NODE_PROXY_SIZE);
        static_assert(sizeof(Assets::Material) == Assets::GPU_SCENE_MATERIAL_SIZE);
        static_assert(sizeof(Assets::GPUDrivenStat) == Assets::GPU_SCENE_GPU_DRIVEN_STAT_SIZE);
        static_assert(sizeof(Assets::VisibilityId) == 8);
        static_assert(sizeof(Assets::SoftMeshShaderVisibleItem) == 16);
        static_assert(sizeof(Assets::SoftMeshShaderResources) == 80);
        static_assert(sizeof(Assets::FRayTracingLodResources) == 32);
        static_assert(sizeof(Assets::ModelData) == 112);
        static_assert(sizeof(Assets::SphericalHarmonics) == Assets::GPU_SCENE_SPHERICAL_HARMONICS_SIZE);
        static_assert(sizeof(Assets::AmbientCube) == Assets::GPU_SCENE_AMBIENT_CUBE_SIZE);
        static_assert(sizeof(Assets::AmbientResources) == 80);
        static_assert(sizeof(Assets::VoxelData) == Assets::GPU_SCENE_VOXEL_DATA_SIZE);
        static_assert(Assets::GPU_SCENE_AMBIENT_PER_CASCADE_COUNT == Assets::kAmbientVoxelsPerCascade);
        static_assert(Assets::GPU_SCENE_AMBIENT_CASCADE_MAX == Assets::CUBE_CASCADE_MAX);
        // The runtime ComputeAmbientArenaLayout (which also covers the Phase 3 brick table) is now
        // the authoritative arena layout; the compile-time
        // GPU_SCENE_AMBIENT_* offsets remain only as a reference for the dense cube/voxel sub-regions.
        static_assert(Assets::GPU_SCENE_AMBIENT_BRICKS_X * Assets::GPU_SCENE_AMBIENT_BRICKS_Y *
                          Assets::GPU_SCENE_AMBIENT_BRICKS_Z ==
                      Assets::GPU_SCENE_AMBIENT_BRICKS_PER_CASCADE);
        static_assert(Assets::GPU_SCENE_AMBIENT_BRICKS_PER_CASCADE * Assets::GPU_SCENE_AMBIENT_BRICK_VOLUME ==
                      Assets::GPU_SCENE_AMBIENT_PER_CASCADE_COUNT);
        static_assert(sizeof(Assets::GPUScene) == 128);
    }

    void Scene::RebuildNodeIndex()
    {
        nodeByInstanceId_.clear();
        nodeByInstanceId_.reserve(nodes_.size());
        nextInstanceId_ = 0;

        for (const auto& node : nodes_)
        {
            RegisterNodeIndex(node);
        }

    }

    void Scene::RegisterNodeIndex(const std::shared_ptr<Node>& node)
    {
        if (!node)
        {
            return;
        }

        const uint32_t instanceId = node->GetInstanceId();
        nodeByInstanceId_[instanceId] = node;
        if (instanceId != SceneSelectionState::invalidNodeId)
        {
            nextInstanceId_ = std::max(nextInstanceId_, instanceId + 1u);
        }
    }

    void Scene::UnregisterNodeIndex(uint32_t id)
    {
        nodeByInstanceId_.erase(id);
    }

    int32_t Scene::FindNodeIdWithComponent(const std::string& componentType) const
    {
        const auto typeIt = componentTypeByName_.find(componentType);
        if (typeIt == componentTypeByName_.end())
        {
            return -1;
        }
        const auto components = GetComponentsByType(typeIt->second);
        return components.empty() || components.front()->GetOwner() == nullptr
                   ? -1
                   : static_cast<int32_t>(components.front()->GetOwner()->GetInstanceId());
    }

    void Scene::RefreshEnvironmentComponentCache()
    {
        environmentComponent_ = nullptr;
        for (const auto& node : nodes_)
        {
            CacheEnvironmentComponentFromNode(node.get());
            if (environmentComponent_ != nullptr)
            {
                return;
            }
        }
    }

    void Scene::CacheEnvironmentComponentFromNode(Node* node)
    {
        if (environmentComponent_ != nullptr || node == nullptr || node->IsSceneReferenceInternal())
        {
            return;
        }

        environmentComponent_ = node->GetComponent<Runtime::EnvironmentComponent>();
    }

    Runtime::EnvironmentComponent* Scene::GetEnvironmentComponent()
    {
        return environmentComponent_;
    }

    const Runtime::EnvironmentComponent* Scene::GetEnvironmentComponent() const
    {
        return environmentComponent_;
    }

    EnvironmentSetting& Scene::GetEnvSettings()
    {
        if (auto* environment = GetEnvironmentComponent())
        {
            return *environment;
        }

        auto node = Node::CreateNode("Environment", glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                     glm::vec3(1.0f), GenerateInstanceId());
        auto environment = std::make_shared<Runtime::EnvironmentComponent>();
        node->AddComponent(environment);
        BindNode(*node);
        nodes_.push_back(node);
        RegisterNodeIndex(node);
        environmentComponent_ = environment.get();
        return *environment;
    }

    const EnvironmentSetting& Scene::GetEnvSettings() const
    {
        if (auto* environment = GetEnvironmentComponent())
        {
            return *environment;
        }
        return DefaultEnvironmentSettings();
    }

    Scene::Scene(Vulkan::CommandPool& commandPool, bool supportRayTracing,
                 const bool allocateAmbientResources, const bool enableCpuAcceleration,
                 const bool enablePhysics) :
        cpuAccelerationStructure_(std::make_unique<Assets::CPU::FCPUAccelerationStructure>()),
        allocateAmbientResources_(allocateAmbientResources),
        enableCpuAcceleration_(enableCpuAcceleration),
        enablePhysics_(enablePhysics),
        commandPool_(&commandPool)
    {
        int flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        const bool allocateAmbientCube =
            allocateAmbientResources_ &&
            (!NextEngine::GetInstance() ||
             NextEngine::GetInstance()->GetRenderer().RegisteredRendererRequirements().requestAmbientCube);
        // Phase 2 right-sizing: allocate Cubes/Voxels for the configured cascade count (default 3)
        // rather than always CUBE_CASCADE_MAX (5). The capacity is fixed for this Scene's lifetime;
        // consumers clamp the effective cascade count to it (a runtime cvar increase only takes
        // effect after a scene reload, but never reads/writes outside the allocation).
        uint32_t configuredCascadeCount = Assets::CUBE_CASCADE_MAX;
        if (NextEngine::GetInstance())
        {
            configuredCascadeCount = Assets::SanitizeAmbientCubeCascadeCount(
                NextEngine::GetInstance()->GetUserSettings().AmbientCubeCascadeCount);
        }
        float poolBrickRatio = 0.66f;
        if (NextEngine::GetInstance())
        {
            poolBrickRatio = NextEngine::GetInstance()->GetUserSettings().AmbientCubePoolBrickRatio;
        }
        poolBricksPerCascade_ = ResolveAmbientPoolBricksPerCascade(poolBrickRatio);
        // Fewer cascades than configured when the arena would not fit the device's budget (mostly
        // phones, see kAmbientArenaHeapShare). The renderer probe already refused ambient renderers
        // when not even one cascade fits, so the floor of one only matters for direct Scene users.
        uint32_t ambientCubeCascadeCapacity = 1u;
        if (allocateAmbientCube)
        {
            const VkDeviceSize budget =
                AmbientArenaBudgetBytes(LargestDeviceLocalHeapBytes(commandPool.Device().PhysicalDevice()));
            ambientCubeCascadeCapacity =
                std::max(1u, FitAmbientCascadeCapacity(configuredCascadeCount, poolBricksPerCascade_, budget));
            if (ambientCubeCascadeCapacity < configuredCascadeCount)
            {
                SPDLOG_WARN("[AmbientArena] {} cascades requested, {} fit the {} MB budget",
                            configuredCascadeCount, ambientCubeCascadeCapacity,
                            static_cast<uint64_t>(budget / (1024 * 1024)));
            }
        }
        ambientCubeCascadeCapacity_ = ambientCubeCascadeCapacity;
        const FAmbientArenaLayout ambientLayout =
            ComputeAmbientArenaLayout(ambientCubeCascadeCapacity, poolBricksPerCascade_);
        ambientVoxelsOffset_ = static_cast<size_t>(ambientLayout.voxelsOffset);
        ambientPongOffset_ = static_cast<size_t>(ambientLayout.pongOffset);
        ambientBrickTableOffset_ = static_cast<size_t>(ambientLayout.brickTableOffset);
        ambientActiveBrickListOffset_ = static_cast<size_t>(ambientLayout.activeBrickListOffset);

        Vulkan::BufferUtil::CreateDeviceBufferLocal(
            commandPool, "SceneDynamic", flags,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            Assets::GPU_SCENE_DYNAMIC_SIZE, sceneDynamicBuffer_, sceneDynamicBufferMemory_);

        if (allocateAmbientResources_)
        {
            Vulkan::BufferUtil::CreateDeviceBufferLocal(
                commandPool, "AmbientArena", flags,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                ambientLayout.totalSize, ambientArenaBuffer_, ambientArenaBufferMemory_);
        }

        if (allocateAmbientCube)
        {
            const double mb = 1024.0 * 1024.0;
            SPDLOG_INFO("[AmbientArena] total {:.1f} MB | cascades {} | pool {}/{} bricks/cascade | "
                        "cubes {:.1f} voxels {:.1f} pong {:.1f} MB",
                        ambientLayout.totalSize / mb, ambientCubeCascadeCapacity, poolBricksPerCascade_,
                        static_cast<uint32_t>(GPU_SCENE_AMBIENT_BRICKS_PER_CASCADE),
                        (ambientLayout.voxelsOffset - ambientLayout.cubesOffset) / mb,
                        (ambientLayout.pongOffset - ambientLayout.voxelsOffset) / mb,
                        (ambientLayout.brickTableOffset - ambientLayout.pongOffset) / mb);
        }

        // Ambient GI resource table (see AmbientResources in BasicTypes.slang). GPUScene carries a
        // single AmbientBase pointer to this table rather than inlining every region address, which
        // keeps the push constant at 128B and decouples the GPU-visible layout from the compile-time
        // GPU_SCENE_AMBIENT_*_OFFSET constants. Region addresses are derived from the arena base once
        // here (they are stable for the arena's lifetime). When ambient cubes are not requested the
        // arena is shrunk to one cascade; the table still stores the nominal offsets, but the shaders
        // in NoAmbient paths never dereference them.
        {
            const VkDeviceAddress arenaBase = ambientArenaBuffer_ ? ambientArenaBuffer_->GetDeviceAddress() : 0;
            AmbientResources resources{};
            if (arenaBase != 0)
            {
                resources.Cubes = arenaBase + ambientLayout.cubesOffset;
                resources.Voxels = arenaBase + ambientLayout.voxelsOffset;
                resources.CubesPong = arenaBase + ambientLayout.pongOffset;
                resources.BrickTable = arenaBase + ambientLayout.brickTableOffset;
                const uint64_t activeListByteOffset =
                    static_cast<uint64_t>(ambientLayout.activeBrickListOffset - ambientLayout.brickTableOffset);
                resources.PoolParams = (activeListByteOffset << 32u) | poolBricksPerCascade_;
            }
            const std::vector<AmbientResources> resourcesData = {resources};
            Vulkan::BufferUtil::CreateDeviceBuffer(commandPool, "AmbientResources", flags, resourcesData,
                                                   ambientResourcesBuffer_, ambientResourcesBufferMemory_);
        }

        // Phase 3b/3c: initialise the brick table and active list to "all unallocated" (INVALID).
        // The CPU brick classifier fills compacted pool slots and the list once the scene is voxelized.
        if (allocateAmbientCube)
        {
            const uint32_t bricksPerCascade = static_cast<uint32_t>(GPU_SCENE_AMBIENT_BRICKS_PER_CASCADE);
            const size_t tableCount = static_cast<size_t>(ambientCubeCascadeCapacity) * bricksPerCascade;
            std::vector<uint32_t> brickTable(tableCount, GPU_SCENE_AMBIENT_BRICK_INVALID);
            void* mapped = ambientArenaBufferMemory_->Map(static_cast<VkDeviceSize>(ambientLayout.brickTableOffset),
                                                          tableCount * sizeof(uint32_t));
            std::memcpy(mapped, brickTable.data(), tableCount * sizeof(uint32_t));
            ambientArenaBufferMemory_->Unmap();

            const size_t activeListCount =
                static_cast<size_t>(ambientCubeCascadeCapacity) * poolBricksPerCascade_;
            std::vector<uint32_t> activeList(activeListCount, GPU_SCENE_AMBIENT_BRICK_INVALID);
            mapped = ambientArenaBufferMemory_->Map(static_cast<VkDeviceSize>(ambientActiveBrickListOffset_),
                                                    activeListCount * sizeof(uint32_t));
            std::memcpy(mapped, activeList.data(), activeListCount * sizeof(uint32_t));
            ambientArenaBufferMemory_->Unmap();
        }

        // Directional-sun CSM: four single-layer D32_SFLOAT shadow maps, initially in DEPTH_READ_ONLY layout.
        {
            const auto& device = commandPool.Device();
            const VkExtent2D extent{kSunShadowResolution, kSunShadowResolution};
            constexpr VkFormat shadowFormat = VK_FORMAT_D32_SFLOAT;
            constexpr VkImageUsageFlags shadowUsage =
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                VK_IMAGE_USAGE_TRANSFER_DST_BIT;

            for (uint32_t i = 0; i < kSunShadowCascadeCount; ++i)
            {
                sunShadowImages_[i].reset(
                    new Vulkan::Image(device, extent, 1, shadowFormat, VK_IMAGE_TILING_OPTIMAL, shadowUsage, false));

                sunShadowMemories_[i].reset(new Vulkan::DeviceMemory(
                    sunShadowImages_[i]->AllocateMemory(VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)));
                sunShadowMemories_[i]->SetName(fmt::format("SunShadowCascade{} Memory", i).c_str());

                sunShadowViews_[i].reset(new Vulkan::ImageView(
                    device, sunShadowImages_[i]->Handle(), shadowFormat, VK_IMAGE_ASPECT_DEPTH_BIT, 1));
            }

            Vulkan::SingleTimeCommands::Submit(commandPool, [&](VkCommandBuffer commandBuffer)
            {
                VkImageSubresourceRange range{};
                range.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
                range.baseMipLevel = 0;
                range.levelCount = 1;
                range.baseArrayLayer = 0;
                range.layerCount = 1;

                for (uint32_t i = 0; i < kSunShadowCascadeCount; ++i)
                {
                    VkImageMemoryBarrier toTransfer{};
                    toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                    toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                    toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                    toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    toTransfer.image = sunShadowImages_[i]->Handle();
                    toTransfer.subresourceRange = range;
                    toTransfer.srcAccessMask = 0;
                    toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                    vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                                         0, nullptr, 0, nullptr, 1, &toTransfer);

                    VkClearDepthStencilValue clearValue{1.0f, 0};
                    vkCmdClearDepthStencilImage(commandBuffer, sunShadowImages_[i]->Handle(),
                                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearValue, 1, &range);

                    VkImageMemoryBarrier toReadOnly{};
                    toReadOnly.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                    toReadOnly.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                    toReadOnly.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
                    toReadOnly.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    toReadOnly.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    toReadOnly.image = sunShadowImages_[i]->Handle();
                    toReadOnly.subresourceRange = range;
                    toReadOnly.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                    toReadOnly.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                    vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                         0, 0, nullptr, 0, nullptr, 1, &toReadOnly);
                }
            });

            Vulkan::SamplerConfig samplerConfig;
            samplerConfig.MagFilter = VK_FILTER_NEAREST;
            samplerConfig.MinFilter = VK_FILTER_NEAREST;
            samplerConfig.AddressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            samplerConfig.AddressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            samplerConfig.AddressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            samplerConfig.BorderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
            samplerConfig.AnisotropyEnable = false;
            samplerConfig.MipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
            sunShadowSampler_.reset(new Vulkan::Sampler(device, samplerConfig));
        }

        RebuildMeshBuffer(commandPool, supportRayTracing);
    }

    Scene::~Scene()
    {
        cpuAccelerationStructure_->ClearAllTasks();

        for (const auto& node : nodes_)
        {
            if (node)
            {
                node->scene_ = nullptr;
            }
        }

        offsetBuffer_.reset();
        offsetBufferMemory_.reset(); // release memory after bound buffer has been destroyed

        indexBuffer_.reset();
        indexBufferMemory_.reset(); // release memory after bound buffer has been destroyed
        vertexBuffer_.reset();
        vertexBufferMemory_.reset(); // release memory after bound buffer has been destroyed
        reorderBuffer_.reset();
        reorderBufferMemory_.reset(); // release memory after bound buffer has been destroyed
        primAddressBuffer_.reset();
        primAddressBufferMemory_.reset(); // release memory after bound buffer has been destroyed
        lightBuffer_.reset();
        lightBufferMemory_.reset();
        lightGridBuffer_.reset();
        lightGridBufferMemory_.reset();

        softMeshShaderPrimBuffer_.reset();
        softMeshShaderPrimBufferMemory_.reset();
        softMeshShaderShadowPrimBuffer_.reset();
        softMeshShaderShadowPrimBufferMemory_.reset();
        softMeshShaderVisibleItemBuffer_.reset();
        softMeshShaderVisibleItemBufferMemory_.reset();
        softMeshShaderDrawArgBuffer_.reset();
        softMeshShaderDrawArgBufferMemory_.reset();
        softMeshShaderDispatchArgBuffer_.reset();
        softMeshShaderDispatchArgBufferMemory_.reset();
        softMeshShaderCounterBuffer_.reset();
        softMeshShaderCounterBufferMemory_.reset();
        softMeshShaderResourcesBuffer_.reset();
        softMeshShaderResourcesBufferMemory_.reset();
        rayTracingLodBuffer_.reset();
        rayTracingLodBufferMemory_.reset();

        sceneDynamicBuffer_.reset();
        sceneDynamicBufferMemory_.reset();
        ambientResourcesBuffer_.reset();
        ambientResourcesBufferMemory_.reset();
        ambientArenaBuffer_.reset();
        ambientArenaBufferMemory_.reset();

        skinWeightBuffer_.reset();
        skinWeightBufferMemory_.reset();
        skinJointBuffer_.reset();
        skinJointBufferMemory_.reset();
        skinnedVertexBuffer_.reset();
        skinnedVertexBufferMemory_.reset();
        jointMatrixBuffer_.reset();
        jointMatrixBufferMemory_.reset();

        cpuShadowMap_.reset();

        sunShadowSampler_.reset();
        for (uint32_t i = 0; i < kSunShadowCascadeCount; ++i)
        {
            sunShadowViews_[i].reset();
            sunShadowImages_[i].reset();
            sunShadowMemories_[i].reset();
        }
    }

    TextureImage& Scene::ShadowMap() const
    {
        if (!cpuShadowMap_)
        {
            Throw(std::runtime_error("CPU shadow map was requested before it was allocated"));
        }
        return *cpuShadowMap_;
    }

    TextureImage& Scene::EnsureCpuShadowMap(Vulkan::CommandPool& commandPool)
    {
        if (!cpuShadowMap_)
        {
            cpuShadowMap_.reset(
                new TextureImage(commandPool, SHADOWMAP_SIZE, SHADOWMAP_SIZE, 1, VK_FORMAT_R32_SFLOAT, nullptr, 0));
            cpuShadowMap_->Image().TransitionImageLayout(commandPool, VK_IMAGE_LAYOUT_GENERAL);
            cpuShadowMap_->SetDebugName("Shadowmap");
        }
        return *cpuShadowMap_;
    }

    uint32_t Scene::AmbientActiveBrickCount(uint32_t cascade) const
    {
        return activeBrickCounts_[std::min<uint32_t>(cascade, CUBE_CASCADE_MAX - 1u)];
    }

    void Scene::SetAmbientActiveBrickCounts(const std::vector<uint32_t>& counts)
    {
        activeBrickCounts_.fill(0u);
        const size_t countToCopy = std::min(counts.size(), activeBrickCounts_.size());
        for (size_t i = 0; i < countToCopy; ++i)
        {
            activeBrickCounts_[i] = std::min(counts[i], poolBricksPerCascade_);
        }
    }

    void Scene::PostLoad(const std::vector<Skeleton>& skeletons)
    {
        for (auto* render : Components<Runtime::RenderComponent>())
        {
            Node* node = render->GetOwner();
            if (node && render->GetSkinIndex() != -1 && render->GetSkinIndex() < skeletons.size())
            {
                auto comp = std::make_shared<Runtime::SkinnedMeshComponent>(skeletons[render->GetSkinIndex()]);
                comp->AddAnimations(tracks_);
                comp->PlayAnimation("Default");
                node->AddComponent(comp);
            }
        }
    }

    void Scene::CleanUp() { cpuAccelerationStructure_->ClearAllTasks(); }

    void Scene::AddNode(std::shared_ptr<Node> node)
    {
        if (!node)
        {
            return;
        }
        CacheEnvironmentComponentFromNode(node.get());
        BindNode(*node);
        nodes_.push_back(node);
        RegisterNodeIndex(node);
        EnsureNodePhysicsBody(node.get());
    }

    void Scene::AddNodes(std::span<const std::shared_ptr<Node>> nodes)
    {
        for (const auto& node : nodes)
        {
            AddNode(node);
        }
    }

    bool Scene::BindPhysicsBody(Node& node, NextBodyID bodyId, Runtime::ENodeMobility mobility)
    {
        NextEngine* engine = NextEngine::GetInstance();
        NextPhysics* physicsEngine = engine ? engine->GetPhysicsEngine() : nullptr;
        if (!physicsEngine || bodyId.IsInvalid() || !physicsEngine->GetBody(bodyId))
        {
            return false;
        }

        // A live render node may already own the implicit static mesh body created by AddNode.
        // Manual primitive ownership supersedes it; leaving both would produce duplicate contacts.
        if (auto staticBody = staticPhysicsBodies_.find(&node); staticBody != staticPhysicsBodies_.end())
        {
            physicsEngine->RemoveBody(staticBody->second);
            staticPhysicsBodies_.erase(staticBody);
        }

        Runtime::PhysicsComponent* component = node.GetComponent<Runtime::PhysicsComponent>();
        if (component)
        {
            const NextBodyID previousBody = component->GetPhysicsBody();
            if (!previousBody.IsInvalid() && previousBody != bodyId)
            {
                physicsEngine->RemoveBody(previousBody);
            }
        }
        else
        {
            auto newComponent = std::make_shared<Runtime::PhysicsComponent>();
            component = newComponent.get();
            node.AddComponent(std::move(newComponent));
        }

        component->SetMobility(mobility);
        component->BindPhysicsBody(bodyId);
        return true;
    }

    NextBodyID Scene::FindNodePhysicsBody(const Node& node) const
    {
        if (const auto it = staticPhysicsBodies_.find(const_cast<Node*>(&node)); it != staticPhysicsBodies_.end())
        {
            return it->second;
        }
        if (const auto* phys = node.GetComponent<Runtime::PhysicsComponent>())
        {
            return phys->GetPhysicsBody();
        }
        return {};
    }

    void Scene::EnsureNodePhysicsBody(Node* node)
    {
        if (!enablePhysics_ || !node)
        {
            return;
        }

        if (NextPhysics* physicsEngine = NextEngine::GetInstance()->GetPhysicsEngine())
        {
            auto render = node->GetComponent<Runtime::RenderComponent>();
            // bind the mesh shape to the node
            if (render && render->GetRayCastVisible() &&
                render->GetModelId() < cachedMeshShapes_.size() && cachedMeshShapes_[render->GetModelId()])
            {
                auto* phys = node->GetComponent<Runtime::PhysicsComponent>();
                Node::ENodeMobility mobility = phys ? phys->GetMobility() : Node::ENodeMobility::Static;

                if (auto staticBody = staticPhysicsBodies_.find(node); staticBody != staticPhysicsBodies_.end())
                {
                    physicsEngine->RemoveBody(staticBody->second);
                    staticPhysicsBodies_.erase(staticBody);
                }

                if (mobility == Node::ENodeMobility::Dynamic)
                {
                    return;
                }

                if (phys)
                {
                    const NextBodyID oldBodyId = phys->GetPhysicsBody();
                    if (!oldBodyId.IsInvalid())
                    {
                        physicsEngine->RemoveBody(oldBodyId);
                    }
                }

                NextMotionType motionType =
                    mobility == Node::ENodeMobility::Static ? NextMotionType::Static : NextMotionType::Kinematic;
                NextObjectLayer layer =
                    mobility == Node::ENodeMobility::Static ? NextLayers::NON_MOVING : NextLayers::MOVING;

                if (cachedMeshShapes_[render->GetModelId()])
                {
                    NextBodyID id = physicsEngine->CreateMeshBody(cachedMeshShapes_[render->GetModelId()],
                                                                  node->WorldTranslation(), node->WorldRotation(),
                                                                  node->WorldScale(), motionType, layer);

                    if (mobility == Node::ENodeMobility::Static && !phys)
                    {
                        staticPhysicsBodies_[node] = id;
                    }
                    else if (!phys)
                    {
                        auto newPhysics = std::make_shared<Runtime::PhysicsComponent>();
                        newPhysics->SetMobility(mobility);
                        phys = newPhysics.get();
                        node->AddComponent(std::move(newPhysics));
                    }
                    if (phys)
                    {
                        phys->BindPhysicsBody(id);
                    }

                    physicsEngine->SetBodyActive(id, render->GetVisible());
                }
            }
        }
    }

    std::shared_ptr<Node> Scene::RemoveNodeByInstanceId(uint32_t id)
    {
        const std::array<uint32_t, 1> ids = {id};
        auto removedNodes = RemoveNodesByInstanceId(ids);
        return removedNodes.empty() ? nullptr : std::move(removedNodes.front());
    }

    std::vector<std::shared_ptr<Node>> Scene::RemoveNodesByInstanceId(std::span<const uint32_t> ids)
    {
        std::vector<std::shared_ptr<Node>> removedNodes;
        if (ids.empty())
        {
            return removedNodes;
        }

        std::unordered_set<uint32_t> removeIds(ids.begin(), ids.end());
        removedNodes.reserve(removeIds.size());
        bool refreshEnvironment = false;
        for (auto it = nodes_.begin(); it != nodes_.end();)
        {
            const auto& node = *it;
            const uint32_t id = node->GetInstanceId();
            if (!removeIds.contains(id))
            {
                ++it;
                continue;
            }

            if (NextPhysics* physicsEngine = NextEngine::GetInstance()->GetPhysicsEngine())
            {
                if (auto staticBody = staticPhysicsBodies_.find(node.get());
                    staticBody != staticPhysicsBodies_.end())
                {
                    physicsEngine->RemoveBody(staticBody->second);
                    staticPhysicsBodies_.erase(staticBody);
                }
                if (auto phys = node->GetComponent<Runtime::PhysicsComponent>())
                {
                    const NextBodyID bodyId = phys->GetPhysicsBody();
                    if (!bodyId.IsInvalid())
                    {
                        physicsEngine->RemoveBody(bodyId);
                    }
                }
            }

            selectionState_.Remove(id);
            if (hoveredId_ == id)
            {
                hoveredId_ = SceneSelectionState::invalidNodeId;
            }
            lockedIds_.erase(id);
            node->ClearParent();
            refreshEnvironment |= node->GetComponent<Runtime::EnvironmentComponent>() == environmentComponent_;
            UnbindNode(*node);
            UnregisterNodeIndex(id);
            removedNodes.push_back(node);
            it = nodes_.erase(it);
        }

        if (refreshEnvironment)
        {
            RefreshEnvironmentComponentCache();
        }
        return removedNodes;
    }

    std::shared_ptr<Node> Scene::GetNodeSharedByInstanceId(uint32_t id) const
    {
        const auto it = nodeByInstanceId_.find(id);
        return it != nodeByInstanceId_.end() ? it->second : nullptr;
    }

    uint32_t Scene::GenerateInstanceId() const
    {
        return nextInstanceId_;
    }

    namespace
    {
        void CollectNodeHierarchy(const std::shared_ptr<Node>& node, std::vector<std::shared_ptr<Node>>& outNodes)
        {
            if (!node)
            {
                return;
            }
            outNodes.push_back(node);
            for (const auto& child : node->Children())
            {
                CollectNodeHierarchy(child, outNodes);
            }
        }
    } // namespace

    std::vector<Scene::RemovedNodeEntry> Scene::RemoveNodeHierarchy(uint32_t id, std::shared_ptr<Node>& outParent)
    {
        std::vector<RemovedNodeEntry> removedEntries;
        auto root = GetNodeSharedByInstanceId(id);
        if (!root)
        {
            outParent = nullptr;
            return removedEntries;
        }

        outParent = nullptr;
        if (Node* parent = root->GetParent())
        {
            outParent = GetNodeSharedByInstanceId(parent->GetInstanceId());
            root->ClearParent();
        }

        std::vector<std::shared_ptr<Node>> nodesToRemove;
        CollectNodeHierarchy(root, nodesToRemove);

        std::unordered_set<uint32_t> removeIds;
        removeIds.reserve(nodesToRemove.size());
        for (const auto& node : nodesToRemove)
        {
            if (NextPhysics* physicsEngine = NextEngine::GetInstance()->GetPhysicsEngine())
            {
                if (auto staticBody = staticPhysicsBodies_.find(node.get());
                    staticBody != staticPhysicsBodies_.end())
                {
                    physicsEngine->RemoveBody(staticBody->second);
                    staticPhysicsBodies_.erase(staticBody);
                }
                if (auto* physics = node->GetComponent<Runtime::PhysicsComponent>())
                {
                    physicsEngine->RemoveBody(physics->GetPhysicsBody());
                    physics->BindPhysicsBody({});
                }
            }
            UnbindNode(*node);
            removeIds.insert(node->GetInstanceId());
        }

        for (uint32_t removeId : removeIds)
        {
            selectionState_.Remove(removeId);
            lockedIds_.erase(removeId);
            UnregisterNodeIndex(removeId);
            if (hoveredId_ == removeId)
            {
                hoveredId_ = SceneSelectionState::invalidNodeId;
            }
        }

        removedEntries.reserve(nodesToRemove.size());
        for (size_t index = 0; index < nodes_.size(); ++index)
        {
            const auto& node = nodes_[index];
            if (removeIds.find(node->GetInstanceId()) != removeIds.end())
            {
                removedEntries.push_back({node, index});
            }
        }

        nodes_.erase(std::remove_if(nodes_.begin(), nodes_.end(), [&removeIds](const std::shared_ptr<Node>& node)
                                    { return removeIds.find(node->GetInstanceId()) != removeIds.end(); }),
                     nodes_.end());
        RefreshEnvironmentComponentCache();

        return removedEntries;
    }

    void Scene::RestoreNodes(const std::vector<RemovedNodeEntry>& entries, const std::shared_ptr<Node>& parent,
                             const std::shared_ptr<Node>& root)
    {
        for (auto it = entries.rbegin(); it != entries.rend(); ++it)
        {
            const size_t index = std::min(it->index, nodes_.size());
            nodes_.insert(nodes_.begin() + index, it->node);
            BindNode(*it->node);
            RegisterNodeIndex(it->node);
            CacheEnvironmentComponentFromNode(it->node.get());
            EnsureNodePhysicsBody(it->node.get());
        }

        if (parent && root)
        {
            root->SetParent(parent);
        }
    }

    Assets::GPUScene Scene::BuildGPUScene(const uint32_t imageIndex, const uint32_t viewBankBase) const
    {
        Assets::GPUScene gpuScene{};
        // Active RenderView's camera UBO (primary == per-image uniform buffer; secondary views
        // supply their own camera so each viewport can use a different camera).
        gpuScene.Camera = NextEngine::GetInstance()->GetRenderer().ActiveViewCameraAddress(imageIndex);
        gpuScene.SceneDynamicBase = sceneDynamicBuffer_->GetDeviceAddress();
        gpuScene.Offsets = offsetBuffer_->GetDeviceAddress();
        gpuScene.Indices = primAddressBuffer_->GetDeviceAddress();
        gpuScene.Vertices = vertexBuffer_->GetDeviceAddress();
        gpuScene.Reorders = reorderBuffer_->GetDeviceAddress();
        gpuScene.ReservedAddress0 = 0;
        gpuScene.AmbientBase = ambientResourcesBuffer_->GetDeviceAddress();
        gpuScene.TLAS = NextEngine::GetInstance()->TryGetGPUAccelerationStructureAddress();

        gpuScene.SkinWeights = skinWeightBuffer_->GetDeviceAddress();
        gpuScene.SkinJoints = skinJointBuffer_->GetDeviceAddress();
        gpuScene.SkinnedVertices = skinnedVertexBuffer_ ? skinnedVertexBuffer_->GetDeviceAddress() : 0;
        gpuScene.JointMatrices = jointMatrixBuffer_ ? jointMatrixBuffer_->GetDeviceAddress() : 0;
        gpuScene.SoftMeshShaderResourcesAddress =
            softMeshShaderResourcesBuffer_ ? softMeshShaderResourcesBuffer_->GetDeviceAddress() : 0;

        gpuScene.SwapChainIndex = imageIndex;
        // Active RenderView RT bank base -> shaders resolve screen-space slots via Bindless::ViewRT.
        // Primary view == 0, so the absolute (legacy) layout is unchanged.
        gpuScene.CustomData0 = viewBankBase;

        return gpuScene;
    }

    const Assets::GPUScene& Scene::FetchGPUScene(const uint32_t imageIndex, const uint32_t viewBankBase) const
    {
        gpuScene_ = BuildGPUScene(imageIndex, viewBankBase);

        return gpuScene_;
    }

    uint32_t Scene::SoftMeshShaderDrawSlotForShadowCascade(uint32_t cascade) const
    {
        return 1u + std::min(cascade, kSunShadowCascadeCount - 1);
    }

    VkDeviceSize Scene::SoftMeshShaderDrawArgByteOffset(uint32_t slot) const
    {
        return static_cast<VkDeviceSize>(std::min(slot, kSoftMeshShaderDrawSlotCount - 1)) * sizeof(VkDrawIndirectCommand);
    }

    void Scene::PlayAllTracks()
    {
        SetTracksPlaying(true);
    }

    void Scene::SetTracksPlaying(const bool playing)
    {
        for (auto& track : tracks_)
        {
            playing ? track.Play() : track.Stop();
        }
    }

    void Scene::EvaluateTracks(const float time)
    {
        bool evaluated = false;
        for (auto& track : tracks_)
        {
            track.Time_ = std::max(0.0f, time);
            if (track.Target_ == AnimationTrack::Target::Environment)
            {
                track.Sample(track.Time_, GetEnvSettings());
                evaluated = true;
                continue;
            }

            Node* node = GetNode(track.NodeName_);
            if (!node)
            {
                continue;
            }

            glm::vec3 translation = node->Translation();
            glm::quat rotation = node->Rotation();
            glm::vec3 scaling = node->Scale();
            track.Sample(track.Time_, translation, rotation, scaling);
            node->SetTranslation(translation);
            node->SetRotation(rotation);
            node->SetScale(scaling);
            node->RecalcTransform(true);
            evaluated = true;
        }

        if (evaluated)
        {
            MarkDirty();
        }
    }

    bool Scene::HasCameraAnimation() const
    {
        const Node* node = GetNode(renderCamera_.NodeName_);
        while (node)
        {
            const bool hasTrack = std::any_of(tracks_.begin(), tracks_.end(), [node](const AnimationTrack& track)
            {
                return track.Target_ == AnimationTrack::Target::NodeTransform &&
                       track.NodeName_ == node->GetName();
            });
            if (hasTrack)
            {
                return true;
            }
            node = node->GetParent();
        }
        return false;
    }

    Node* Scene::GetNode(const std::string& name)
    {
        return const_cast<Node*>(std::as_const(*this).GetNode(name));
    }

    const Node* Scene::GetNode(const std::string& name) const
    {
        for (const auto& node : nodes_)
        {
            if (node->GetName() == name)
            {
                return node.get();
            }
        }
        return nullptr;
    }

    Node* Scene::GetNodeByInstanceId(uint32_t id)
    {
        const auto node = GetNodeSharedByInstanceId(id);
        return node ? node.get() : nullptr;
    }

    bool Scene::GetNodeBounds(uint32_t nodeId, glm::vec3& center, float& radius) const
    {
        if (nodeId == SceneSelectionState::invalidNodeId)
        {
            return false;
        }

        const auto foundNode = GetNodeSharedByInstanceId(nodeId);
        if (!foundNode)
            return false;

        if (foundNode->GetComponent<Runtime::SceneReferenceComponent>())
        {
            glm::vec3 minBounds(FLT_MAX, FLT_MAX, FLT_MAX);
            glm::vec3 maxBounds(-FLT_MAX, -FLT_MAX, -FLT_MAX);
            bool foundChildBounds = false;
            for (const auto& child : foundNode->Children())
            {
                glm::vec3 childCenter;
                float childRadius = 0.0f;
                if (!GetNodeBounds(child->GetInstanceId(), childCenter, childRadius))
                {
                    continue;
                }

                const glm::vec3 extent(childRadius);
                minBounds = glm::min(minBounds, childCenter - extent);
                maxBounds = glm::max(maxBounds, childCenter + extent);
                foundChildBounds = true;
            }

            if (foundChildBounds)
            {
                center = (minBounds + maxBounds) * 0.5f;
                radius = glm::length(maxBounds - minBounds) * 0.5f;
                return true;
            }
        }

        center = glm::vec3(foundNode->WorldTransform()[3]);

        auto renderComp = foundNode->GetComponent<Runtime::RenderComponent>();
        if (renderComp)
        {
            const auto* model = GetModel(renderComp->GetModelId());
            if (model)
            {
                glm::vec3 localCenter = (model->GetLocalAABBMax() + model->GetLocalAABBMin()) * 0.5f;
                center = glm::vec3(foundNode->WorldTransform() * glm::vec4(localCenter, 1.0f));

                const auto& transform = foundNode->WorldTransform();
                const glm::vec3 localExtent = model->GetLocalAABBMax() - model->GetLocalAABBMin();
                const glm::vec3 extent = glm::abs(glm::vec3(transform[0])) * localExtent.x +
                                         glm::abs(glm::vec3(transform[1])) * localExtent.y +
                                         glm::abs(glm::vec3(transform[2])) * localExtent.z;
                radius = glm::length(extent) * 0.5f;
                return true;
            }
        }

        // Non-render container nodes inherit bounds from their renderable children.
        glm::vec3 childMin(FLT_MAX);
        glm::vec3 childMax(-FLT_MAX);
        bool hasChildBounds = false;
        for (const auto& child : foundNode->Children())
        {
            glm::vec3 childCenter;
            float childRadius = 0.0f;
            if (GetNodeBounds(child->GetInstanceId(), childCenter, childRadius))
            {
                childMin = glm::min(childMin, childCenter - glm::vec3(childRadius));
                childMax = glm::max(childMax, childCenter + glm::vec3(childRadius));
                hasChildBounds = true;
            }
        }
        if (hasChildBounds)
        {
            center = (childMin + childMax) * 0.5f;
            radius = glm::length(childMax - childMin) * 0.5f;
            return true;
        }

        // Fallback for non-render nodes (default small radius)
        radius = 1.0f;
        return true;
    }

    const Model* Scene::GetModel(uint32_t id) const
    {
        if (id < models_.size())
        {
            return &models_[id];
        }
        return nullptr;
    }

    const FMaterial* Scene::GetMaterial(uint32_t id) const
    {
        if (id < materials_.size())
        {
            return &materials_[id];
        }
        return nullptr;
    }

    uint32_t Scene::AddMaterial(const FMaterial& material)
    {
        materials_.push_back(material);
        materialDirty_ = true;
        return uint32_t(materials_.size() - 1);
    }

    uint32_t Scene::DuplicateMaterial(uint32_t id)
    {
        if (id >= materials_.size())
        {
            return static_cast<uint32_t>(-1);
        }

        FMaterial material = materials_[id];
        material.name_ += "_copy";
        return AddMaterial(material);
    }

    bool Scene::RemoveMaterial(uint32_t id, uint32_t* outSelectedMaterialId)
    {
        if (id >= materials_.size())
        {
            return false;
        }

        if (materials_.size() == 1)
        {
            materials_[0].gpuMaterial_ = Material::Lambertian(glm::vec3(0.75f));
            materials_[0].name_ = "DefaultMaterial";
            materialDirty_ = true;
            MarkDirty();
            if (outSelectedMaterialId != nullptr)
            {
                *outSelectedMaterialId = 0;
            }
            return true;
        }

        const uint32_t replacement = id == 0 ? 1u : 0u;
        for (auto* render : Components<Runtime::RenderComponent>())
        {
            auto materialRefs = render->GetMaterials();
            bool changed = false;
            for (uint32_t& materialRef : materialRefs)
            {
                if (materialRef == id)
                {
                    materialRef = replacement;
                    changed = true;
                }
                if (materialRef > id)
                {
                    --materialRef;
                    changed = true;
                }
            }
            if (changed)
            {
                render->SetMaterials(materialRefs);
            }
        }

        materials_.erase(materials_.begin() + static_cast<std::ptrdiff_t>(id));
        materialDirty_ = true;
        MarkDirty();
        if (outSelectedMaterialId != nullptr)
        {
            *outSelectedMaterialId = std::min<uint32_t>(id, static_cast<uint32_t>(materials_.size() - 1));
        }
        return true;
    }

    void Scene::MarkDirty()
    {
        sceneDirty_ = true;
        cpuBvhDirty_ = true;
        NextEngine::GetInstance()->SetProgressiveRendering(false);
    }

    void Scene::MarkTransformDirty()
    {
        sceneDirty_ = true;
        NextEngine::GetInstance()->SetProgressiveRendering(false);
    }

    void Scene::MarkSelectionDirty()
    {
        sceneDirty_ = true;
    }

    void Scene::OverrideModelView(glm::mat4& outMatrix)
    {
        if (requestOverrideModelView)
        {
            requestOverrideModelView = false;
            outMatrix = overrideModelView;
        }
    }

    FSceneCpuMemoryStats Scene::GetCpuMemoryStats() const
    {
        FSceneCpuMemoryStats stats{};

        stats.sceneGraphBytes += static_cast<uint64_t>(models_.capacity()) * sizeof(Model);
        for (const Model& model : models_)
        {
            uint64_t modelCpuBytes = 0;
            modelCpuBytes += static_cast<uint64_t>(model.CPUVertices().capacity()) * sizeof(Vertex);
            modelCpuBytes += static_cast<uint64_t>(model.CPUIndices().capacity()) * sizeof(uint32_t);
            modelCpuBytes += static_cast<uint64_t>(model.CPULodIndices().capacity()) * sizeof(std::vector<uint32_t>);
            for (const auto& lod : model.CPULodIndices())
            {
                modelCpuBytes += static_cast<uint64_t>(lod.capacity()) * sizeof(uint32_t);
            }
            modelCpuBytes += static_cast<uint64_t>(model.CPULodErrors().capacity()) * sizeof(float);
            modelCpuBytes += static_cast<uint64_t>(model.CPUWeights().capacity()) * sizeof(glm::vec4);
            modelCpuBytes += static_cast<uint64_t>(model.CPUJoints().capacity()) * sizeof(glm::uvec4);
            stats.modelCpuGeometryBytes += modelCpuBytes;
            if (!model.CPUVertices().empty() || !model.CPUIndices().empty())
            {
                ++stats.retainedCpuModelCount;
            }
        }

        std::unordered_set<const Runtime::TerrainComponent::FGridData*> seenTerrains;
        for (const Runtime::TerrainComponent* terrain : Components<Runtime::TerrainComponent>())
        {
            if (terrain == nullptr || !terrain->HasData())
            {
                continue;
            }
            const auto& grid = terrain->GetGridData();
            if (!seenTerrains.insert(grid.get()).second)
            {
                continue;
            }
            ++stats.terrainCount;
            stats.terrainGridBytes += sizeof(Runtime::TerrainComponent::FGridData);
            stats.terrainGridBytes += static_cast<uint64_t>(grid->verts.capacity()) * sizeof(glm::dvec3);
            stats.terrainGridBytes += static_cast<uint64_t>(grid->diagFlip.capacity()) * sizeof(uint8_t);
            stats.terrainGridBytes += static_cast<uint64_t>(grid->biome.capacity()) * sizeof(uint8_t);
            stats.terrainGridBytes += static_cast<uint64_t>(grid->flags.capacity()) * sizeof(uint8_t);
            stats.terrainGridBytes += static_cast<uint64_t>(grid->waterLevel.capacity()) * sizeof(double);
            stats.terrainGridBytes += static_cast<uint64_t>(grid->palette.capacity());
        }

        stats.nodeProxyBytes += static_cast<uint64_t>(nodeProxies.capacity()) * sizeof(NodeProxy);
        stats.nodeProxyBytes += static_cast<uint64_t>(nodeProxiesBackup.capacity()) * sizeof(NodeProxy);
        stats.nodeProxyBytes += static_cast<uint64_t>(nodeProxyWorkItems_.capacity()) * sizeof(NodeProxyUpdateWorkItem);

        stats.sceneGraphBytes += static_cast<uint64_t>(nodes_.capacity()) * sizeof(std::shared_ptr<Node>);
        for (const auto& node : nodes_)
        {
            if (!node)
            {
                continue;
            }
            stats.sceneGraphBytes += sizeof(Node);
            stats.sceneGraphBytes += static_cast<uint64_t>(node->GetName().capacity());
            stats.sceneGraphBytes += static_cast<uint64_t>(node->GetMetadata().capacity());
            stats.sceneGraphBytes += static_cast<uint64_t>(node->Children().size()) * (sizeof(std::shared_ptr<Node>) + 32u);
        }
        stats.sceneGraphBytes += static_cast<uint64_t>(nodeByInstanceId_.size()) * (sizeof(uint32_t) + sizeof(std::shared_ptr<Node>) + 24u);
        stats.sceneGraphBytes += static_cast<uint64_t>(staticPhysicsBodies_.size()) * (sizeof(Node*) + sizeof(NextBodyID) + 24u);
        stats.sceneGraphBytes += static_cast<uint64_t>(cachedMeshShapes_.capacity()) * sizeof(NextMeshShapeHandle);
        stats.sceneGraphBytes += static_cast<uint64_t>(offsets_.capacity()) * sizeof(ModelData);
        stats.sceneGraphBytes += static_cast<uint64_t>(modelSectionRanges_.capacity()) * sizeof(ModelSectionRange);
        stats.sceneGraphBytes += static_cast<uint64_t>(materials_.capacity()) * sizeof(FMaterial);
        stats.sceneGraphBytes += static_cast<uint64_t>(gpuMaterials_.capacity()) * sizeof(Material);
        stats.sceneGraphBytes += static_cast<uint64_t>(lights_.capacity()) * sizeof(LightObject);
        stats.sceneGraphBytes += static_cast<uint64_t>(lightHousings_.size()) * (sizeof(uint64_t) + sizeof(FLightHousing) + 24u);
        stats.sceneGraphBytes += static_cast<uint64_t>(tracks_.capacity()) * sizeof(AnimationTrack);
        for (const auto& [typeId, bucket] : componentBuckets_)
        {
            (void)typeId;
            stats.sceneGraphBytes += static_cast<uint64_t>(bucket.components.capacity()) * sizeof(Component*);
            stats.sceneGraphBytes += static_cast<uint64_t>(bucket.slotByOwner.size()) * (sizeof(Node*) + sizeof(size_t) + 24u);
        }

        if (groundMarks_)
        {
            stats.groundMarkBytes = groundMarks_->GetCpuMemoryBytes();
            stats.groundMarkTileCount = static_cast<uint32_t>(groundMarks_->TileCount());
        }

        for (const auto& shape : cachedMeshShapes_)
        {
            if (shape)
            {
                ++stats.cachedMeshShapeCount;
            }
        }

        return stats;
    }

} // namespace Assets
