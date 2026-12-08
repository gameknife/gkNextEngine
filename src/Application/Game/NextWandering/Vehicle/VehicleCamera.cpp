#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Vehicle/VehicleCamera.hpp"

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
        yawOffset_ = -0.22f;
        pitch_ = 0.22f;
        distance_ = 13.5f;
        glm::vec3 fwd = vehicle.RenderBodyRotation() * glm::vec3(1.0f, 0.0f, 0.0f);
        fwd.y = 0.0f;
        smoothedForward_ = glm::length(fwd) > 0.05f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, -1.0f);
        initialized_ = true;
    }

    void FVehicleCamera::ToggleViewMode()
    {
        mode_ = (mode_ == EViewMode::OrbitWheelWatch) ? EViewMode::InCab : EViewMode::OrbitWheelWatch;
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

    FCameraSample FVehicleCamera::Update(float deltaSeconds, const FTransporterVehicle& vehicle)
    {
        const float dt = std::clamp(deltaSeconds, 1.0e-4f, 0.08f);
        const glm::vec3 bodyPos = vehicle.RenderBodyPosition();
        const glm::quat bodyRot = vehicle.RenderBodyRotation();

        if (mode_ == EViewMode::InCab)
        {
            // Driver seat inside the open-glazed CN171-11 cab looking directly over the glowing
            // spherical steering wheel (SCAD [3.68, 0.55, 2.94] -> engine [+3.68, 2.94-1.45, -0.55]).
            const glm::vec3 eyeLocal(2.55f, 3.22f - FTransporterVehicle::kChassisOriginHeight, -0.55f);
            const glm::vec3 lookLocal(18.0f, 2.65f - FTransporterVehicle::kChassisOriginHeight, -0.35f);
            const glm::vec3 eye = bodyPos + bodyRot * eyeLocal;
            const glm::vec3 target = bodyPos + bodyRot * lookLocal;
            const glm::vec3 up = bodyRot * glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::mat4 view = glm::lookAtRH(eye, target, up);
            FCameraSample out{};
            out.Position = eye;
            out.Rotation = glm::normalize(glm::quat_cast(glm::inverse(view)));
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
        const glm::vec3 target = bodyPos + camFwd * 1.4f + camRight * 0.9f + glm::vec3(0.0f, 0.35f, 0.0f);
        const float horiz = std::cos(pitch_) * distance_;
        const float vert = std::sin(pitch_) * distance_;
        const glm::vec3 eye = target - camFwd * horiz + glm::vec3(0.0f, vert, 0.0f);

        const glm::mat4 view = glm::lookAtRH(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
        FCameraSample out{};
        out.Position = eye;
        out.Rotation = glm::normalize(glm::quat_cast(glm::inverse(view)));
        out.FovDeg = 54.0f;
        out.FocalDistance = distance_;
        out.Aperture = 0.0f;
        return out;
    }
}
