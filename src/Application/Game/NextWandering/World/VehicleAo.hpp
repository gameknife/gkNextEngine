#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    enum class EVehicleOccluderKind : uint8_t
    {
        HeavyTransporter,
        LightTruck,
        Scout,
        SemiS04,
        SemiS05,
        SceneVehicle,
    };

    // GPU-packed analytical underbody + wheel contact occluder (80 bytes, 16-byte aligned).
    // Local frame: origin at the chassis belly centre, +X forward, +Y up, +Z right.
    struct alignas(16) FVehicleOccluder
    {
        glm::vec4 BellyCenterAndRadius{0.0f};      // xyz = world belly centre, w = conservative world bounding radius
        glm::vec4 Rotation{0.0f, 0.0f, 0.0f, 1.0f}; // xyzw = unit quaternion (local -> world)
        glm::vec4 HalfExtentsAndHeight{0.0f};      // x = halfLength, y = halfWidth, z = bellyClearance, w = strengthScale
        glm::vec4 WheelGeom{0.0f};                 // x = halfTrackZ, y = wheelRadius, z = wheelWidth, w = axleCount (0..4)
        glm::vec4 AxleX{0.0f};                     // up to 4 axle local X coordinates relative to belly centre
    };
    static_assert(sizeof(FVehicleOccluder) == 80);

    struct FVehicleAoState
    {
        static constexpr uint32_t kMaxOccluders = 64u;
        static constexpr float kMaxCullDistance = 145.0f;

        std::vector<FVehicleOccluder> Occluders;
        float Strength = 1.0f;

        void Clear()
        {
            Occluders.clear();
        }
    };

    // Builds an occluder from a vehicle's ground-reference (or semi deck-reference) world pose.
    FVehicleOccluder MakeVehicleOccluder(EVehicleOccluderKind kind, const glm::vec3& worldPos,
                                         const glm::quat& worldRot, float wheelbaseOverride = 0.0f);

    void RegisterVehicleAoPass();
}
