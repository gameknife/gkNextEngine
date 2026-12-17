#include <catch2/catch_all.hpp>
#include "TestCommon.hpp"
#include "Test_CPUAccelerationAccess.hpp"

#include "Engine/Assets/Acceleration/AmbientBakeCache.hpp"
#include "Engine/Assets/Acceleration/CPUAccelerationStructure.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Vulkan/Device.hpp"
#include "Engine/Vulkan/MemoryAndShader.hpp"

#include <filesystem>
#include <fstream>
#include <algorithm>
#include <functional>
#include <thread>

using namespace Assets::CPU;

namespace
{
    // A structurally valid but tiny payload: one cascade, one pool brick. Load() validates the
    // section sizes against the header, so the shapes have to be consistent even at this size.
    FAmbientBakeCachePayload MakeTinyPayload()
    {
        FAmbientBakeCachePayload payload;
        payload.cascadeCount = 1;
        payload.cascadeCapacity = 1;
        payload.voxelCountPerCascade = 64;
        payload.poolBricksPerCascade = 1;

        payload.voxels.resize(payload.voxelCountPerCascade);
        for (uint32_t i = 0; i < payload.voxelCountPerCascade; ++i)
        {
            payload.voxels[i].matId = i % 3u;
            payload.voxels[i].distanceToSolid = 0x12345678u ^ i;
        }

        payload.brickTable.assign(Assets::GPU_SCENE_AMBIENT_BRICKS_PER_CASCADE,
                                  Assets::GPU_SCENE_AMBIENT_BRICK_INVALID);
        payload.brickTable[7] = 0u;
        payload.activeBricksPerCascade.assign(1, 1u);
        payload.cascadeGrids.assign(1, glm::vec4(-24.0f, 5.5f, -24.0f, 0.25f));
        payload.cascadeWraps.assign(1, glm::ivec4(3, 1, 22, 0));

        payload.cubes.resize(static_cast<size_t>(Assets::GPU_SCENE_AMBIENT_BRICK_VOLUME));
        for (size_t i = 0; i < payload.cubes.size(); ++i)
        {
            payload.cubes[i].PosZ = static_cast<uint32_t>(i);
            payload.cubes[i].NegX = static_cast<uint32_t>(i * 7u + 1u);
        }
        return payload;
    }

    std::filesystem::path AmbientCacheDirectory()
    {
        return std::filesystem::path(GetAmbientBakeCachePath(0)).parent_path();
    }

    // A finished entry only: the writer renames from "<name>.tmp", and a test that counted the
    // temporary would read a file that is still being written.
    bool IsFinishedAmbientCacheFile(const std::filesystem::path& path)
    {
        const std::string name = path.filename().string();
        return name.rfind("ambient", 0) == 0 && path.extension() == ".gncook";
    }

    // The cache file name is derived from a key the test does not recompute, so the end-to-end test
    // watches the whole directory instead.
    size_t CountAmbientCacheFiles()
    {
        size_t count = 0;
        std::error_code errorCode;
        for (const auto& entry : std::filesystem::directory_iterator(AmbientCacheDirectory(), errorCode))
        {
            if (IsFinishedAmbientCacheFile(entry.path()))
            {
                ++count;
            }
        }
        return count;
    }

    // The end-to-end test does not recompute the engine's key, so it recovers it from the file name
    // (ambient<16 hex>.gncook) to read the payload back.
    bool FindAmbientCacheKey(uint64_t& outKey)
    {
        std::error_code errorCode;
        for (const auto& entry : std::filesystem::directory_iterator(AmbientCacheDirectory(), errorCode))
        {
            const std::string name = entry.path().filename().string();
            if (!IsFinishedAmbientCacheFile(entry.path()) || name.size() < 7 + 16)
            {
                continue;
            }
            outKey = std::stoull(name.substr(7, 16), nullptr, 16);
            return true;
        }
        return false;
    }

    void RemoveAmbientCacheFiles()
    {
        std::error_code errorCode;
        for (const auto& entry : std::filesystem::directory_iterator(AmbientCacheDirectory(), errorCode))
        {
            if (entry.path().filename().string().rfind("ambient", 0) == 0)
            {
                std::filesystem::remove(entry.path(), errorCode);
            }
        }
    }

