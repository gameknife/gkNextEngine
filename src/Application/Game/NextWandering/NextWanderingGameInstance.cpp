#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Application/Game/NextWandering/World/Atmosphere.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Config/CVarSystem.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Interface/AgentQueries.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Engine/Utilities/FileHelper.hpp"
#include "Modules/ScadLoader/ScadModule.hpp"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <SDL3/SDL.h>

std::unique_ptr<NextGameInstanceBase> CreateGameInstance(Vulkan::WindowConfig& config,
                                                         Runtime::Config::Options& options, NextEngine* engine)
{
    Modules::Scad::Register();
    return std::make_unique<NextWanderingGameInstance>(config, options, engine);
}

namespace
{
    constexpr const char* kConfigPath = "assets/configs/nextwandering/gameplay.json";

    bool IsNoCollisionModule(const std::string& name)
    {
        return name == "we_veh_transport" || name == "we_part_chassis" || name == "we_part_flint_core" ||
               name == "we_part_wheel" || name == "we_part_plume" || name == "we_mega_engine" ||
               name == "we_mega_engine_far" || name == "we_mega_bwe" || name == "we_mega_nozzle" ||
               name == "we_sky_jupiter" || name == "we_sky_station" || name == "we_sky_cloud_ring" ||
               name == "we_sky_earth_arc" || name == "we_sky_earth_sun" || name == "we_sky_station_hero" ||
               name == "we_far_ice_horizon";
    }
}

NextWanderingGameInstance::NextWanderingGameInstance(Vulkan::WindowConfig& config,
                                                     Runtime::Config::Options& options, NextEngine* engine)
    : NextGameInstanceBase(config, options, engine)
{
    config.Title = "NextWandering";
    config.Width = 1280;
    config.Height = 720;
    config.ForceSDR = false;
    config.HideTitleBar = false;
}

void NextWanderingGameInstance::ConfigureCVars(NextCVar::FCVarSystem& cvars)
{
    std::string error;
    cvars.SetDefaultFromString("r.camera.farPlane", "10000", &error);
    cvars.SetDefaultFromString("r.bloom", "true", &error);
    cvars.SetDefaultFromString("r.bloom.intensity", "0.26", &error);
    cvars.SetDefaultFromString("r.bloom.threshold", "1.05", &error);

    cvars.RegisterFloat("nw.shotTime", -1.0f, &forcedShotTime_, NextCVar::ECVarFlags::None,
                        "Lock long-take timeline to a fixed second (< 0 resumes normal clock)",
                        [this]() { shotClock_.SetForcedTime(forcedShotTime_); }, -1.0, 120.0);
    cvars.RegisterBool("nw.letterbox", true, &letterboxEnabled_, NextCVar::ECVarFlags::None,
                       "Display 2.39:1 cinema letterbox bars in Shot mode");
    cvars.RegisterBool("nw.plumeLockToShot", false, &plumeLockToShot_, NextCVar::ECVarFlags::None,
                       "Lock plasma plume pulsation clock to shotTime for deterministic captures",
                       [this]() { shotClock_.SetDecorLockToShot(plumeLockToShot_); });
    cvars.RegisterBool("nw.infiniteFuel", false, &infiniteFuel_, NextCVar::ECVarFlags::None,
                       "Disable diesel consumption while driving the 8x8 transporter");
}

void NextWanderingGameInstance::RegisterAgentQueries(Runtime::Agent::FAgentQueryRegistry& reg)
{
    reg.Add("mode", [this]() -> std::string { return ModeName(); });
    reg.Add("shotTime", [this]() { return static_cast<double>(shotClock_.ShotTime()); });
    reg.Add("beat", [this]() { return static_cast<int64_t>(shotClock_.CurrentBeat()); });
    reg.Add("paused", [this]() { return shotClock_.IsPaused(); });
    reg.Add("camKeyCount", [this]() { return static_cast<int64_t>(cameraRail_.KeyCount()); });
    reg.Add("convoyCount", [this]() { return static_cast<int64_t>(convoy_.Count()); });
    reg.Add("liveRebuilds", [this]() { return static_cast<int64_t>(liveWatcher_.RebuildCount()); });
    reg.Add("nearTransporter", [this]() { return nearTransporterIdx_ >= 0; });
    reg.Add("gearMode", [this]() -> std::string { return vehicle_.Drivetrain().GearCode(); });
    reg.Add("awd", [this]() { return vehicle_.Drivetrain().Awd; });
    reg.Add("diffLock", [this]() { return vehicle_.Drivetrain().DiffLock; });
    reg.Add("surface", [this]() -> std::string { return NextWandering::FSurfaceQuery::SurfaceCode(vehicle_.DominantSurface()); });
    reg.Add("speedKmh", [this]() { return static_cast<double>(vehicle_.SpeedKmh()); });
    reg.Add("fuel", [this]() { return static_cast<double>(vehicle_.FuelLiters()); });
    reg.Add("winchAttached", [this]() { return winch_.IsAttached(); });
    reg.Add("winchHook", [this]() -> std::string { return winch_.HookName(); });
    reg.Add("winchCandidates", [this]() { return static_cast<int64_t>(winch_.InRangeCandidates().size()); });
    reg.Add("flintIntegrity", [this]() { return static_cast<double>(flintMission_.Integrity()); });
    reg.Add("relayDelivered", [this]() { return flintMission_.Delivered(); });
    reg.Add("cameraView", [this]() -> std::string
            { return vehicleCamera_.ViewMode() == NextWandering::FVehicleCamera::EViewMode::InCab ? "cab" : "orbit"; });
    reg.Add("playerX", [this]()
            { return static_cast<double>(mode_ == EMode::Drive ? vehicle_.BodyPosition().x : suitPlayer_.Position().x); });
    reg.Add("playerZ", [this]()
            { return static_cast<double>(mode_ == EMode::Drive ? vehicle_.BodyPosition().z : suitPlayer_.Position().z); });
}

