#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Application/Game/NextWandering/Shot/AntarcticStages.hpp"
#include "Application/Game/NextWandering/Shot/AntarcticTake.hpp"
#include "Application/Game/NextWandering/Shot/ShotStages.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Engine/Utilities/FileHelper.hpp"

#include <cmath>
#include <filesystem>
#include <fmt/format.h>
#include <glm/gtc/quaternion.hpp>

namespace
{
    // Shortest rotation taking unit vector `a` onto unit vector `b`.
    glm::quat RotationBetween(const glm::vec3& a, const glm::vec3& b)
    {
        const float c = glm::dot(a, b);
        if (c < -0.9999f)
        {
            glm::vec3 axis = glm::cross(a, glm::vec3(1.0f, 0.0f, 0.0f));
            if (glm::length(axis) < 1.0e-3f)
            {
                axis = glm::cross(a, glm::vec3(0.0f, 0.0f, 1.0f));
            }
            return glm::angleAxis(3.14159265f, glm::normalize(axis));
        }
        const glm::vec3 axis = glm::cross(a, b);
        const float s = std::sqrt((1.0f + c) * 2.0f);
        return glm::normalize(glm::quat(s * 0.5f, axis / s));
    }
}

float NextWanderingGameInstance::EarthSwapTime() const
{
    return IsAntarcticTake() ? NextWandering::AntarcticStages::kEarthSwap : NextWandering::ShotStages::kEarthSwap;
}

void NextWanderingGameInstance::ResolveShotMusic()
{
    shotMusicPath_.clear();
    if (config_.Music.empty())
    {
        return;
    }
    const auto musicPath = Utilities::FileHelper::ResolveWritablePath(config_.Music);
    std::error_code error;
    if (std::filesystem::is_regular_file(musicPath, error))
    {
        shotMusicPath_ = musicPath.generic_string();
        SPDLOG_INFO("[NextWandering] using local long-take music '{}'", shotMusicPath_);
    }
}

void NextWanderingGameInstance::LoadTake(int index, const std::string& sceneOverride, bool startShift)
{
    if (workLive_ && !Checkpoint())
    {
        takeId_ = config_.TakeId();
        return;
    }
    workLive_ = false;
    qualityPanel_.SetOpen(GetEngine(), false);
    startShift_ = startShift;
    const bool switching = sceneReady_;
    sceneReady_ = false;
    loadingTake_ = true;
    ClearInputState();
    UpdateShotMusic(false);
    {
        // Take back the Antarctic sun-glare bloom if the take is left while it is on screen.
        auto& userSettings = GetEngine().GetUserSettings();
        userSettings.BloomIntensity = std::max(0.0f, userSettings.BloomIntensity - glareBloomAdded_);
        userSettings.BloomAnamorphicIntensity = std::max(0.0f, userSettings.BloomAnamorphicIntensity - glareStreakAdded_);
        glareBloomAdded_ = 0.0f;
        glareStreakAdded_ = 0.0f;
    }
    config_.SelectTake(index);
    takeId_ = config_.TakeId();
    takeRequested_ = false;
    LoadTakeHaul();
    shotClock_.Configure(config_.Shot.DurationSeconds, config_.Shot.BeatTimes);
    shotClock_.SetTime(0.0f);
    shotClock_.SetForcedTime(forcedShotTime_);
    shotClock_.SetDecorLockToShot(plumeLockToShot_);
    ResolveShotMusic();
    liveWatcher_.Open(sceneOverride.empty() ? config_.TakeScene(startShift) : sceneOverride);
    SPDLOG_INFO("[NextWandering] loading take '{}' ('{}', {}, live={})", takeId_, liveWatcher_.LoadPath(),
                startShift ? "shift" : "film", liveWatcher_.IsLive());
    if (switching && !startShift)
    {
        PushToast(IsAntarcticTake() ? "长镜头二：南极竖井" : "长镜头一：行星发动机");
    }
    GetEngine().RequestLoadScene({.filename = liveWatcher_.LoadPath()});
}