    // Archived cvars are written back when the fixture's engine shuts down, so a test that changes
    // them would silently rewrite the developer's own renderer and GI settings.
    struct FScopedSettings
    {
        explicit FScopedSettings(NextEngine& engine)
            : engine_(engine), settings_(engine.GetUserSettings()),
              rendererType_(engine.GetUserSettings().RendererType),
              cascadeCount_(engine.GetUserSettings().AmbientCubeCascadeCount),
              bakeTargetFps_(engine.GetUserSettings().AmbientCubeBakeTargetFps),
              diskCache_(engine.GetUserSettings().AmbientCubeDiskCache),
              tickAnimation_(engine.GetUserSettings().TickAnimation),
              follow_(engine.GetUserSettings().AmbientCubeFollow),
              publishPasses_(engine.GetUserSettings().AmbientCubePublishPasses)
        {
        }

        ~FScopedSettings()
        {
            settings_.AmbientCubeCascadeCount = cascadeCount_;
            settings_.AmbientCubeBakeTargetFps = bakeTargetFps_;
            settings_.AmbientCubeDiskCache = diskCache_;
            settings_.TickAnimation = tickAnimation_;
            settings_.AmbientCubeFollow = follow_;
            settings_.AmbientCubePublishPasses = publishPasses_;
            engine_.RequestRendererType(static_cast<Vulkan::ERendererType>(rendererType_));
            settings_.RendererType = rendererType_;
        }

        NextEngine& engine_;
        Runtime::Config::UserSettings& settings_;
        int32_t rendererType_;
        int cascadeCount_;
        uint32_t bakeTargetFps_;
        bool diskCache_;
        bool tickAnimation_;
        bool follow_;
        uint32_t publishPasses_;
    };

    // The ambient cache is a cache: clearing it costs a re-bake, not data. The end-to-end test
    // needs a known-empty directory to detect the entry it produces, and clears again afterwards so
    // its one-cascade entry (which no normal run would ever hit) does not linger.
    struct FScopedEmptyAmbientCache
    {
        FScopedEmptyAmbientCache() { RemoveAmbientCacheFiles(); }
        ~FScopedEmptyAmbientCache() { RemoveAmbientCacheFiles(); }
    };

    struct FScopedCacheFile
    {
        explicit FScopedCacheFile(uint64_t key) : path(GetAmbientBakeCachePath(key)) { Remove(); }
        ~FScopedCacheFile() { Remove(); }

        void Remove() const
        {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
            std::filesystem::remove(path + ".tmp", ignored);
        }

        std::string path;
    };
}

TEST_CASE("Ambient bake cache round-trips a payload and rejects mismatches", "[Unit][AmbientBake]")
{
    constexpr uint64_t kKey = 0xA11CEB0BDEADBEEFull;
    const FScopedCacheFile cacheFile(kKey);
    const FAmbientBakeCachePayload written = MakeTinyPayload();

    REQUIRE(SaveAmbientBakeCache(kKey, written));
    REQUIRE(std::filesystem::exists(cacheFile.path));
    // The write goes through a .tmp rename, so a partial file is never left under the real key.
    CHECK_FALSE(std::filesystem::exists(cacheFile.path + ".tmp"));

    SECTION("A hit restores every section byte for byte")
    {
        FAmbientBakeCachePayload read;
        REQUIRE(LoadAmbientBakeCache(kKey, read));

        CHECK(read.cascadeCount == written.cascadeCount);
        CHECK(read.cascadeCapacity == written.cascadeCapacity);
        CHECK(read.voxelCountPerCascade == written.voxelCountPerCascade);
        CHECK(read.poolBricksPerCascade == written.poolBricksPerCascade);
        REQUIRE(read.voxels.size() == written.voxels.size());
        CHECK(std::memcmp(read.voxels.data(), written.voxels.data(),
                          written.voxels.size() * sizeof(Assets::VoxelData)) == 0);
        CHECK(read.brickTable == written.brickTable);
        CHECK(read.activeBricksPerCascade == written.activeBricksPerCascade);
        CHECK(read.cascadeGrids == written.cascadeGrids);
        CHECK(read.cascadeWraps == written.cascadeWraps);
        REQUIRE(read.cubes.size() == written.cubes.size());
        CHECK(std::memcmp(read.cubes.data(), written.cubes.data(),
                          written.cubes.size() * sizeof(Assets::AmbientCube)) == 0);
    }

    SECTION("A different key is a miss, not a wrong restore")
    {
        FAmbientBakeCachePayload read;
        CHECK_FALSE(LoadAmbientBakeCache(kKey ^ 1ull, read));
    }

    SECTION("A truncated file is a miss")
    {
        const auto size = std::filesystem::file_size(cacheFile.path);
        REQUIRE(size > 32);
        std::filesystem::resize_file(cacheFile.path, size / 2);

        FAmbientBakeCachePayload read;
        CHECK_FALSE(LoadAmbientBakeCache(kKey, read));
    }

    SECTION("A corrupt header is a miss")
    {
        std::fstream file(cacheFile.path, std::ios::binary | std::ios::in | std::ios::out);
        REQUIRE(file.is_open());
        const uint32_t garbage = 0xDEADC0DEu;
        file.write(reinterpret_cast<const char*>(&garbage), sizeof(garbage));
        file.close();

        FAmbientBakeCachePayload read;
        CHECK_FALSE(LoadAmbientBakeCache(kKey, read));
    }
}

