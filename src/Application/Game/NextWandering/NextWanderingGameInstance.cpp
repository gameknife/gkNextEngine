#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Application/Game/NextWandering/World/Atmosphere.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Options.hpp"
#include "Engine/Runtime/Config/CVarSystem.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Interface/AgentQueries.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Modules/ScadLoader/ScadModule.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <algorithm>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

using namespace NextWandering;

namespace
{
    constexpr const char* kConfigPath = "assets/configs/nextwandering/gameplay.json";

    bool IsNoCollisionModule(const std::string& name)
    {
        return name == "we_veh_transport" || name == "we_part_chassis" || name == "we_part_flint_core" ||
               name == "we_part_wheel" || name == "we_part_plume" || name == "we_part_portal_gate" ||
               name == "we_mega_engine" || name == "we_mega_engine_far" ||
               name == "we_sky_jupiter" || name == "we_sky_station";
    }
}

std::unique_ptr<NextGameInstanceBase> CreateGameInstance(Vulkan::WindowConfig& config,
                                                         Runtime::Config::Options& options, NextEngine* engine)
{
    Modules::Scad::Register();
    return std::make_unique<NextWanderingGameInstance>(config, options, engine);
}

NextWanderingGameInstance::NextWanderingGameInstance(Vulkan::WindowConfig& config,
                                                     Runtime::Config::Options& options, NextEngine* engine)
    : NextGameInstanceBase(config, options, engine)
{
    ConfigureWindow(config, options, "NextWandering", 1920, 1080, false);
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
}

void NextWanderingGameInstance::RegisterAgentQueries(Runtime::Agent::FAgentQueryRegistry& reg)
{
    reg.Add("game.mode", [this]() -> std::string { return ModeName(); });
    reg.Add("game.shotTime", [this]() { return static_cast<double>(shotClock_.ShotTime()); });
    reg.Add("game.beat", [this]() { return static_cast<int64_t>(shotClock_.CurrentBeat()); });
    reg.Add("game.paused", [this]() { return shotClock_.IsPaused(); });
    reg.Add("game.camKeyCount", [this]() { return static_cast<int64_t>(cameraRail_.KeyCount()); });
    reg.Add("game.convoyCount", [this]() { return static_cast<int64_t>(convoy_.Count()); });
    reg.Add("game.liveRebuilds", [this]() { return static_cast<int64_t>(liveWatcher_.RebuildCount()); });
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
                                                   std::vector<Assets::Model>& /*models*/,
                                                   std::vector<Assets::FMaterial>& /*materials*/,
                                                   std::vector<Assets::LightObject>& /*lights*/,
                                                   std::vector<Assets::AnimationTrack>& tracks)
{
    sceneReady_ = false;
    convoy_.Clear();
    plume_.Clear();
    cameraRail_.Clear();

    // Strip the loader's default linear campath track for our long-take path so Scene::Update
    // does not overwrite OverrideRenderCamera with its own wall-clock animation playback.
    const std::string ownedCamNode = "campath_" + config_.Shot.PathName;
    tracks.erase(
        std::remove_if(tracks.begin(), tracks.end(),
                       [&](const Assets::AnimationTrack& tr)
                       { return tr.NodeName_ == ownedCamNode || tr.AnimationName == config_.Shot.PathName; }),
        tracks.end());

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
    FAtmosphere::Apply(scene, config_.Atmosphere);

    levelIndex_ = FLevelIndex::Build(scene, config_.Shot.PathName);
    cameraRail_.SetKeys(levelIndex_.CameraKeys);
    if (cameraRail_.Duration() > 1.0f)
    {
        shotClock_.Configure(cameraRail_.Duration(), config_.Shot.BeatTimes);
    }
    convoy_.Bind(levelIndex_, config_.Vehicle.WheelRadius);
    plume_.Bind(levelIndex_.Plumes);

    convoy_.Update(shotClock_.ShotTime());
    plume_.Update(shotClock_.DecorTime());
    activeCamera_ = cameraRail_.Sample(shotClock_.ShotTime());
    scene.MarkTransformDirty();
    sceneReady_ = true;

    SPDLOG_INFO("[NextWandering] bound {} camkeys, {} transporters, {} plumes, {} winch anchors",
                cameraRail_.KeyCount(), convoy_.Count(), levelIndex_.Plumes.size(), levelIndex_.WinchAnchors.size());
    if (liveWatcher_.RebuildCount() > 0)
    {
        PushToast(fmt::format("SCAD 热重建 #{} 完成", liveWatcher_.RebuildCount()));
    }
}

