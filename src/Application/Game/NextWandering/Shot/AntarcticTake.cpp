#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/AntarcticTake.hpp"

#include "Application/Game/NextWandering/Shot/AntarcticStages.hpp"
#include "Engine/Assets/Core/Scene.hpp"

#include <algorithm>
#include <cmath>

namespace NextWandering::Antarctic
{
    namespace
    {
        using namespace AtmosphereMath;
        using namespace AntarcticStages;

        // Ground light: overcast polar daylight. The sun stands ~40 degrees up in the south-east, high
        // enough to clear the ranges around the plaza, so the south faces the camera looks at are lit;
        // a strong sky term keeps the shade (dark parkas, rock) readable instead of black.
        const glm::vec3 kGroundSun = glm::normalize(glm::vec3(0.55f, 0.66f, 0.52f));
        const glm::vec3 kFogColor(0.74f, 0.80f, 0.88f);
        constexpr float kFogRadiance = 66.0f;

        float HarmonicNoise(float t, float baseFreq, float phase)
        {
            const float w0 = 6.2831853f * baseFreq;
            return 0.52f * std::sin(t * w0 + phase) +
                   0.31f * std::sin(t * w0 * 1.73205f + phase * 1.618f + 1.13f) +
                   0.17f * std::sin(t * w0 * 2.82843f + phase * 2.414f + 2.71f);
        }

        Assets::FLocalCloudLayer CylinderCloud(const FCloudAnchor& anchor, float amount, float cloudTime, const glm::vec3& seed)
        {
            Assets::FLocalCloudLayer layer{};
            layer.Center = anchor.Center;
            layer.OuterRadius = anchor.OuterRadius;
            layer.HalfHeight = anchor.HalfHeight;
            layer.InnerRadius = anchor.InnerRadius;
            layer.EdgeWidth = anchor.EdgeWidth;
            layer.Extinction = anchor.Extinction * amount;
            layer.NoiseOffset = seed + cloudTime * glm::vec3(0.021f, 0.004f, -0.016f);
            layer.NoiseScale = anchor.NoiseScale;
            return layer;
        }

        Assets::ColorGradingSetting GroundGrade()
        {
            Assets::ColorGradingSetting g{};
            g.Slope = glm::vec3(0.96f, 0.99f, 1.04f);
            g.Offset = glm::vec3(-0.002f, -0.001f, 0.0f);
            g.Power = glm::vec3(1.05f, 1.04f, 1.02f);
            g.Saturation = 0.86f;
            g.ShadowTint = glm::vec3(0.86f, 0.95f, 1.08f);
            g.HighlightTint = glm::vec3(1.05f, 1.01f, 0.95f);
            g.SplitToneStrength = 0.26f;
            g.VignetteScale = 1.0f;
            g.Enabled = true;
            return g;
        }

        Assets::ColorGradingSetting Grade(float t)
        {
            const Assets::ColorGradingSetting ground = GroundGrade();

            // Inside the shaft: steel-grey city, a little more contrast for the lights.
            Assets::ColorGradingSetting city = ground;
            city.Power = glm::vec3(1.09f, 1.08f, 1.06f);
            city.Saturation = 0.82f;
            city.HighlightTint = glm::vec3(1.08f, 1.01f, 0.92f);
            city.SplitToneStrength = 0.32f;

            Assets::ColorGradingSetting space{};
            space.Slope = glm::vec3(1.0f, 1.01f, 1.04f);
            space.Power = glm::vec3(1.04f, 1.03f, 1.01f);
            space.Saturation = 1.02f;
            space.ShadowTint = glm::vec3(0.90f, 0.97f, 1.05f);
            space.HighlightTint = glm::vec3(1.04f, 1.0f, 1.0f);
            space.SplitToneStrength = 0.18f;
            space.VignetteScale = 0.9f;
            space.Enabled = true;

            // The burning array: everything reads as cyan frost.
            Assets::ColorGradingSetting array = space;
            array.Slope = glm::vec3(0.93f, 1.0f, 1.05f);
            array.Saturation = 1.06f;
            array.ShadowTint = glm::vec3(0.84f, 0.97f, 1.08f);
            array.HighlightTint = glm::vec3(0.96f, 1.02f, 1.06f);
            array.SplitToneStrength = 0.30f;

            const float uCity = Bump(kCityDuskIn, kCityDuskOut, 2.0f, t);
            const float uSpace = SmoothStep(kEarthSwap - 0.2f, kEarthSwap + 1.0f, t);
            const float uArray = SmoothStep(kIgnitionStart, kIgnitionStart + 2.5f, t);
            return LerpGrading(LerpGrading(LerpGrading(ground, city, uCity), space, uSpace), array, uArray);
        }
    }