void NextWanderingGameInstance::OnInit()
{
    GOption->KeepCPUMeshData = true;
    config_.Load(kConfigPath);
    shotClock_.Configure(config_.Shot.DurationSeconds, config_.Shot.BeatTimes);
    shotClock_.SetForcedTime(forcedShotTime_);
    shotClock_.SetDecorLockToShot(plumeLockToShot_);

    std::string scene = config_.ScenePath;
    if (GOption && !GOption->SceneName.empty())
    {
        scene = GOption->SceneName;
    }
    liveWatcher_.Open(scene);
    SPDLOG_INFO("[NextWandering] loading scene '{}' (live={})", liveWatcher_.LoadPath(), liveWatcher_.IsLive());
    GetEngine().RequestLoadScene({.filename = liveWatcher_.LoadPath()});
}

void NextWanderingGameInstance::BeforeSceneRebuild(std::vector<std::shared_ptr<Assets::Node>>& nodes,
                                                   std::vector<Assets::Model>& models,
                                                   std::vector<Assets::FMaterial>& materials,
                                                   std::vector<Assets::LightObject>& /*lights*/,
                                                   std::vector<Assets::AnimationTrack>& tracks)
{
    sceneReady_ = false;
    winch_.Detach();
    vehicle_.Exit(GetEngine().GetPhysicsEngine());
    suitPlayer_.Despawn();
    convoy_.Clear();
    plume_.Clear();
    cameraRail_.Clear();
    cameraHandoff_.Cancel();
    mode_ = EMode::Shot;

    // Strip the loader's default linear campath track for our long-take path so Scene::Update
    // does not overwrite OverrideRenderCamera with its own wall-clock animation playback.
    const std::string ownedCamNode = "campath_" + config_.Shot.PathName;
    tracks.erase(
        std::remove_if(tracks.begin(), tracks.end(),
                       [&](const Assets::AnimationTrack& tr)
                       { return tr.NodeName_ == ownedCamNode || tr.AnimationName == config_.Shot.PathName; }),
        tracks.end());

    // Inject winter suit character rig & 3D winch steel cable before GPU primitive buffer sizing.
    suitPlayer_.InjectRigAssets(models, materials);
    winch_.InjectCableAsset(models, materials);

    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        if (node && IsNoCollisionModule(node->GetName()))
        {
            Assets::NodeUtils::SetRayCastVisibleRecursive(node, false);
        }
    }
}

void NextWanderingGameInstance::OnSceneLoaded()
{
    liveWatcher_.OnSceneLoaded();
    Assets::Scene& scene = GetEngine().GetScene();
    NextWandering::FAtmosphere::Apply(scene, config_.Atmosphere);

    levelIndex_ = NextWandering::FLevelIndex::Build(scene, config_.Shot.PathName);
    cameraRail_.SetKeys(levelIndex_.CameraKeys);
    if (cameraRail_.Duration() > 1.0f)
    {
        shotClock_.Configure(cameraRail_.Duration(), config_.Shot.BeatTimes);
    }
    convoy_.Bind(levelIndex_, config_.Vehicle.WheelRadius);
    plume_.Bind(levelIndex_.Plumes);
    suitPlayer_.OnSceneLoaded(scene);
    winch_.OnSceneLoaded(scene);
    winch_.BindAnchors(levelIndex_.WinchAnchors, config_.Winch);
    flintMission_.Bind(levelIndex_);
    lastStageMask_ = 0xFFFFFFFFu;

    convoy_.Update(shotClock_.ShotTime());
    plume_.Update(shotClock_.DecorTime());
    UpdateShotStageVisuals(shotClock_.ShotTime(), shotClock_.DecorTime());
    activeCamera_ = cameraRail_.Sample(shotClock_.ShotTime());
    scene.MarkTransformDirty();
    sceneReady_ = true;

    SPDLOG_INFO("[NextWandering] bound {} camkeys, {} transporters, {} plumes, {} winch anchors, {} ice bodies",
                cameraRail_.KeyCount(), convoy_.Count(), levelIndex_.Plumes.size(), levelIndex_.WinchAnchors.size(),
                levelIndex_.IceBridgeBodyIds.size());
    if (liveWatcher_.RebuildCount() > 0)
    {
        PushToast(fmt::format("SCAD 热重建 #{} 完成", liveWatcher_.RebuildCount()));
    }
}