TEST_CASE_METHOD(EngineTestFixture, "Ambient bake key tracks the scene's initial structure",
                 "[GPU][Integration][AmbientBake]")
{
    // Only GI-participating geometry is hashed, so the scene is not ready for this test until its
    // render components exist -- nodes alone can be the previous scene's.
    const auto findBakedNode = [](Assets::Scene& scene) -> Assets::Node*
    {
        for (auto* render : scene.Components<Runtime::RenderComponent>())
        {
            if (render->GetOwner() != nullptr && render->GetVisible() &&
                render->GetModelId() != static_cast<uint32_t>(-1) &&
                (render->GetRenderParticipationMask() &
                 (Runtime::RenderParticipation::giBake | Runtime::RenderParticipation::gpuAs)) != 0u)
            {
                return render->GetOwner();
            }
        }
        return nullptr;
    };

    engine_->RequestLoadScene({.filename = "assets/models/playground.glb"});
    Assets::Node* bakedNode = nullptr;
    for (int i = 0; i < 1200 && bakedNode == nullptr; ++i)
    {
        Simulate(1);
        bakedNode = findBakedNode(engine_->GetScene());
    }
    Simulate(5);

    Assets::Scene& scene = engine_->GetScene();
    REQUIRE(bakedNode != nullptr);

    FAmbientBakeKeyInputs inputs;
    inputs.baseUnit = Assets::CUBE_UNIT;
    inputs.cascadeCount = 3;
    inputs.cascadeRatio = 2.0f;
    inputs.poolBricksPerCascade = scene.AmbientPoolBricksPerCascade();

    const uint64_t baseline = ComputeAmbientBakeKey(scene, inputs);
    CHECK(baseline != 0u);
    // Same scene, same key: the key may not depend on anything transient.
    CHECK(ComputeAmbientBakeKey(scene, inputs) == baseline);

    SECTION("Grid parameters change the key")
    {
        FAmbientBakeKeyInputs other = inputs;
        other.cascadeCount = 2;
        CHECK(ComputeAmbientBakeKey(scene, other) != baseline);

        other = inputs;
        other.baseUnit = Assets::CUBE_UNIT * 2.0f;
        CHECK(ComputeAmbientBakeKey(scene, other) != baseline);

        other = inputs;
        other.hardwareBake = !inputs.hardwareBake;
        CHECK(ComputeAmbientBakeKey(scene, other) != baseline);

        // In fit-scene mode a cascade's window, not the ratio setting, decides what it holds.
        other = inputs;
        other.cascadeOrigins[1] += glm::vec3(4.0f, 0.0f, 0.0f);
        CHECK(ComputeAmbientBakeKey(scene, other) != baseline);
    }

    SECTION("Moving a node changes the key")
    {
        Assets::Node* node = bakedNode;
        const glm::vec3 original = node->Translation();
        node->SetTranslation(original + glm::vec3(0.0f, 3.0f, 0.0f));
        node->RecalcTransform(true);
        CHECK(ComputeAmbientBakeKey(scene, inputs) != baseline);

        node->SetTranslation(original);
        node->RecalcTransform(true);
        CHECK(ComputeAmbientBakeKey(scene, inputs) == baseline);
    }

    SECTION("GPU-only decoration does not change the bake key")
    {
        auto decoration = Assets::Node::CreateNode("gpu_grass", {}, glm::quat(1, 0, 0, 0), glm::vec3(1),
                                                    scene.GenerateInstanceId());
        auto render = std::make_shared<Runtime::RenderComponent>();
        render->SetModelId(bakedNode->GetComponent<Runtime::RenderComponent>()->GetModelId());
        render->SetRayCastVisible(false);
        render->SetReceiveGI(false);
        decoration->AddComponent(render);
        scene.AddNode(decoration);
        CHECK(ComputeAmbientBakeKey(scene, inputs) == baseline);
        render->SetRayCastVisible(true);
        decoration->SetTranslation(glm::vec3(3, 4, 5));
        decoration->RecalcTransform(true);
        CHECK(ComputeAmbientBakeKey(scene, inputs) == baseline);
        render->SetVisible(false);
        CHECK(ComputeAmbientBakeKey(scene, inputs) == baseline);
    }

    SECTION("Moving the sun changes the key")
    {
        Assets::EnvironmentSetting& env = scene.GetEnvSettings();
        const float originalRotation = env.SunRotation;
        env.SunRotation = originalRotation + 0.25f;
        CHECK(ComputeAmbientBakeKey(scene, inputs) != baseline);

        env.SunRotation = originalRotation;
        CHECK(ComputeAmbientBakeKey(scene, inputs) == baseline);
    }
}

