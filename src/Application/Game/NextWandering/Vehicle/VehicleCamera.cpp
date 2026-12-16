#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Vehicle/VehicleCamera.hpp"

#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
#include <algorithm>
#include <cmath>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

namespace NextWandering
{
    void FVehicleCamera::Reset(const FTransporterVehicle& vehicle)
    {
        mode_ = EViewMode::OrbitWheelWatch;
        yawOffset_ = northSample ? -0.34f : -0.22f;
        pitch_ = northSample ? 0.30f : 0.22f;
        distance_ = northSample ? 19.0f : 13.5f;
        glm::vec3 fwd = vehicle.RenderBodyRotation() * glm::vec3(1.0f, 0.0f, 0.0f);
        fwd.y = 0.0f;
        smoothedForward_ = glm::length(fwd) > 0.05f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, -1.0f);
        initialized_ = true;
        hasPrevCabMotion_ = false;
        headPitchRad_ = 0.0f;
        headPitchVel_ = 0.0f;
        headRollRad_ = 0.0f;
        headRollVel_ = 0.0f;
        headBobY_ = 0.0f;
        headBobVel_ = 0.0f;
    }

    void FVehicleCamera::ToggleViewMode()
    {
        mode_ = (mode_ == EViewMode::OrbitWheelWatch) ? EViewMode::InCab : EViewMode::OrbitWheelWatch;
        hasPrevCabMotion_ = false;
        headPitchRad_ = 0.0f;
        headPitchVel_ = 0.0f;
        headRollRad_ = 0.0f;
        headRollVel_ = 0.0f;
        headBobY_ = 0.0f;
        headBobVel_ = 0.0f;
    }

    void FVehicleCamera::AddOrbitDelta(float deltaX, float deltaY)
    {
        yawOffset_ -= deltaX * 0.0045f;
        pitch_ = std::clamp(pitch_ + deltaY * 0.0038f, 0.04f, 1.05f);
    }

    void FVehicleCamera::AdjustZoom(float wheelDelta)
    {
        distance_ = std::clamp(distance_ - wheelDelta * 0.9f, 8.5f, 24.0f);
    }

    void FVehicleCamera::ApplyAutoFocus(FCameraSample& camera, const FTransporterVehicle& vehicle) const
    {
        if (mode_ == EViewMode::InCab)
        {
            // Keep both the controls at arm's length and the road ahead readable.
            camera.Aperture = 0.0f;
            return;
        }

        // Project the visible truck (including bumpers, wheels and cab) onto the view axis.
        const glm::vec3 forward = camera.Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 localForward = glm::conjugate(vehicle.RenderBodyRotation()) * forward;
        const float center = glm::dot(vehicle.RenderBodyPosition() - camera.Position, forward) + 0.5f * localForward.y;
        const float extent = glm::dot(glm::abs(localForward), vehicle.Setup().Scout() ? glm::vec3(2.85f, 1.55f, 1.25f) : glm::vec3(6.0f, 2.0f, 2.0f));
        if (center <= extent)
        {
            camera.Aperture = 0.0f;
            return;
        }

        // CoC is linear in inverse depth. The harmonic mean balances blur at both ends.
        // Limit the worst blur to about one pixel at 1080p / 54 degrees, retaining the wide shot aperture.
        const float depthProduct = (center - extent) * (center + extent);
        camera.FocalDistance = depthProduct / center;
        camera.Aperture = std::min(0.12f, 0.002f * depthProduct / extent);
    }

    FCameraSample FVehicleCamera::Update(float deltaSeconds, const FTransporterVehicle& vehicle, float shakeScale)
    {
        const float dt = std::clamp(deltaSeconds, 1.0e-4f, 0.08f);
        const glm::vec3 bodyPos = vehicle.RenderBodyPosition();
        const glm::quat bodyRot = vehicle.RenderBodyRotation();

        if (mode_ == EViewMode::InCab)
        {
            const float s = std::max(0.0f, shakeScale);
            cabClock_ += dt;
            glm::vec3 localAccel(0.0f);
            if (hasPrevCabMotion_)
            {
                const glm::vec3 vel = (bodyPos - prevBodyPos_) / dt;
                const glm::vec3 worldAccel = (vel - prevBodyVel_) / dt;
                localAccel = glm::inverse(bodyRot) * worldAccel;
                prevBodyVel_ = vel;
            }
            else
            {
                prevBodyVel_ = glm::vec3(0.0f);
                hasPrevCabMotion_ = true;
            }
            prevBodyPos_ = bodyPos;

            // Second-order spring-damper driver head inertia (longitudinal pitch, lateral roll, vertical bump).
            constexpr float kSpring = 54.0f;
            constexpr float kDamping = 13.5f;
            const float targetPitch = std::clamp(-localAccel.x * 0.012f, glm::radians(-4.0f), glm::radians(4.0f)) * s;
            const float targetRoll = std::clamp(localAccel.z * 0.011f, glm::radians(-3.2f), glm::radians(3.2f)) * s;
            const float targetBob = std::clamp(-localAccel.y * 0.0045f, -0.032f, 0.032f) * s;

            headPitchVel_ += (kSpring * (targetPitch - headPitchRad_) - kDamping * headPitchVel_) * dt;
            headPitchRad_ = std::clamp(headPitchRad_ + headPitchVel_ * dt, glm::radians(-4.5f), glm::radians(4.5f));
            headRollVel_ += (kSpring * (targetRoll - headRollRad_) - kDamping * headRollVel_) * dt;
            headRollRad_ = std::clamp(headRollRad_ + headRollVel_ * dt, glm::radians(-3.5f), glm::radians(3.5f));
            headBobVel_ += (kSpring * (targetBob - headBobY_) - kDamping * headBobVel_) * dt;
            headBobY_ = std::clamp(headBobY_ + headBobVel_ * dt, -0.035f, 0.035f);

            const float idlePitch = glm::radians(0.045f) * s * std::sin(cabClock_ * 6.2831853f * 13.5f);
            const float idleRoll = glm::radians(0.035f) * s * std::sin(cabClock_ * 6.2831853f * 9.8f + 1.4f);

            // Driver seat inside the open-glazed CN171-11 cab looking directly over the glowing
            // spherical steering wheel (SCAD [3.68, 0.55, 2.94] -> engine [+3.68, 2.94-1.45, -0.55]).
            // The two sealed utility cabs use an exterior windscreen camera.
            const auto setup = vehicle.Setup();
            const float eyeX = setup.Scout() ? 1.24f : setup.Light() ? 5.65f : 2.55f;
            const float eyeY = setup.Scout() ? 2.18f : setup.Light() ? 3.09f : 3.22f;
            const glm::vec3 eyeLocal(eyeX, eyeY - FTransporterVehicle::kChassisOriginHeight + headBobY_, -0.55f);
            const glm::vec3 lookLocal(18.0f, eyeY - 0.57f - FTransporterVehicle::kChassisOriginHeight, -0.35f);
            const glm::vec3 eye = bodyPos + bodyRot * eyeLocal;
            const glm::vec3 target = bodyPos + bodyRot * lookLocal;
            const glm::vec3 up = bodyRot * glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::mat4 view = glm::lookAtRH(eye, target, up);
            const glm::quat baseRot = glm::normalize(glm::quat_cast(glm::inverse(view)));
            const glm::quat headRot =
                glm::angleAxis(headPitchRad_ + idlePitch, glm::vec3(1.0f, 0.0f, 0.0f)) *
                glm::angleAxis(headRollRad_ + idleRoll, glm::vec3(0.0f, 0.0f, 1.0f));
            FCameraSample out{};
            out.Position = eye;
            out.Rotation = glm::normalize(baseRot * headRot);
            out.FovDeg = 68.0f;
            out.FocalDistance = 18.0f;
            out.Aperture = 0.0f;
            return out;
        }

        glm::vec3 fwd = bodyRot * glm::vec3(1.0f, 0.0f, 0.0f);
        fwd.y = 0.0f;
        if (glm::length(fwd) > 0.05f)
        {
            fwd = glm::normalize(fwd);
            if (!initialized_)
            {
                smoothedForward_ = fwd;
                initialized_ = true;
            }
            else
            {
                const float alpha = 1.0f - std::exp(-dt * 3.5f);
                smoothedForward_ = glm::normalize(glm::mix(smoothedForward_, fwd, alpha));
            }
        }

        const glm::quat orbit = glm::angleAxis(yawOffset_, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::vec3 camFwd = orbit * smoothedForward_;
        const glm::vec3 camRight = glm::normalize(glm::cross(camFwd, glm::vec3(0.0f, 1.0f, 0.0f)));

        // Off-center lateral offset + low anchor keeps all 4 articulated side tires & snow sink clearly framed.
        const auto motion = vehicle.RideMotion() * std::clamp(shakeScale, 0.f, 1.f);
        const glm::vec3 target = bodyPos + camFwd * 1.4f + camRight * (0.9f - 6.f * motion.y)
                               + glm::vec3(0.0f, 0.35f - 0.65f * motion.z, 0.0f);
        // Ease under the N-017 truss, including the trailing camera on exit.
        const float approach = glm::smoothstep(20.f, 50.f, vehicle.SpeedKmh());
        const float bridge = (1.f - glm::smoothstep(42.f, 62.f, std::abs(bodyPos.z + 23.f))) *
                             (1.f - glm::smoothstep(9.f, 18.f, std::abs(bodyPos.x + 301.f)));
        const float range = distance_ * (vehicle.Setup().Scout() ? 0.74f : 1.f) * (1.f + 0.12f * approach + 1.25f * motion.x * (1.f - bridge));
        const float horiz = std::cos(pitch_) * range;
        const float height = std::sin(pitch_) * range;
        const float vert = glm::mix(height, std::min(height, 2.6f), bridge);
        const glm::vec3 eye = target - camFwd * horiz + glm::vec3(0.0f, vert, 0.0f);

        const glm::mat4 view = glm::lookAtRH(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
        FCameraSample out{};
        out.Position = eye;
        out.Rotation = glm::normalize(glm::quat_cast(glm::inverse(view)));
        out.FovDeg = chaseFovDeg;
        out.FocalDistance = range;
        out.Aperture = 0.0f;
        return out;
    }
}