void NextWanderingGameInstance::OnSceneUnloaded()
{
    sceneReady_ = false;
    winch_.OnSceneUnloaded();
    vehicle_.Exit(GetEngine().GetPhysicsEngine());
    suitPlayer_.OnSceneUnloaded();
    convoy_.Clear();
    plume_.Clear();
    cameraRail_.Clear();
    cameraHandoff_.Cancel();
    mode_ = EMode::Shot;
}

void NextWanderingGameInstance::OnDestroy()
{
    OnSceneUnloaded();
}

void NextWanderingGameInstance::ClearInputState()
{
    keyForward_ = false;
    keyBack_ = false;
    keyLeft_ = false;
    keyRight_ = false;
    keyUp_ = false;
    keyDown_ = false;
    keyFast_ = false;
    keySpace_ = false;
    keyWinchReel_ = false;
    jumpQueued_ = false;
    rmbDown_ = false;
    hasLastMouse_ = false;
}

void NextWanderingGameInstance::EnterFootRoam()
{
    if (!sceneReady_)
    {
        return;
    }
    ClearInputState();

    // Place the winter-suit scout safely beside the lead transporter so the player immediately sees
    // the 8x8 CN171-11 rig, frozen basin, dual routes, and towering Planetary Engine.
    glm::vec3 spawnPos(0.0f, 0.0f, 180.0f);
    float spawnYaw = 0.0f;
    if (convoy_.Count() > 0)
    {
        const NextWandering::FConvoyPose lead = convoy_.CurrentPose(0);
        const glm::vec3 rigForward = lead.Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 rigRight = lead.Rotation * glm::vec3(0.0f, 0.0f, 1.0f);
        spawnPos = lead.Position - rigRight * 6.5f - rigForward * 2.5f;
        spawnYaw = std::atan2(-rigForward.x, -rigForward.z);
    }
    else
    {
        spawnPos = activeCamera_.Position;
        spawnPos.x = std::clamp(spawnPos.x, -420.0f, 420.0f);
        spawnPos.z = std::clamp(spawnPos.z, -420.0f, 420.0f);
    }
    spawnPos.y = levelIndex_.SampleGroundHeight(spawnPos.x, spawnPos.z, spawnPos.y);

    cameraHandoff_.Begin(activeCamera_, 0.65f);
    suitPlayer_.Spawn(GetEngine().GetPhysicsEngine(), spawnPos, spawnYaw);
    mode_ = EMode::Foot;
    PushToast("镜头已定格 —— 防寒服着陆勘路，靠近运载车按 [E] 驾驶 / [Tab] 返回长镜头");
}

void NextWanderingGameInstance::TryBoardNearestTransporter()
{
    if (!sceneReady_ || mode_ != EMode::Foot)
    {
        return;
    }
    float dist = 0.0f;
    const int idx = convoy_.FindNearestTransporter(suitPlayer_.Position(), 12.0f, dist);
    if (idx < 0)
    {
        PushToast("附近没有 CN171-11 运载车（靠近车体 12 m 内按 [E]）");
        return;
    }
    const NextWandering::FTransporterNodeSet* rig = convoy_.GetTransporter(idx);
    if (!rig)
    {
        return;
    }
    const NextWandering::FConvoyPose pose = convoy_.CurrentPose(idx);
    NextPhysics* physics = GetEngine().GetPhysicsEngine();
    if (!vehicle_.Enter(physics, idx, *rig, pose, config_.Vehicle, levelIndex_.IceBridgeBodyIds))
    {
        PushToast("无法启动运载车物理底盘");
        return;
    }

    suitPlayer_.Despawn();
    ClearInputState();
    winch_.Reset();
    flintMission_.Reset();
    vehicleCamera_.Reset(vehicle_);
    cameraHandoff_.Begin(activeCamera_, 0.9f);
    mode_ = EMode::Drive;
    PushToast(fmt::format("已接管 CN171-11 ({}) —— [1-4] 分动箱 [Q] AWD [X] 差速锁 [F/V/G] 绞盘 [C] 视角", rig->Id));
}

