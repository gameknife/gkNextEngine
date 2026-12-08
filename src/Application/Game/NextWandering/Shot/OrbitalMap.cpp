#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/OrbitalMap.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    namespace
    {
        constexpr float kOpenSeconds = 1.9f;
        constexpr float kCloseSeconds = 1.3f;
        constexpr float kMinPitchDeg = 28.0f;
        constexpr float kMaxPitchDeg = 86.0f;
        constexpr float kMinZoom = 0.18f; // of the fit distance
        constexpr float kMaxZoom = 1.3f;

        float MapSmoothStep(float e0, float e1, float x)
        {
            const float t = std::clamp((x - e0) / std::max(1.0e-4f, e1 - e0), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        float MapWrapAngle(float a)
        {
            const float twoPi = glm::two_pi<float>();
            a = std::fmod(a + glm::pi<float>(), twoPi);
            if (a < 0.0f)
            {
                a += twoPi;
            }
            return a - glm::pi<float>();
        }

        // Same convention as FFreeCam: yaw 0 looks along engine -Z (north), + turns towards +X
        // (east); pitchDown > 0 looks below the horizon. No roll.
        glm::vec3 MapForwardFrom(float yaw, float pitchDown)
        {
            return glm::vec3(std::sin(yaw) * std::cos(pitchDown), -std::sin(pitchDown),
                             -std::cos(yaw) * std::cos(pitchDown));
        }

        glm::quat MapRotationFrom(float yaw, float pitchDown)
        {
            return glm::normalize(glm::angleAxis(-yaw, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                  glm::angleAxis(-pitchDown, glm::vec3(1.0f, 0.0f, 0.0f)));
        }

        void MapAnglesFrom(const glm::quat& rotation, float& yaw, float& pitchDown)
        {
            const glm::vec3 f = glm::normalize(rotation * glm::vec3(0.0f, 0.0f, -1.0f));
            pitchDown = std::asin(std::clamp(-f.y, -0.999f, 0.999f));
            yaw = std::atan2(f.x, -f.z);
        }
    }

    float FOrbitalMap::FitDistance(const glm::vec2& halfExtent, float pitchRad)
    {
        // Smallest distance at which all four ground corners sit inside the middle of a 16:9 frame
        // (north up), leaving room for the side panels and the title bar.
        const glm::mat4 proj = glm::perspectiveRH_NO(glm::radians(kFovDeg), 16.0f / 9.0f, 1.0f, 100000.0f);
        const glm::vec3 fwd = MapForwardFrom(0.0f, pitchRad);
        const glm::vec3 corners[4] = {
            {-halfExtent.x, 0.0f, -halfExtent.y}, {halfExtent.x, 0.0f, -halfExtent.y},
            {-halfExtent.x, 0.0f, halfExtent.y},  {halfExtent.x, 0.0f, halfExtent.y},
        };
        for (float d = 50.0f; d < 50000.0f; d *= 1.02f)
        {
            const glm::mat4 view = glm::lookAtRH(-fwd * d, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            bool fits = true;
            for (const glm::vec3& c : corners)
            {
                const glm::vec4 clip = proj * view * glm::vec4(c, 1.0f);
                if (clip.w <= 0.0f || std::abs(clip.x / clip.w) > 0.62f || std::abs(clip.y / clip.w) > 0.80f)
                {
                    fits = false;
                    break;
                }
            }
            if (fits)
            {
                return d;
            }
        }
        return 2000.0f;
    }

    void FOrbitalMap::SetArea(const glm::vec2& minXZ, const glm::vec2& maxXZ, float groundY)
    {
        areaMin_ = glm::min(minXZ, maxXZ);
        areaMax_ = glm::max(minXZ, maxXZ);
        groundY_ = groundY;
        fitDistance_ = FitDistance((areaMax_ - areaMin_) * 0.5f, glm::radians(kDefaultPitchDeg));
    }

    void FOrbitalMap::Open()
    {
        if (!open_ && progress_ <= 0.0f)
        {
            // A fresh pull-up always frames the whole area north-up; reopening mid-descent keeps
            // the view the player had.
            // Slightly west of the centre: the area sits right of the console's left column.
            const glm::vec2 c = (areaMin_ + areaMax_) * 0.5f - glm::vec2((areaMax_.x - areaMin_.x) * 0.05f, 0.0f);
            focusGoal_ = focus_ = glm::vec3(c.x, groundY_, c.y);
            yawGoal_ = yaw_ = 0.0f;
            pitchGoal_ = pitch_ = glm::radians(kDefaultPitchDeg);
            distanceGoal_ = distance_ = fitDistance_;
        }
        open_ = true;
    }

    void FOrbitalMap::Close()
    {
        open_ = false;
    }

    void FOrbitalMap::Reset()
    {
        open_ = false;
        progress_ = 0.0f;
    }

    float FOrbitalMap::OverlayAlpha() const
    {
        return MapSmoothStep(0.8f, 1.0f, progress_);
    }

    float FOrbitalMap::TransitAlpha() const
    {
        if (!open_)
        {
            return 0.0f;
        }
        return MapSmoothStep(0.02f, 0.12f, progress_) * (1.0f - MapSmoothStep(0.82f, 0.97f, progress_));
    }

    void FOrbitalMap::Update(float deltaSeconds, const FOrbitalMapInput& input)
    {
        const float dt = std::max(0.0f, deltaSeconds);
        progress_ = std::clamp(progress_ + (open_ ? dt / kOpenSeconds : -dt / kCloseSeconds), 0.0f, 1.0f);
        if (!open_)
        {
            return;
        }

        const float speed = distance_ * 0.6f * (input.Fast ? 2.5f : 1.0f);
        const glm::vec3 fwdFlat(std::sin(yaw_), 0.0f, -std::cos(yaw_));
        const glm::vec3 right(std::cos(yaw_), 0.0f, std::sin(yaw_));
        focusGoal_ += (fwdFlat * input.Forward + right * input.Right) * speed * dt;
        yawGoal_ += input.Rotate * 1.3f * dt;

        const glm::vec2 margin = (areaMax_ - areaMin_) * 0.15f;
        focusGoal_.x = std::clamp(focusGoal_.x, areaMin_.x - margin.x, areaMax_.x + margin.x);
        focusGoal_.z = std::clamp(focusGoal_.z, areaMin_.y - margin.y, areaMax_.y + margin.y);
        focusGoal_.y = groundY_;

        const float k = 1.0f - std::exp(-dt * 9.0f);
        focus_ = glm::mix(focus_, focusGoal_, k);
        yaw_ += MapWrapAngle(yawGoal_ - yaw_) * k;
        pitch_ = glm::mix(pitch_, pitchGoal_, k);
        distance_ = glm::mix(distance_, distanceGoal_, k);
    }

    void FOrbitalMap::AddOrbitDelta(float dx, float dy)
    {
        if (!open_)
        {
            return;
        }
        yawGoal_ += dx * 0.005f;
        pitchGoal_ = std::clamp(pitchGoal_ + dy * 0.004f, glm::radians(kMinPitchDeg), glm::radians(kMaxPitchDeg));
    }

    void FOrbitalMap::AddPanDelta(float dx, float dy)
    {
        if (!open_)
        {
            return;
        }
        // Grab-and-drag: the ground under the cursor follows it (roughly, at 720-1080p).
        const float perPixel = distance_ * 0.0011f;
        const glm::vec3 fwdFlat(std::sin(yaw_), 0.0f, -std::cos(yaw_));
        const glm::vec3 right(std::cos(yaw_), 0.0f, std::sin(yaw_));
        focusGoal_ += (-right * dx + fwdFlat * (dy / std::max(0.3f, std::sin(pitch_)))) * perPixel;
    }

    void FOrbitalMap::FlyTo(const glm::vec3& ground)
    {
        if (!open_)
        {
            return;
        }
        // Update() clamps it to the area margin.
        focusGoal_ = glm::vec3(ground.x, groundY_, ground.z);
    }

    void FOrbitalMap::AdjustZoom(float wheel)
    {
        if (!open_)
        {
            return;
        }
        distanceGoal_ = std::clamp(distanceGoal_ * std::pow(0.85f, wheel), fitDistance_ * kMinZoom,
                                   fitDistance_ * kMaxZoom);
    }

    FCameraSample FOrbitalMap::MapCamera() const
    {
        FCameraSample cam{};
        const glm::vec3 fwd = MapForwardFrom(yaw_, pitch_);
        cam.Position = focus_ - fwd * distance_;
        cam.Rotation = MapRotationFrom(yaw_, pitch_);
        cam.FovDeg = kFovDeg;
        cam.FocalDistance = distance_;
        cam.Aperture = 0.0f;
        return cam;
    }

    FCameraSample FOrbitalMap::Compose(const FCameraSample& ground) const
    {
        const float u = progress_;
        if (u <= 0.0f)
        {
            return ground;
        }
        const FCameraSample map = MapCamera();
        if (u >= 1.0f)
        {
            return map;
        }

        // Lift first, travel second: the camera rises straight off the player, then sweeps over
        // to the overview while still climbing. Altitude blends in log space so the pull-out reads
        // as an even zoom from a few metres to a kilometre.
        const float sv = MapSmoothStep(0.0f, 0.72f, u);
        const float sh = MapSmoothStep(0.22f, 1.0f, u);
        const float sr = MapSmoothStep(0.04f, 0.9f, u);

        FCameraSample out{};
        const float base = std::min(groundY_, ground.Position.y - 2.0f);
        const float altGround = std::max(1.0f, ground.Position.y - base);
        const float altMap = std::max(altGround, map.Position.y - base);
        out.Position.y = base + std::exp(glm::mix(std::log(altGround), std::log(altMap), sv));
        out.Position.x = glm::mix(ground.Position.x, map.Position.x, sh);
        out.Position.z = glm::mix(ground.Position.z, map.Position.z, sh);

        float groundYaw = 0.0f;
        float groundPitch = 0.0f;
        MapAnglesFrom(ground.Rotation, groundYaw, groundPitch);
        const float yaw = groundYaw + MapWrapAngle(yaw_ - groundYaw) * sr;
        const float pitch = glm::mix(groundPitch, pitch_, sr);
        out.Rotation = MapRotationFrom(yaw, pitch);

        out.FovDeg = glm::mix(ground.FovDeg, map.FovDeg, sh);
        out.FocalDistance = glm::mix(ground.FocalDistance, map.FocalDistance, sv);
        out.Aperture = glm::mix(ground.Aperture, 0.0f, sv);
        return out;
    }
}
