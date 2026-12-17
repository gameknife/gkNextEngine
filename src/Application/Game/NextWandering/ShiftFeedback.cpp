#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Subsystems/NextAudio.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"

#include "Engine/Utilities/FileHelper.hpp"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr const char* hoistPath = "local/nextwandering/vehicles/hoist_loop.wav";
}

void NextWanderingGameInstance::PlayMechanism(std::string_view cue, float gain)
{
    auto* audio = GetEngine().GetAudio();
    if (!audio || !driveAudio_ || !haul_.Book().Expedition()) return;
    const auto path = fmt::format("local/nextwandering/vehicles/{}.wav", cue);
    if (Utilities::FileHelper::IsAssetAvailable(path)) audio->PlaySfx(path, gain);
}

void NextWanderingGameInstance::BeginHoist(float seconds)
{
    if (!driveAudio_ || !haul_.Book().Expedition() || !Utilities::FileHelper::IsAssetAvailable(hoistPath)) return;
    PlayMechanism("hoist_start", 0.22f);
    driveSound_.Hoist = seconds;
}

void NextWanderingGameInstance::UpdateDriveAudio(float dt, bool driving)
{
    auto* audio = GetEngine().GetAudio();
    if (!audio)
    {
        return;
    }

    using Mix = NextWandering::FDriveMix;
    auto& state = driveSound_;
    const auto& setup = vehicle_.Setup();
    const char* bank = !haul_.Book().Expedition() ? "default" : setup.Scout() ? "scout" : setup.Light() ? "light" : "heavy";
    const bool switched = driving && (state.Bank != bank || state.Truck != ActiveTruck());
    if (state.Hoist > 0.f)
    {
        state.Hoist = driving && driveAudio_ && !switched ? std::max(0.f, state.Hoist - dt) : 0.f;
        if (state.Hoist > 0.f)
            audio->UpdateLoop(hoistPath, 0.125f, 0.86f + 0.16f * glm::smoothstep(0.f, 0.45f, state.Hoist));
        else
        {
            audio->PauseSound(hoistPath, true);
            if (driving && !switched)
            {
                PlayMechanism("hoist_stop", 0.20f);
                PlayMechanism("latch", 0.24f);
            }
        }
    }
    if (!driving || !driveAudio_ || switched)
    {
        const bool wasPlaying = std::any_of(driveGains_.begin(), driveGains_.end(), [](float v) { return v > 0.f; });
        for (size_t i = 0; i < Mix::Count; ++i)
        {
            if (driveGains_[i] > 0.0f)
            {
                audio->PauseSound(drivePaths_[i], true);
                driveGains_[i] = 0.0f;
            }
        }
        if (wasPlaying && state.Powered && state.Truck >= 0)
        {
            audio->PauseSound(fmt::format("local/nextwandering/vehicles/{}/start.wav", state.Bank), true);
            if (mode_ == EMode::Foot && sceneReady_) PlayMechanism(state.Bank + "/stop", 0.22f);
        }
        if (mode_ == EMode::Foot || !sceneReady_ || !driveAudio_) state.Truck = -1;
        if (!driving || !driveAudio_) return;
    }

    if (drivePaths_[0].empty() || state.Bank != bank)
    {
        for (size_t i = 0; i < Mix::Count; ++i)
        {
            const auto local = fmt::format("local/nextwandering/{}.wav", Mix::names[i]);
            drivePaths_[i] = !NextWandering::northSample && Utilities::FileHelper::IsAssetAvailable(local)
                ? local : fmt::format("assets/sounds/nextwandering/{}.wav", Mix::names[i]);
        }
        state.Bank = bank;
        if (haul_.Book().Expedition() && (setup.Scout() || setup.Light()))
        {
            for (size_t i = Mix::Idle; i <= Mix::High; ++i)
            {
                const auto path = fmt::format("local/nextwandering/vehicles/{}/{}.wav", bank, Mix::names[i]);
                if (Utilities::FileHelper::IsAssetAvailable(path)) drivePaths_[i] = path;
            }
        }
        spdlog::info("NextWandering drive audio: {} {}", bank, drivePaths_[0]);
    }

    const auto& drive = vehicle_.Drivetrain();
    const bool powered = vehicle_.FuelLiters() > 0.f || infiniteFuel_;
    const float speed = std::abs(vehicle_.SpeedKmh());
    state.BumpCooldown = std::max(0.f, state.BumpCooldown - dt);
    state.ShiftDip = std::max(0.f, state.ShiftDip - dt);
    if (haul_.Book().Expedition())
    {
        if (switched || state.Powered != powered)
        {
            audio->PauseSound(fmt::format("local/nextwandering/vehicles/{}/{}.wav", bank, powered ? "stop" : "start"), true);
            PlayMechanism(state.Bank + (powered ? "/start" : "/stop"), 0.21f);
            state.BumpCooldown = 0.8f;
            state.Braking = false;
            state.ShiftDip = 0.f;
        }
        else
        {
            if (state.Drive.Gear != drive.Gear)
            {
                PlayMechanism(setup.Scout() ? "scout/gear" : setup.Light() ? "gear" : "heavy_gear", 0.32f);
                state.ShiftDip = 0.26f;
            }
            if (state.Drive.Awd != drive.Awd) PlayMechanism("awd", 0.44f);
            if (state.Drive.DiffLock != drive.DiffLock) PlayMechanism("diff", 0.36f);
            if (state.Hand != vehicle_.HandbrakeActive())
                PlayMechanism(state.Hand ? "hand_off" : "hand_on", 0.22f);
            if (speed > 7.f && (keyBack_ || brake_ > 0.f) && vehicle_.ForwardSpeedMs() > 0.f) state.Braking = true;
            if (state.Braking && ((!keyBack_ && brake_ == 0.f) || speed < 1.f))
            {
                PlayMechanism("brake", setup.Scout() ? 0.08f : 0.21f);
                state.Braking = false;
            }
            const float shock = std::abs(vehicle_.BodyAcceleration().y);
            if (speed > 3.f && shock > 5.f && state.BumpCooldown <= 0.f)
            {
                PlayMechanism("bump", std::min(0.24f, shock * 0.019f));
                state.BumpCooldown = 0.7f;
            }
        }
    }
    state.Truck = ActiveTruck();
    state.Drive = drive;
    state.Hand = vehicle_.HandbrakeActive();
    state.Powered = powered;

    Mix mix(vehicle_.Rpm(), vehicle_.Throttle(), haul_.Book().BayLoadFactor(ActiveTruck()),
            powered, winch_.IsReeling(), vehicle_.SpeedKmh());
    for (size_t i = 0; i < vehicle_.WheelContacts().size(); ++i)
    {
        if (vehicle_.WheelContacts()[i])
        {
            mix.AddContact(vehicle_.WheelSurfaces()[i], vehicle_.WheelSlips()[i], vehicle_.Setup().Wheels());
        }
    }
    for (size_t i = 0; i < Mix::Count; ++i)
    {
        if (haul_.Book().Expedition())
        {
            if (i <= Mix::High) mix.Gain[i] *= 1.f - 1.9f * state.ShiftDip;
            if (vehicleCamera_.ViewMode() == NextWandering::FVehicleCamera::EViewMode::InCab)
                mix.Gain[i] *= i <= Mix::High ? 0.82f : 0.48f;
        }
        float& gain = driveGains_[i];
        if (gain == 0.0f && mix.Gain[i] < 0.002f)
        {
            continue;
        }
        const float blend = 1.0f - std::exp(-dt * (mix.Gain[i] > gain ? 10.0f : 6.0f));
        drivePitch_[i] = gain == 0.0f ? mix.Pitch[i] : glm::mix(drivePitch_[i], mix.Pitch[i], blend);
        gain = glm::mix(gain, mix.Gain[i], blend);
        if (gain < 0.002f && mix.Gain[i] < 0.002f)
        {
            audio->PauseSound(drivePaths_[i], true);
            gain = 0.0f;
        }
        else
        {
            audio->UpdateLoop(drivePaths_[i], NextWandering::northSample ? gain * 0.42f : gain, drivePitch_[i]);
        }
    }
}

