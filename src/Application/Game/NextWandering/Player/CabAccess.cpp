#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Engine/Runtime/Engine.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace
{
    // Match the authored sprint_f and run_b stride lengths in we_suit.scad.
    constexpr float approachSpeed = 5.4f;
    constexpr float retreatSpeed = 3.2f;
    constexpr float alignSeconds = 0.06f;
    constexpr float exitLeadSeconds = 0.14f;
    constexpr float boardingRate = 1.65f;
    constexpr float descentRate = 1.75f;

    float Facing(const glm::vec3& direction)
    {
        return std::atan2(direction.x, direction.z);
    }

    float TurnToward(float from, float to, float weight)
    {
        return from + std::remainder(to - from, 6.2831853f) * weight;
    }
}

void NextWanderingGameInstance::BeginCabAccess(int truck, bool boarding)
{
    if (!sceneReady_ || truck < 0 || access_.truck >= 0) return;
    if (truck == ActiveTruck() && vehicle_.SpeedKmh() > 1.0f)
    {
        PushToast("先停稳");
        return;
    }

    FCabAccess a;
    a.truck = truck;
    a.boarding = boarding;
    const auto setup = haul_.Book().Setup(truck);
    const char* suffix = setup.Scout() ? "_scout" : setup.Light() ? "_light" : "";
    const std::string clip = std::string(boarding ? "board" : "exit") + suffix;
    a.climb = suitPlayer_.AccessClip(clip.c_str());
    a.approach = suitPlayer_.AccessClip(boarding ? "sprint_f" : "run_b");
    if (!a.climb || !a.approach)
    {
        SPDLOG_ERROR("[NextWandering] missing cab access animation {}", clip);
        return;
    }

    // kit_wandering.scad: ladder between axles 1 and 2, utility cab
    // step and scout running board. Z includes clearance for the boot toe.
    a.ladderX = setup.Scout() ? 0.36f : setup.Light() ? 3.60f : 2.70f;
    a.ladderZ = setup.Scout() ? 1.51f : setup.Light() ? 2.05f : 2.32f;
    a.sillHeight = setup.Scout() ? 0.96f : setup.Light() ? 1.72f : 1.97f;
    const auto pose = convoy_.CurrentPose(truck);
    const bool live = truck == ActiveTruck();
    const glm::vec3 base = live ? vehicle_.RenderGroundPosition() : pose.Position;
    const glm::quat rotation = live ? vehicle_.RenderBodyRotation() : pose.Rotation;
    a.start = glm::inverse(rotation) * (suitPlayer_.Position() - base);
    a.start.y = 0;
    a.startYaw = suitPlayer_.Yaw();
    a.side = boarding ? (a.start.z < 0 ? -1.0f : 1.0f) : cabSide_;
    const glm::vec3 ladder(a.ladderX, 0, a.side * a.ladderZ);
    if (boarding)
    {
        // Get clear of the wheels before walking along either flank.
        a.corner = a.start;
        if (std::abs(a.start.z) < a.ladderZ && std::abs(a.start.x - ladder.x) > 0.8f)
        {
            a.corner.z = a.side * (a.ladderZ + 0.32f);
        }
        a.firstLeg = glm::distance(a.start, a.corner);
        a.distance = a.firstLeg + glm::distance(a.corner, ladder);
    }
    else
    {
        a.distance = 1.55f;
        ReleaseWinch();
    }
    // Score both ends of the move, then keep the chosen side for the whole clip.
    const glm::vec3 door = base + rotation * ladder + glm::vec3(0, 1.4f, 0);
    const glm::vec3 outside = door + rotation * glm::vec3(0, 0, a.side * 1.55f);
    constexpr glm::vec3 views[] = {{-2.75f,0.56f,3.5f}, {2.75f,0.7f,3.5f}, {0,1.8f,3.2f},
                                   {-3,2.1f,1.4f}, {3,2.1f,1.4f}, {0,4.5f,1.6f}};
    float best = -1.f;
    for (auto offset : views)
    {
        offset.z *= a.side;
        const auto dir = glm::normalize(rotation * offset);
        const float length = glm::length(offset);
        float score = 1.f;
        for (const auto& point : {door, outside})
            score = std::min(score, CameraObstacle(point, dir, length, truck).value_or(length) / length);
        if (score > best)
        {
            best = score;
            a.viewOffset = offset;
        }
        if (score >= 1.f) break;
    }
    ClearInputState();
    suitPlayer_.BeginAccess();
    cameraHandoff_.Begin(activeCamera_, 0.28f);
    access_ = a;
}