    bool ShowsEarth(float shotTime, bool inShot)
    {
        return inShot && shotTime >= kEarthSwap;
    }

    void ApplyAtmosphere(Assets::Scene& scene, float t, bool inShot, const FSkyInputs& sky, bool gameplay,
                         bool cinemaGrade)
    {
        Assets::EnvironmentSetting& env = scene.GetEnvSettings();
        auto& fog = env.Atmosphere;
        env.HasSky = true;
        env.HasSun = true;
        env.SkyIdx = 2;
        env.SkyColor = glm::vec3(0.72f, 0.79f, 0.88f);
        env.SkyIntensity = 240.0f;
        env.SunColor = glm::vec3(0.97f, 0.97f, 1.0f);
        env.SunIntensity = 170.0f;
        SetSunDirection(env, kGroundSun);
        env.HeightFogEnabled = true;
        fog.FogInscatteringColor = kFogColor * kFogRadiance;
        fog.FogDensity = 0.00040f;
        fog.FogHeightFalloff = 0.0011f;
        fog.FogBaseHeight = 0.0f;
        fog.FogStartDistance = 40.0f;
        fog.FogMaxOpacity = 0.72f;
        fog.FogWindTime = sky.CloudTime;
        fog.VolumetricMaxDistance = 420.0f;
        fog.VolumetricScatteringG = 0.72f;
        fog.LocalClouds = {};
        env.ColorGrading = cinemaGrade ? (inShot ? Grade(t) : GroundGrade()) : Assets::ColorGradingSetting{};

        if (!inShot)
        {
            fog.GroundBlizzardStrength = 0.7f;
            if (gameplay)
            {
                fog.FogDensity = 0.004f;
                fog.FogStartDistance = 8.0f;
                fog.FogMaxOpacity = 0.85f;
            }
            return;
        }

        fog.GroundBlizzardStrength = 0.8f * (1.0f - SmoothStep(kPlazaSnowOut, kPlazaSnowOut + 4.0f, t)) +
                                     0.5f * Bump(18.5f, 27.5f, 1.5f, t);

        if (!ShowsEarth(t, inShot))
        {
            // Opening snow haze over the plaza; it clears as the camera rises past the plaque.
            BlendWhiteout(env, kFogColor * kFogRadiance * 1.1f, 0.010f, 0.42f * (1.0f - SmoothStep(1.5f, 6.5f, t)));

            // Clouds: the peak's face and the ridge first, then the shaft mist and the cloud sea.
            if (sky.FaceClouds)
            {
                const float amount = Bump(kFaceCloudIn - 1.0f, kFaceCloudOut + 1.0f, 1.5f, t);
                if (amount > 0.0f)
                {
                    fog.LocalClouds[0] = CylinderCloud(*sky.FaceClouds, amount, sky.CloudTime, glm::vec3(1.4f, 2.5f, 9.7f));
                }
            }
            if (sky.ShaftMist && t >= kShaftMistIn - 1.5f)
            {
                fog.LocalClouds[0] = CylinderCloud(*sky.ShaftMist, SmoothStep(kShaftMistIn - 1.5f, kShaftMistIn, t),
                                                   sky.CloudTime, glm::vec3(6.1f, 0.4f, 3.3f));
            }
            if (sky.SummitClouds)
            {
                const float amount = Bump(kSummitCloudIn - 1.0f, kSummitCloudOut + 1.0f, 1.5f, t);
                if (amount > 0.0f)
                {
                    fog.LocalClouds[1] = CylinderCloud(*sky.SummitClouds, amount, sky.CloudTime, glm::vec3(7.5f, 3.1f, 1.6f));
                }
            }
            if (sky.CloudSea && t >= kCloudSeaIn - 1.5f)
            {
                fog.LocalClouds[1] = CylinderCloud(*sky.CloudSea, SmoothStep(kCloudSeaIn - 1.5f, kCloudSeaIn, t),
                                                   sky.CloudTime * 4.0f, glm::vec3(2.7f, 8.1f, 4.4f));
            }

            // Inside the shaft the sky is a disc far above: darker, the city lights carry the frame.
            const float dusk = Bump(kCityDuskIn, kCityDuskOut, 2.0f, t);
            env.SkyIntensity *= 1.0f - 0.25f * dusk;
            env.SunIntensity *= 1.0f - 0.30f * dusk;

            // The haze thins as the camera climbs out of the atmosphere.
            const float thin = SmoothStep(52.0f, 56.0f, t);
            fog.FogDensity *= 1.0f - 0.85f * thin;
            fog.FogMaxOpacity *= 1.0f - 0.6f * thin;
            env.SkyColor = glm::mix(env.SkyColor, glm::vec3(0.30f, 0.46f, 0.78f), thin);
        }
        else
        {
            env.SkyColor = glm::vec3(0.004f, 0.006f, 0.012f);
            env.SkyIntensity = 0.14f;
            env.HeightFogEnabled = false;
            fog.FogDensity = 0.0f;
            fog.GroundBlizzardStrength = 0.0f;
            if (sky.PlanetRadius > 0.0f)
            {
                // The globe is 1:1000 and the camera flies 110-500 m (km) above it, so the deck is
                // Earth's own: a few km up and ~10 km thick, with storm cells tens of km across.
                const float kmPerUnit = 6371.0f / sky.PlanetRadius;
                Assets::FLocalCloudLayer shell{};
                shell.Center = sky.PlanetCenter;
                shell.Extinction = 0.45f * kmPerUnit;
                shell.NoiseOffset = glm::vec3(5.2f, 1.9f, 7.4f) + sky.CloudTime * glm::vec3(0.06f, 0.0f, -0.04f);
                shell.NoiseScale = 0.6f * kmPerUnit;
                shell.PlanetRadius = sky.PlanetRadius;
                shell.BaseAltitude = 3.0f / kmPerUnit;
                shell.Thickness = 16.0f / kmPerUnit;
                shell.Coverage = 0.52f;
                fog.LocalClouds[0] = shell;
            }

            // Sun: behind the limb at first (towards the visible sun sphere), then it sets and the
            // ground below falls into night; the burning array finally lights the frost from the front.
            const glm::vec3 sunDir = sky.HasSpaceSun ? glm::normalize(sky.SpaceSunDirection)
                                                     : glm::normalize(glm::vec3(-0.6f, 0.3f, -0.7f));
            glm::vec3 below = sky.EarthCenter - sky.CameraPosition;
            below = glm::length(below) > 1.0f ? glm::normalize(below) : glm::vec3(0.0f, -1.0f, 0.0f);
            // The sun sphere already follows RaisedSunDirection (sunrise lift and sunset included).
            const float uSunset = SmoothStep(kSunsetStart, kSunsetEnd, t);
            glm::vec3 dir = sunDir;
            float intensity = 265.0f * (1.0f - 0.9f * uSunset) * (1.0f - SmoothStep(65.5f, 67.3f, t));
            glm::vec3 colour(1.0f, 0.95f, 0.88f);
            const float uFill = SmoothStep(kFrontFillIn, kFrontFillFull, t);
            if (uFill > 0.0f)
            {
                dir = -below;
                intensity = 150.0f * uFill;
                colour = glm::vec3(0.55f, 0.85f, 1.0f);
            }
            SetSunDirection(env, dir);
            env.SunIntensity = intensity;
            env.SunColor = colour;
        }

        // The pink aurora veil the layers swap in (reference 56.5-58.5 s).
        const float veil = Bump(kAuroraVeilIn, kAuroraVeilOut, 0.55f, t);
        BlendWhiteout(env, glm::vec3(1.0f, 0.68f, 0.86f) * kFogRadiance * 1.9f, 0.03f,
                      veil * (0.32f + 0.6f * Bump(kEarthSwap - 0.3f, kEarthSwap + 0.3f, 0.2f, t)));
    }

