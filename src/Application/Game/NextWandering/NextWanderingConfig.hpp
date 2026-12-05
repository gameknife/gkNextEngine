#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace NextWandering
{
    struct FShotConfig
    {
        std::string PathName = "longtake";
        float DurationSeconds = 54.0f;
        std::vector<float> BeatTimes = {0.0f, 5.5f, 11.5f, 18.0f, 24.5f, 31.0f, 38.0f, 45.0f, 50.0f};
        float HandoffDurationSeconds = 1.1f;
        float LetterboxAspect = 2.39f;
    };

    struct FAtmosphereConfig
    {
        int SkyIdx = 2;
        float SkyIntensity = 34.0f;
        glm::vec3 SkyColor{0.24f, 0.34f, 0.52f};
        float SunIntensity = 78.0f;
        glm::vec3 SunColor{0.68f, 0.80f, 1.0f};
        float SunRotation = 0.32f;
        float SunElevationDeg = 12.0f;
        bool HeightFogEnabled = true;
        glm::vec3 FogColor{0.16f, 0.24f, 0.36f};
        // Fog in-scattering is a radiance in the same units as sky/sun light, not a 0..1 colour:
        // the engine composites FogColor * FogRadiance directly against the lit scene.
        float FogRadiance = 60.0f;
        float FogDensity = 0.00055f;
        float FogHeightFalloff = 0.0055f;
        float FogBaseHeight = -8.0f;
        float FogStartDistance = 45.0f;
        float FogMaxOpacity = 0.68f;
        float BloomIntensity = 0.26f;
        float BloomThreshold = 1.05f;
    };

    struct FSurfaceParams
    {
        float LongFriction = 0.95f;
        float LatFriction = 0.85f;
        float Drag = 0.0f;
        float SinkMeters = 0.0f;
    };

    struct FSurfacesConfig
    {
        FSurfaceParams PackedRoad{0.95f, 0.85f, 0.0f, 0.0f};
        FSurfaceParams BlackIce{0.45f, 0.22f, 40.0f, 0.0f};
        FSurfaceParams ShallowSnow{0.68f, 0.62f, 900.0f, 0.06f};
        FSurfaceParams DeepSnow{0.38f, 0.48f, 3400.0f, 0.22f};
    };

    struct FVehicleConfig
    {
        float MassKg = 16500.0f;
        glm::vec3 ChassisHalfExtent{5.85f, 0.95f, 1.65f};
        glm::vec3 CenterOfMassOffset{0.0f, -0.45f, 0.0f};
        float MaxSteerAngleDeg = 30.0f;
        float SecondAxleSteerScale = 0.58f;
        std::array<float, 4> AxleX{4.25f, 1.85f, -1.85f, -4.25f};
        float TrackHalfWidth = 1.82f;
        float WheelMountY = -0.35f;
        float WheelRadius = 0.80f;
        float WheelWidth = 0.62f;
        float SuspensionMin = 0.20f;
        float SuspensionMax = 0.72f;
        float FrontSuspensionFrequency = 1.15f;
        float RearSuspensionFrequency = 1.35f;
        float SuspensionDamping = 0.45f;
        float FrontAntiRoll = 18000.0f;
        float RearAntiRoll = 24000.0f;
        float MaxTorqueNm = 5600.0f;
        float LowGearMaxSpeedMps = 4.2f;
        float HighGearTargetSpeedMps = 14.5f;
        float HighGearStallSpeedMps = 3.2f;
        float FuelCapacityL = 360.0f;
        float FuelIdleRateLps = 0.06f;
        float FuelThrottleRateLps = 0.85f;
        float FuelAwdMultiplier = 1.35f;
        float FuelSlipPenaltyLps = 0.95f;
    };

    struct FWinchConfig
    {
        float MaxRangeMeters = 22.0f;
        float MaxForceNewtons = 195000.0f;
        float HoldDamping = 18000.0f;
        float ReelSpeedMps = 2.8f;
    };

    struct FBoundsConfig
    {
        float HalfExtentMeters = 480.0f;
        float WarningMarginMeters = 60.0f;
    };

    struct FConfig
    {
        std::string ScenePath = "assets/scad/source/wandering/longtake_surface.scad";
        std::string PlayerRigPath = "assets/scad/characters/we_suit.scad";
        FShotConfig Shot{};
        FAtmosphereConfig Atmosphere{};
        FVehicleConfig Vehicle{};
        FSurfacesConfig Surfaces{};
        FWinchConfig Winch{};
        FBoundsConfig Bounds{};

        bool Load(const std::string& assetPath);
    };
}
