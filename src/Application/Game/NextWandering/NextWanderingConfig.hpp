#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace NextWandering
{
#if NW_NORTH_SAMPLE
    inline constexpr bool northSample = true;
#else
    inline constexpr bool northSample = false;
#endif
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
        float GameplayFogDensity = 0.012f;
        float GameplayFogStartDistance = 6.0f;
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
        FSurfaceParams PackedRoad{1.20f, 1.25f, 35.0f, 0.0f};
        FSurfaceParams BlackIce{0.30f, 0.22f, 30.0f, 0.0f};
        FSurfaceParams ShallowSnow{0.95f, 0.94f, 260.0f, 0.05f};
        FSurfaceParams DeepSnow{0.46f, 0.54f, 2800.0f, 0.22f};
    };

    struct FVehicleConfig
    {
        float MassKg = 16500.0f;
        glm::vec3 ChassisHalfExtent{5.85f, 0.95f, 1.65f};
        glm::vec3 CenterOfMassOffset{0.0f, 0.23f, 0.0f};
        float MaxSteerAngleDeg = 30.0f;
        float SecondAxleSteerScale = 0.58f;
        float SteerRate = 2.0f;
        float SteerReturnRate = 1.7f;
        std::array<float, 4> AxleX{3.80f, 1.55f, -1.55f, -3.80f};
        float TrackHalfWidth = 1.55f;
        float WheelMountY = -0.15f;
        float WheelRadius = 0.85f;
        float WheelWidth = 0.58f;
        float WheelInertia = 32.0f;
        float WheelAngularDamping = 1.2f;
        float MaxBrakeTorqueNm = 24000.0f;
        float MaxHandBrakeTorqueNm = 26000.0f;
        float SuspensionMin = 0.18f;
        float SuspensionMax = 0.68f;
        float FrontSuspensionFrequency = 0.92f;
        float RearSuspensionFrequency = 0.92f;
        float SuspensionDamping = 0.72f;
        float FrontAntiRoll = 100.0f;
        float RearAntiRoll = 140.0f;
        float MaxTorqueNm = 3650.0f;
        float DifferentialRatio = 5.8f;
        float LowGearMaxSpeedMps = 6.2f;
        float HighGearTargetSpeedMps = 22.0f;
        float HighGearStallSpeedMps = 3.2f;
        float FuelCapacityL = 360.0f;
        float FuelIdleRateLps = 0.06f;
        float FuelThrottleRateLps = 0.85f;
        float FuelAwdMultiplier = 1.45f;
        float FuelSlipPenaltyLps = 0.95f;
    };

    struct FWinchConfig
    {
        float MaxRangeMeters = 22.0f;
        float MaxForceNewtons = 195000.0f;
        float HoldDamping = 18000.0f;
        float ReelSpeedMps = 2.8f;
    };

    // The work area: a rectangle in engine XZ (x east, z south). The base city closes its north side.
    struct FBoundsConfig
    {
        glm::vec2 Min{-770.0f, -640.0f};
        glm::vec2 Max{770.0f, 770.0f};
        float WarningMarginMeters = 60.0f;
        // How far a truck may run past the edge before the rescue crew tows it back inside.
        float TowBackMeters = 40.0f;
        // Engine Y below which a truck or the suit has fallen off the work area (the S-1 shaft) and is
        // brought back to the garage; the default never triggers.
        float FloorY = -1.0e9f;
        // A pit (the S-1 shaft) in which falling below PitFloorY already counts as gone over the rim.
        glm::vec2 PitCenter{0.0f};
        float PitRadius = 0.0f;
        float PitFloorY = -1.0e9f;

        bool Fallen(const glm::vec3& p) const
        {
            if (p.y < FloorY) return true;
            return p.y < PitFloorY && glm::length(glm::vec2(p.x, p.z) - PitCenter) < PitRadius;
        }

        // Distance to the nearest edge: positive inside, negative outside.
        float InsideDistance(const glm::vec2& p) const
        {
            return std::min(std::min(p.x - Min.x, Max.x - p.x), std::min(p.y - Min.y, Max.y - p.y));
        }
        glm::vec2 Clamp(const glm::vec2& p, float inset = 0.0f) const
        {
            return glm::clamp(p, Min + glm::vec2(inset), Max - glm::vec2(inset));
        }
    };

    // What the minimap and orbital map cover (engine XZ) and which low ground reads as a pit there.
    struct FMapAreaConfig
    {
        glm::vec2 Min{-800.0f};
        glm::vec2 Max{800.0f};
        glm::vec2 PitCenter{0.0f};
        float PitRadius = 215.0f;
        float PitBelowY = -5.0f;
    };

    // One work area and its long take: the level a shift plays, the film scene that adds the
    // camera path and the film-only layers to it, beats, music and walkable area. There are two:
    // "surface" (the root keys of gameplay.json) and "antarctic" (the `takes` array).
    struct FTakeConfig
    {
        std::string Id = "surface";
        std::string ScenePath = "assets/scad/source/wandering/longtake_surface.scad";
        // The gameplay level a shift loads ("level"); empty plays the shift in ScenePath.
        std::string LevelPath;
        FShotConfig Shot{};
        // Local music file (next to the executable's writable data, never shipped).
        std::string Music = "longtake.wav";
        FBoundsConfig Bounds{};
        // The haul map played when the take is paused (Tab): contracts, sites and cargo.
        std::string Contracts = "assets/configs/nextwandering/contracts.json";
        FMapAreaConfig Map{};
    };

    struct FConfig
    {
        // Active take; SelectTake copies a take's values into these.
        std::string ScenePath = "assets/scad/source/wandering/longtake_surface.scad";
        std::string LevelPath;
        std::string PlayerRigPath = "assets/scad/characters/we_suit.scad";
        std::string Music = "longtake.wav";
        FShotConfig Shot{};
        FAtmosphereConfig Atmosphere{};
        FVehicleConfig Vehicle{};
        FSurfacesConfig Surfaces{};
        FWinchConfig Winch{};
        FBoundsConfig Bounds{};
        std::string Contracts = "assets/configs/nextwandering/contracts.json";
        FMapAreaConfig Map{};
        std::vector<FTakeConfig> Takes;
        int ActiveTake = 0;

        bool Load(const std::string& assetPath);
        int FindTake(const std::string& id) const;
        // Take whose film scene is `scenePath` (compared by file name, so --scene may be any path form).
        int FindTakeByScene(const std::string& scenePath) const;
        // Take whose gameplay level is `scenePath`, compared the same way.
        int FindTakeByLevel(const std::string& scenePath) const;
        // The scene LoadTake opens for the active take: its level for a shift, else its film.
        const std::string& TakeScene(bool shift) const { return shift && !LevelPath.empty() ? LevelPath : ScenePath; }
        void SelectTake(int index);
        const std::string& TakeId() const;
    };
}