    FExposureDirector Exposure(float t, bool inShot)
    {
        const FExposureDirector ground{-0.55f, 0.35f, 1.10f};
        if (!inShot)
        {
            return ground;
        }
        const FExposureDirector city{-0.80f, 0.55f, 0.85f};
        const FExposureDirector earthDay{-0.80f, 0.20f, 0.40f};
        const FExposureDirector night{-0.40f, 0.10f, -0.10f};
        const FExposureDirector array{-1.20f, 0.10f, 0.05f};
        auto lerpDir = [](const FExposureDirector& a, const FExposureDirector& b, float w) -> FExposureDirector
        {
            return {glm::mix(a.MinEV, b.MinEV, w), glm::mix(a.MaxEV, b.MaxEV, w),
                    glm::mix(a.CompensationEV, b.CompensationEV, w)};
        };
        // Looking straight down on sunlit snow during the climb: pull the ground's +1.1 EV lift back.
        const FExposureDirector climb{-0.55f, 0.35f, 0.15f};
        FExposureDirector out = lerpDir(ground, city, Bump(kCityDuskIn, kCityDuskOut, 2.0f, t));
        out = lerpDir(out, climb, SmoothStep(kCityDuskOut - 2.5f, kCityDuskOut, t));
        out = lerpDir(out, earthDay, SmoothStep(kEarthSwap - 0.2f, kEarthSwap + 1.0f, t));
        out = lerpDir(out, night, SmoothStep(kSunsetStart, kSunsetEnd + 0.5f, t));
        return lerpDir(out, array, SmoothStep(kIgnitionStart, kIgnitionStart + 1.5f, t));
    }

