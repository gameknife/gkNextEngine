#pragma once

namespace NextWandering::ShotStages
{
    // Long-take layer timeline (shot seconds), matched to the reference: one continuous camera,
    // with the ground layer swapped for the Earth layer while the plasma white-out fills the frame
    // and the camera has just risen above the Earth's top cap.
    constexpr float kGroundPlumeEnd = 25.0f;   // engine's wide plume hides before the nozzle view
    constexpr float kIndustryHazeIn = 18.6f;   // dense haze over the industrial belt and the base city
    constexpr float kIndustryHazeOut = 25.0f;
    constexpr float kCloudWhiteoutIn = 23.9f;  // through the cloud deck beside the armour wall
    constexpr float kCloudWhiteoutOut = 26.5f;
    constexpr float kWeatherHandoffSeconds = 1.5f;
    constexpr float kNozzlePilotIn = 25.7f;
    constexpr float kNozzleIgnitionIn = 28.83f;
    constexpr float kNozzleIgnitionFull = 29.22f;
    constexpr float kPlasmaWhiteoutIn = 28.8f; // diving into the main beam
    constexpr float kEarthSwap = 30.15f;       // ground/nozzle layer -> Earth layer
    constexpr float kPlasmaWhiteoutOut = 30.8f;
    constexpr float kNightfallStart = 37.0f;   // sun light swings behind the Earth (terminator crosses
    constexpr float kNightfallEnd = 39.6f;     // the visible disk around 38.3 s, as in the reference)
    constexpr float kSunVisible = 36.0f;
    constexpr float kStarsVisible = 37.5f;
    constexpr float kLimbVisible = 38.0f;
    constexpr float kStationVisible = 41.0f;
    constexpr float kStationKeyIn = 42.0f;     // key light from behind-right: the spine and inner ring the camera skims
    constexpr float kStationHoldKeyIn = 46.6f; // key light from the upper left: the wheel's far face in the final hold
    constexpr float kStationShutterSettleStart = 49.8f;
    constexpr float kStationShutterSettleEnd = 53.5f;
}
