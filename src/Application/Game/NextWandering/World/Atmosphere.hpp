#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"

#include <glm/glm.hpp>

namespace Assets
{
    class Node;
    class Scene;
    struct EnvironmentSetting;
}

namespace NextWandering
{
    struct FShotSkyInputs
    {
        // Engine-space direction towards the visible deep-space sun (from the level's sun node).
        bool HasSpaceSun = false;
        glm::vec3 SpaceSunDirection{0.0f, 1.0f, 0.0f};
        // Engine-space pull axis (Earth centre -> station), along which the camera leaves the Earth.
        bool HasStationAxis = false;
        glm::vec3 StationAxis{0.0f, 0.0f, 1.0f};
        const Assets::Node* CloudDeck = nullptr;
        const Assets::Node* NozzleClouds = nullptr;
        float NozzleIgnition = 0.0f;
        glm::vec3 PlanetCenter{};
        float PlanetRadius = 0.0f;
        float CloudTime = 0.0f;
    };

    struct FHeightFog
    {
        glm::vec3 Radiance{};
        float Density = 0.0f;
        float Falloff = 0.0f;
        float BaseHeight = 0.0f;
        float StartDistance = 0.0f;
        float MaxOpacity = 0.0f;

        static FHeightFog Read(const Assets::EnvironmentSetting& env);
        void BlendInto(Assets::EnvironmentSetting& env, float targetWeight) const;
    };

    struct FExposureDirector
    {
        float MinEV = -0.55f;
        float MaxEV = 0.35f;
        float CompensationEV = 1.15f;
    };

    // Drives the long take's light as a pure function of shot time: blizzard daylight on the
    // ground, white-outs through the cloud deck and the plasma beam, a lit stratosphere over the
    // Earth's top cap, then nightfall as the sun swings behind the Earth into black deep space.
    class FAtmosphere
    {
    public:
        static void Apply(Assets::Scene& scene, const FAtmosphereConfig& config);
        static void ApplyForShot(Assets::Scene& scene, const FAtmosphereConfig& config,
                                 float shotTimeSeconds, bool spaceTransitionEnabled,
                                 const FShotSkyInputs& sky = {}, bool gameplay = false,
                                 bool cinemaGrade = true);
        static FExposureDirector ComputeExposureDirector(float shotTimeSeconds, bool spaceTransitionEnabled);
    };
}
