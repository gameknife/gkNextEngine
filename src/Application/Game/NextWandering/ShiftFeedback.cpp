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

void NextWanderingGameInstance::UpdateDriveAudio(float dt, bool driving)
{
    auto* audio = GetEngine().GetAudio();
    if (!audio)
    {
        return;
    }

    using Mix = NextWandering::FDriveMix;
    if (!driving || !driveAudio_)
    {
        for (size_t i = 0; i < Mix::Count; ++i)
        {
            if (driveGains_[i] > 0.0f)
            {
                audio->PauseSound(drivePaths_[i], true);
                driveGains_[i] = 0.0f;
            }
        }
        return;
    }

    if (drivePaths_[0].empty())
    {
        for (size_t i = 0; i < Mix::Count; ++i)
        {
            const auto local = fmt::format("local/nextwandering/{}.wav", Mix::names[i]);
            drivePaths_[i] = Utilities::FileHelper::IsAssetAvailable(local)
                ? local : fmt::format("assets/sounds/nextwandering/{}.wav", Mix::names[i]);
        }
        spdlog::info("NextWandering drive audio: {}", drivePaths_[0]);
    }

    Mix mix(vehicle_.Rpm(), vehicle_.Throttle(), haul_.Book().BayLoadFactor(ActiveTruck()),
            vehicle_.FuelLiters() > 0.0f || infiniteFuel_, winch_.IsReeling(), vehicle_.SpeedKmh());
    for (size_t i = 0; i < vehicle_.WheelContacts().size(); ++i)
    {
        if (vehicle_.WheelContacts()[i])
        {
            mix.AddContact(vehicle_.WheelSurfaces()[i], vehicle_.WheelSlips()[i]);
        }
    }
    for (size_t i = 0; i < Mix::Count; ++i)
    {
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
            audio->UpdateLoop(drivePaths_[i], gain, drivePitch_[i]);
        }
    }
}

void NextWanderingGameInstance::OpenReview()
{
    if (review_.Open() || !haul_.Book().ShiftComplete() || !haul_.FindSite("bridge_w") || !haul_.FindSite("ridge_obs"))
    {
        return;
    }
    if (mode_ == EMode::Drive && vehicle_.SpeedKmh() > 2.0f)
    {
        PushToast("请先停车再查看交班记录");
        return;
    }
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
        SaveWork(true);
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
    const auto* bridge = haul_.FindSite("bridge_w");
    const auto* ridge = haul_.FindSite("ridge_obs");
    // The site marker is at the north landing, 29 m beyond the centre of the deck.
    activeCamera_ = review_.Camera(bridge->Position + glm::vec3(0, 0, 29), ridge->Position);
    if (!review_.Playing())
    {
        // Place the station to the left of the report.
        activeCamera_.Rotation *= glm::angleAxis(glm::radians(-14.0f), glm::vec3(0, 1, 0));
    }
    UpdateShotStageVisuals(shotClock_.ShotTime(), dt);
    UpdateSnowfall(shotClock_.ShotTime(), dt, !playing || review_.Time <= dt);
}