void NextWanderingGameInstance::ExitVehicleToFoot()
{
    if (!sceneReady_ || mode_ != EMode::Drive || !vehicle_.IsActive())
    {
        return;
    }
    const glm::vec3 vehGround = vehicle_.GroundPosition();
    const glm::quat vehRot = vehicle_.BodyRotation();
    const int idx = vehicle_.TransporterIndex();

    const glm::vec3 right = vehRot * glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec3 footPos = vehGround - right * 5.2f;
    footPos.y = levelIndex_.SampleGroundHeight(footPos.x, footPos.z, vehGround.y);

    winch_.Detach();
    vehicle_.Exit(GetEngine().GetPhysicsEngine());
    // Keep the convoy transporter parked cleanly at its timeline pose when stepping out on foot.
    if (idx >= 0)
    {
        convoy_.RestoreTransporter(idx, shotClock_.ShotTime());
    }

    ClearInputState();
    cameraHandoff_.Begin(activeCamera_, 0.8f);
    suitPlayer_.Spawn(GetEngine().GetPhysicsEngine(), footPos, 0.0f);
    mode_ = EMode::Foot;
    PushToast("已下车步行勘路 —— [E] 重新上车 / [Tab] 无损返回长镜头");
}

void NextWanderingGameInstance::ReturnToShotLossless()
{
    if (!sceneReady_ || mode_ == EMode::Shot)
    {
        return;
    }
    const int detachedIdx = vehicle_.IsActive() ? vehicle_.TransporterIndex() : -1;
    winch_.Detach();
    flintMission_.Reset();
    vehicle_.Exit(GetEngine().GetPhysicsEngine());
    suitPlayer_.Despawn();

    // Losslessly snap the driven transporter and all 8 wheels back to pure f(shotTime).
    if (detachedIdx >= 0)
    {
        convoy_.RestoreTransporter(detachedIdx, shotClock_.ShotTime());
    }
    convoy_.Update(shotClock_.ShotTime(), -1);

    ClearInputState();
    cameraHandoff_.Begin(activeCamera_, 0.65f);
    mode_ = EMode::Shot;
    PushToast(fmt::format("无损回归长镜头轨道 (t={:.2f}s)", shotClock_.ShotTime()));
}

void NextWanderingGameInstance::UpdateShotStageVisuals(float shotTime, float decorTime)
{
    Assets::Scene& scene = GetEngine().GetScene();
    const bool inShot = (mode_ == EMode::Shot);

    NextWandering::FAtmosphere::ApplyForShot(scene, config_.Atmosphere, shotTime, inShot);

    // Pure f(shotTime) visibility layering across the 3 nested altitude domains:
    //   Ground / Nozzle (t < 30.6s or gameplay roam/drive): mining basin + engine + cloud ring + fiery nozzle
    //   Stratosphere / Earth Arc (30.6s <= t < 41.0s): curved planet + 65 planetary engine beams (ground hidden!)
    //   Deep Space / Hero Station (t >= 41.0s): dark planet+sun + 4-ring hero space station in pure black cosmos
    const bool showGround = !inShot || shotTime < 30.6f;
    const bool showGroundPlumes = !inShot || shotTime < 25.0f;
    const bool showCloudNozzle = !inShot || shotTime < 30.6f;
    const bool showEarthArc = inShot && shotTime >= 30.4f && shotTime < 41.0f;
    const bool showDeepSpace = inShot && shotTime >= 41.0f;

    const uint32_t stageMask = (showGround ? 1u : 0u) | (showCloudNozzle ? 2u : 0u) |
                               (showEarthArc ? 4u : 0u) | (showDeepSpace ? 8u : 0u) |
                               (showGroundPlumes ? 16u : 0u);
    if (stageMask != lastStageMask_)
    {
        lastStageMask_ = stageMask;
        for (const std::shared_ptr<Assets::Node>& gnode : levelIndex_.GroundStageNodes)
        {
            Assets::NodeUtils::SetVisible(gnode, showGround);
        }
        // Hide the ground engine's wide thick plume once inside the nozzle/cloud climb (t >= 25s)
        // so we_mega_nozzle's crisp 12-spoke interior and slender central beam are never washed out.
        if (!showGroundPlumes)
        {
            for (const NextWandering::FPlumeNode& pl : levelIndex_.Plumes)
            {
                if (pl.Node)
                {
                    Assets::NodeUtils::SetVisibleRecursive(pl.Node, false);
                }
            }
        }
        if (levelIndex_.CloudRingNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.CloudRingNode, showCloudNozzle);
        }
        if (levelIndex_.NozzleNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.NozzleNode, showCloudNozzle);
        }
        if (levelIndex_.EarthArcNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.EarthArcNode, showEarthArc);
        }
        if (levelIndex_.EarthSunNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.EarthSunNode, showDeepSpace);
        }
        if (levelIndex_.StationHeroNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.StationHeroNode, showDeepSpace);
        }
        scene.MarkDirty();
    }
    if (levelIndex_.StationHeroNode && showDeepSpace)
    {
        // Gentle centrifugal rotation around the station's axial spine (local +Z in engine space).
        const float spinRad = decorTime * glm::radians(4.2f);
        const glm::quat spin = glm::angleAxis(spinRad, glm::vec3(0.0f, 0.0f, 1.0f));
        levelIndex_.StationHeroNode->SetRotation(glm::normalize(levelIndex_.StationHeroBaseRot * spin));
        levelIndex_.StationHeroNode->RecalcTransform(true);
    }
}

