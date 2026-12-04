#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/GameInstance.hpp"

#include "Application/Game/NextWandering/Level/LevelIndex.hpp"
#include "Application/Game/NextWandering/Level/LiveScadWatcher.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"
#include "Application/Game/NextWandering/Shot/FreeCam.hpp"
#include "Application/Game/NextWandering/Shot/ShotClock.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"
#include "Application/Game/NextWandering/World/ConvoySystem.hpp"
#include "Application/Game/NextWandering/World/EnginePlume.hpp"

#include <string>

class NextWanderingGameInstance final : public NextGameInstanceBase
{
public:
    NextWanderingGameInstance(Vulkan::WindowConfig& config, Runtime::Config::Options& options, NextEngine* engine);
    ~NextWanderingGameInstance() override = default;

    void ConfigureCVars(NextCVar::FCVarSystem& cvars) override;
    void RegisterAgentQueries(Runtime::Agent::FAgentQueryRegistry& reg) override;
    void OnInit() override;
    void OnTick(double deltaSeconds) override;
    void OnDestroy() override;

    void BeforeSceneRebuild(std::vector<std::shared_ptr<Assets::Node>>& nodes, std::vector<Assets::Model>& models,
                            std::vector<Assets::FMaterial>& materials, std::vector<Assets::LightObject>& lights,
                            std::vector<Assets::AnimationTrack>& tracks) override;
    void OnSceneLoaded() override;
    void OnSceneUnloaded() override;

    bool OverrideRenderCamera(Assets::Camera& outRenderCamera) const override;
    bool OnRenderUI() override;

    bool OnKey(SDL_Event& event) override;
    bool OnMouseButton(SDL_Event& event) override;
    bool OnCursorPosition(double xpos, double ypos) override;
    bool OnScroll(double xoffset, double yoffset) override;

private:
    enum class EMode : uint8_t
    {
        Shot,
        FreeCam,
    };

    const char* ModeName() const;
    void PushToast(std::string message, float seconds = 2.6f);

    NextWandering::FConfig config_{};
    NextWandering::FLiveScadWatcher liveWatcher_;
    NextWandering::FLevelIndex levelIndex_{};
    NextWandering::FShotClock shotClock_;
    NextWandering::FCameraRail cameraRail_;
    NextWandering::FFreeCam freeCam_;
    NextWandering::FConvoySystem convoy_;
    NextWandering::FEnginePlume plume_;
    NextWandering::FWanderingHud hud_;

    EMode mode_ = EMode::Shot;
    NextWandering::FCameraSample activeCamera_{};
    bool sceneReady_ = false;
    bool showHud_ = true;

    // CVars
    float forcedShotTime_ = -1.0f;
    bool letterboxEnabled_ = true;
    bool plumeLockToShot_ = false;
    float letterboxAlpha_ = 1.0f;

    // FreeCam input state
    bool keyForward_ = false;
    bool keyBack_ = false;
    bool keyLeft_ = false;
    bool keyRight_ = false;
    bool keyUp_ = false;
    bool keyDown_ = false;
    bool keyFast_ = false;
    bool rmbDown_ = false;
    glm::dvec2 lastMouse_{0.0, 0.0};
    bool hasLastMouse_ = false;

    std::string toast_;
    float toastTimer_ = 0.0f;
};