// Exercise the active-list pass limit in both GPU bake kernels, including probes whose individual
// sample count is lower than their brick's CPU pass count.
TEST_CASE_METHOD(EngineTestFixture, "Ambient geometry requeue limits GPU accumulation without publishing fresh probes",
                 "[GPU][Integration][AmbientBake]")
{
    const FScopedSettings settingsGuard(*engine_);
    auto& settings = engine_->GetUserSettings();
    settings.AmbientCubeCascadeCount = 1;
    settings.AmbientCubeFollow = false;
    settings.AmbientCubeDiskCache = false;
    settings.AmbientCubeBakeTargetFps = 1;
    settings.AmbientCubePublishPasses = 4;
    settings.TickAnimation = false;
    engine_->RequestRendererType(Vulkan::ERT_SoftwareModern);

    SECTION("Hardware bake when available")
    {
        options_->ForceSoftGen = false;
    }
    SECTION("Software bake")
    {
        options_->ForceSoftGen = true;
    }

    engine_->RequestLoadScene({.filename = "assets/models/playground.glb"});
    Assets::Scene& scene = engine_->GetScene();
    FCPUAccelerationStructure& acceleration = scene.GetCPUAccelerationStructure();
    bool converged = false;
    for (uint32_t frame = 0; frame < 6000; ++frame)
    {
        Simulate(1);
        const auto stats = acceleration.GetAmbientBakeQueueStats();
        if (engine_->IsSceneReady() && stats.allocatedBricks > 0u && stats.pendingBricks == 0u)
        {
            converged = true;
            break;
        }
        std::this_thread::yield();
    }
    REQUIRE(converged);
    engine_->GetRenderer().Device().WaitIdle();

    FCPUBrickTable& table = FCPUAccelerationStructureTestAccess::BrickTable(acceleration);
    std::vector<Assets::AmbientCube> probes(FAmbientBrickCache::kProbesPerBrick);
    std::vector<uint32_t> sampled;
    uint32_t brick = 0;
    size_t cubeOffset = 0;
    for (; brick < table.brickTable.size(); ++brick)
    {
        const uint32_t slot = table.brickTable[brick];
        if (slot == Assets::GPU_SCENE_AMBIENT_BRICK_INVALID)
        {
            continue;
        }
        cubeOffset = scene.AmbientCubesByteOffset() + static_cast<size_t>(slot) * FAmbientBrickCache::kBytesPerEntry;
        const void* mapped = scene.AmbientArenaMemory().Map(cubeOffset, FAmbientBrickCache::kBytesPerEntry);
        CopyFromDeviceMemory(probes.data(), mapped, FAmbientBrickCache::kBytesPerEntry);
        scene.AmbientArenaMemory().Unmap();
        sampled.clear();
        for (uint32_t probe = 0; probe < probes.size(); ++probe)
        {
            if (((probes[probe].SkyVisibilityPXNXS0S1 >> 16u) & 0xFFu) >= 16u)
            {
                sampled.push_back(probe);
            }
        }
        if (sampled.size() >= 3u)
        {
            break;
        }
    }
    REQUIRE(sampled.size() >= 3u);
    // The same batch contains a converged probe, a fresh one and one still below the publish
    // threshold. The CPU pass limit must accelerate the first without increasing the latter two.
    const auto setSamples = [&](uint32_t probe, uint32_t count)
    {
        probes[probe].SkyVisibilityPXNXS0S1 =
            (probes[probe].SkyVisibilityPXNXS0S1 & ~0x00FF0000u) | (count << 16u);
    };
    setSamples(sampled[0], 32u);
    setSamples(sampled[1], 0u);
    setSamples(sampled[2], 2u);
    void* mapped = scene.AmbientArenaMemory().Map(cubeOffset, FAmbientBrickCache::kBytesPerEntry);
    std::memcpy(mapped, probes.data(), FAmbientBrickCache::kBytesPerEntry);
    scene.AmbientArenaMemory().Unmap();

    constexpr uint32_t publishPasses = 4u;
    table.RequeueBricks(0u, {brick}, scene.AmbientPoolBricksPerCascade(), publishPasses);
    Simulate(1);
    REQUIRE(table.bakePasses[brick] == publishPasses + 1u);
    engine_->GetRenderer().Device().WaitIdle();
    mapped = scene.AmbientArenaMemory().Map(cubeOffset, FAmbientBrickCache::kBytesPerEntry);
    CopyFromDeviceMemory(probes.data(), mapped, FAmbientBrickCache::kBytesPerEntry);
    scene.AmbientArenaMemory().Unmap();
    CHECK(((probes[sampled[0]].SkyVisibilityPXNXS0S1 >> 16u) & 0xFFu) == 5u);
    CHECK(((probes[sampled[1]].SkyVisibilityPXNXS0S1 >> 16u) & 0xFFu) == 1u);
    CHECK(((probes[sampled[2]].SkyVisibilityPXNXS0S1 >> 16u) & 0xFFu) == 3u);
}