    glm::vec3 RaisedSunDirection(float t, const glm::vec3& sunDir, const glm::vec3& up)
    {
        // The reference keeps the polar cloud deck in daylight right after the swap, then brings
        // the sun down onto the limb (61-62 s) and behind it: start it high above the camera's
        // horizon, let it sink to a few degrees above its authored place, then set it.
        const float lift = glm::radians(glm::mix(30.0f, 5.0f, SmoothStep(kEarthSwap + 1.1f, kSunsetStart, t)));
        const float sunToUp = std::acos(std::clamp(glm::dot(sunDir, up), -1.0f, 1.0f));
        const glm::vec3 raised = sunToUp > 1e-3f ? SlerpDirection(sunDir, up, std::min(1.0f, lift / sunToUp)) : sunDir;
        return SlerpDirection(raised, -up, SmoothStep(kSunsetStart, kSunsetEnd, t));
    }

    FCameraShakeSample Shake(float t, float strength)
    {
        FCameraShakeSample out{};
        if (strength <= 0.0f || t >= kEarthSwap)
        {
            return out;
        }
        glm::vec3 euler(0.0f);
        // Wind on the peak's face and over the summit ridge.
        const float wind = Bump(14.0f, 27.5f, 1.5f, t);
        euler.x += 0.11f * wind * HarmonicNoise(t, 3.1f, 0.6f);
        euler.y += 0.08f * wind * HarmonicNoise(t, 2.6f, 2.4f);
        euler.z += 0.13f * wind * HarmonicNoise(t, 3.7f, 4.1f);
        // The excavator's boom sweeping past (reference ~30 s).
        const float digger = Bump(29.2f, 32.2f, 0.8f, t);
        euler.x += 0.15f * digger * HarmonicNoise(t, 2.2f, 1.7f);
        euler.z += 0.12f * digger * HarmonicNoise(t, 2.8f, 5.1f);
        // The climb through the cloud sea.
        const float climb = Bump(52.5f, kEarthSwap, 1.0f, t);
        euler.x += 0.10f * climb * HarmonicNoise(t, 4.4f, 0.2f);
        euler.y += 0.07f * climb * HarmonicNoise(t, 3.9f, 3.0f);
        out.EulerDeg = euler * strength;
        return out;
    }

    float SnowTarget(float t)
    {
        return 0.85f * (1.0f - SmoothStep(kPlazaSnowOut - 1.5f, kPlazaSnowOut + 2.0f, t)) +
               0.45f * Bump(18.5f, 27.5f, 1.5f, t);
    }

    void Focus(float t, float plaqueDistance, float& outFocus, float& outAperture)
    {
        const float uFly = SmoothStep(5.5f, 8.5f, t);
        const float uFar = SmoothStep(10.0f, 14.0f, t);
        outFocus = glm::mix(glm::mix(plaqueDistance, 140.0f, uFly), 3000.0f, uFar);
        outAperture = glm::mix(glm::mix(0.11f, 0.03f, uFly), 0.0f, uFar);
    }

    FShotPlasma Plasma(float t, const glm::vec3& earthCenter, float earthRadius, const glm::vec3& poleAxis,
                       const glm::vec3& igniteDir)
    {
        FShotPlasma plasma{};
        if (t < kEarthSwap || earthRadius <= 0.0f)
        {
            return plasma;
        }
        plasma.Field = EPlasmaField::Polar;
        plasma.Origin = earthCenter;
        plasma.PlanetRadius = earthRadius;
        plasma.Time = t;
        plasma.Axis = poleAxis;
        plasma.Aurora = 3.0f * SmoothStep(kEarthSwap - 0.3f, kEarthSwap + 1.2f, t) *
                        (1.0f - SmoothStep(kAuroraOut - 2.0f, kAuroraOut, t));
        plasma.IgniteDir = igniteDir;
        plasma.IgniteStart = kIgnitionStart;
        plasma.WaveSeconds = 2.4f;
        plasma.SurfaceGlow = 24.0f;
        plasma.BeamLength = 0.55f * earthRadius;
        plasma.CityLights = 60.0f * Bump(62.5f, 68.5f, 1.0f, t);
        plasma.Ignition = SmoothStep(kIgnitionStart, kIgnitionWaveEnd, t);
        return plasma;
    }

    float ShutterScale(float t)
    {
        return glm::mix(1.0f, 0.5f, SmoothStep(kIgnitionStart, kIgnitionStart + 1.0f, t));
    }
}