void NextWanderingGameInstance::OnTick(double deltaSeconds)
{
    const float dt = static_cast<float>(std::min(deltaSeconds, 0.1));
    if (toastTimer_ > 0.0f)
    {
        toastTimer_ = std::max(0.0f, toastTimer_ - dt);
        if (toastTimer_ <= 0.0f)
        {
            toast_.clear();
        }
    }

    std::string reloadPath;
    if (liveWatcher_.Tick(dt, reloadPath))
    {
        SPDLOG_INFO("[NextWandering] live SCAD change detected; rebuilding '{}'", reloadPath);
        GetEngine().RequestLoadScene({.filename = reloadPath});
        return;
    }

    if (!sceneReady_)
    {
        return;
    }

    const bool frozen = (mode_ != EMode::Shot);
    shotClock_.Tick(dt, frozen);

    const float targetLetterbox = (mode_ == EMode::Shot && letterboxEnabled_) ? 1.0f : 0.0f;
    letterboxAlpha_ = glm::mix(letterboxAlpha_, targetLetterbox, std::min(1.0f, dt * 8.0f));

    const int detachedIdx = (mode_ == EMode::Drive && vehicle_.IsActive()) ? vehicle_.TransporterIndex() : -1;
    convoy_.Update(shotClock_.ShotTime(), detachedIdx);
    plume_.Update(shotClock_.DecorTime());
    UpdateShotStageVisuals(shotClock_.ShotTime(), shotClock_.DecorTime());

    NextWandering::FCameraSample desiredCam = activeCamera_;
    nearTransporterIdx_ = -1;
    nearTransporterDist_ = 999.0f;

    if (mode_ == EMode::FreeCam)
    {
        freeCam_.Update(dt, keyForward_, keyBack_, keyLeft_, keyRight_, keyUp_, keyDown_, keyFast_);
        desiredCam = freeCam_.CurrentSample();
    }
    else if (mode_ == EMode::Foot)
    {
        NextWandering::FFootInput footIn{};
        footIn.Forward = (keyForward_ ? 1.0f : 0.0f) - (keyBack_ ? 1.0f : 0.0f);
        footIn.Right = (keyRight_ ? 1.0f : 0.0f) - (keyLeft_ ? 1.0f : 0.0f);
        footIn.Sprint = keyFast_;
        footIn.Jump = jumpQueued_;
        jumpQueued_ = false;

        suitPlayer_.Update(dt, footIn, levelIndex_.Terrains, 460.0f);
        nearTransporterIdx_ = convoy_.FindNearestTransporter(suitPlayer_.Position(), 12.0f, nearTransporterDist_);
        desiredCam = suitPlayer_.BuildCameraSample();
    }
    else if (mode_ == EMode::Drive)
    {
        NextWandering::FDriveInput driveIn{};
        driveIn.Throttle = keyForward_ ? 1.0f : 0.0f;
        driveIn.Brake = keyBack_ ? 1.0f : 0.0f;
        driveIn.Steer = (keyRight_ ? 1.0f : 0.0f) - (keyLeft_ ? 1.0f : 0.0f);
        driveIn.Handbrake = keySpace_;

        NextPhysics* physics = GetEngine().GetPhysicsEngine();
        vehicle_.Tick(dt, physics, levelIndex_.Terrains, driveIn, infiniteFuel_);
        winch_.Tick(dt, physics, vehicle_, keyWinchReel_);

        glm::vec3 bodyVel(0.0f);
        if (physics)
        {
            if (const NextBodyID bid = vehicle_.BodyId(physics); !bid.IsInvalid())
            {
                if (const FNextPhysicsBody* body = physics->GetBody(bid))
                {
                    bodyVel = body->velocity;
                }
            }
        }
        const float fuelFrac = vehicle_.FuelLiters() / std::max(1.0f, vehicle_.FuelCapacity());
        const NextWandering::FFlintMissionTickResult missionRes =
            flintMission_.Update(dt, vehicle_.GroundPosition(), bodyVel, vehicle_.ForwardSpeedMs(), fuelFrac);
        if (missionRes.Refueling)
        {
            vehicle_.Refuel(missionRes.RefuelLiters);
        }
        if (missionRes.JustDelivered)
        {
            PushToast("火石核心已成功送达 3 号中继台！信标灯塔已点亮！", 5.0f);
        }
        else if (missionRes.TookShockDamage)
        {
            PushToast(fmt::format("警告：剧烈撞击！火石抗震完好度降至 {:.0f}%", flintMission_.Integrity()), 2.0f);
        }

        desiredCam = vehicleCamera_.Update(dt, vehicle_);
    }
    else if (cameraRail_.HasKeys())
    {
        desiredCam = cameraRail_.Sample(shotClock_.ShotTime());
    }

    activeCamera_ = cameraHandoff_.Update(dt, desiredCam);
    GetEngine().GetScene().MarkTransformDirty();
}

