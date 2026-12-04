#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"

namespace NextWandering
{
    // Smoothly transitions the active render camera between Shot rail, Foot scout, and Drive views.
    class FCameraHandoff final
    {
    public:
        void Begin(const FCameraSample& from, float durationSeconds = 1.1f);
        void Cancel();

        bool IsActive() const { return active_; }
        FCameraSample Update(float deltaSeconds, const FCameraSample& target);

    private:
        bool active_ = false;
        float elapsed_ = 0.0f;
        float duration_ = 1.1f;
        FCameraSample from_{};
    };
}
