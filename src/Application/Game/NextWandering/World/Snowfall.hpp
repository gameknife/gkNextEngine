#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    struct FSnowfall
    {
        float Time = 0.0f;
        float Strength = 0.0f;
        float ShutterScale = 0.0f;
        float FrameSeconds = 0.0f;
        glm::vec3 TruckGround{0.0f};
        glm::quat TruckRotation{1.0f, 0.0f, 0.0f, 0.0f};
        bool HasTruck = false;
        float WheelSprayStrength = 0.0f;
        float TruckSpeedMs = 0.0f;
        float WheelSlip = 0.0f;
        float BrakeLight = 0.0f;
    };

    void RegisterSnowfallPass();
}
