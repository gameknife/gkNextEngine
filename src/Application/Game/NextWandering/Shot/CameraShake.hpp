#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    // Purely rotational (+ micro FOV) deterministic shake sample. Zero translation offset
    // prevents the camera from ever clipping into narrow geometry (e.g., the BWE arch).
    struct FCameraShakeSample
    {
        glm::vec3 EulerDeg{0.0f}; // x = pitch, y = yaw, z = roll (degrees)
        float FovDeltaDeg = 0.0f;

        glm::quat ApplyToRotation(const glm::quat& baseRotation) const;
    };

    class FCameraShake final
    {
    public:
        static FCameraShakeSample EvaluateHandheld(float seconds, float strength);

        // Pure function of shotTimeSeconds: bit-deterministic for align.py captures and replays,
        // and strictly zero from 30.5 s onward for the vacuum-of-space silence contrast.
        static FCameraShakeSample EvaluateShot(float shotTimeSeconds, float strength = 1.0f);
    };
}
