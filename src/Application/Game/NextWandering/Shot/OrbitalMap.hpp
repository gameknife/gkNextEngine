#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"

#include <glm/glm.hpp>

namespace NextWandering
{
    struct FOrbitalMapInput
    {
        float Forward = 0.0f; // pan towards the top of the screen
        float Right = 0.0f;   // pan towards the right of the screen
        float Rotate = 0.0f;  // + turns the view clockwise (the map counter-clockwise)
        bool Fast = false;
    };

    // The full map as a camera: M lifts the roaming camera straight up off the player, out to a
    // tilted overview of the whole work area (the "navigation platform" looking down), and drops it
    // back onto the live roaming camera when closed. The ground camera keeps updating underneath,
    // so closing lands exactly where the chase / suit camera is now, and reversing mid-flight is
    // continuous: the blend is one progress value that runs up while open and down while closed.
    class FOrbitalMap final
    {
    public:
        // Ground area the map frames (engine XZ) and its mean ground height.
        void SetArea(const glm::vec2& minXZ, const glm::vec2& maxXZ, float groundY);

        // Open frames the whole area north-up; the player's ground position is kept for the HUD.
        void Open();
        void Close();
        void Toggle() { open_ ? Close() : Open(); }
        // Instantly closed (mode changes, scene unload).
        void Reset();

        bool IsOpen() const { return open_; }
        bool IsVisible() const { return progress_ > 0.0f; }
        bool IsSettled() const { return open_ && progress_ >= 1.0f; }
        float Progress() const { return progress_; }
        // 0..1 alpha for the map overlay: only once the camera has mostly arrived.
        float OverlayAlpha() const;
        // 0..1 bump while the camera is in flight (the "uplink" banner).
        float TransitAlpha() const;

        void Update(float deltaSeconds, const FOrbitalMapInput& input);
        void AddOrbitDelta(float dx, float dy);
        void AddPanDelta(float dx, float dy);
        void AdjustZoom(float wheel);
        // Glide the view centre over a ground point (console selection), keeping yaw and zoom.
        void FlyTo(const glm::vec3& ground);

        FCameraSample MapCamera() const;
        // Camera for this frame: the ground camera lifted towards the map camera by the progress.
        FCameraSample Compose(const FCameraSample& ground) const;

        glm::vec3 Focus() const { return focus_; }
        float Yaw() const { return yaw_; }
        glm::vec2 AreaMin() const { return areaMin_; }
        glm::vec2 AreaMax() const { return areaMax_; }
        float GroundY() const { return groundY_; }
        float Altitude() const { return MapCamera().Position.y - groundY_; }
        float ZoomFraction() const { return distance_ / std::max(1.0f, fitDistance_); }

        static constexpr float kFovDeg = 40.0f;
        static constexpr float kDefaultPitchDeg = 56.0f;

    private:
        static float FitDistance(const glm::vec2& halfExtent, float pitchRad);

        glm::vec2 areaMin_{-500.0f};
        glm::vec2 areaMax_{500.0f};
        float groundY_ = 0.0f;
        float fitDistance_ = 1200.0f;

        bool open_ = false;
        float progress_ = 0.0f;

        // Current view and where the input is taking it (eased towards each frame).
        glm::vec3 focus_{0.0f};
        float yaw_ = 0.0f; // 0 = looking north (engine -Z), + turns towards east
        float pitch_ = 0.0f;
        float distance_ = 1200.0f;
        glm::vec3 focusGoal_{0.0f};
        float yawGoal_ = 0.0f;
        float pitchGoal_ = 0.0f;
        float distanceGoal_ = 1200.0f;
    };
}