// End to end: a cold load bakes and writes the cache, a second load of the same scene restores it
// and never starts a bake. One cascade keeps the runtime sane while still exercising every step.
TEST_CASE_METHOD(EngineTestFixture, "Ambient bake cache replaces the bake on the second load",
                 "[GPU][Integration][AmbientBake][Slow]")
{
    const FScopedEmptyAmbientCache cacheGuard;
    REQUIRE(CountAmbientCacheFiles() == 0);

    const FScopedSettings settingsGuard(*engine_);
    engine_->GetUserSettings().AmbientCubeCascadeCount = 1;
    engine_->GetUserSettings().AmbientCubeDiskCache = true;
    // The fixture ticks with a forced 1/30 s delta, so the bake's frame-time controller reads every
    // frame as "already too slow" for the default 60 FPS target and never grows past one dispatch
    // group per frame -- 442k frames to converge. A target below the forced delta lets it ramp.
    engine_->GetUserSettings().AmbientCubeBakeTargetFps = 1;
    engine_->RequestRendererType(Vulkan::ERT_SoftwareTracing);
    Simulate(5);
    REQUIRE(engine_->GetRenderer().ActiveRendererRequirements().requestAmbientCube);

    const auto waitFor = [this](const std::function<bool()>& predicate, int maxFrames)
    {
        for (int i = 0; i < maxFrames; ++i)
        {
            Simulate(1);
            if (predicate())
            {
                return true;
            }
            if (i % 500 == 499)
            {
                const Vulkan::FAmbientBakeProgress progress = engine_->GetRenderer().GetAmbientBakeProgress();
                SPDLOG_INFO("[test] frame {}: bake {} of {} groups", static_cast<uint32_t>(i + 1),
                            progress.completedDispatchGroups, progress.totalDispatchGroups);
            }
        }
        return false;
    };

    // ---- Cold: the full bake runs and its result is written out ----
    engine_->RequestLoadScene({.filename = "assets/models/playground.glb"});
    bool sawCacheSaveStage = false;
    REQUIRE(waitFor(
        [this, &sawCacheSaveStage]
        {
            sawCacheSaveStage =
                sawCacheSaveStage ||
                engine_->GetScene().GetCPUAccelerationStructure().GetProbeBakeProgress().stage ==
                    EProbeBakeStage::CacheSave;
            return CountAmbientCacheFiles() == 1;
        },
        6000));
    // The footer's bake indicator is driven by this stage: without it the seconds spent writing the
    // cache would read as "Complete" while a scene switch could still block on the write.
    CHECK(sawCacheSaveStage);

    Assets::CPU::FCPUAccelerationStructure& coldAcceleration =
        engine_->GetScene().GetCPUAccelerationStructure();
    CHECK(coldAcceleration.GetAmbientBakeQueueStats().pendingBricks == 0);

    // What landed on disk has to be the bake, not a zeroed arena: a readback at the wrong offset or
    // before the GPU finished would still produce a structurally valid file.
    uint64_t writtenKey = 0;
    REQUIRE(FindAmbientCacheKey(writtenKey));
    FAmbientBakeCachePayload storedPayload;
    REQUIRE(LoadAmbientBakeCache(writtenKey, storedPayload));
    REQUIRE(storedPayload.cascadeCount == 1);
    const size_t litCubes = static_cast<size_t>(std::count_if(
        storedPayload.cubes.begin(), storedPayload.cubes.end(),
        [](const Assets::AmbientCube& cube)
        { return (cube.PosY | cube.NegY | cube.PosX | cube.NegX | cube.PosZ | cube.NegZ |
                  cube.SunDirect | cube.SkyEmissiveDirect) != 0u; }));
    const size_t solidVoxels = static_cast<size_t>(std::count_if(
        storedPayload.voxels.begin(), storedPayload.voxels.end(),
        [](const Assets::VoxelData& voxel) { return voxel.matId != 0u; }));
    CHECK(solidVoxels > 0);
    CHECK(litCubes > storedPayload.cubes.size() / 100);

    // ---- Warm: the same scene comes back without a bake ----
    // The restore happens inside the scene commit, so no bake work may ever become visible: the
    // cold path above queued its voxel groups and reached a non-zero dirty revision well within
    // this window (the bake started ~1 s after the load).
    engine_->RequestLoadScene({.filename = "assets/models/playground.glb"});
    for (int i = 0; i < 600; ++i)
    {
        Simulate(1);
        const Assets::CPU::FCPUAccelerationStructure& warmAcceleration =
            engine_->GetScene().GetCPUAccelerationStructure();
        const FProbeBakeProgress probeProgress = warmAcceleration.GetProbeBakeProgress();
        REQUIRE(probeProgress.stage == EProbeBakeStage::Idle);
        REQUIRE(probeProgress.totalVoxelGroups == 0);
        REQUIRE(warmAcceleration.GetAmbientBakeQueueStats().pendingBricks == 0);
        REQUIRE_FALSE(engine_->GetRenderer().GetAmbientBakeProgress().active);
    }
    // A hit must not write a second entry.
    CHECK(CountAmbientCacheFiles() == 1);

    // ---- A geometry change re-voxelizes and rebakes only around it ----
    Assets::Scene& warmScene = engine_->GetScene();
    Assets::CPU::FCPUAccelerationStructure& acceleration = warmScene.GetCPUAccelerationStructure();
    // The smallest GI object in the level, so the change is local.
    Assets::Node* moved = nullptr;
    float movedSize = std::numeric_limits<float>::max();
    for (auto* render : warmScene.Components<Runtime::RenderComponent>())
    {
        if (render->GetOwner() != nullptr && render->GetVisible() && render->GetReceiveGI() &&
            render->GetModelId() != static_cast<uint32_t>(-1))
        {
            const Assets::Model& model = warmScene.Models()[render->GetModelId()];
            const float size = glm::length(model.GetLocalAABBMax() - model.GetLocalAABBMin()) *
                               glm::length(glm::vec3(render->GetOwner()->WorldTransform()[0]));
            if (size > 0.0f && size < movedSize)
            {
                movedSize = size;
                moved = render->GetOwner();
            }
        }
    }
    REQUIRE(moved != nullptr);
    const uint32_t revoxelsBefore = acceleration.GetAmbientScrollStats().dirtyRevoxelCount;
    const uint32_t allocatedBefore = acceleration.GetAmbientBakeQueueStats().allocatedBricks;
    moved->SetTranslation(moved->Translation() + glm::vec3(0.0f, 0.5f, 0.0f));
    moved->RecalcTransform(true);
    warmScene.MarkDirty();
    // The CPU snapshot is rebuilt at most every 30 frames, then the voxel job runs on workers.
    REQUIRE(waitFor([&] { return acceleration.GetAmbientScrollStats().dirtyRevoxelCount > revoxelsBefore; }, 600));
    const FAmbientBakeQueueStats requeued = acceleration.GetAmbientBakeQueueStats();
    CHECK(requeued.pendingBricks > 0u);
    // Far from everything rebakes: the rest of the level keeps its converged probes.
    CHECK(requeued.pendingBricks < allocatedBefore / 2u);
    REQUIRE(waitFor([&] { return acceleration.GetAmbientBakeQueueStats().pendingBricks == 0u; }, 6000));
    // The rebake is not a fresh full bake, so nothing new is written to the cache.
    CHECK(CountAmbientCacheFiles() == 1);
}
