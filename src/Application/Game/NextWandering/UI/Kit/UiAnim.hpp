#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <string>
#include <string_view>
#include <unordered_map>

namespace NextWandering::Ui
{
    // Small per-id tween table for the HUD (design §2.4): fades for panels that come and go and
    // values that chase their target. Ids are stable string keys ("drive.cluster", "fuel").
    class FUiAnim
    {
    public:
        void BeginFrame(float deltaSeconds) { dt_ = deltaSeconds; }

        // 0..1 visibility: rises over `inSeconds` while visible, falls over `outSeconds` when not.
        float Fade(std::string_view id, bool visible, float inSeconds = 0.18f, float outSeconds = 0.12f);
        // Value easing towards `target` (critically damped-ish, ~`seconds` to settle).
        float Follow(std::string_view id, float target, float seconds = 0.25f);
        // Ease-out cubic of a fade value, for slide offsets.
        static float EaseOut(float t);
        void Clear() { values_.clear(); }

    private:
        float& Slot(std::string_view id, float initial);

        float dt_ = 0.0f;
        std::unordered_map<std::string, float> values_;
    };
}
