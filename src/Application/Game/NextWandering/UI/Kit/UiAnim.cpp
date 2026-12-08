#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiAnim.hpp"

#include <algorithm>
#include <cmath>

namespace NextWandering::Ui
{
    float& FUiAnim::Slot(std::string_view id, float initial)
    {
        auto it = values_.find(std::string(id));
        if (it == values_.end())
        {
            it = values_.emplace(std::string(id), initial).first;
        }
        return it->second;
    }

    float FUiAnim::Fade(std::string_view id, bool visible, float inSeconds, float outSeconds)
    {
        float& v = Slot(id, 0.0f);
        const float rate = visible ? dt_ / std::max(1.0e-3f, inSeconds) : -dt_ / std::max(1.0e-3f, outSeconds);
        v = std::clamp(v + rate, 0.0f, 1.0f);
        return v;
    }

    float FUiAnim::Follow(std::string_view id, float target, float seconds)
    {
        float& v = Slot(id, target);
        const float k = 1.0f - std::exp(-dt_ * 4.0f / std::max(1.0e-3f, seconds));
        v += (target - v) * k;
        if (std::abs(target - v) < 1.0e-4f)
        {
            v = target;
        }
        return v;
    }

    float FUiAnim::EaseOut(float t)
    {
        const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
        return 1.0f - u * u * u;
    }
}
