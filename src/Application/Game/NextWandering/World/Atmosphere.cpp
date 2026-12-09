#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/Atmosphere.hpp"

#include "Application/Game/NextWandering/Shot/ShotStages.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace NextWandering
{
    namespace
    {
        float SmoothStep(float e0, float e1, float x)
        {
            const float t = std::clamp((x - e0) / std::max(1.0e-4f, e1 - e0), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        // 0 outside [in, out], 1 on the plateau, smooth ramps of `ramp` seconds on both sides.
        float Bump(float in, float out, float ramp, float x)
        {
            return SmoothStep(in, in + ramp, x) * (1.0f - SmoothStep(out - ramp, out, x));
        }

        glm::vec3 DirectionFromAngles(float rotation, float elevationRad)
        {
            const float azimuth = rotation * glm::pi<float>();
            const float h = std::cos(elevationRad);
            return glm::normalize(glm::vec3(std::sin(azimuth) * h, std::sin(elevationRad), std::cos(azimuth) * h));
        }

        void AnglesFromDirection(const glm::vec3& dir, float& rotation, float& elevationRad)
        {
            const glm::vec3 d = glm::normalize(dir);
            elevationRad = std::asin(std::clamp(d.y, -1.0f, 1.0f));
            rotation = std::atan2(d.x, d.z) / glm::pi<float>();
        }

        glm::vec3 SlerpDirection(const glm::vec3& a, const glm::vec3& b, float t)
        {
            const float cosAngle = std::clamp(glm::dot(a, b), -1.0f, 1.0f);
            const float angle = std::acos(cosAngle);
            if (angle < 1.0e-3f)
            {
                return glm::normalize(glm::mix(a, b, t));
            }
            if (angle > glm::pi<float>() - 1.0e-3f)
            {
                // Antipodal: rotate through any perpendicular axis.
                glm::vec3 axis = glm::cross(a, glm::vec3(0.0f, 1.0f, 0.0f));
                if (glm::length(axis) < 1.0e-3f)
                {
                    axis = glm::cross(a, glm::vec3(1.0f, 0.0f, 0.0f));
                }
                axis = glm::normalize(axis);
                const float phi = angle * t;
                return glm::normalize(a * std::cos(phi) + glm::cross(axis, a) * std::sin(phi));
            }
            const float s = std::sin(angle);
            return glm::normalize(a * (std::sin((1.0f - t) * angle) / s) + b * (std::sin(t * angle) / s));
        }

        void ApplyGround(Assets::EnvironmentSetting& env, const FAtmosphereConfig& config)
        {
            env.SkyIntensity = config.SkyIntensity;
            env.SkyColor = config.SkyColor;
            env.SunIntensity = config.SunIntensity;
            env.SunColor = config.SunColor;
            env.SunRotation = config.SunRotation;
            env.SunElevation = glm::radians(config.SunElevationDeg);
            env.HeightFogEnabled = config.HeightFogEnabled;
            env.Atmosphere.FogInscatteringColor = config.FogColor * config.FogRadiance;
            env.Atmosphere.FogDensity = config.FogDensity;
            env.Atmosphere.FogHeightFalloff = config.FogHeightFalloff;
            env.Atmosphere.FogBaseHeight = config.FogBaseHeight;
            env.Atmosphere.FogStartDistance = config.FogStartDistance;
            env.Atmosphere.FogMaxOpacity = config.FogMaxOpacity;
        }

        void ApplyLocalClouds(Assets::AtmosphereSetting& atmosphere, const FShotSkyInputs& sky)
        {
            atmosphere.LocalClouds = {};
            if (sky.PlanetRadius > 0.0f)
            {
                const float scale = sky.PlanetRadius / 4600.0f;
                atmosphere.LocalClouds[0] = {
                    .Center = sky.PlanetCenter,
                    .Extinction = 0.052f / scale,
                    .NoiseOffset = glm::vec3(2.7f, 8.1f, 4.4f) + sky.CloudTime * glm::vec3(0.013f, 0.0f, -0.009f),
                    .NoiseScale = 0.014f / scale,
                    .PlanetRadius = sky.PlanetRadius,
                    .BaseAltitude = 22.0f * scale,
                    .Thickness = 124.0f * scale,
                    .Coverage = 0.34f,
                };
                return;
            }
            if (sky.CloudDeck)
            {
                atmosphere.LocalClouds[0] = {
                    .Center = sky.CloudDeck->WorldTranslation() - glm::vec3(0.0f, 20.0f, 0.0f),
                    .OuterRadius = 625.0f,
                    .HalfHeight = 130.0f,
                    .InnerRadius = 125.0f,
                    .EdgeWidth = 145.0f,
                    .Extinction = 0.065f,
                    .NoiseOffset = glm::vec3(1.4f, 2.5f, 9.7f) + sky.CloudTime * glm::vec3(0.025f, 0.0f, -0.018f),
                    .NoiseScale = 0.011f,
                };
            }
            if (sky.NozzleClouds)
            {
                atmosphere.LocalClouds[1] = {
                    .Center = sky.NozzleClouds->WorldTranslation() + glm::vec3(0.0f, 105.0f, 0.0f),
                    .OuterRadius = 735.0f,
                    .HalfHeight = 102.0f,
                    .InnerRadius = 252.0f,
                    .EdgeWidth = 125.0f,
                    .Extinction = 0.057f,
                    .NoiseOffset = glm::vec3(7.5f, 3.1f, 1.6f) + sky.CloudTime * glm::vec3(-0.022f, 0.010f, 0.024f),
                    .NoiseScale = 0.019f,
                    .InnerLightRadiance = glm::mix(glm::vec3(82.0f, 31.0f, 11.0f),
                                                 glm::vec3(220.0f, 146.0f, 118.0f), sky.NozzleIgnition),
                    .InnerLightRadius = glm::mix(425.0f, 520.0f, sky.NozzleIgnition),
                };
            }
        }

        // Uniform (height-independent) fog that swallows sky and geometry alike. `radiance` is in
        // scene light units (the sky here is ~100-150), not a 0..1 colour.
        void BlendWhiteout(Assets::EnvironmentSetting& env, const glm::vec3& radiance, float density, float amount)
        {
            if (amount <= 0.0f)
            {
                return;
            }
            env.HeightFogEnabled = true;
            env.Atmosphere.FogInscatteringColor = glm::mix(env.Atmosphere.FogInscatteringColor, radiance, amount);
            env.Atmosphere.FogDensity = glm::mix(env.Atmosphere.FogDensity, density, amount);
            env.Atmosphere.FogHeightFalloff = glm::mix(env.Atmosphere.FogHeightFalloff, 0.0f, amount);
            env.Atmosphere.FogStartDistance = glm::mix(env.Atmosphere.FogStartDistance, 0.0f, amount);
            env.Atmosphere.FogMaxOpacity = glm::mix(env.Atmosphere.FogMaxOpacity, 0.985f, amount);
        }

        Assets::ColorGradingSetting LerpGrading(const Assets::ColorGradingSetting& a,
                                                const Assets::ColorGradingSetting& b, float t)
        {
            Assets::ColorGradingSetting out{};
            out.Slope = glm::mix(a.Slope, b.Slope, t);
            out.Offset = glm::mix(a.Offset, b.Offset, t);
            out.Power = glm::mix(a.Power, b.Power, t);
            out.Saturation = glm::mix(a.Saturation, b.Saturation, t);
            out.ShadowTint = glm::mix(a.ShadowTint, b.ShadowTint, t);
            out.HighlightTint = glm::mix(a.HighlightTint, b.HighlightTint, t);
            out.SplitToneStrength = glm::mix(a.SplitToneStrength, b.SplitToneStrength, t);
            out.VignetteScale = glm::mix(a.VignetteScale, b.VignetteScale, t);
            out.Enabled = a.Enabled || b.Enabled;
            return out;
        }

        Assets::ColorGradingSetting BuildCinemaGrade(float shotTimeSeconds, bool spaceTransitionEnabled)
        {
            // Stage 1: Polar heavy-industry ground look (cool steel-cyan shadows, crisp black floor,
            // slightly desaturated documentary winter palette with warm vehicle/beacon highlights).
            Assets::ColorGradingSetting ground{};
            ground.Slope = glm::vec3(0.96f, 0.99f, 1.04f);
            ground.Offset = glm::vec3(-0.002f, -0.001f, 0.000f);
            ground.Power = glm::vec3(1.05f, 1.04f, 1.02f);
            ground.Saturation = 0.90f;
            ground.ShadowTint = glm::vec3(0.86f, 0.95f, 1.08f);
            ground.HighlightTint = glm::vec3(1.06f, 1.01f, 0.94f);
            ground.SplitToneStrength = 0.28f;
            ground.VignetteScale = 1.0f;
            ground.Enabled = true;

            if (!spaceTransitionEnabled)
            {
                return ground;
            }

            // Stage 2: Cloud crossing & nozzle ignition (cold storm clouds vs fiery orange-white plasma).
            Assets::ColorGradingSetting nozzle{};
            nozzle.Slope = glm::vec3(1.02f, 0.99f, 0.98f);
            nozzle.Offset = glm::vec3(-0.003f, -0.002f, -0.001f);
            nozzle.Power = glm::vec3(1.07f, 1.06f, 1.05f);
            nozzle.Saturation = 0.96f;
            nozzle.ShadowTint = glm::vec3(0.82f, 0.92f, 1.08f);
            nozzle.HighlightTint = glm::vec3(1.12f, 1.01f, 0.88f);
            nozzle.SplitToneStrength = 0.38f;
            nozzle.VignetteScale = 1.0f;
            nozzle.Enabled = true;

            // Stage 3: Stratosphere & deep space / station (IMAX 70mm pure-black zero-lift contrast).
            Assets::ColorGradingSetting space{};
            space.Slope = glm::vec3(1.00f, 1.01f, 1.04f);
            space.Offset = glm::vec3(0.0f, 0.0f, 0.0f);
            space.Power = glm::vec3(1.04f, 1.03f, 1.01f);
            space.Saturation = 1.04f;
            space.ShadowTint = glm::vec3(0.92f, 0.96f, 1.04f);
            space.HighlightTint = glm::vec3(1.04f, 1.02f, 0.98f);
            space.SplitToneStrength = 0.16f;
            space.VignetteScale = 0.85f;
            space.Enabled = true;

            const float uNozzle = SmoothStep(24.5f, 26.5f, shotTimeSeconds);
            const float uSpace = SmoothStep(ShotStages::kEarthSwap - 0.15f, ShotStages::kEarthSwap + 1.35f, shotTimeSeconds);
            return LerpGrading(LerpGrading(ground, nozzle, uNozzle), space, uSpace);
        }
    }

    namespace AtmosphereMath
    {
        float SmoothStep(float e0, float e1, float x)
        {
            return NextWandering::SmoothStep(e0, e1, x);
        }

        float Bump(float in, float out, float ramp, float x)
        {
            return NextWandering::Bump(in, out, ramp, x);
        }

        glm::vec3 SlerpDirection(const glm::vec3& a, const glm::vec3& b, float t)
        {
            return NextWandering::SlerpDirection(a, b, t);
        }

        void SetSunDirection(Assets::EnvironmentSetting& env, const glm::vec3& towardsSun)
        {
            AnglesFromDirection(towardsSun, env.SunRotation, env.SunElevation);
        }

        void BlendWhiteout(Assets::EnvironmentSetting& env, const glm::vec3& radiance, float density, float amount)
        {
            NextWandering::BlendWhiteout(env, radiance, density, amount);
        }

        Assets::ColorGradingSetting LerpGrading(const Assets::ColorGradingSetting& a,
                                                const Assets::ColorGradingSetting& b, float t)
        {
            return NextWandering::LerpGrading(a, b, t);
        }
    }

    FHeightFog FHeightFog::Read(const Assets::EnvironmentSetting& env)
    {
        const auto& fog = env.Atmosphere;
        return {fog.FogInscatteringColor, env.HeightFogEnabled ? fog.FogDensity : 0.0f,
                fog.FogHeightFalloff, fog.FogBaseHeight, fog.FogStartDistance, fog.FogMaxOpacity};
    }

    void FHeightFog::BlendInto(Assets::EnvironmentSetting& env, float targetWeight) const
    {
        const FHeightFog target = Read(env);
        auto& fog = env.Atmosphere;
        fog.FogInscatteringColor = glm::mix(Radiance, target.Radiance, targetWeight);
        fog.FogDensity = glm::mix(Density, target.Density, targetWeight);
        fog.FogHeightFalloff = glm::mix(Falloff, target.Falloff, targetWeight);
        fog.FogBaseHeight = glm::mix(BaseHeight, target.BaseHeight, targetWeight);
        fog.FogStartDistance = glm::mix(StartDistance, target.StartDistance, targetWeight);
        fog.FogMaxOpacity = glm::mix(MaxOpacity, target.MaxOpacity, targetWeight);
        env.HeightFogEnabled = fog.FogDensity > 0.0f;
    }

    void FAtmosphere::Apply(Assets::Scene& scene, const FAtmosphereConfig& config)
    {
        ApplyForShot(scene, config, 0.0f, false);
    }

    void FAtmosphere::ApplyForShot(Assets::Scene& scene, const FAtmosphereConfig& config,
                                   float shotTimeSeconds, bool spaceTransitionEnabled,
                                   const FShotSkyInputs& sky, bool gameplay, bool cinemaGrade)
    {
        using namespace ShotStages;
        Assets::EnvironmentSetting& env = scene.GetEnvSettings();
        env.HasSky = true;
        env.HasSun = true;
        env.SkyIdx = config.SkyIdx;
        ApplyGround(env, config);
        ApplyLocalClouds(env.Atmosphere, sky);
        env.Atmosphere.FogWindTime = sky.CloudTime;
        env.Atmosphere.VolumetricMaxDistance = 420.0f;
        env.Atmosphere.VolumetricScatteringG = 0.72f;
        env.Atmosphere.GroundBlizzardStrength = spaceTransitionEnabled
            ? (1.0f - SmoothStep(18.0f, 24.5f, shotTimeSeconds)) * 0.85f
            : 0.75f;
        env.ColorGrading = cinemaGrade ? BuildCinemaGrade(shotTimeSeconds, spaceTransitionEnabled)
                                       : Assets::ColorGradingSetting{};
        if (!spaceTransitionEnabled)
        {
            if (gameplay && env.HeightFogEnabled)
            {
                auto& fog = env.Atmosphere;
                fog.FogDensity = config.GameplayFogDensity;
                fog.FogStartDistance = config.GameplayFogStartDistance;
                fog.FogMaxOpacity = 0.9f;
            }
            return;
        }
        const float t = shotTimeSeconds;

        // Cinema grade for the ground stage: the reference's snow is a grey-blue, not paper white, and its
        // shadows are much darker than the open-world sky fill gives (the trucks' shadows read blue-grey).
        // Down in the pit (10-19 s) most of the floor lies in the east rim's shadow (a 28 deg sun throws it
        // ~100 m), while the reference pit reads as bright overcast snow: give the sky fill back there.
        constexpr float kShotSunScale = 0.92f;
        const float kShotSkyScale = 0.68f + 0.32f * Bump(10.0f, 19.0f, 1.5f, t);

        // Opening blizzard: the convoy emerges from a thick white wall (headlights, dark hulls and
        // nothing else); it clears while the camera pans onto the lead truck's flank (reference 3.0 s).
        const float blizzard = 1.0f - SmoothStep(2.4f, 3.5f, t);
        BlendWhiteout(env, glm::vec3(0.80f, 0.84f, 0.90f) * config.FogRadiance * 1.15f, 0.045f, 0.8f * blizzard);

        // Haze over the industrial belt and the engine-base city (reference 19-24 s): the far
        // structures and the engine's support arms read as pale silhouettes, not hard dark walls.
        BlendWhiteout(env, config.FogColor * config.FogRadiance * 0.78f, 0.0055f,
                      0.8f * Bump(kIndustryHazeIn, kIndustryHazeOut, 1.2f, t));

        // Sky: ground overcast -> bright stratosphere blue over the Earth -> navy -> black space. The blue
        // only comes in inside the plasma white-out: above the nozzle the reference is still the grey
        // overcast with dark grey clouds, not a blue sky lighting them lilac.
        const float uStrato = SmoothStep(kPlasmaWhiteoutIn, kEarthSwap, t);
        const float uDusk = SmoothStep(31.0f, kNightfallStart, t);
        const float uSpace = SmoothStep(kNightfallStart - 0.5f, kStationVisible, t);
        const glm::vec3 stratoSky(0.22f, 0.46f, 0.92f);
        const glm::vec3 duskSky(0.03f, 0.08f, 0.24f);
        const glm::vec3 spaceSky(0.004f, 0.006f, 0.012f);
        env.SkyColor = glm::mix(glm::mix(glm::mix(config.SkyColor, stratoSky, uStrato), duskSky, uDusk), spaceSky, uSpace);
        env.SkyIntensity = glm::mix(
            glm::mix(glm::mix(config.SkyIntensity * kShotSkyScale, 90.0f, uStrato), 16.0f, uDusk), 0.14f, uSpace);

        // Sun: ground daylight -> a high sun over the Earth's top cap (switched inside the
        // white-out) -> swings behind the Earth so the planet falls into night as the camera leaves.
        const glm::vec3 groundSun = DirectionFromAngles(config.SunRotation, glm::radians(config.SunElevationDeg));
        // From the east and fairly high (engine +x, +y; SCAD +x, +z): the camera looks north over
        // the cap, so the cumulus are side-lit from screen right with their shadowed flanks on the
        // left, as in the reference, instead of front-lit flat discs.
        const glm::vec3 earthDaySun = glm::normalize(glm::vec3(0.72f, 0.66f, -0.18f));
        float stationKeyDim = 0.0f;
        const glm::vec3 spaceSun = sky.HasSpaceSun ? glm::normalize(sky.SpaceSunDirection)
                                                   : DirectionFromAngles(-0.18f, glm::radians(26.0f));
        const float uDaySwap = SmoothStep(kEarthSwap - 0.6f, kEarthSwap, t);
        const float uNight = SmoothStep(kNightfallStart, kNightfallEnd, t);
        glm::vec3 sunDir = SlerpDirection(SlerpDirection(groundSun, earthDaySun, uDaySwap), spaceSun, uNight);
        if (sky.HasStationAxis)
        {
            // The visible sun sits behind the Earth, so the station would only ever show its dark side.
            // Cinematic cheat, as in the reference: once the Earth is a speck the key light comes from
            // the departing camera's side. While the camera skims the lane right of and below the spine
            // it lights the faces turned to the camera; for the final hold it swings to the upper left
            // so the wheel's far face reads against the sun. +axis = towards the departing camera,
            // +x = screen right and `up` = screen up when looking back at the Earth.
            const glm::vec3 axis = glm::normalize(sky.StationAxis);
            const glm::vec3 right(1.0f, 0.0f, 0.0f);
            const glm::vec3 up = glm::normalize(glm::cross(axis, right));
            const glm::vec3 laneSide = 0.6f * right - 0.3f * up;
            const glm::vec3 holdSide = -0.5f * right + 0.6f * up;
            const float laneElevation = std::atan2(0.55f, glm::length(laneSide));
            const float holdElevation = std::atan2(0.6f, glm::length(holdSide));
            const float uHold = SmoothStep(kStationHoldKeyIn, kStationHoldKeyIn + 1.8f, t);
            // Sweep around the station axis. A great-circle blend of the two full directions
            // swings almost head-on to the wheel halfway through, causing a brief light flash.
            const glm::vec3 side = SlerpDirection(glm::normalize(laneSide), glm::normalize(holdSide), uHold);
            const float elevation = glm::mix(laneElevation, holdElevation, uHold);
            const glm::vec3 stationKey = axis * std::sin(elevation) + side * std::cos(elevation);
            const float uLane = SmoothStep(kStationKeyIn, kStationKeyIn + 1.5f, t);
            sunDir = SlerpDirection(sunDir, stationKey, uLane);
            // Slightly softer key on the station so the brightest white hull panels do not clip; the
            // panel mosaic (per-panel value, composite and bare-metal panels) carries the contrast now.
            stationKeyDim = uLane;
        }
        AnglesFromDirection(sunDir, env.SunRotation, env.SunElevation);
        env.SunIntensity =
            glm::mix(glm::mix(config.SunIntensity * kShotSunScale, 270.0f, uDaySwap), 250.0f, uNight) *
            (1.0f - 0.2f * stationKeyDim);
        env.SunColor = glm::mix(glm::mix(config.SunColor, glm::vec3(1.0f, 0.92f, 0.80f), uDaySwap),
                                glm::vec3(0.98f, 0.97f, 0.95f), uNight);

        // The ground haze thins out above the engine and is gone once the Earth layer is up.
        const float hazeFade = 1.0f - SmoothStep(28.0f, kEarthSwap, t);
        env.HeightFogEnabled = config.HeightFogEnabled && hazeFade > 0.02f;
        env.Atmosphere.FogDensity *= hazeFade;
        env.Atmosphere.FogMaxOpacity *= hazeFade;

        // Once the localized cloud supplies the bulk of the extinction, keep just a little
        // extra haze during the fast climb. The plasma white-out still covers the Earth swap.
        const float cloudCrossing = Bump(kCloudWhiteoutIn, kCloudWhiteoutOut, 0.7f, t);
        BlendWhiteout(env, glm::vec3(0.70f, 0.76f, 0.86f) * config.FogRadiance * 1.25f,
                      sky.CloudDeck ? 0.012f : 0.05f, cloudCrossing * (sky.CloudDeck ? 0.42f : 1.0f));
        const float swapFlash = Bump(kEarthSwap - 0.34f, kEarthSwap + 0.32f, 0.25f, t);
        BlendWhiteout(env, glm::vec3(1.05f, 1.08f, 1.15f) * config.FogRadiance * 2.1f, 0.028f,
                      (0.68f + 0.32f * swapFlash) * Bump(kPlasmaWhiteoutIn, kPlasmaWhiteoutOut, 0.65f, t));
    }

    FExposureDirector FAtmosphere::ComputeExposureDirector(float shotTimeSeconds, bool spaceTransitionEnabled)
    {
        // Ground & gameplay snowfields need positive compensation so bright snow does not meter
        // down to 18% mid-grey, while still allowing gentle lift in shadowed pit floors.
        const FExposureDirector ground{-0.55f, 0.35f, 1.15f};
        if (!spaceTransitionEnabled)
        {
            return ground;
        }

        // Nozzle ignition allows a brief ~0.3s blinding flash via SpeedToLight=3.6 before the
        // iris smoothly clamps down into the glowing plasma core.
        const FExposureDirector nozzle{-1.35f, 0.30f, 0.85f};
        // Sunlit Earth cap and deep-space / station hold: strictly cap MaxEV <= 0.12 so black
        // deep space never lifts to grey while keeping sunlit hull panels crisp.
        const FExposureDirector earthDay{-0.70f, 0.18f, 0.45f};
        const FExposureDirector deepSpace{-0.55f, 0.12f, 0.05f};

        const float uNozzle = SmoothStep(24.5f, 26.5f, shotTimeSeconds);
        const float uEarth = SmoothStep(ShotStages::kEarthSwap - 0.15f, ShotStages::kEarthSwap + 1.15f, shotTimeSeconds);
        const float uSpace = SmoothStep(ShotStages::kNightfallStart - 0.5f, ShotStages::kNightfallEnd + 0.5f, shotTimeSeconds);

        auto lerpDir = [](const FExposureDirector& a, const FExposureDirector& b, float w) -> FExposureDirector
        {
            return {
                glm::mix(a.MinEV, b.MinEV, w),
                glm::mix(a.MaxEV, b.MaxEV, w),
                glm::mix(a.CompensationEV, b.CompensationEV, w),
            };
        };
        return lerpDir(lerpDir(lerpDir(ground, nozzle, uNozzle), earthDay, uEarth), deepSpace, uSpace);
    }
}
