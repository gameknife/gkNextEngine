#pragma once

namespace NextWandering::AntarcticStages
{
    // Second long take ("antarctic", 78 s), matched to the reference: memorial plaza -> summit radome
    // -> the polar shaft city -> a fast climb through the cloud sea -> the Earth's southern engine
    // array. One continuous camera; the ground layer gives way to the scaled Earth layer inside a pink
    // aurora veil while the camera looks straight down from ~100 km.
    constexpr float kPlazaSnowOut = 9.0f;      // snowfall thins once the camera has passed the plaque
    constexpr float kFaceCloudIn = 13.5f;      // cloud wisps on the main peak's south face
    constexpr float kFaceCloudOut = 23.0f;
    constexpr float kSummitCloudIn = 20.5f;    // cloud rolling over the summit ridge past the radome
    constexpr float kSummitCloudOut = 29.0f;
    constexpr float kShaftMistIn = 28.5f;      // the mist that fills the shaft
    constexpr float kCityDuskIn = 38.0f;       // inside the shaft: darker, city lights read
    constexpr float kCityDuskOut = 52.5f;
    constexpr float kCloudSeaIn = 55.0f;       // cloud sea under the climbing camera (reference: bare shaft at 53 s)
    constexpr float kAuroraVeilIn = 56.4f;
    constexpr float kEarthSwap = 57.5f;        // ground layer -> Earth layer
    constexpr float kAuroraVeilOut = 58.7f;
    constexpr float kAuroraOut = 65.0f;        // the aurora curtains fade as the camera enters the night
    constexpr float kSunsetStart = 62.6f;      // the sun drops behind the limb...
    constexpr float kSunsetEnd = 64.6f;        // ...and the surface below is in full night
    constexpr float kSunVisibleEnd = 64.0f;
    constexpr float kIgnitionStart = 67.35f;   // first engine clusters next to the camera
    constexpr float kIgnitionWaveEnd = 71.2f;  // every ring of the array burning
    constexpr float kFrontFillIn = 69.0f;      // the burning hemisphere lights the frost cyan
    constexpr float kFrontFillFull = 72.5f;
    constexpr float kTitleIn = 74.2f;
}
