#include <catch2/catch_all.hpp>
#include "TestCommon.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Assets/Data/Material.hpp"
#include "Engine/Assets/Loaders/LoaderRegistry.hpp"
#include "Engine/Rendering/PipelineCommon/ResourceStateTracker.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Rendering/ExternalPassRegistry.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include <memory>
#include <array>
#include <cstring>
#include <thread>

TEST_CASE("Visibility buffer capacity contract", "[Unit][Rendering][Visibility]")
{
    STATIC_REQUIRE(sizeof(Assets::VisibilityId) == sizeof(uint32_t) * 2);
    STATIC_REQUIRE(Assets::Scene::kRenderProxyCapacity == 131072);
    STATIC_REQUIRE(Assets::Scene::kMaxTrianglesPerSection == 65535);
    STATIC_REQUIRE(Assets::Scene::kRenderProxyCapacity <= 0x00FFFFFFu);
}

TEST_CASE("Mixture material keeps a valid dielectric IOR", "[Unit][Material]")
{
    const Assets::Material material = Assets::Material::Mixture(glm::vec3(0.5f), 0.1f);
    CHECK(material.RefractionIndex == Catch::Approx(1.45f));
    CHECK(material.RefractionIndex2 == Catch::Approx(material.RefractionIndex));
}

TEST_CASE("Foliage material preserves Lambertian layout and secondary shading", "[Unit][Material]")
{
    STATIC_REQUIRE(sizeof(Assets::Material) == 64);
    const auto opaque = Assets::Material::Lambertian(glm::vec3(0.3f), 7);
    auto foliage = Assets::Material::Foliage(glm::vec3(0.3f), 0.7f, 0.08f, 7);
    CHECK_FALSE(opaque.IsFoliage());
    CHECK(foliage.IsFoliage());
    CHECK(foliage.Reserved2 == Catch::Approx(0.7f));
    CHECK(foliage.Reserved3 == Catch::Approx(0.08f));
    // Only the two reserved slots change; all existing BSDF inputs stay identical.
    foliage.Reserved2 = foliage.Reserved3 = 0.0f;
    CHECK(std::memcmp(&opaque, &foliage, sizeof(opaque)) == 0);
    CHECK(Assets::Material::Foliage(glm::vec3(1), -1.0f).Reserved2 == 0.0f);
    const auto clamped = Assets::Material::Foliage(glm::vec3(1), 2.0f, 1.0f);
    CHECK(clamped.Reserved2 == 1.0f);
    CHECK(clamped.Reserved3 == Catch::Approx(0.3f));
}

TEST_CASE("RenderComponent Usage", "[Unit][RenderComponent]") {
    auto node = Assets::Node::CreateNode("RenderNode", glm::vec3(0), glm::quat(1,0,0,0), glm::vec3(1), 0);
    
    SECTION("Basic Properties") {
        auto renderComp = std::make_shared<Runtime::RenderComponent>();
        
        renderComp->SetModelId(123);
        renderComp->SetVisible(true);
        renderComp->SetRayCastVisible(false);
        
        std::array<uint32_t, 16> mats;
        mats.fill(7);
        renderComp->SetMaterials(mats);
        
        node->AddComponent(renderComp);
        
        auto retrieved = node->GetComponent<Runtime::RenderComponent>();
        REQUIRE(retrieved != nullptr);
        CHECK(retrieved->GetModelId() == 123);
        CHECK(retrieved->GetVisible() == true);
        CHECK(retrieved->GetRayCastVisible() == false);
        CHECK(retrieved->GetMaterials()[0] == 7);
    }

    SECTION("Render participation mask") {
        Runtime::RenderComponent renderComp;
        CHECK(renderComp.GetRenderParticipationMask() == Runtime::RenderParticipation::defaultMask);

        renderComp.SetMainVisible(false);
        CHECK((renderComp.GetRenderParticipationMask() & Runtime::RenderParticipation::mainVisibility) == 0u);
        CHECK((renderComp.GetRenderParticipationMask() & Runtime::RenderParticipation::shadowCaster) != 0u);
        CHECK((renderComp.GetRenderParticipationMask() & Runtime::RenderParticipation::gpuAs) != 0u);
        CHECK((renderComp.GetRenderParticipationMask() & Runtime::RenderParticipation::giBake) != 0u);

        renderComp.SetVisible(false);
        CHECK(renderComp.GetRenderParticipationMask() == Runtime::RenderParticipation::none);
    }
}

