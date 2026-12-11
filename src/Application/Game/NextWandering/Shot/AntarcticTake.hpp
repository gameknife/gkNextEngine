#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
#include "Application/Game/NextWandering/Shot/CameraShake.hpp"
#include "Application/Game/NextWandering/World/Atmosphere.hpp"
#include "Application/Game/NextWandering/World/EnginePlume.hpp"

#include <glm/glm.hpp>

namespace Assets
{
    class Scene;
}

namespace NextWandering
{
    // The second long take's director: every function is a pure function of shot time plus the
    // positions the scene supplies, like the first take's FAtmosphere / ShotStages.
    namespace Antarctic
    {
        struct FSkyInputs
        {
            const FCloudAnchor* FaceClouds = nullptr;
            const FCloudAnchor* SummitClouds = nullptr;
            const FCloudAnchor* YardMist = nullptr;
            const FCloudAnchor* ShaftMist = nullptr;
            const FCloudAnchor* ShaftWisps = nullptr;
            const FCloudAnchor* CloudSea = nullptr;
            // Earth layer cloud shell (0 radius = none / volumetric clouds off).
            glm::vec3 PlanetCenter{0.0f};
            float PlanetRadius = 0.0f;
            // Towards the visible sun sphere from the camera (Earth layer).
            bool HasSpaceSun = false;
            glm::vec3 SpaceSunDirection{0.0f, 1.0f, 0.0f};
            // Camera position and the planet centre, for the night and the frontal fill.
            glm::vec3 CameraPosition{0.0f};
            glm::vec3 EarthCenter{0.0f};
            float CloudTime = 0.0f;
        };

        bool ShowsEarth(float shotTime, bool inShot);
        void ApplyAtmosphere(Assets::Scene& scene, float shotTime, bool inShot, const FSkyInputs& sky, bool gameplay,
                             bool cinemaGrade);
        FExposureDirector Exposure(float shotTime, bool inShot);
        // Extra bloom while the sun glare sits on the limb (59.5-62.5 s); shotTime < 0 = not in the shot.
        FSunGlare SunGlare(float shotTime);
        FCameraShakeSample Shake(float shotTime, float strength);
        // Direction to the sun from the camera for the Earth phase. `fromCentre` = camera - Earth centre
        // (not normalised), `planetRadius` in the same units: the authored azimuth is kept and the
        // elevation is pinned to the horizon dip seen from the camera, so the sun rides the limb at
        // any altitude, then sets behind it. The game moves the sun sphere along it, so the disc and
        // the light stay together.
        glm::vec3 RaisedSunDirection(float shotTime, const glm::vec3& sunDir, const glm::vec3& fromCentre,
                                     float planetRadius);
        // Shot snowfall before the altitude fade.
        float SnowTarget(float shotTime);
        // Cinema focus: distance to the memorial plaque early on, deep focus later.
        void Focus(float shotTime, float plaqueDistance, float& outFocus, float& outAperture);
        // Polar plasma field once the Earth layer is up (Field None before).
        FShotPlasma Plasma(float shotTime, const glm::vec3& earthCenter, float earthRadius, const glm::vec3& poleAxis,
                           const glm::vec3& igniteDir);
        // Motion-blur shutter scale: shorter for the needle-sharp jets.
        float ShutterScale(float shotTime);
    }
}