void NextWanderingGameInstance::OnSceneUnloaded()
{
    sceneReady_ = false;
    convoy_.Clear();
    plume_.Clear();
    cameraRail_.Clear();
}

void NextWanderingGameInstance::OnDestroy()
{
    OnSceneUnloaded();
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

    convoy_.Update(shotClock_.ShotTime());
    plume_.Update(shotClock_.DecorTime());

    if (mode_ == EMode::FreeCam)
    {
        freeCam_.Update(dt, keyForward_, keyBack_, keyLeft_, keyRight_, keyUp_, keyDown_, keyFast_);
        activeCamera_ = freeCam_.CurrentSample();
    }
    else if (cameraRail_.HasKeys())
    {
        activeCamera_ = cameraRail_.Sample(shotClock_.ShotTime());
    }

    GetEngine().GetScene().MarkTransformDirty();
}

bool NextWanderingGameInstance::OverrideRenderCamera(Assets::Camera& outRenderCamera) const
{
    if (!sceneReady_ || (!cameraRail_.HasKeys() && mode_ == EMode::Shot))
    {
        return false;
    }
    FCameraRail::FillEngineCamera(activeCamera_, outRenderCamera);
    return true;
}

bool NextWanderingGameInstance::OnRenderUI()
{
    FHudSnapshot snap{};
    snap.ModeName = ModeName();
    snap.ShotTime = shotClock_.ShotTime();
    snap.ShotDuration = shotClock_.Duration();
    snap.Beat = shotClock_.CurrentBeat();
    snap.Paused = shotClock_.IsPaused();
    snap.Letterbox = letterboxEnabled_;
    snap.LetterboxAlpha = letterboxAlpha_;
    snap.LetterboxAspect = config_.Shot.LetterboxAspect;
    snap.ShowHud = showHud_;
    snap.LiveScad = liveWatcher_.IsLive();
    snap.LiveError = liveWatcher_.LastError();
    snap.Toast = toast_;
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
    const SDL_Keycode key = event.key.key;

    if (mode_ == EMode::FreeCam)
    {
        switch (key)
        {
        case SDLK_W: keyForward_ = down; return true;
        case SDLK_S: keyBack_ = down; return true;
        case SDLK_A: keyLeft_ = down; return true;
        case SDLK_D: keyRight_ = down; return true;
        case SDLK_E: keyUp_ = down; return true;
        case SDLK_Q: keyDown_ = down; return true;
        case SDLK_LSHIFT:
        case SDLK_RSHIFT: keyFast_ = down; return true;
        default: break;
        }
    }

    if (!down)
    {
        return false;
    }

    if (key == SDLK_F9)
    {
        if (mode_ == EMode::Shot)
        {
            freeCam_.SyncFromSample(activeCamera_);
            mode_ = EMode::FreeCam;
            PushToast("进入自由调镜相机 (F9退出 / K记录关键帧)");
        }
        else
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
    if (key == SDLK_H)
    {
        showHud_ = !showHud_;
        return true;
    }
    if (key == SDLK_SPACE && mode_ == EMode::Shot)
    {
        shotClock_.TogglePause();
        return true;
    }
    if (key == SDLK_LEFT && mode_ == EMode::Shot)
    {
        shotClock_.Step(-1.0f);
        return true;
    }
    if (key == SDLK_RIGHT && mode_ == EMode::Shot)
    {
        shotClock_.Step(1.0f);
        return true;
    }
    if (key >= SDLK_1 && key <= SDLK_9 && mode_ == EMode::Shot)
    {
        shotClock_.JumpToBeat(static_cast<int>(key - SDLK_1) + 1);
        return true;
    }
    return false;
}

bool NextWanderingGameInstance::OnMouseButton(SDL_Event& event)
{
    if (mode_ != EMode::FreeCam)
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
    if (mode_ != EMode::FreeCam || !rmbDown_)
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
    freeCam_.AddLookDelta(static_cast<float>(delta.x), static_cast<float>(delta.y));
    return true;
}

bool NextWanderingGameInstance::OnScroll(double /*xoffset*/, double yoffset)
{
    if (mode_ != EMode::FreeCam)
    {
        return false;
    }
    freeCam_.AdjustSpeed(static_cast<float>(yoffset));
    return true;
}

const char* NextWanderingGameInstance::ModeName() const
{
    return mode_ == EMode::FreeCam ? "freecam" : "shot";
}

void NextWanderingGameInstance::PushToast(std::string message, float seconds)
{
    toast_ = std::move(message);
    toastTimer_ = seconds;
}