NextWandering::FCameraSample NextWanderingGameInstance::TickCabAccess(float dt)
{
    auto& a = access_;
    if (vehicle_.IsActive())
    {
        NextWandering::FDriveInput parked{};
        parked.Handbrake = true;
        vehicle_.Tick(dt, GetEngine().GetPhysicsEngine(), levelIndex_.Terrains, parked, true);
    }
    const auto pose = convoy_.CurrentPose(a.truck);
    const bool live = a.truck == ActiveTruck();
    const glm::vec3 base = live ? vehicle_.RenderGroundPosition() : pose.Position;
    const glm::quat rotation = live ? vehicle_.RenderBodyRotation() : pose.Rotation;
    const glm::vec3 outward = rotation * glm::vec3(0, 0, a.side);
    const glm::vec3 forward = rotation * glm::vec3(1, 0, 0);
    const glm::vec3 ladder(a.ladderX, 0, a.side * a.ladderZ);
    const float faceCab = Facing(-outward);
    // Ramp speed down over the last stride. Sample the gait by distance
    // rather than wall time so the slowing boots do not skate.
    const float speed = a.boarding ? approachSpeed : retreatSpeed;
    const float ramp = std::min(0.18f, a.distance / speed);
    const float walkTime = a.distance / speed + 0.5f * ramp;
    const float climbTime = a.climb->duration / (a.boarding ? boardingRate : descentRate);
    const float lead = a.boarding ? walkTime + alignSeconds : exitLeadSeconds;
    const float end = lead + climbTime + (a.boarding ? 0.0f : walkTime);
    a.elapsed = std::min(end, a.elapsed + dt);
    // Rush the middle rungs, keep the initial grip and the sill transfer readable.
    // All contacts, root travel and framing share this single clip phase.
    const float t = std::clamp((a.elapsed - lead) / climbTime, 0.0f, 1.0f);
    const float climb = t + 0.24f * t * (1.0f - t) * (2.0f * t - 1.0f);
    const float heightPhase = a.boarding ? climb : 1.0f - climb;
    const float inside = glm::smoothstep(1.0f - 0.48f / a.climb->duration, 1.0f, heightPhase);
    const bool approaching = a.boarding && a.elapsed < walkTime;
    const bool retreating = !a.boarding && a.elapsed > lead + climbTime;
    glm::vec3 local = ladder;
    float yaw = faceCab;
    float phase = climb;
    const Assets::FRigClip* clip = a.climb;
    if (approaching || retreating)
    {
        clip = a.approach;
        const float seconds = approaching ? a.elapsed : a.elapsed - lead - climbTime;
        const float braking = std::max(0.0f, seconds - (walkTime - ramp));
        const float travel = speed * (seconds - 0.5f * braking * braking / std::max(0.001f, ramp));
        phase = std::fmod(travel / (speed * clip->duration), 1.0f);
        if (approaching)
        {
            const bool first = travel < a.firstLeg;
            const glm::vec3 origin = first ? a.start : a.corner;
            const glm::vec3 target = first ? a.corner : ladder;
            const float distance = first ? travel : travel - a.firstLeg;
            local = glm::mix(origin, target, distance / std::max(0.001f, glm::length(target - origin)));
            const float walking = Facing(rotation * (target - origin));
            yaw = TurnToward(a.startYaw, walking, glm::smoothstep(0.0f, 0.14f, seconds));
            yaw = TurnToward(yaw, faceCab, glm::smoothstep(walkTime - 0.17f, walkTime, seconds));
        }
        else
        {
            local.z += a.side * travel;
        }
    }
    else
    {
        // Duck under the roof and turn toward the controls as the pack
        // clears the sill. Reverse the path when stepping onto the ladder.
        local.z -= a.side * inside * 1.15f;
        local.x += inside * 0.48f;
        yaw = TurnToward(faceCab, Facing(forward), inside);
    }
    glm::vec3 position = base + rotation * local;
    const float ground = levelIndex_.SampleGroundHeight(position.x, position.z, position.y);
    // On bridge decks the terrain may be several metres below the truck.
    if (std::abs(ground - position.y) < 0.85f)
    {
        position.y = glm::mix(ground, position.y, glm::smoothstep(0.0f, 0.28f, heightPhase));
    }
    const bool grabRail = clip == a.climb && (clip->name == "board" || clip->name == "exit");
    suitPlayer_.PoseAccess(*clip, phase, position, yaw, dt, grabRail ? a.side : 0.0f);

    // Keep both the contact foot and the grab rail in frame.
    const glm::vec3 focus = position + glm::vec3(0, 1.04f + a.sillHeight * heightPhase * 0.79f, 0);
    NextWandering::FCameraSample camera;
    camera.Position = focus + rotation * a.viewOffset;
    camera.Rotation = glm::quat_cast(glm::inverse(glm::lookAtRH(camera.Position, focus, glm::vec3(0, 1, 0))));
    camera.FovDeg = 44.0f;
    camera.FocalDistance = glm::length(camera.Position - focus);

    if (a.elapsed >= end)
    {
        SPDLOG_INFO("[NextWandering] {}: {:.2f} m, {:.2f} s on foot, {:.2f} s climbing, {:.2f} s total",
                    a.climb->name, a.distance, walkTime, climbTime, end);
        const int truck = a.truck;
        const bool boarding = a.boarding;
        const float side = a.side;
        access_ = {};
        if (boarding && BoardTruck(truck))
        {
            cabSide_ = side;
            cameraHandoff_.Begin(activeCamera_, 0.48f);
            PushToast(fmt::format("已接管 {}", TruckCode(truck)));
        }
        else
        {
            if (boarding)
            {
                position = base + rotation * ladder + outward * 1.55f;
                position.y = levelIndex_.SampleGroundHeight(position.x, position.z, position.y);
            }
            suitPlayer_.Spawn(GetEngine().GetPhysicsEngine(), position, faceCab - 3.14159265f);
            ClearInputState();
            cameraHandoff_.Begin(activeCamera_, 0.4f);
            mode_ = EMode::Foot;
            if (!boarding) PushToast("已下车 · 车辆拉手刹待命");
        }
    }
    return camera;
}