void NextWanderingGameInstance::UpdateAntarcticStageVisuals(float shotTime, bool inShot, bool useLocalClouds)
{
    namespace Antarctic = NextWandering::Antarctic;
    Assets::Scene& scene = GetEngine().GetScene();
    const bool showEarth = Antarctic::ShowsEarth(shotTime, inShot);
    const bool showGround = !showEarth;

    Antarctic::FSkyInputs sky{};
    sky.CloudTime = inShot ? shotTime : shotClock_.DecorTime();
    if (useLocalClouds && showGround)
    {
        sky.FaceClouds = levelIndex_.FindCloudAnchor("face");
        sky.SummitClouds = levelIndex_.FindCloudAnchor("summit");
        sky.YardMist = levelIndex_.FindCloudAnchor("yard");
        sky.ShaftMist = levelIndex_.FindCloudAnchor("shaft");
        sky.ShaftWisps = levelIndex_.FindCloudAnchor("shaft_wisps");
        sky.CloudSea = levelIndex_.FindCloudAnchor("sea");
    }
    const glm::vec3 earthCenter =
        levelIndex_.EarthArcNode ? levelIndex_.EarthArcNode->WorldTranslation() : glm::vec3(0.0f);
    if (useLocalClouds && showEarth && levelIndex_.EarthSurfaceNode)
    {
        const Assets::Node& globe = *levelIndex_.EarthSurfaceNode;
        sky.PlanetCenter = globe.WorldTranslation();
        sky.PlanetRadius = levelIndex_.EarthSurfaceRadius * glm::length(glm::vec3(globe.WorldTransform()[1]));
    }
    if (levelIndex_.SunNode && levelIndex_.EarthArcNode)
    {
        // Move the sun sphere itself, so the analytic disc the renderer draws in the light
        // direction keeps sitting on it.
        Assets::Node& sun = *levelIndex_.SunNode;
        const glm::mat4 parentWorld = sun.GetParent() ? sun.GetParent()->WorldTransform() : glm::mat4(1.0f);
        glm::vec3 sunLocal = levelIndex_.SunBaseTranslation;
        const glm::vec3 basePosition = glm::vec3(parentWorld * glm::vec4(sunLocal, 1.0f));
        const glm::vec3 fromCamera = basePosition - activeCamera_.Position;
        const float distance = glm::length(fromCamera);
        const glm::vec3 up = activeCamera_.Position - earthCenter;
        if (inShot && showEarth && distance > 1.0f && glm::length(up) > 1.0f)
        {
            const glm::vec3 dir =
                Antarctic::RaisedSunDirection(shotTime, fromCamera / distance, up, levelIndex_.EarthRadius);
            sunLocal = glm::vec3(glm::inverse(parentWorld) * glm::vec4(activeCamera_.Position + dir * distance, 1.0f));
        }
        if (glm::any(glm::greaterThan(glm::abs(sunLocal - sun.Translation()), glm::vec3(0.01f))))
        {
            sun.SetTranslation(sunLocal);
            sun.RecalcTransform(true);
        }
    }
    if (levelIndex_.SunNode)
    {
        const glm::vec3 toSun = levelIndex_.SunNode->WorldTranslation() - activeCamera_.Position;
        if (glm::length(toSun) > 1.0f)
        {
            sky.HasSpaceSun = true;
            sky.SpaceSunDirection = glm::normalize(toSun);
        }
    }
    sky.CameraPosition = activeCamera_.Position;
    sky.EarthCenter = earthCenter;
    const bool gameplay = mode_ == EMode::Foot || mode_ == EMode::Drive;
    Antarctic::ApplyAtmosphere(scene, shotTime, inShot, sky, gameplay, cinemaGrade_);
    {
        auto& userSettings = GetEngine().GetUserSettings();
        const NextWandering::FExposureDirector expDir = Antarctic::Exposure(shotTime, inShot);
        userSettings.AutoExposureMinEV = expDir.MinEV;
        userSettings.AutoExposureMaxEV = expDir.MaxEV;
        userSettings.AutoExposureCompensationEV = expDir.CompensationEV;

        // The sun pressed onto the limb (59.5-62.5 s) is a huge glare with a horizontal streak in the
        // reference. Bloom clamps and Karis-weights single bright pixels, so a brighter disc cannot
        // make it; lift the bloom itself for that window. Only the shot's own increment is added and
        // removed, so console/user bloom settings survive.
        const NextWandering::FSunGlare glare = Antarctic::SunGlare(inShot ? shotTime : -1.0f);
        userSettings.BloomIntensity = glm::clamp(userSettings.BloomIntensity - glareBloomAdded_ + glare.Bloom, 0.0f, 2.0f);
        userSettings.BloomAnamorphicIntensity =
            glm::clamp(userSettings.BloomAnamorphicIntensity - glareStreakAdded_ + glare.Streak, 0.0f, 2.0f);
        glareBloomAdded_ = glare.Bloom;
        glareStreakAdded_ = glare.Streak;
    }
    if (weatherHandoffSeconds_ > 0.0f)
    {
        const float weight =
            1.0f - glm::smoothstep(0.0f, NextWandering::ShotStages::kWeatherHandoffSeconds, weatherHandoffSeconds_);
        handoffFog_.BlendInto(scene.GetEnvSettings(), weight);
    }
    if (review_.Open())
    {
        auto& air = scene.GetEnvSettings().Atmosphere;
        air.FogDensity *= 0.28f;
        air.FogMaxOpacity *= 0.45f;
    }
    shotPlasma_ = showEarth ? Antarctic::Plasma(shotTime, earthCenter, levelIndex_.EarthRadius, earthPoleAxis_,
                                                antarcticIgniteDir_)
                            : NextWandering::FShotPlasma{};

    // Pure f(shotTime) layer visibility: the ground layer until the swap, then the Earth layer.
    // Retire the geometric limb ring once the engine array's radial plasma spikes frame the globe
    // (otherwise the hard white limb ring outlines the ignited sphere unnaturally).
    const bool showLimb = showEarth && (!inShot || shotTime < NextWandering::AntarcticStages::kLimbFadeOutEnd);
    const uint32_t stageMask =
        (showGround ? 1u : 0u) | (showEarth ? (4u | 64u | 128u) : 0u) | (showLimb ? 32u : 0u);
    if (stageMask != lastStageMask_)
    {
        // The rail cuts from the ground layer to the Earth layer here (inside the aurora veil):
        // drop the temporal history so no motion blur or TAA smear spans the jump.
        if (lastStageMask_ != 0xFFFFFFFFu && ((lastStageMask_ & 4u) != (stageMask & 4u)))
        {
            GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
        }
        lastStageMask_ = stageMask;
        for (const std::shared_ptr<Assets::Node>& node : levelIndex_.GroundStageNodes)
        {
            Assets::NodeUtils::SetVisible(node, showGround);
        }
        const std::shared_ptr<Assets::Node>* spaceLayers[] = {
            &levelIndex_.EarthArcNode, &levelIndex_.SunNode, &levelIndex_.StarsNode,
        };
        for (const std::shared_ptr<Assets::Node>* layer : spaceLayers)
        {
            if (*layer)
            {
                Assets::NodeUtils::SetVisibleRecursive(*layer, showEarth);
            }
        }
        if (levelIndex_.EarthLimbNode)
        {
            Assets::NodeUtils::SetVisibleRecursive(levelIndex_.EarthLimbNode, showLimb);
        }
        scene.MarkDirty();
    }
    if (levelIndex_.EarthLimbNode && showLimb && levelIndex_.EarthLimbNode->GetParent() == nullptr)
    {
        // Slide the flat limb ring onto the planet's tangent circle as seen from the camera and turn
        // it to face the camera (the scene authors it facing SCAD +Z, engine +Y): this take looks at
        // the limb from a few hundred kilometres up, where the ring must follow the view.
        const glm::vec3 centre = levelIndex_.EarthLimbBaseTranslation;
        const glm::vec3 toCamera = activeCamera_.Position - centre;
        const float distance = glm::length(toCamera);
        const float radius = levelIndex_.EarthRadius;
        if (distance > radius * 1.02f)
        {
            const float k = radius / distance;
            levelIndex_.EarthLimbNode->SetTranslation(centre + (toCamera / distance) * (radius * k));
            levelIndex_.EarthLimbNode->SetScale(levelIndex_.EarthLimbBaseScale * std::sqrt(1.0f - k * k));
            levelIndex_.EarthLimbNode->SetRotation(RotationBetween(glm::vec3(0.0f, 1.0f, 0.0f), toCamera / distance));
            levelIndex_.EarthLimbNode->RecalcTransform(true);
        }
    }
}