TEST_CASE("Node provides one cached component lookup path", "[Unit][RenderComponent][Node]")
{
    auto node = Assets::Node::CreateNode(
        "CachedRenderNode", glm::vec3(0), glm::quat(1, 0, 0, 0), glm::vec3(1), 0);
    CHECK(node->GetComponent<Runtime::RenderComponent>() == nullptr);

    auto first = std::make_shared<Runtime::RenderComponent>();
    first->SetModelId(11);
    node->AddComponent(first);
    CHECK(node->GetComponent<Runtime::RenderComponent>() == first.get());

    auto replacement = std::make_shared<Runtime::RenderComponent>();
    replacement->SetModelId(22);
    node->AddComponent(replacement);
    CHECK(node->GetComponent<Runtime::RenderComponent>() == replacement.get());
    CHECK(node->GetComponent<Runtime::RenderComponent>()->GetModelId() == 22);

    node->RemoveComponent<Runtime::RenderComponent>();
    CHECK(node->GetComponent<Runtime::RenderComponent>() == nullptr);
}

TEST_CASE("Visibility opacity leaves shadow and ray participation intact", "[Unit][RenderComponent][Visibility]")
{
    STATIC_REQUIRE(sizeof(Assets::NodeProxy) == 224);
    auto node = Assets::Node::CreateNode(
        "FadingNode", glm::vec3(0), glm::quat(1, 0, 0, 0), glm::vec3(1), 0);
    auto render = std::make_shared<Runtime::RenderComponent>();
    node->AddComponent(render);
    Assets::NodeProxy proxy{};
    node->GetNodeProxy(proxy);
    CHECK(proxy.reserved2 == 0u); // default opaque, including zero-initialized GPU data

    for (float opacity : {0.0f, 0.25f, 0.5f, 1.0f})
    {
        render->SetMainOpacity(opacity);
        node->GetNodeProxy(proxy);
        CHECK(proxy.visible == Runtime::RenderParticipation::defaultMask);
        CHECK(proxy.reserved1 == 0u);
        CHECK((proxy.reserved2 & 0xffffu) == 0u); // outline bits stay available
        const float decodedOpacity = 1.0f -
            static_cast<float>(proxy.reserved2 >> Assets::NODE_PROXY_MAIN_TRANSPARENCY_SHIFT) /
                Assets::NODE_PROXY_MAIN_TRANSPARENCY_MAX;
        CHECK(decodedOpacity == Catch::Approx(opacity).margin(1.0f / 65535.0f));
    }
}

