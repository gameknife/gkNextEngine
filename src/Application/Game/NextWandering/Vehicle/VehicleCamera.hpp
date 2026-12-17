#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"

#include <glm/glm.hpp>

namespace NextWandering
{
    class FVehicleCamera final
    {
    public:
        static constexpr float chaseFovDeg = 54.0f;

        enum class EViewMode : uint8_t
        {
            OrbitWheelWatch = 0, // SnowRunner signature off-center low wheel-watching chase camera
            InCab = 1,           // Interior view behind the spherical steering wheel & dashboard
        };

        void Reset(const FTransporterVehicle& vehicle);
        void ToggleViewMode();
        EViewMode ViewMode() const { return mode_; }
        float YawOffset() const { return yawOffset_; }
        void ApplyAutoFocus(FCameraSample& camera, const FTransporterVehicle& vehicle) const;
        const char* ViewModeName() const { return mode_ == EViewMode::InCab ? "驾驶室视角" : "重卡越野视角"; }

        void AddOrbitDelta(float deltaX, float deltaY);
        void AdjustZoom(float wheelDelta);

        FCameraSample Update(float deltaSeconds, const FTransporterVehicle& vehicle, float shakeScale = 1.0f);

    private:
        EViewMode mode_ = EViewMode::OrbitWheelWatch;
        float yawOffset_ = -0.22f; // Slight off-center offset so the 4 wheels along the flank stay visible
        float pitch_ = 0.22f;
        float distance_ = 13.5f;
        glm::vec3 smoothedForward_{0.0f, 0.0f, -1.0f};
        bool initialized_ = false;

        // Second-order spring-damper cab head inertia state.
        glm::vec3 prevBodyPos_{0.0f};
        glm::vec3 prevBodyVel_{0.0f};
        bool hasPrevCabMotion_ = false;
        float cabClock_ = 0.0f;
        float headPitchRad_ = 0.0f;
        float headPitchVel_ = 0.0f;
        float headRollRad_ = 0.0f;
        float headRollVel_ = 0.0f;
        float headBobY_ = 0.0f;
        float headBobVel_ = 0.0f;
    };
}
