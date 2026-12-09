#pragma once

namespace NextWandering::AntarcticStages
{
    // Second long take ("antarctic", 78 s), matched frame-by-frame to the reference: memorial plaza ->
    // close dark hill & valley site -> steep south face -> summit radome 03 (passed on the left) ->
    // mega diggers & shaft rim -> vertical top-down wall city -> climb through cloud sea -> 1:1000
    // Earth oblique limb sunrise, ribbon aurora, dark-teal night clouds -> southern engine array
    // ignition & oblique-to-centred pull-out.
    constexpr float kPlazaSnowOut = 9.0f;      // snowfall thins once the camera clears the plaque & convoy
    constexpr float kFaceCloudIn = 14.5f;      // cloud wisps rolling across the valley and main peak's south face
    constexpr float kFaceCloudOut = 24.5f;
    constexpr float kSummitCloudIn = 21.0f;    // low cloud / blowing snow over summit ridge & mining quarry
    constexpr float kSummitCloudOut = 34.8f;
    constexpr float kShaftMistIn = 34.0f;      // dark abyssal mist deep inside the shaft
    constexpr float kCityDuskIn = 37.0f;       // inside the shaft: darker ambient so city lights & east sunlit wall pop
    constexpr float kCityDuskOut = 53.0f;
    constexpr float kCloudSeaIn = 54.0f;       // stratocumulus sea closing under the climbing camera
    constexpr float kAuroraVeilIn = 56.6f;
    constexpr float kEarthSwap = 57.5f;        // ground layer -> Earth layer
    constexpr float kAuroraVeilOut = 58.6f;
    constexpr float kAuroraOut = 64.8f;        // ribbon aurora fades as camera enters deep night
    constexpr float kSunsetStart = 61.9f;      // sun sits on the oblique limb at 60-61.8 s, then sets
    constexpr float kSunsetEnd = 63.3f;        // surface enters dark-teal night cloud deck
    constexpr float kSunVisibleEnd = 63.2f;
    constexpr float kIgnitionStart = 67.25f;   // first engine clusters burst beside/ahead of the camera
    constexpr float kIgnitionWaveEnd = 70.8f;  // entire southern polar array burning
    constexpr float kLimbFadeOutStart = 67.8f; // retire the geometric limb ring once plasma spikes silhouette the globe
    constexpr float kLimbFadeOutEnd = 68.8f;
    constexpr float kFrontFillIn = 68.0f;      // burning hemisphere lights the polar clouds cyan-teal
    constexpr float kFrontFillFull = 71.5f;
    constexpr float kTitleIn = 74.2f;
}
