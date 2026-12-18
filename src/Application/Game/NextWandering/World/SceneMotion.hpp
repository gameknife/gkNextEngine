#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"

#include <memory>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Assets
{
    class Node;
    class Scene;
}

namespace Runtime
{
    class TerrainComponent;
}

namespace NextWandering
{
    // Machines that move on their own, declared in SCAD with anim_* module parameters (see
    // docs/AGENT_GUIDE/NextWandering.md). A moving part is its own module call whose local origin
    // is its pivot (spin / swing) or start point (slide):
    //   anim_spin  = deg/s                   continuous rotation about anim_axis
    //   anim_swing = amplitude deg           anim_period s, sine oscillation about anim_axis
    //   anim_slide = m/s                     translation along anim_axis, wrapping every anim_repeat m
    //   anim_axis  = "x" | "y" | "z"         SCAD local axis of the part (default "z")
    //   anim_phase                           deg (spin, swing: of the cycle) or m (slide)
    // Vehicles follow a closed polyline:
    //   anim_route = [x, y, z, x, y, z, ...] SCAD world points; anim_speed m/s; anim_phase m along it;
    //   anim_base  = wheelbase m (heading = rear -> front sample); anim_ground = "terrain" snaps to the
    //   terrain instead of the authored z. Descendants with anim_roll = radius roll with the distance.
    enum class EMotionKind : uint8_t
    {
        Spin,
        Swing,
        Slide,
    };

    struct FMotionSpec
    {
        EMotionKind Kind = EMotionKind::Spin;
        glm::vec3 Axis{0.0f, 1.0f, 0.0f}; // engine-space axis in the part's own frame
        float Rate = 0.0f;                // spin deg/s, swing amplitude deg, slide m/s
        float Period = 0.0f;              // swing seconds, slide repeat metres
        float Phase = 0.0f;               // deg, or metres for slides
    };

    struct FRoute
    {
        std::vector<glm::vec3> Points; // engine world space, closed loop
        std::vector<float> Cumulative; // arc length at the start of each segment
        float Length = 0.0f;

        void Build(std::vector<glm::vec3> points);
        glm::vec3 PointAt(float distance) const; // wraps around the loop
    };

    struct FRoutePose
    {
        glm::vec3 Position{0.0f};
        glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 Forward{1.0f, 0.0f, 0.0f};
    };

    class FSceneMotion
    {
    public:
        // Pure helpers (unit tested).
        static glm::vec3 ScadAxis(std::string_view axis);
        static float SpinAngleDeg(const FMotionSpec& spec, float timeSeconds);
        static float SlideOffset(const FMotionSpec& spec, float timeSeconds);
        // Vehicle pose at a distance along the route: midpoint of the axles a wheelbase apart, heading
        // rear -> front, local +X forward and +Y up (as the transporters).
        static FRoutePose SampleRoute(const FRoute& route, float distance, float wheelbase);

        void Bind(Assets::Scene& scene, NextPhysics* physics, const std::vector<Runtime::TerrainComponent*>& terrains);
        void Clear();

        // film: every pose is f(time). Roaming: the clock carries on from the frozen shot time and
        // vehicles hold back while something in `obstacles` (player truck, suit) or another vehicle
        // is right in front of them.
        void Update(float shotTime, bool film, float deltaSeconds, const std::vector<glm::vec3>& obstacles,
                    NextPhysics* physics);

        size_t PartCount() const { return parts_.size(); }
        size_t VehicleCount() const { return vehicles_.size(); }
        // Distance travelled by vehicle `index` (queries / tests).
        float VehicleTravel(size_t index) const;
        glm::vec3 VehiclePosition(size_t index) const;
        FRoutePose VehiclePose(size_t index) const { return index < vehicles_.size() ? vehicles_[index].Pose : FRoutePose{}; }
        float VehicleWheelbase(size_t index) const { return index < vehicles_.size() ? vehicles_[index].Wheelbase : 8.0f; }
        const std::shared_ptr<Assets::Node>& VehicleNode(size_t index) const
        {
            static const std::shared_ptr<Assets::Node> kEmpty;
            return index < vehicles_.size() ? vehicles_[index].Node : kEmpty;
        }

    private:
        struct FPart
        {
            std::shared_ptr<Assets::Node> Node;
            FMotionSpec Spec;
            glm::vec3 BaseTranslation{0.0f};
            glm::quat BaseRotation{1.0f, 0.0f, 0.0f, 0.0f};
            glm::vec3 BaseScale{1.0f};
        };

        struct FRollPart
        {
            std::shared_ptr<Assets::Node> Node;
            glm::quat BaseRotation{1.0f, 0.0f, 0.0f, 0.0f};
            float Radius = 1.0f;
        };

        struct FBodyHome
        {
            NextBodyID Body;
            glm::vec3 LocalPosition{0.0f}; // body pose in the vehicle's frame at load
            glm::quat LocalRotation{1.0f, 0.0f, 0.0f, 0.0f};
        };

        struct FVehicle
        {
            std::shared_ptr<Assets::Node> Node;
            FRoute Route;
            float Speed = 0.0f;
            float Phase = 0.0f;
            float Wheelbase = 8.0f;
            bool SnapToTerrain = false;
            std::vector<FRollPart> Wheels;
            std::vector<FBodyHome> Bodies;
            float Travel = 0.0f;
            float Throttle = 1.0f; // 0..1 while roaming (yield)
            FRoutePose Pose;
        };

        void ApplyPart(const FPart& part, float time) const;
        void ApplyVehicle(FVehicle& vehicle, NextPhysics* physics) const;

        std::vector<FPart> parts_;
        std::vector<FVehicle> vehicles_;
        std::vector<Runtime::TerrainComponent*> terrains_;
        float clock_ = 0.0f;
    };
}