void NextWanderingGameInstance::OpenReview()
{
    const char* start = NextWandering::northSample ? "yard" : IsAntarcticTake() ? "rim_lift" : "bridge_w";
    const char* end = NextWandering::northSample ? "mast" : IsAntarcticTake() ? "substation" : "ridge_obs";
    if (review_.Open() || !haul_.Book().ShiftComplete() || !haul_.FindSite(start) || !haul_.FindSite(end))
    {
        return;
    }
    if (mode_ == EMode::Drive && vehicle_.SpeedKmh() > 2.0f)
    {
        PushToast("请先停车再查看交班记录");
        return;
    }
    if (workLive_ && !Checkpoint()) return;
    ClearInputState();
    UpdateDriveAudio(0.0f, false);
    auto* physics = GetEngine().GetPhysicsEngine();
    resumePhysics_ = physics && !physics->IsPaused();
    if (resumePhysics_)
    {
        physics->SetPaused(true);
    }
    haul_.UpdateVisuals(GetEngine().GetScene(), physics, false, true, true, 0.0f);
    reviewReturnCamera_ = activeCamera_;
    review_.ShowReport();
    if (workLive_ && !reportSeen_)
    {
        reportSeen_ = true;
        if (!SaveWork(true))
        {
            reportSeen_ = false;
            CloseReview();
            SetBreak(EBreak::SaveError);
            return;
        }
    }
    hud_.ClearNotices();
    GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
}