bool NextWanderingGameInstance::OverrideRenderCamera(Assets::Camera& outRenderCamera) const
{
    if (!sceneReady_ || (!cameraRail_.HasKeys() && mode_ == EMode::Shot))
    {
        return false;
    }
    NextWandering::FCameraRail::FillEngineCamera(activeCamera_, outRenderCamera);
    return true;
}

bool NextWanderingGameInstance::OnRenderUI()
{
    NextWandering::FHudSnapshot snap{};
    snap.ModeName = ModeName();
    snap.ShotTime = shotClock_.ShotTime();
    snap.ShotDuration = shotClock_.Duration();
    snap.Beat = shotClock_.CurrentBeat();
    snap.BeatCount = static_cast<int>(config_.Shot.BeatTimes.size());
    snap.StationTitleAlpha = (mode_ == EMode::Shot && shotClock_.ShotTime() >= 49.0f)
        ? std::clamp((shotClock_.ShotTime() - 49.0f) / 1.8f, 0.0f, 1.0f)
        : 0.0f;
    snap.Paused = shotClock_.IsPaused();
    snap.Letterbox = letterboxEnabled_;
    snap.LetterboxAlpha = letterboxAlpha_;
    snap.LetterboxAspect = config_.Shot.LetterboxAspect;
    snap.ShowHud = showHud_;
    snap.LiveScad = liveWatcher_.IsLive();
    snap.LiveError = liveWatcher_.LastError();
    snap.Toast = toast_;

    snap.NearTransporter = (mode_ == EMode::Foot && nearTransporterIdx_ >= 0);
    snap.NearTransporterDist = nearTransporterDist_;
    snap.NearBoundary = (mode_ == EMode::Foot && suitPlayer_.IsNearBoundary());

    if (mode_ == EMode::Drive && vehicle_.IsActive())
    {
        snap.Driving = true;
        snap.SpeedKmh = vehicle_.SpeedKmh();
        snap.Rpm = vehicle_.Rpm();
        snap.GearCode = vehicle_.Drivetrain().GearShortName();
        snap.Awd = vehicle_.Drivetrain().Awd;
        snap.DiffLock = vehicle_.Drivetrain().DiffLock;
        snap.Handbrake = vehicle_.HandbrakeActive();
        snap.FuelLiters = vehicle_.FuelLiters();
        snap.FuelCapacity = vehicle_.FuelCapacity();
        snap.FuelBurnLPerMin = vehicle_.FuelBurnLPerMin();
        snap.SurfaceName = NextWandering::FSurfaceQuery::ParamsFor(vehicle_.DominantSurface()).DisplayName;
        snap.CameraViewName = vehicleCamera_.ViewModeName();
        snap.WheelSlips = vehicle_.WheelSlips();
        snap.WheelSinks = vehicle_.WheelSinks();
        snap.WheelSurfaces = vehicle_.WheelSurfaces();

        snap.WinchAttached = winch_.IsAttached();
        snap.WinchReeling = winch_.IsReeling();
        snap.WinchHookName = winch_.HookName();
        snap.WinchTargetLabel = winch_.AttachedAnchorLabel();
        snap.WinchLength = winch_.CableLength();
        snap.WinchCandidates = winch_.InRangeCandidates();

        snap.FlintIntegrity = flintMission_.Integrity();
        snap.RelayDelivered = flintMission_.Delivered();
        snap.RefuelingNow = flintMission_.RefuelingNow();
        snap.DistanceToRelay = flintMission_.DistanceToRelay();
        snap.MissionElapsedSeconds = flintMission_.ElapsedDriveSeconds();
        snap.RelayMarkerWorldPos = flintMission_.RelayPadPos() + glm::vec3(0.0f, 16.0f, 0.0f);

        Assets::Camera tmpCam{};
        NextWandering::FCameraRail::FillEngineCamera(activeCamera_, tmpCam);
        snap.CameraView = tmpCam.ModelView;
        snap.CameraFovDeg = tmpCam.FieldOfView;
    }

    hud_.Draw(snap);
    return true;
}