TEST_CASE_METHOD(EngineTestFixture, "Large model keeps its tail section and the following model",
                 "[GPU][Integration][Scene][Visibility]")
{
    constexpr uint32_t fullSectionCount = 10;
    constexpr uint32_t indicesPerSection = Assets::Scene::kMaxTrianglesPerSection * 3;
    constexpr uint32_t largeIndexCount = fullSectionCount * indicesPerSection + 3;
    constexpr auto sceneName = "LargeModelSectionTest.proc";
    Assets::FLoaderRegistry::Get().RegisterProcScene(
        sceneName, [](Assets::EnvironmentSetting& environment, auto& nodes, auto& models, auto&, auto&, auto&)
        {
            Assets::Camera camera{};
            camera.ModelView = glm::lookAt(glm::vec3(0, 0, 8), glm::vec3(0), glm::vec3(0, 1, 0));
            camera.FieldOfView = 45.0f;
            camera.FocalDistance = 8.0f;
            environment.cameras.push_back(camera);

            std::vector<Assets::Vertex> vertices = {
                {{-3, -1, 0}, {0, 0, 1}, {1, 0, 0, 1}, {0, 0}, 0},
                {{-1, -1, 0}, {0, 0, 1}, {1, 0, 0, 1}, {1, 0}, 0},
                {{-1, 1, 0}, {0, 0, 1}, {1, 0, 0, 1}, {1, 1}, 0},
            };
            auto tailVertices = vertices;
            for (auto& vertex : tailVertices)
            {
                vertex.Position.x += 2.0f;
            }
            // Keep the repeated triangle subpixel so the test exercises sectioning without heavy overdraw.
            for (auto& vertex : vertices)
            {
                vertex.Position = glm::vec3(-2, 0, 0) + vertex.Position * 0.001f;
            }
            vertices.insert(vertices.end(), tailVertices.begin(), tailVertices.end());

            std::vector<uint32_t> indices(largeIndexCount);
            for (uint32_t i = 0; i < largeIndexCount - 3; i += 3)
            {
                indices[i + 1] = 1;
                indices[i + 2] = 2;
            }
            indices[largeIndexCount - 3] = 3;
            indices[largeIndexCount - 2] = 4;
            indices[largeIndexCount - 1] = 5;
            models.push_back(Assets::Model::CreateFromGeometry(
                "Large model", std::move(vertices), std::move(indices), false));
            models.back().SetGenerateLods(false);
            models.push_back(Assets::Model::CreateFromGeometry(
                "Following model", std::move(tailVertices), {0, 1, 2}, false));

            for (uint32_t modelId = 0; modelId < models.size(); ++modelId)
            {
                auto node = Assets::Node::CreateNode(models[modelId].Name(), glm::vec3(2.0f * modelId, 0, 0),
                    glm::quat(1, 0, 0, 0), glm::vec3(1), modelId);
                auto render = std::make_shared<Runtime::RenderComponent>();
                render->SetModelId(modelId);
                node->AddComponent(render);
                nodes.push_back(std::move(node));
            }
        });

    auto& renderer = engine_->GetRenderer();
    if (renderer.SupportsRayTracing())
    {
        engine_->RequestRendererType(Vulkan::ERT_PathTracingLite);
    }
    engine_->RequestLoadScene({.filename = sceneName});
    for (int i = 0; i < 1200 && !engine_->IsSceneReady(); ++i)
    {
        Simulate(1);
        std::this_thread::yield();
    }
    INFO(engine_->GetSceneLoadError());
    REQUIRE(engine_->IsSceneReady());
    Simulate(2);

    const auto& scene = engine_->GetScene();
    const auto large = scene.GetModelSectionRange(0);
    const auto following = scene.GetModelSectionRange(1);
    REQUIRE(large.firstSection == 0);
    REQUIRE(large.sectionCount == fullSectionCount + 1);
    REQUIRE(following.firstSection == large.sectionCount);
    REQUIRE(following.sectionCount == 1);
    CHECK(scene.GetModelSectionRange(2).sectionCount == 0);
    REQUIRE(scene.Offsets().size() == large.sectionCount + following.sectionCount);
    REQUIRE(scene.GetNodeProxies().size() == scene.Offsets().size());
    CHECK(scene.GetIndicesCount() == largeIndexCount + 3);
    for (uint32_t section = 0; section < scene.Offsets().size(); ++section)
    {
        const auto& offset = scene.Offsets()[section];
        const auto& proxy = scene.GetNodeProxies()[section];
        CHECK(proxy.modelId == section);
        const size_t nodeIndex = section < following.firstSection ? 0 : 1;
        CHECK(proxy.instanceId == scene.Nodes()[nodeIndex]->GetInstanceId());
        const uint32_t expectedCount = section < fullSectionCount ? indicesPerSection : 3;
        const uint32_t expectedOffset = section == following.firstSection ? largeIndexCount : section * indicesPerSection;
        CHECK(offset.lodIndexOffset[0] == expectedOffset);
        CHECK(offset.lodIndexCount[0] == expectedCount);
    }
    if (renderer.SupportsRayTracing())
    {
        CHECK(renderer.ActiveTLASHandle() != VK_NULL_HANDLE);
    }
}

