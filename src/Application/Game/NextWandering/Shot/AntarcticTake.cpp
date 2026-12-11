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

        // Ground light: cold overcast polar light from the south-west (engine -X = west, +Y = up,
        // +Z = south = -SCAD Y). Lights the memorial plaque, convoy, south face of the main peak,
        // upper-left of radome 03, and inside the shaft it shines across from the west onto the east
        // (screen-right) wall while leaving the west (screen-left) wall in deep shade — matching ref.
        const glm::vec3 kGroundSun = glm::normalize(glm::vec3(-0.66f, 0.56f, 0.50f));
        const glm::vec3 kFogColor(0.62f, 0.68f, 0.74f);
        constexpr float kFogRadiance = 46.0f;

        Assets::FLocalCloudLayer CylinderCloud(const FCloudAnchor& anchor, float amount, float cloudTime,
                                                const glm::vec3& seed, float diffuseFill, float shadow)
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
            layer.Coverage = shadow;
            // Soft neutral fill from the overcast sky and the surrounding snow and ice.
            // The compositor scatters it through the same density field as the sunlight.
            layer.InnerLightRadiance = glm::vec3(1.04f, 0.91f, 1.22f) * diffuseFill;
            layer.InnerLightRadius = 1.45f * std::max(anchor.OuterRadius, 2.0f * anchor.HalfHeight);
            return layer;
        }

        Assets::ColorGradingSetting GroundGrade()
        {
            Assets::ColorGradingSetting g{};
            g.Slope = glm::vec3(0.92f, 0.96f, 1.00f);
            g.Offset = glm::vec3(-0.004f, -0.002f, 0.0f);
            g.Power = glm::vec3(1.07f, 1.05f, 1.03f);
            g.Saturation = 0.78f;
            g.ShadowTint = glm::vec3(0.84f, 0.94f, 1.04f);
            g.HighlightTint = glm::vec3(1.02f, 1.01f, 0.98f);
            g.SplitToneStrength = 0.24f;
            g.VignetteScale = 1.05f;
            g.Enabled = true;
            return g;
        }

        Assets::ColorGradingSetting Grade(float t)
        {
            // Reference snow and overcast are neutral grey, with cooler blue-green shadows.
            Assets::ColorGradingSetting ground = GroundGrade();
            ground.Slope = glm::vec3(0.74f, 0.85f, 0.70f);
            ground.Offset = glm::vec3(0.004f, 0.006f, 0.007f);
            ground.Power = glm::vec3(1.01f, 0.99f, 1.02f);
            ground.Saturation = 0.72f;
            ground.ShadowTint = glm::vec3(0.86f, 1.06f, 1.05f);
            ground.HighlightTint = glm::vec3(1.02f, 1.02f, 0.93f);
            ground.SplitToneStrength = 0.38f;
            ground.Slope *= 1.0f - 0.33f * Bump(13.0f, 24.0f, 3.0f, t);

            // Inside the shaft: cold dark steel abyss, crisp industrial highlights.
            Assets::ColorGradingSetting city = ground;
            city.Slope = glm::vec3(0.78f, 1.00f, 0.89f) * (1.0f - 0.28f * Bump(31.0f, 40.0f, 2.8f, t));
            city.Offset = glm::vec3(-0.003f, 0.0f, -0.001f);
            city.Power = glm::vec3(1.03f, 0.98f, 1.00f);
            city.Saturation = 0.81f;
            city.ShadowTint = glm::vec3(0.80f, 1.10f, 1.06f);
            city.HighlightTint = glm::vec3(1.05f, 1.02f, 0.96f);
            city.SplitToneStrength = 0.40f;

            Assets::ColorGradingSetting space{};
            space.Slope = glm::vec3(0.26f, 0.37f, 0.36f);
            space.Saturation = 0.93f;
            space.ShadowTint = glm::vec3(0.82f, 1.08f, 1.04f);
            space.HighlightTint = glm::vec3(1.06f, 1.01f, 0.98f);
            space.SplitToneStrength = 0.34f;
            space.VignetteScale = 0.9f;
            space.Enabled = true;

            Assets::ColorGradingSetting night = space;
            night.Slope = glm::vec3(0.23f, 0.50f, 0.37f);
            night.Power = glm::vec3(1.17f, 1.10f, 1.12f);
            night.Saturation = 1.04f;

            // The burning array: cool ice-cyan frost and deep space contrast.
            Assets::ColorGradingSetting array = space;
            array.Slope = glm::vec3(0.80f, 1.31f, 1.20f);
            array.Saturation = 1.08f;
            array.ShadowTint = glm::vec3(0.79f, 1.08f, 1.04f);
            array.HighlightTint = glm::vec3(0.76f, 1.16f, 1.12f);
            array.SplitToneStrength = 0.43f;

            const float uCity = Bump(29.0f, 54.0f, 5.0f, t);
            const float uSpace = SmoothStep(kEarthSwap - 0.2f, kEarthSwap + 1.0f, t);
            const float uNight = SmoothStep(kSunsetStart, kSunsetEnd + 0.4f, t);
            const float uArray = SmoothStep(kIgnitionStart, kIgnitionStart + 0.85f, t);
            const auto earthGrade = LerpGrading(LerpGrading(space, night, uNight), array, uArray);
            return LerpGrading(LerpGrading(ground, city, uCity), earthGrade, uSpace);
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
        env.SkyColor = glm::vec3(0.64f, 0.71f, 0.78f);
        env.SkyIntensity = 158.0f;
        env.SunColor = glm::vec3(0.95f, 0.97f, 1.0f);
        env.SunIntensity = 148.0f;
        SetSunDirection(env, kGroundSun);
        env.HeightFogEnabled = true;
        fog.FogInscatteringColor = kFogColor * kFogRadiance;
        fog.FogDensity = 0.00042f;
        fog.FogHeightFalloff = 0.0012f;
        fog.FogBaseHeight = 0.0f;
        fog.FogStartDistance = 35.0f;
        fog.FogMaxOpacity = 0.68f;
        fog.FogWindTime = sky.CloudTime;
        fog.VolumetricMaxDistance = 460.0f;
        fog.VolumetricScatteringG = 0.72f;
        fog.LocalClouds = {};
        env.ColorGrading = cinemaGrade ? (inShot ? Grade(t) : GroundGrade()) : Assets::ColorGradingSetting{};

        if (!inShot)
        {
            fog.GroundBlizzardStrength = 0.65f;
            if (gameplay)
            {
                fog.FogDensity = 0.004f;
                fog.FogStartDistance = 8.0f;
                fog.FogMaxOpacity = 0.85f;
            }
            return;
        }

        fog.GroundBlizzardStrength = 0.75f * (1.0f - SmoothStep(kPlazaSnowOut, kPlazaSnowOut + 3.5f, t)) +
                                     0.55f * Bump(17.0f, 33.5f, 1.8f, t);

        if (!ShowsEarth(t, inShot))
        {
            // Light opening snow haze over the plaza (keep plaque and background rock crisp).
            BlendWhiteout(env, kFogColor * kFogRadiance * 1.05f, 0.0045f, 0.22f * (1.0f - SmoothStep(1.5f, 6.0f, t)));

            const auto placeCloud = [&](size_t slot, const FCloudAnchor* anchor, float amount,
                                        const glm::vec3& seed, float diffuseFill,
                                        float shadow = 0.0f, float timeScale = 1.0f)
            {
                if (anchor && amount > 0.0f)
                {
                    fog.LocalClouds[slot] = CylinderCloud(*anchor, amount, sky.CloudTime * timeScale,
                                                         seed, diffuseFill, shadow);
                }
            };
            // Each slot fades to zero before its next volume begins. The other slot
            // holds the adjacent layer through the face, quarry and shaft transitions.
            placeCloud(0, sky.FaceClouds, Bump(kFaceCloudIn - 1.0f, kFaceCloudOut + 0.5f, 2.0f, t),
                       glm::vec3(1.4f, 2.5f, 9.7f), 38.0f);
            placeCloud(0, sky.YardMist, Bump(25.0f, 35.8f, 1.8f, t), glm::vec3(2.9f, 7.4f, 4.0f), 44.0f, 0.25f);
            placeCloud(0, sky.ShaftWisps, Bump(36.8f, 51.0f, 2.0f, t), glm::vec3(9.6f, 2.3f, 5.1f), 28.0f, 0.52f);
            placeCloud(0, sky.CloudSea, SmoothStep(kCloudSeaIn - 3.0f, kCloudSeaIn + 0.6f, t),
                       glm::vec3(2.7f, 8.1f, 4.4f), 50.0f, 0.0f, 2.5f);
            placeCloud(1, sky.SummitClouds, Bump(kSummitCloudIn, kSummitCloudOut, 2.0f, t),
                       glm::vec3(7.5f, 3.1f, 1.6f), 55.0f);
            placeCloud(1, sky.ShaftMist, SmoothStep(kShaftMistIn, kShaftMistIn + 6.0f, t) *
                       (1.0f - SmoothStep(54.5f, 56.8f, t)), glm::vec3(6.1f, 0.4f, 3.3f), 15.0f, 0.86f);

            // Inside the shaft (37-53 s): raise sun elevation slightly from the west so direct light
            // reaches deep down the east (screen-right) wall city while keeping the west wall shaded
            // and the deep abyssal mist a rich steel-teal.
            const float dusk = Bump(kCityDuskIn, kCityDuskOut, 2.2f, t);
            if (dusk > 0.0f)
            {
                const glm::vec3 shaftSun = glm::normalize(glm::vec3(-0.56f, 0.78f, 0.28f));
                SetSunDirection(env, SlerpDirection(kGroundSun, shaftSun, dusk));
            }
            env.SkyIntensity *= 1.0f - 0.08f * dusk;
            env.SunIntensity *= 1.0f + 0.25f * dusk;
            const float shaftFog = Bump(34.5f, 54.5f, 2.5f, t);
            fog.FogInscatteringColor = glm::mix(fog.FogInscatteringColor, glm::vec3(0.18f, 0.24f, 0.30f) * 26.0f,
                                               shaftFog * 0.90f);
            fog.FogDensity *= 1.0f - 0.81f * shaftFog;

            // High-altitude climb out through bright polar stratocumulus sea (53-57.5 s).
            const float thin = SmoothStep(52.8f, 56.5f, t);
            fog.FogInscatteringColor = glm::mix(fog.FogInscatteringColor, glm::vec3(0.84f, 0.89f, 0.96f) * 72.0f, thin);
            fog.FogDensity *= 1.0f - 0.88f * thin;
            fog.FogMaxOpacity *= 1.0f - 0.65f * thin;
            env.SkyColor = glm::mix(env.SkyColor, glm::vec3(0.32f, 0.46f, 0.72f), thin);
        }
        else
        {
            const float uSunset = SmoothStep(kSunsetStart, kSunsetEnd, t);
            const float uNightDeck = uSunset * (1.0f - SmoothStep(kFrontFillIn, kFrontFillFull, t));
            const float uDeepSpace = SmoothStep(69.2f, 71.5f, t);
            // Keep bright polar sky scatter on the cloud deck while the sun hugs the limb (57.5-62.5 s),
            // drop to very dark stormy teal in the night deck (63.3-67.5 s), then pure black deep space.
            const float uDayScatter = 1.0f - uSunset;
            env.SkyColor = glm::mix(
                glm::mix(glm::vec3(0.010f, 0.036f, 0.052f), glm::vec3(0.45f, 0.60f, 0.75f), uDayScatter),
                glm::vec3(0.002f, 0.004f, 0.008f), uDeepSpace);
            env.SkyIntensity = glm::mix(0.32f + 16.0f * uDayScatter + 0.28f * uNightDeck, 0.08f, uDeepSpace);
            env.HeightFogEnabled = false;
            fog.FogDensity = 0.0f;
            fog.GroundBlizzardStrength = 0.0f;

            if (sky.PlanetRadius > 0.0f)
            {
                const float kmPerUnit = 6371.0f / sky.PlanetRadius;
                Assets::FLocalCloudLayer shell{};
                shell.Center = sky.PlanetCenter;
                shell.Extinction = 0.42f * kmPerUnit;
                shell.NoiseOffset = glm::vec3(5.2f, 1.9f, 7.4f) + sky.CloudTime * glm::vec3(0.03f, 0.0f, -0.02f);
                // Broad, sweeping planetary cloud systems (no cow-spot speckles).
                shell.NoiseScale = 0.19f * kmPerUnit;
                shell.PlanetRadius = sky.PlanetRadius;
                shell.BaseAltitude = 3.5f / kmPerUnit;
                shell.Thickness = 20.0f / kmPerUnit;
                shell.Coverage = 0.76f;
                fog.LocalClouds[0] = shell;
            }

            const glm::vec3 sunDir = sky.HasSpaceSun ? glm::normalize(sky.SpaceSunDirection)
                                                     : glm::normalize(glm::vec3(-0.3f, 0.2f, -0.9f));
            glm::vec3 below = sky.EarthCenter - sky.CameraPosition;
            below = glm::length(below) > 1.0f ? glm::normalize(below) : glm::vec3(0.0f, -1.0f, 0.0f);
            const glm::vec3 localUp = -below;
            const glm::vec3 sunTangent = glm::normalize(sunDir - localUp * glm::dot(sunDir, localUp));

            // While the visible sun sphere hugs the oblique limb (-16.5 deg below camera horizontal),
            // give the directional sunlight a grazing +6..+15 deg lift above the local surface so the
            // foreground cloud sea at 59-62 s stays dramatically sunlit in icy white-cyan rather than black!
            const float dayGrazingElev = glm::radians(glm::mix(16.0f, 4.5f, SmoothStep(kEarthSwap + 0.5f, kSunsetStart, t)));
            const glm::vec3 dayLightDir = glm::normalize(sunTangent * std::cos(dayGrazingElev) + localUp * std::sin(dayGrazingElev));

            glm::vec3 dir = SlerpDirection(dayLightDir, sunDir, uSunset);
            float intensity = 240.0f * (1.0f - 0.985f * uSunset);
            glm::vec3 colour(1.0f, 0.96f, 0.92f);

            // Deep dark-teal ambient cloud relief in the night deck (63.3-67.5 s): dark enough to match
            // reference 65 s (~10% luminance) while still showing rich stormy teal cloud swirls.
            if (uNightDeck > 0.01f)
            {
                const glm::vec3 nightDir = glm::normalize(localUp * 0.55f + sunTangent * 0.83f);
                dir = SlerpDirection(dir, nightDir, uNightDeck);
                intensity = std::max(intensity, 4.2f * uNightDeck);
                colour = glm::mix(colour, glm::vec3(0.10f, 0.36f, 0.50f), uNightDeck);
            }

            // Burning southern array floods the polar clouds and ice cap in vivid glacial cyan,
            // kept moderate so the concentric engine rings keep deep high-contrast dark moats.
            // The first clusters flash the clouds around them at once (reference 67.5 s), the rest of
            // the hemisphere follows with the ignition wave.
            const float uFill = std::max(0.55f * SmoothStep(kIgnitionStart, kIgnitionStart + 0.3f, t),
                                         SmoothStep(kFrontFillIn, kFrontFillFull, t));
            if (uFill > 0.0f)
            {
                dir = glm::normalize(glm::mix(dir, localUp, uFill));
                intensity = glm::mix(intensity, 74.0f, uFill);
                colour = glm::mix(colour, glm::vec3(0.24f, 0.72f, 1.0f), uFill);
            }
            SetSunDirection(env, dir);
            env.SunIntensity = intensity;
            env.SunColor = colour;
        }

        // Soft pink-magenta aurora transition veil across the 57.5 s swap (reference 57-58.5 s).
        const float veil = Bump(kAuroraVeilIn, kAuroraVeilOut, 0.50f, t);
        BlendWhiteout(env, glm::vec3(1.0f, 0.64f, 0.84f) * kFogRadiance * 2.1f, 0.024f,
                      veil * (0.28f + 0.56f * Bump(kEarthSwap - 0.25f, kEarthSwap + 0.28f, 0.18f, t)));
    }

    FExposureDirector Exposure(float t, bool inShot)
    {
        const FExposureDirector ground{-0.65f, 0.25f, 0.65f};
        if (!inShot)
        {
            return ground;
        }
        const FExposureDirector city{-0.85f, 0.45f, 0.92f};
        const FExposureDirector climb{-0.60f, 0.30f, 0.28f};
        const FExposureDirector earthDay{-0.75f, 0.20f, 1.35f};
        // Lock the night deck EV window negative so auto-exposure never lifts the stormy dark-teal
        // night clouds to mid-grey (finalEV is clamped to [MinEV, MaxEV]).
        const FExposureDirector night{-2.60f, -1.45f, -2.10f};
        const FExposureDirector array{-1.35f, 0.08f, -0.10f};
        auto lerpDir = [](const FExposureDirector& a, const FExposureDirector& b, float w) -> FExposureDirector
        {
            return {glm::mix(a.MinEV, b.MinEV, w), glm::mix(a.MaxEV, b.MaxEV, w),
                    glm::mix(a.CompensationEV, b.CompensationEV, w)};
        };
        FExposureDirector out = lerpDir(ground, city, Bump(kCityDuskIn, kCityDuskOut, 2.0f, t));
        out = lerpDir(out, climb, SmoothStep(kCityDuskOut - 2.0f, kCityDuskOut + 0.5f, t));
        out = lerpDir(out, earthDay, SmoothStep(kEarthSwap - 0.2f, kEarthSwap + 1.0f, t));
        out = lerpDir(out, night, SmoothStep(kSunsetStart, kSunsetEnd + 0.4f, t));
        return lerpDir(out, array, SmoothStep(kIgnitionStart, kIgnitionStart + 0.8f, t));
    }

    FSunGlare SunGlare(float t)
    {
        if (t < 0.0f)
        {
            return {};
        }
        const float w = SmoothStep(kSunOnLimb - 0.45f, kSunOnLimb + 0.15f, t) * (1.0f - SmoothStep(kSunDiscSetStart + 0.4f, 62.5f, t));
        return {1.4f * w, 1.0f * w};
    }

    glm::vec3 RaisedSunDirection(float t, const glm::vec3& sunDir, const glm::vec3& fromCentre, float planetRadius)
    {
        // Reference 59.5-62.5 s: the sun is a glare pressed onto the atmosphere limb, entering at the
        // top-left corner and sliding down along the limb as the camera rolls and pitches, then sinking
        // behind it at ~62.4 s. Measure the elevation from the geometric horizon seen from the camera
        // (dip = acos(R / distance)), not from the camera's horizontal, so it stays on the limb while
        // the altitude changes. The visible limb glow is ~2-3 deg above the geometric horizon.
        const float distance = glm::length(fromCentre);
        const glm::vec3 upUnit = fromCentre / std::max(distance, 1e-3f);
        const glm::vec3 tangent = glm::normalize(sunDir - upUnit * glm::dot(sunDir, upUnit));
        const float dip = (planetRadius > 0.0f && distance > planetRadius) ? std::acos(planetRadius / distance)
                                                                            : glm::radians(18.5f);
        // Above the frame right after the swap, then down onto the limb as it enters the corner.
        const float elevEarly = glm::radians(6.0f);
        // Reference: just clear of the limb glow at 59.5-60.5 s, touching it at 61 s, half sunk at 62 s.
        float overLimb = glm::mix(glm::radians(7.0f), glm::radians(2.6f), SmoothStep(kSunOnLimb, 61.0f, t));
        overLimb = glm::mix(overLimb, glm::radians(-0.6f), SmoothStep(kSunDiscSetStart, 62.3f, t));
        overLimb += glm::radians(-3.5f) * SmoothStep(62.3f, kSunDiscSetEnd, t);
        const float elev = glm::mix(elevEarly, overLimb - dip, SmoothStep(kEarthSwap + 0.6f, kSunOnLimb, t));
        return glm::normalize(tangent * std::cos(elev) + upUnit * std::sin(elev));
    }

    FCameraShakeSample Shake(float /*t*/, float /*strength*/)
    {
        // The Antarctic long take is a stabilized aerial/orbital CG crane shot with no handheld or
        // high-frequency buffet; synthetic multi-harmonic jitter aliases harshly at 24 fps.
        return {};
    }

    float SnowTarget(float t)
    {
        return 0.72f * (1.0f - SmoothStep(kPlazaSnowOut - 1.5f, kPlazaSnowOut + 2.0f, t)) +
               0.42f * Bump(17.5f, 33.0f, 1.5f, t);
    }

    void Focus(float t, float plaqueDistance, float& outFocus, float& outAperture)
    {
        const float uFly = SmoothStep(5.5f, 8.5f, t);
        const float uFar = SmoothStep(10.0f, 14.0f, t);
        outFocus = glm::mix(glm::mix(plaqueDistance, 140.0f, uFly), 3000.0f, uFar);
        outAperture = glm::mix(glm::mix(0.09f, 0.025f, uFly), 0.0f, uFar);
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
        plasma.Aurora = 3.8f * SmoothStep(kEarthSwap - 0.3f, kEarthSwap + 1.0f, t) *
                        (1.0f - SmoothStep(kAuroraOut - 2.2f, kAuroraOut, t));
        plasma.IgniteDir = igniteDir;
        plasma.IgniteStart = kIgnitionStart;
        plasma.WaveSeconds = 2.0f;
        plasma.SurfaceGlow = 26.0f;
        plasma.BeamLength = 0.85f * earthRadius;
        plasma.CityLights = 45.0f * Bump(62.8f, 68.2f, 1.0f, t);
        plasma.Ignition = SmoothStep(kIgnitionStart, kIgnitionWaveEnd, t);
        return plasma;
    }

    float ShutterScale(float t)
    {
        return glm::mix(1.0f, 0.45f, SmoothStep(kIgnitionStart, kIgnitionStart + 1.0f, t));
    }
}