bool NextWanderingGameInstance::OnKey(SDL_Event& event)
{
    if (event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_KEY_UP)
    {
        return false;
    }
    const bool down = event.type == SDL_EVENT_KEY_DOWN;
    const bool repeat = event.key.repeat != 0;
    const SDL_Keycode key = event.key.key;

    // Continuous movement / driving keys
    if (mode_ == EMode::FreeCam || mode_ == EMode::Foot || mode_ == EMode::Drive)
    {
        switch (key)
        {
        case SDLK_W: keyForward_ = down; return true;
        case SDLK_S: keyBack_ = down; return true;
        case SDLK_A: keyLeft_ = down; return true;
        case SDLK_D: keyRight_ = down; return true;
        case SDLK_LSHIFT:
        case SDLK_RSHIFT: keyFast_ = down; return true;
        default: break;
        }
    }
    if (mode_ == EMode::FreeCam)
    {
        if (key == SDLK_E) { keyUp_ = down; return true; }
        if (key == SDLK_Q) { keyDown_ = down; return true; }
    }
    if (mode_ == EMode::Drive && key == SDLK_SPACE)
    {
        keySpace_ = down;
        return true;
    }
    if (mode_ == EMode::Drive && key == SDLK_F)
    {
        keyWinchReel_ = down;
        if (down && !repeat && !winch_.IsAttached())
        {
            std::string status;
            winch_.TryAttach(vehicle_, &status);
            PushToast(status);
        }
        return true;
    }
    if (mode_ == EMode::Foot && key == SDLK_SPACE && down && !repeat)
    {
        jumpQueued_ = true;
        return true;
    }

    if (!down || repeat)
    {
        return false;
    }

    // Global HUD toggle
    if (key == SDLK_H)
    {
        showHud_ = !showHud_;
        return true;
    }

    // Tab: Freeze-Roam <-> Lossless Return to Shot
    if (key == SDLK_TAB)
    {
        if (mode_ == EMode::Shot)
        {
            EnterFootRoam();
        }
        else
        {
            ReturnToShotLossless();
        }
        return true;
    }

    // F9: Authoring FreeCam toggle
    if (key == SDLK_F9)
    {
        if (mode_ == EMode::Shot)
        {
            freeCam_.SyncFromSample(activeCamera_);
            mode_ = EMode::FreeCam;
            PushToast("进入自由调镜相机 (F9退出 / K记录关键帧)");
        }
        else if (mode_ == EMode::FreeCam)
        {
            mode_ = EMode::Shot;
            PushToast("返回长镜头轨道");
        }
        return true;
    }
    if (key == SDLK_K && mode_ == EMode::FreeCam)
    {
        std::string line;
        if (freeCam_.AppendKeyframeToScad(liveWatcher_.LoadPath(), config_.Shot.PathName, shotClock_.ShotTime(), line))
        {
            SPDLOG_INFO("[NextWandering] appended keyframe: {}", line);
            PushToast(fmt::format("已写入 t={:.2f}s 关键帧", shotClock_.ShotTime()));
        }
        else
        {
            PushToast("写入关键帧失败（只读场景）");
        }
        return true;
    }

    // Foot mode controls
    if (mode_ == EMode::Foot)
    {
        if (key == SDLK_E)
        {
            TryBoardNearestTransporter();
            return true;
        }
        return false;
    }

    // Drive mode SnowRunner controls
    if (mode_ == EMode::Drive)
    {
        if (key == SDLK_E)
        {
            ExitVehicleToFoot();
            return true;
        }
        if (key == SDLK_Q)
        {
            vehicle_.ToggleAwd();
            PushToast(vehicle_.Drivetrain().Awd ? "全轮驱动 AWD 已开启 (8x8)" : "全轮驱动 AWD 已关闭 (8x4)");
            return true;
        }
        if (key == SDLK_X)
        {
            std::string reason;
            vehicle_.TryToggleDiffLock(&reason);
            PushToast(reason);
            return true;
        }
        if (key == SDLK_C)
        {
            vehicleCamera_.ToggleViewMode();
            PushToast(fmt::format("切换视角: {}", vehicleCamera_.ViewModeName()));
            return true;
        }
        if (key == SDLK_V)
        {
            winch_.CycleHook(vehicle_);
            PushToast(fmt::format("切换绞盘挂点: {}", winch_.HookName()));
            return true;
        }
        if (key == SDLK_G)
        {
            if (winch_.IsAttached())
            {
                winch_.Detach();
                PushToast("绞盘已脱钩");
            }
            return true;
        }
        if (key == SDLK_1) { vehicle_.SetGear(NextWandering::EGearMode::Low); PushToast("分动箱: 低速脱困挡 [L]"); return true; }
        if (key == SDLK_2) { vehicle_.SetGear(NextWandering::EGearMode::Auto); PushToast("分动箱: 自动挡 [A]"); return true; }
        if (key == SDLK_3) { vehicle_.SetGear(NextWandering::EGearMode::High); PushToast("分动箱: 高速挡 [H]"); return true; }
        if (key == SDLK_4) { vehicle_.SetGear(NextWandering::EGearMode::Reverse); PushToast("分动箱: 倒挡 [R]"); return true; }
        if (key == SDLK_5) { vehicle_.SetGear(NextWandering::EGearMode::Neutral); PushToast("分动箱: 空挡 [N]"); return true; }
        if (key == SDLK_UP)
        {
            vehicle_.ShiftUp();
            PushToast(fmt::format("分动箱: [{}]", vehicle_.Drivetrain().GearShortName()));
            return true;
        }
        if (key == SDLK_DOWN)
        {
            vehicle_.ShiftDown();
            PushToast(fmt::format("分动箱: [{}]", vehicle_.Drivetrain().GearShortName()));
            return true;
        }
        if (key == SDLK_R)
        {
            glm::vec3 pos = vehicle_.GroundPosition();
            pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, pos.y);
            glm::vec3 fwd = vehicle_.BodyRotation() * glm::vec3(1.0f, 0.0f, 0.0f);
            fwd.y = 0.0f;
            if (glm::length(fwd) < 0.05f) fwd = glm::vec3(0.0f, 0.0f, -1.0f);
            fwd = glm::normalize(fwd);
            const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
            const glm::quat upright = glm::normalize(glm::quat_cast(glm::mat3(fwd, glm::vec3(0.0f, 1.0f, 0.0f), right)));
            vehicle_.Recover(GetEngine().GetPhysicsEngine(), pos, upright);
            PushToast("已完成原地救援扶正");
            return true;
        }
        return false;
    }

    // Shot mode playback controls
    if (mode_ == EMode::Shot)
    {
        if (key == SDLK_SPACE)
        {
            shotClock_.TogglePause();
            return true;
        }
        if (key == SDLK_LEFT)
        {
            shotClock_.Step(-1.0f);
            return true;
        }
        if (key == SDLK_RIGHT)
        {
            shotClock_.Step(1.0f);
            return true;
        }
        if (key >= SDLK_1 && key <= SDLK_9)
        {
            shotClock_.JumpToBeat(static_cast<int>(key - SDLK_1) + 1);
            return true;
        }
    }
    return false;
}

