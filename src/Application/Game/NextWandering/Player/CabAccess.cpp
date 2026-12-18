#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Assets/Core/Node.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace
{
    // Match the authored sprint_f stride length in we_suit.scad.
    constexpr float approachSpeed = 5.4f;
    constexpr float stepBack = 0.32f;
    // Exit keys in we_suit.scad. Air time is computed from the actual drop.
    constexpr float takeoff = 1.80f;
    constexpr float touchdown = 2.46f;
    constexpr float gravity = 9.81f;
    constexpr float pushSpeed = 0.64f;
    constexpr float boardingRate = 1.30f;
    constexpr float descentRate = 1.36f;

    float Facing(const glm::vec3& direction)
    {
        return std::atan2(direction.x, direction.z);
    }

    float TurnToward(float from, float to, float weight)
    {
        return from + std::remainder(to - from, 6.2831853f) * weight;
    }
}

int NextWanderingGameInstance::NearbyAccess(bool rear, float& distance) const
{
    int best = -1;
    distance = rear ? 1.05f : 1.25f;
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (!IsFleetTruck(i)) continue;
        const bool live = i == ActiveTruck();
        const auto pose = convoy_.CurrentPose(i);
        const auto setup = haul_.Book().Setup(i);
        const auto base = live ? vehicle_.RenderGroundPosition() : pose.Position;
        const auto rotation = live ? vehicle_.RenderBodyRotation() : pose.Rotation;
        auto local = glm::inverse(rotation) * (suitPlayer_.Position() - base);
        local.z = std::abs(local.z);
        const auto step = setup.CabStep();
        if (rear ? local.x > setup.ParcelX() - 0.30f : local.z < step.z - 0.36f) continue;
        const float gap = glm::distance(local, rear ? glm::vec3(setup.ParcelX() - 0.65f, 0, 0) : step);
        if (gap <= distance)
        {
            best = i;
            distance = gap;
        }
    }
    return best;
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
    if (boarding) a.approach = suitPlayer_.AccessClip("sprint_f");
    if (!a.climb || (boarding && !a.approach))
    {
        SPDLOG_ERROR("[NextWandering] missing cab access animation {}", clip);
        return;
    }

    // kit_wandering.scad: ladder between axles 1 and 2, utility cab
    // step and scout running board. Z includes clearance for the boot toe.
    a.ladderX = setup.CabStep().x;
    a.ladderZ = setup.CabStep().z;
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
        // Third tread from the top, including the sill. Ignore the terrain under bridge decks.
        a.launchHeight = setup.Scout() ? 0.42f : setup.Light() ? 0.96f : 1.34f;
        const auto start = base + rotation * ladder;
        const auto landing = start + rotation * glm::vec3(0, 0, a.side * stepBack);
        const float ground = levelIndex_.SampleGroundHeight(landing.x, landing.z, landing.y);
        a.landingY = std::abs(ground - landing.y) < 0.85f ? ground : landing.y;
        const float drop = start.y + a.launchHeight - a.landingY;
        a.flightSeconds = (pushSpeed + std::sqrt(pushSpeed * pushSpeed + 2.f * gravity * std::max(0.f, drop))) / gravity;
        ReleaseWinch();
    }
    // Score both ends of the move, then keep the chosen side for the whole clip.
    const glm::vec3 door = base + rotation * ladder + glm::vec3(0, 1.4f, 0);
    const glm::vec3 outside = door + rotation * glm::vec3(0, 0, a.side * stepBack);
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
    const float ramp = std::min(0.18f, a.distance / approachSpeed);
    const float walkTime = a.distance / approachSpeed + 0.5f * ramp;
    const auto setup = haul_.Book().Setup(a.truck);
    const auto seat = setup.CabSeat(a.side);
    const float duration = a.climb->duration;
    const float climbTime = a.boarding ? duration / boardingRate
        : (takeoff + duration - touchdown) / descentRate + a.flightSeconds;
    const float end = walkTime + climbTime;
    a.elapsed = std::min(end, a.elapsed + dt);
    const float flight = a.boarding ? 0.f : glm::clamp((a.elapsed - takeoff / descentRate) / a.flightSeconds, 0.f, 1.f);
    float clock = std::max(0.f, a.elapsed - walkTime) * boardingRate;
    if (!a.boarding)
    {
        clock = std::min(a.elapsed * descentRate, takeoff) + flight * (touchdown - takeoff)
              + std::max(0.f, a.elapsed - takeoff / descentRate - a.flightSeconds) * descentRate;
    }
    const float climb = glm::clamp(clock / duration, 0.f, 1.f);
    // The same 1.42 seconds of door and seat contacts run in opposite directions.
    const float sample = a.boarding ? duration * climb : duration * (1.f - climb);
    const float sill = duration - 1.42f;
    const float inside = glm::smoothstep(duration - 1.16f, duration - 0.07f, sample);
    const float pull = glm::smoothstep(sill, sill + 0.51f, sample);
    const float closeStart = duration - 0.62f;
    const float close = glm::smoothstep(closeStart, duration - 0.09f, sample);
    const glm::vec3 hinge(setup.Scout() ? 0.96f : setup.Light() ? 5.12f : 4.34f, 0,
                          a.side * (setup.Scout() ? 1.09f : setup.Light() ? 1.60f : 1.72f));
    const auto turn = glm::angleAxis(a.side * (pull - close) * glm::radians(72.f), glm::vec3(0, 1, 0));
    if (const auto* rig = convoy_.GetTransporter(a.truck))
    {
        if (const auto& door = rig->CabDoors[a.side > 0 ? 1 : 0])
        {
            door->SetRotation(turn);
            door->SetTranslation(hinge - turn * hinge);
        }
    }
    const bool approaching = a.boarding && a.elapsed < walkTime;
    glm::vec3 local = ladder;
    float yaw = faceCab;
    float phase = climb;
    const Assets::FRigClip* clip = a.climb;
    if (approaching)
    {
        clip = a.approach;
        const float braking = std::max(0.f, a.elapsed - (walkTime - ramp));
        const float travel = approachSpeed * (a.elapsed - 0.5f * braking * braking / std::max(0.001f, ramp));
        phase = std::fmod(travel / (approachSpeed * clip->duration), 1.f);
        const bool first = travel < a.firstLeg;
        const glm::vec3 origin = first ? a.start : a.corner;
        const glm::vec3 target = first ? a.corner : ladder;
        const float distance = first ? travel : travel - a.firstLeg;
        local = glm::mix(origin, target, distance / std::max(0.001f, glm::length(target - origin)));
        const float walking = Facing(rotation * (target - origin));
        yaw = TurnToward(a.startYaw, walking, glm::smoothstep(0.f, 0.14f, a.elapsed));
        yaw = TurnToward(yaw, faceCab, glm::smoothstep(walkTime - 0.17f, walkTime, a.elapsed));
    }
    else
    {
        // Duck under the roof and turn toward the controls as the pack
        // clears the sill. Reverse the path when stepping onto the ladder.
        // Move along the sill before crossing it, clear of the rear door post.
        const float cross = glm::smoothstep(duration - 1.02f, duration - 0.10f, sample);
        const float doorX = setup.Scout() ? 0.19f : setup.Light() ? 4.12f : 3.34f;
        local.x = glm::mix(glm::mix(ladder.x, doorX, glm::smoothstep(duration - 1.34f, duration - 0.80f, sample)),
                           seat.x, cross);
        local.z = glm::mix(ladder.z, seat.z, cross);
        yaw = TurnToward(faceCab, Facing(forward), inside);
    }
    glm::vec3 position = base + rotation * local;
    if (a.boarding)
    {
        const float ground = levelIndex_.SampleGroundHeight(position.x, position.z, position.y);
        if (std::abs(ground - position.y) < 0.85f)
            position.y = glm::mix(ground, position.y, glm::smoothstep(0.f, 0.28f, climb));
    }
    else
    {
        position += outward * (stepBack * flight);
        position.y = glm::mix(position.y + a.launchHeight, a.landingY, flight)
                   + 0.5f * gravity * a.flightSeconds * a.flightSeconds * flight * (1.f - flight);
    }
    NextWandering::FSuitPlayer::FCabGrips hands{};
    const auto world = [&](glm::vec3 point) { return base + rotation * point; };
    if (clip == a.climb)
    {
        const int outer = a.side < 0 ? 0 : 1;
        const auto panel = [&](glm::vec3 point) { return world(hinge + turn * (point - hinge)); };
        const glm::vec3 handle = setup.Scout() ? glm::vec3(-0.14f, 1.41f, a.side * 1.09f)
            : setup.Light() ? glm::vec3(3.92f, 2.29f, a.side * 1.64f) : glm::vec3(3.08f, 2.45f, a.side * 1.76f);
        const float grip = glm::smoothstep(sill - 0.34f, sill - 0.03f, sample) *
                           (1.f - glm::smoothstep(0.35f, 0.93f, pull));
        // Facing across the vehicle, the hand nearest the nose operates the latch.
        hands[outer] = {panel(handle), grip};
        if (!setup.Scout())
        {
            const float height = std::clamp(1.50f + seat.y * sample / sill, seat.y + 0.11f, seat.y + 1.21f);
            const glm::vec3 rail = setup.Light() ? glm::vec3(3.26f, height, a.side * 1.81f)
                                                : glm::vec3(2.62f, height, a.side * 1.76f);
            hands[1 - outer] = {world(rail), glm::smoothstep(a.boarding ? 0.3f : duration - takeoff, a.boarding ? 0.72f : sill, sample) *
                                (1.f - glm::smoothstep(duration - 1.32f, duration - 0.91f, sample))};
        }
        if (inside > 0.f)
        {
            const glm::vec3 inner = setup.Scout() ? glm::vec3(0.16f, 1.28f, a.side * 0.81f)
                : setup.Light() ? glm::vec3(4.33f, 2.18f, a.side * 1.29f) : glm::vec3(3.51f, 2.31f, a.side * 1.49f);
            for (int i = 0; i < 2; ++i)
            {
                const auto wheel = world(seat + glm::vec3(0.50f, 0.86f, i == 0 ? -0.216f : 0.216f));
                const float release = glm::smoothstep(duration - 0.21f, duration, sample);
                const auto target = i == outer ? glm::mix(panel(inner), wheel, release) : wheel;
                // Fade between two IK targets without dropping a partly weighted grip.
                const float previous = hands[i].weight * (1.f - inside);
                const float weight = previous + inside;
                hands[i] = {glm::mix(hands[i].target, target, inside / weight), weight};
            }
        }
    }
    const float twist = glm::smoothstep(a.boarding ? 0.f : duration - takeoff, sill * (a.boarding ? 0.4f : 1.f), sample)
                      * (1.f - inside);
    suitPlayer_.PoseAccess(*clip, phase, position, yaw, dt, hands, -a.side * glm::radians(15.f) * twist);

    // A continuous low tracking shot rises with the climber. Push in at the
    // latch, then arc towards a broadside view through the open doorway.
    const float rise = a.boarding ? glm::smoothstep(0.f, sill, sample) : glm::smoothstep(duration - touchdown, sill, sample);
    const float detail = glm::smoothstep(a.boarding ? sill * 0.61f : duration - takeoff, sill, sample) *
                         (1.f - glm::smoothstep(sill, sill + 0.94f, sample));
    const float clear = glm::smoothstep(closeStart, duration, sample);
    const auto shoulders = position + glm::vec3(0, 1.02f + rise * (seat.y - a.launchHeight - 0.12f), 0);
    const auto handFocus = world(glm::vec3(ladder.x + 0.20f, seat.y + 0.32f, ladder.z));
    const auto focus = glm::mix(glm::mix(shoulders, handFocus, 0.48f * detail),
                                world(seat + glm::vec3(0.23f, 0.84f, 0)), inside);
    auto offset = a.viewOffset;
    offset.x *= 1.f - 0.95f * inside;
    offset.y = glm::mix(offset.y - 0.92f, 0.16f, rise);
    // Keep the push-in continuous across the hand-off from latch to seat.
    const float push = glm::smoothstep(a.boarding ? 0.42f * sill : duration - takeoff, duration - 0.46f, sample);
    offset *= 1.04f - 0.36f * push + 0.22f * clear;
    const auto direction = glm::normalize(rotation * offset);
    const float distance = glm::length(offset);
    const float available = CameraObstacle(focus, direction, distance, a.truck).value_or(distance);
    NextWandering::FCameraSample camera;
    camera.Position = focus + direction * std::max(0.42f, available - 0.09f);
    camera.Rotation = glm::quat_cast(glm::inverse(glm::lookAtRH(camera.Position, focus, glm::vec3(0, 1, 0))));
    camera.FovDeg = 42.f - 6.f * push + 8.f * clear;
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
                position = base + rotation * ladder + outward * stepBack;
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