void NextWanderingGameInstance::CloseReview()
{
    if (!review_.Open())
    {
        return;
    }
    if (auto* physics = GetEngine().GetPhysicsEngine(); physics && resumePhysics_)
    {
        physics->SetPaused(false);
    }
    resumePhysics_ = false;
    review_ = {};
    activeCamera_ = reviewReturnCamera_;
    ClearInputState();
    if (sceneReady_)
    {
        GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
    }
}

void NextWanderingGameInstance::TickReview(float dt)
{
    const bool playing = review_.Playing();
    review_.Advance(dt);
    if (playing && !review_.Playing())
    {
        GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
    }
    if constexpr (NextWandering::northSample)
    {
        const glm::vec3 station = haul_.FindSite("mast")->Position;
        const float t = review_.Playing() ? glm::smoothstep(0.0f, review_.duration, review_.Time) : 1.0f;
        activeCamera_.Position = station + glm::vec3(-95.0f + 123.0f * t, 6.0f + 24.0f * t,
                                                      10.0f + 32.0f * std::sin(t * 2.56f));
        const glm::vec3 target = station + glm::vec3(-54.0f * (1 - t) * (1 - t), 2 + 11 * t, -16 * t);
        const glm::vec3 delta = target - activeCamera_.Position;
        activeCamera_.Rotation = glm::quatLookAtRH(glm::normalize(delta), glm::vec3(0, 1, 0));
        activeCamera_.FovDeg = 48.0f;
        activeCamera_.FocalDistance = glm::length(delta);
    }
    else if (IsAntarcticTake())
    {
        // Follow the outside of the rim; a straight chord cuts across the open shaft.
        const auto lift = haul_.FindSite("rim_lift")->Position;
        const auto power = haul_.FindSite("substation")->Position;
        const float t = review_.Playing() ? glm::smoothstep(0.06f, 0.96f, review_.Time / review_.duration) : 1.0f;
        const float rise = std::sin(t * 3.14159265f);
        const auto point = [&](float f)
        {
            const auto p = glm::mix(lift, power, f);
            return p + glm::vec3(0, 0, 960 * f * (1 - f));
        };
        // Turn back towards the live circuit as the camera reaches the east wing.
        const float turn = glm::smoothstep(0.70f, 1.0f, t);
        activeCamera_.Position = point(t) + glm::vec3(-74 + 135 * turn, 52 + 106 * rise, 78 + 130 * rise);
        const auto target = point(std::min(1.0f, t + 0.12f * rise)) + glm::vec3(-76 * turn, 16, -15);
        const auto delta = target - activeCamera_.Position;
        activeCamera_.Rotation = glm::quatLookAtRH(glm::normalize(delta), glm::vec3(0, 1, 0));
        activeCamera_.FovDeg = 53.0f;
        activeCamera_.FocalDistance = glm::length(delta);
    }
    else
    {
        const auto* bridge = haul_.FindSite("bridge_w");
        const auto* ridge = haul_.FindSite("ridge_obs");
        activeCamera_ = review_.Camera(bridge->Position + glm::vec3(0, 0, 29), ridge->Position);
    }
    if (!review_.Playing())
    {
        // Place the station to the left of the report.
        activeCamera_.Rotation *= glm::angleAxis(glm::radians(-14.0f), glm::vec3(0, 1, 0));
    }
    UpdateShotStageVisuals(shotClock_.ShotTime(), dt);
    UpdateSnowfall(shotClock_.ShotTime(), dt, !playing || review_.Time <= dt);
}