bool NextWanderingGameInstance::OnMouseButton(SDL_Event& event)
{
    if (mode_ == EMode::Shot)
    {
        return false;
    }
    if (event.button.button == SDL_BUTTON_RIGHT)
    {
        rmbDown_ = (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        hasLastMouse_ = false;
        return true;
    }
    return false;
}

bool NextWanderingGameInstance::OnCursorPosition(double xpos, double ypos)
{
    if (mode_ == EMode::Shot || !rmbDown_)
    {
        return false;
    }
    const glm::dvec2 cur(xpos, ypos);
    if (!hasLastMouse_)
    {
        lastMouse_ = cur;
        hasLastMouse_ = true;
        return true;
    }
    const glm::dvec2 delta = cur - lastMouse_;
    lastMouse_ = cur;
    if (mode_ == EMode::FreeCam)
    {
        freeCam_.AddLookDelta(static_cast<float>(delta.x), static_cast<float>(delta.y));
    }
    else if (mode_ == EMode::Foot)
    {
        suitPlayer_.AddLookDelta(static_cast<float>(delta.x), static_cast<float>(delta.y));
    }
    else if (mode_ == EMode::Drive)
    {
        vehicleCamera_.AddOrbitDelta(static_cast<float>(delta.x), static_cast<float>(delta.y));
    }
    return true;
}

bool NextWanderingGameInstance::OnScroll(double /*xoffset*/, double yoffset)
{
    if (mode_ == EMode::FreeCam)
    {
        freeCam_.AdjustSpeed(static_cast<float>(yoffset));
        return true;
    }
    if (mode_ == EMode::Foot)
    {
        suitPlayer_.AdjustZoom(static_cast<float>(yoffset));
        return true;
    }
    if (mode_ == EMode::Drive)
    {
        vehicleCamera_.AdjustZoom(static_cast<float>(yoffset));
        return true;
    }
    return false;
}

const char* NextWanderingGameInstance::ModeName() const
{
    switch (mode_)
    {
    case EMode::FreeCam: return "freecam";
    case EMode::Foot:    return "foot";
    case EMode::Drive:   return "drive";
    case EMode::Shot:
    default:             return "shot";
    }
}

void NextWanderingGameInstance::PushToast(std::string message, float seconds)
{
    toast_ = std::move(message);
    toastTimer_ = seconds;
}
