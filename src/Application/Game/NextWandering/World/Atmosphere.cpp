#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/Atmosphere.hpp"

#include "Engine/Assets/Core/Scene.hpp"

#include <algorithm>
#include <glm/glm.hpp>

namespace NextWandering
{
    namespace
    {
        float SmoothStep(float e0, float e1, float x)
        {
            const float t = std::clamp((x - e0) / std::max(1.0e-4f, e1 - e0), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }
    }

    void FAtmosphere::Apply(Assets::Scene& scene, const FAtmosphereConfig& config)
    {
        ApplyForShot(scene, config, 0.0f, false);
    }

    void FAtmosphere::ApplyForShot(Assets::Scene& scene, const FAtmosphereConfig& config,
                                   float shotTimeSeconds, bool spaceTransitionEnabled)
    {
        Assets::EnvironmentSetting& env = scene.GetEnvSettings();
        env.HasSky = true;
        env.HasSun = true;
        env.SkyIdx = config.SkyIdx;
        env.SunRotation = config.SunRotation;
        env.SunElevation = glm::radians(config.SunElevationDeg);

        if (!spaceTransitionEnabled || shotTimeSeconds <= 24.0f)
        {
            env.SkyIntensity = config.SkyIntensity;
            env.SkyColor = config.SkyColor;
            env.SunIntensity = config.SunIntensity;
            env.SunColor = config.SunColor;
            env.HeightFogEnabled = config.HeightFogEnabled;
            env.Atmosphere.FogInscatteringColor = config.FogColor;
            env.Atmosphere.FogDensity = config.FogDensity;
            env.Atmosphere.FogHeightFalloff = config.FogHeightFalloff;
            env.Atmosphere.FogBaseHeight = config.FogBaseHeight;
            env.Atmosphere.FogStartDistance = config.FogStartDistance;
            env.Atmosphere.FogMaxOpacity = config.FogMaxOpacity;
            return;
        }

        // Smooth climb from bright arctic blizzard (24s) -> deep cobalt stratosphere (31s) -> pitch-black space (40.5s+).
        const float uStrato = SmoothStep(24.0f, 31.8f, shotTimeSeconds);
        const float uSpace = SmoothStep(32.5f, 41.0f, shotTimeSeconds);

        const glm::vec3 stratoSky(0.03f, 0.13f, 0.40f);
        const glm::vec3 spaceSky(0.004f, 0.006f, 0.012f);
        env.SkyColor = glm::mix(glm::mix(config.SkyColor, stratoSky, uStrato), spaceSky, uSpace);
        env.SkyIntensity = glm::mix(glm::mix(config.SkyIntensity, 24.0f, uStrato), 0.14f, uSpace);

        // Keep strong crisp front-3/4 directional sunlight in space so the hero space station's
        // camera-facing metallic rings & ribs gleam sharply (azimuth = -0.18*pi hits station normal!).
        env.SunIntensity = glm::mix(config.SunIntensity, 250.0f, uSpace);
        env.SunColor = glm::mix(config.SunColor, glm::vec3(0.96f, 0.97f, 1.0f), uSpace);
        env.SunRotation = glm::mix(config.SunRotation, -0.18f, uSpace);
        env.SunElevation = glm::radians(glm::mix(config.SunElevationDeg, 26.0f, uSpace));

        const float fogFade = 1.0f - SmoothStep(24.5f, 30.4f, shotTimeSeconds);
        env.HeightFogEnabled = config.HeightFogEnabled && fogFade > 0.02f;
        env.Atmosphere.FogInscatteringColor = glm::mix(config.FogColor, glm::vec3(0.32f, 0.48f, 0.72f), uStrato);
        env.Atmosphere.FogDensity = config.FogDensity * fogFade;
        env.Atmosphere.FogHeightFalloff = config.FogHeightFalloff;
        env.Atmosphere.FogBaseHeight = config.FogBaseHeight;
        env.Atmosphere.FogStartDistance = config.FogStartDistance;
        env.Atmosphere.FogMaxOpacity = config.FogMaxOpacity * fogFade;
    }
}