TEST_CASE("Image state tracker preserves and discards contents explicitly", "[Unit][Rendering][ResourceState]")
{
    using namespace Vulkan::PipelineCommon;
    FResourceStateTracker tracker;
    constexpr FImageHandle image{1};

    auto first = tracker.Use({.image = image, .stages = ERenderStage::Compute,
                              .access = EResourceAccess::ShaderWrite,
                              .layout = VK_IMAGE_LAYOUT_GENERAL}, "shade");
    REQUIRE(first);
    CHECK(first->oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    CHECK(first->srcAccess == 0);

    auto copy = tracker.Use({.image = image, .stages = ERenderStage::Transfer,
                             .access = EResourceAccess::TransferRead,
                             .layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL}, "copy history");
    REQUIRE(copy);
    CHECK(copy->oldLayout == VK_IMAGE_LAYOUT_GENERAL);
    CHECK((copy->srcAccess & VK_ACCESS_SHADER_WRITE_BIT) != 0);
    CHECK((copy->dstAccess & VK_ACCESS_TRANSFER_READ_BIT) != 0);

    auto steadyRead = tracker.Use({.image = image, .stages = ERenderStage::Compute,
                                   .access = EResourceAccess::ShaderRead,
                                   .layout = VK_IMAGE_LAYOUT_GENERAL}, "read history");
    REQUIRE(steadyRead);
    CHECK(steadyRead->oldLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    auto discard = tracker.Use({.image = image, .stages = ERenderStage::Transfer,
                                .access = EResourceAccess::TransferWrite,
                                .layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                .discardPreviousContents = true}, "clear");
    REQUIRE(discard);
    CHECK(discard->oldLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    CHECK(discard->srcAccess == 0);
    REQUIRE(tracker.Find(image));
    CHECK(tracker.Find(image)->lastPass == "clear");
    CHECK((FResourceStateTracker::ToVkStages(ERenderStage::Fragment) &
           VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT) != 0);
    CHECK(tracker.Stats().uses == 4);
    CHECK(tracker.Stats().barriers == 4);
    CHECK(tracker.Stats().discards == 1);
}

TEST_CASE("Renderer contracts describe prepasses outputs and history", "[Unit][Rendering][RendererContract]")
{
    using namespace Vulkan;

    const auto& path = GetRendererContract(ERT_PathTracing);
    CHECK(HasAny(path.sceneResources, ESceneResource::TLAS));
    CHECK(HasAny(path.prepasses, EViewPrepass::Visibility));
    CHECK_FALSE(HasAny(path.prepasses, EViewPrepass::CSM));
    CHECK(HasAll(path.post, EPostProcess::Upscale | EPostProcess::RayReconstruction));
    CHECK(HasAll(path.history, EHistoryChannel::Diffuse | EHistoryChannel::Specular |
                               EHistoryChannel::Albedo | EHistoryChannel::ObjectId));

    const auto& pathLite = GetRendererContract(ERT_PathTracingLite);
    CHECK(HasAny(pathLite.sceneResources, ESceneResource::TLAS));
    CHECK_FALSE(HasAny(pathLite.sceneResources, ESceneResource::SHARC));
    CHECK(HasAll(pathLite.post, EPostProcess::Upscale | EPostProcess::RayReconstruction));

    const auto& softwareTracing = GetRendererContract(ERT_SoftwareTracing);
    const auto& softwareModern = GetRendererContract(ERT_SoftwareModern);
    CHECK(HasAny(softwareTracing.post, EPostProcess::Upscale));
    CHECK(HasAny(softwareModern.post, EPostProcess::Upscale));
    CHECK_FALSE(HasAny(softwareTracing.post, EPostProcess::RayReconstruction));
    CHECK_FALSE(HasAny(softwareModern.post, EPostProcess::RayReconstruction));

    const auto& voxel = GetRendererContract(ERT_VoxelTracing);
    CHECK(voxel.prepasses == EViewPrepass::None);
    CHECK(voxel.outputs == ERenderOutput::Color);
    CHECK(voxel.history == EHistoryChannel::None);
    CHECK_FALSE(HasAny(voxel.post, EPostProcess::Temporal |
                                  EPostProcess::DebugGBuffer));

    const auto& noAmbient = GetRendererContract(ERT_SoftwareModernNoAmbient);
    // Shades finite lights through the world-space light grid, but wants none of the heavier
    // scene resources: no ambient cubes, no voxels, no acceleration structure.
    CHECK(noAmbient.sceneResources == ESceneResource::LightGrid);
    CHECK_FALSE(HasAny(noAmbient.sceneResources,
                       ESceneResource::Ambient | ESceneResource::Voxel | ESceneResource::TLAS));
    CHECK(HasAny(noAmbient.outputs, ERenderOutput::Depth | ERenderOutput::Motion |
                                    ERenderOutput::ObjectId | ERenderOutput::Normal));
    CHECK(HasAny(noAmbient.post, EPostProcess::Upscale));
    CHECK_FALSE(HasAny(noAmbient.post, EPostProcess::RayReconstruction));
    CHECK(noAmbient.history == EHistoryChannel::None);
    CHECK(noAmbient.supportsSceneOverrideWithoutPrepare);
    CHECK_FALSE(path.supportsSceneOverrideWithoutPrepare);
}

TEST_CASE("RenderView history invalidation records generation and reason", "[Unit][Rendering][History]")
{
    Vulkan::FViewDesc desc{};
    desc.renderExtent = {640, 360};
    Vulkan::RenderView view(0, desc, "history test");
    const uint64_t initialGeneration = view.State().historyGeneration;

    view.InvalidateTemporalHistory(Vulkan::EHistoryInvalidationReason::RendererChanged);

    CHECK(view.State().resetHistory);
    CHECK(view.State().historyGeneration == initialGeneration + 1);
    CHECK(view.State().historyInvalidationReason == Vulkan::EHistoryInvalidationReason::RendererChanged);
    CHECK(std::string_view(Vulkan::GetHistoryInvalidationReasonName(
              view.State().historyInvalidationReason)) == "renderer-changed");
}

TEST_CASE("RenderView manager releases banks when views are destroyed", "[Unit][Rendering][RenderView]")
{
    Vulkan::RenderViewManager manager;
    Vulkan::FViewDesc desc{};
    std::vector<Vulkan::RenderView*> views;
    for (uint32_t index = 1; index < Vulkan::FBankAllocator::kMaxConcurrentBanks; ++index)
    {
        views.push_back(manager.CreateView(desc, "bank test"));
        REQUIRE(views.back() != nullptr);
    }
    CHECK(manager.CreateView(desc, "over capacity") == nullptr);

    const uint32_t releasedBank = views[2]->RtBankBase();
    const Vulkan::FRenderViewHandle staleHandle = views[2]->Handle();
    REQUIRE(manager.DestroyView(*views[2]));
    CHECK(manager.Resolve(staleHandle) == nullptr);
    Vulkan::RenderView* replacement = manager.CreateView(desc, "replacement");
    REQUIRE(replacement != nullptr);
    CHECK(replacement->RtBankBase() == releasedBank);
    CHECK(replacement->Handle().generation != staleHandle.generation);
    CHECK(manager.Resolve(replacement->Handle()) == replacement);
}

TEST_CASE("External pass contracts reject missing renderer outputs", "[Unit][Rendering][ExternalPass]")
{
    Vulkan::FExternalPassContract pass{
        .name = "depth overlay",
        .requiredOutputs = static_cast<uint32_t>(
            Vulkan::ERenderOutput::Color | Vulkan::ERenderOutput::Depth),
    };
    const uint32_t colorOnly = static_cast<uint32_t>(Vulkan::ERenderOutput::Color);
    const uint32_t colorDepth = static_cast<uint32_t>(
        Vulkan::ERenderOutput::Color | Vulkan::ERenderOutput::Depth);
    CHECK_FALSE(Vulkan::AreExternalPassInputsAvailable(pass, colorOnly));
    CHECK(Vulkan::AreExternalPassInputsAvailable(pass, colorDepth));
}
