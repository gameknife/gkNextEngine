#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/SceneMotion.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Modules/ScadLoader/FScadShared.h"

#include <algorithm>
#include <cmath>
#if IOS
#include <locale>
#include <sstream>
#else
#include <charconv>
#endif

namespace NextWandering
{
    namespace
    {
        constexpr double kTwoPi = 6.283185307179586;
        // Roaming: a vehicle holds back while something is this far in front of its centre and
        // within half a lane of its heading.
        constexpr float kYieldAhead = 19.0f;
        constexpr float kYieldHalfWidth = 4.6f;
        constexpr float kThrottleUp = 0.6f;   // per second
        constexpr float kThrottleDown = 3.0f; // per second

        std::vector<float> ParseNumberList(std::string_view text)
        {
            std::vector<float> out;
            size_t pos = 0;
            while (pos < text.size())
            {
                size_t end = text.find(',', pos);
                if (end == std::string_view::npos)
                {
                    end = text.size();
                }
                std::string_view token = text.substr(pos, end - pos);
                while (!token.empty() && token.front() == ' ')
                {
                    token.remove_prefix(1);
                }
                float value = 0.0f;
#if IOS
                // Floating-point from_chars requires iOS 26. SCAD numbers use a decimal point.
                std::istringstream number{std::string(token)};
                number.imbue(std::locale::classic());
                if (number >> std::noskipws >> value)
#else
                const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), value);
                if (ec == std::errc() && ptr != token.data())
#endif
                {
                    out.push_back(value);
                }
                pos = end + 1;
            }
            return out;
        }

        // SCAD world (x east, y north, z up) -> engine world (x, z, -y).
        glm::vec3 ScadPoint(float x, float y, float z)
        {
            return {x, z, -y};
        }

        float WrapPositive(double value, double period)
        {
            if (period <= 0.0)
            {
                return 0.0f;
            }
            double r = std::fmod(value, period);
            if (r < 0.0)
            {
                r += period;
            }
            return static_cast<float>(r);
        }

        FRoutePose PoseFromAxles(const glm::vec3& front, const glm::vec3& back)
        {
            FRoutePose pose{};
            pose.Position = (front + back) * 0.5f;
            glm::vec3 forward = front - back;
            if (glm::length(forward) < 1.0e-4f)
            {
                forward = glm::vec3(1.0f, 0.0f, 0.0f);
            }
            forward = glm::normalize(forward);
            const glm::vec3 worldUp(0.0f, 1.0f, 0.0f);
            glm::vec3 right = glm::cross(forward, worldUp);
            right = glm::length(right) < 1.0e-4f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::normalize(right);
            const glm::vec3 up = glm::normalize(glm::cross(right, forward));
            // Columns: +X forward, +Y up, +Z right (SCAD +X forward, +Z up, -Y right).
            pose.Rotation = glm::normalize(glm::quat_cast(glm::mat3(forward, up, right)));
            pose.Forward = forward;
            return pose;
        }

        void PlaceNodeAtWorldPose(const std::shared_ptr<Assets::Node>& node, const glm::vec3& pos, const glm::quat& rot)
        {
            if (const Assets::Node* parent = node->GetParent())
            {
                const glm::quat inv = glm::inverse(parent->WorldRotation());
                node->SetTranslation(inv * (pos - parent->WorldTranslation()));
                node->SetRotation(glm::normalize(inv * rot));
            }
            else
            {
                node->SetTranslation(pos);
                node->SetRotation(rot);
            }
            node->RecalcTransform(true);
        }

        void CollectRollParts(const std::shared_ptr<Assets::Node>& node, std::vector<std::shared_ptr<Assets::Node>>& out,
                              std::vector<float>& radii)
        {
            for (const std::shared_ptr<Assets::Node>& child : node->Children())
            {
                if (!child)
                {
                    continue;
                }
                const Assets::Scad::FMetadata meta = Assets::Scad::ParseScadMetadata(child->GetMetadata());
                const float radius = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_roll", 0.0));
                if (radius > 0.01f)
                {
                    out.push_back(child);
                    radii.push_back(radius);
                }
                CollectRollParts(child, out, radii);
            }
        }

        void CollectVehicleBodies(const Assets::Scene& scene, const std::shared_ptr<Assets::Node>& node,
                           std::vector<NextBodyID>& out)
        {
            if (const NextBodyID bid = scene.FindNodePhysicsBody(*node); !bid.IsInvalid())
            {
                out.push_back(bid);
            }
            for (const std::shared_ptr<Assets::Node>& child : node->Children())
            {
                if (child)
                {
                    CollectVehicleBodies(scene, child, out);
                }
            }
        }
    }

    void FRoute::Build(std::vector<glm::vec3> points)
    {
        Points = std::move(points);
        Cumulative.assign(Points.size(), 0.0f);
        Length = 0.0f;
        for (size_t i = 0; i < Points.size(); ++i)
        {
            Cumulative[i] = Length;
            Length += glm::length(Points[(i + 1) % Points.size()] - Points[i]);
        }
    }

    glm::vec3 FRoute::PointAt(float distance) const
    {
        if (Points.empty())
        {
            return glm::vec3(0.0f);
        }
        if (Points.size() == 1 || Length <= 1.0e-4f)
        {
            return Points.front();
        }
        const float s = WrapPositive(distance, Length);
        const auto it = std::upper_bound(Cumulative.begin(), Cumulative.end(), s);
        const size_t i = static_cast<size_t>(std::max<ptrdiff_t>(0, (it - Cumulative.begin()) - 1));
        const glm::vec3& a = Points[i];
        const glm::vec3& b = Points[(i + 1) % Points.size()];
        const float segment = glm::length(b - a);
        const float u = segment > 1.0e-5f ? std::clamp((s - Cumulative[i]) / segment, 0.0f, 1.0f) : 0.0f;
        return glm::mix(a, b, u);
    }

    glm::vec3 FSceneMotion::ScadAxis(std::string_view axis)
    {
        if (axis == "x")
        {
            return {1.0f, 0.0f, 0.0f};
        }
        if (axis == "y")
        {
            return {0.0f, 0.0f, -1.0f};
        }
        return {0.0f, 1.0f, 0.0f};
    }

    float FSceneMotion::SpinAngleDeg(const FMotionSpec& spec, float timeSeconds)
    {
        if (spec.Kind == EMotionKind::Swing)
        {
            if (spec.Period <= 1.0e-3f)
            {
                return 0.0f;
            }
            const double cycle = kTwoPi * static_cast<double>(timeSeconds) / spec.Period + glm::radians(static_cast<double>(spec.Phase));
            return static_cast<float>(spec.Rate * std::sin(cycle));
        }
        if (spec.Kind == EMotionKind::Spin)
        {
            return WrapPositive(static_cast<double>(spec.Phase) + static_cast<double>(spec.Rate) * timeSeconds, 360.0);
        }
        return 0.0f;
    }

    float FSceneMotion::SlideOffset(const FMotionSpec& spec, float timeSeconds)
    {
        if (spec.Kind != EMotionKind::Slide)
        {
            return 0.0f;
        }
        return WrapPositive(static_cast<double>(spec.Phase) + static_cast<double>(spec.Rate) * timeSeconds, spec.Period);
    }

    FRoutePose FSceneMotion::SampleRoute(const FRoute& route, float distance, float wheelbase)
    {
        const float half = std::max(0.1f, wheelbase * 0.5f);
        return PoseFromAxles(route.PointAt(distance + half), route.PointAt(distance - half));
    }

    void FSceneMotion::Bind(Assets::Scene& scene, NextPhysics* physics,
                            const std::vector<Runtime::TerrainComponent*>& terrains)
    {
        Clear();
        terrains_ = terrains;
        for (const std::shared_ptr<Assets::Node>& node : scene.Nodes())
        {
            if (!node)
            {
                continue;
            }
            const std::string& raw = node->GetMetadata();
            if (raw.find("anim_") == std::string::npos)
            {
                continue;
            }
            const Assets::Scad::FMetadata meta = Assets::Scad::ParseScadMetadata(raw);

            const std::vector<float> route = ParseNumberList(Assets::Scad::MetadataString(meta, "anim_route", ""));
            if (route.size() >= 6)
            {
                FVehicle vehicle{};
                vehicle.Node = node;
                std::vector<glm::vec3> points;
                for (size_t i = 0; i + 2 < route.size(); i += 3)
                {
                    points.push_back(ScadPoint(route[i], route[i + 1], route[i + 2]));
                }
                vehicle.Route.Build(std::move(points));
                vehicle.Speed = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_speed", 6.0));
                vehicle.Phase = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_phase", 0.0));
                vehicle.Wheelbase = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_base", 8.0));
                vehicle.SnapToTerrain = Assets::Scad::MetadataString(meta, "anim_ground", "") == "terrain";

                std::vector<std::shared_ptr<Assets::Node>> rollNodes;
                std::vector<float> radii;
                CollectRollParts(node, rollNodes, radii);
                for (size_t i = 0; i < rollNodes.size(); ++i)
                {
                    vehicle.Wheels.push_back({rollNodes[i], rollNodes[i]->Rotation(), radii[i]});
                }

                if (physics)
                {
                    const glm::vec3 nodePos = node->WorldTranslation();
                    const glm::quat invRot = glm::inverse(glm::normalize(node->WorldRotation()));
                    std::vector<NextBodyID> ids;
                    CollectVehicleBodies(scene, node, ids);
                    for (const NextBodyID id : ids)
                    {
                        if (const FNextPhysicsBody* body = physics->GetBody(id))
                        {
                            vehicle.Bodies.push_back({id, invRot * (body->position - nodePos),
                                                      glm::normalize(invRot * body->rotation)});
                        }
                    }
                }
                vehicles_.push_back(std::move(vehicle));
                continue;
            }

            FPart part{};
            part.Node = node;
            part.BaseTranslation = node->Translation();
            part.BaseRotation = node->Rotation();
            part.BaseScale = node->Scale();
            part.Spec.Axis = ScadAxis(Assets::Scad::MetadataString(meta, "anim_axis", "z"));
            part.Spec.Phase = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_phase", 0.0));
            const float spin = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_spin", 0.0));
            const float swing = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_swing", 0.0));
            const float slide = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_slide", 0.0));
            if (spin != 0.0f)
            {
                part.Spec.Kind = EMotionKind::Spin;
                part.Spec.Rate = spin;
            }
            else if (swing != 0.0f)
            {
                part.Spec.Kind = EMotionKind::Swing;
                part.Spec.Rate = swing;
                part.Spec.Period = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_period", 20.0));
            }
            else if (slide != 0.0f)
            {
                part.Spec.Kind = EMotionKind::Slide;
                part.Spec.Rate = slide;
                part.Spec.Period = static_cast<float>(Assets::Scad::MetadataNumber(meta, "anim_repeat", 0.0));
                if (part.Spec.Period <= 1.0e-3f)
                {
                    continue;
                }
            }
            else
            {
                continue;
            }
            parts_.push_back(std::move(part));
        }
    }

    void FSceneMotion::Clear()
    {
        parts_.clear();
        vehicles_.clear();
        terrains_.clear();
        clock_ = 0.0f;
    }

    void FSceneMotion::ApplyPart(const FPart& part, float time) const
    {
        if (part.Spec.Kind == EMotionKind::Slide)
        {
            const float offset = SlideOffset(part.Spec, time);
            part.Node->SetTranslation(part.BaseTranslation +
                                      part.BaseRotation * (part.BaseScale * part.Spec.Axis * offset));
        }
        else
        {
            const float angle = glm::radians(SpinAngleDeg(part.Spec, time));
            part.Node->SetRotation(glm::normalize(part.BaseRotation * glm::angleAxis(angle, part.Spec.Axis)));
        }
        part.Node->RecalcTransform(true);
    }

    void FSceneMotion::ApplyVehicle(FVehicle& vehicle, NextPhysics* physics) const
    {
        const float half = std::max(0.1f, vehicle.Wheelbase * 0.5f);
        glm::vec3 front = vehicle.Route.PointAt(vehicle.Travel + half);
        glm::vec3 back = vehicle.Route.PointAt(vehicle.Travel - half);
        if (vehicle.SnapToTerrain)
        {
            for (glm::vec3* p : {&front, &back})
            {
                for (const Runtime::TerrainComponent* terrain : terrains_)
                {
                    if (terrain && terrain->HasData() && terrain->ContainsWorld(p->x, p->z))
                    {
                        p->y = terrain->SampleHeight(p->x, p->z);
                        break;
                    }
                }
            }
        }
        vehicle.Pose = PoseFromAxles(front, back);
        PlaceNodeAtWorldPose(vehicle.Node, vehicle.Pose.Position, vehicle.Pose.Rotation);

        for (const FRollPart& wheel : vehicle.Wheels)
        {
            // Axle along SCAD Y (engine -Z): rolling forward turns it about engine +Z by -s / r.
            const float angle = -WrapPositive(vehicle.Travel / wheel.Radius, kTwoPi);
            wheel.Node->SetRotation(glm::normalize(wheel.BaseRotation *
                                                   glm::angleAxis(angle, glm::vec3(0.0f, 0.0f, 1.0f))));
            wheel.Node->RecalcTransform(true);
        }

        if (physics)
        {
            for (const FBodyHome& body : vehicle.Bodies)
            {
                physics->SetBodyTransform(body.Body, vehicle.Pose.Position + vehicle.Pose.Rotation * body.LocalPosition,
                                          glm::normalize(vehicle.Pose.Rotation * body.LocalRotation), true);
            }
        }
    }

    void FSceneMotion::Update(float shotTime, bool film, float deltaSeconds, const std::vector<glm::vec3>& obstacles,
                              NextPhysics* physics)
    {
        const float dt = std::max(0.0f, deltaSeconds);
        if (film)
        {
            clock_ = shotTime;
            for (FVehicle& vehicle : vehicles_)
            {
                vehicle.Travel = vehicle.Phase + vehicle.Speed * shotTime;
                vehicle.Throttle = 1.0f;
            }
        }
        else
        {
            clock_ += dt;
            for (size_t i = 0; i < vehicles_.size(); ++i)
            {
                FVehicle& vehicle = vehicles_[i];
                const glm::vec3 pos = vehicle.Pose.Position;
                glm::vec3 forward = vehicle.Pose.Forward;
                forward.y = 0.0f;
                forward = glm::length(forward) > 1.0e-4f ? glm::normalize(forward) : glm::vec3(1.0f, 0.0f, 0.0f);
                auto blocks = [&](const glm::vec3& other)
                {
                    glm::vec3 d = other - pos;
                    d.y = 0.0f;
                    const float ahead = glm::dot(d, forward);
                    const float lateral = glm::length(d - forward * ahead);
                    return ahead > 0.5f && ahead < kYieldAhead && lateral < kYieldHalfWidth;
                };
                bool blocked = false;
                for (const glm::vec3& o : obstacles)
                {
                    blocked = blocked || blocks(o);
                }
                // Only queue behind traffic going the same way: the oncoming lane of a two-lane ramp
                // is inside the yield width, and two haulers waiting for each other would never move.
                for (size_t j = 0; j < vehicles_.size() && !blocked; ++j)
                {
                    blocked = j != i && glm::dot(vehicles_[j].Pose.Forward, vehicle.Pose.Forward) > 0.3f &&
                              blocks(vehicles_[j].Pose.Position);
                }
                const float target = blocked ? 0.0f : 1.0f;
                const float rate = target < vehicle.Throttle ? kThrottleDown : kThrottleUp;
                vehicle.Throttle += std::clamp(target - vehicle.Throttle, -rate * dt, rate * dt);
                vehicle.Travel += vehicle.Speed * vehicle.Throttle * dt;
            }
        }

        for (const FPart& part : parts_)
        {
            ApplyPart(part, clock_);
        }
        // Colliders ride along only while somebody can bump into them.
        for (FVehicle& vehicle : vehicles_)
        {
            ApplyVehicle(vehicle, film ? nullptr : physics);
        }
    }

    float FSceneMotion::VehicleTravel(size_t index) const
    {
        return index < vehicles_.size() ? vehicles_[index].Travel : 0.0f;
    }

    glm::vec3 FSceneMotion::VehiclePosition(size_t index) const
    {
        return index < vehicles_.size() ? vehicles_[index].Pose.Position : glm::vec3(0.0f);
    }
}
