#include <catch2/catch_all.hpp>

#include "Application/Game/NextWandering/Shot/CameraRail.hpp"
#include "Application/Game/NextWandering/Shot/ShotClock.hpp"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"
#include "Application/Game/NextWandering/Vehicle/WinchSystem.hpp"
#include "Application/Game/NextWandering/World/ConvoySystem.hpp"
#include "Application/Game/NextWandering/World/FlintMission.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"

#include <cmath>
#include <glm/gtc/quaternion.hpp>

TEST_CASE("FShotClock tracks beats, pause, freeze, forced time and decorative time", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FShotClock clock;
    clock.Configure(54.0f, {0.0f, 5.5f, 11.5f, 18.0f, 24.5f, 31.0f, 38.0f, 45.0f, 50.0f});

    CHECK(clock.ShotTime() == Catch::Approx(0.0f));
    CHECK(clock.CurrentBeat() == 1);

    clock.Tick(6.0f, false);
    CHECK(clock.ShotTime() == Catch::Approx(6.0f));
    CHECK(clock.DecorTime() == Catch::Approx(6.0f));
    CHECK(clock.CurrentBeat() == 2);

    // Roam freeze halts shotTime while keeping decorTime alive for plasma plumes.
    clock.Tick(3.5f, true);
    CHECK(clock.ShotTime() == Catch::Approx(6.0f));
    CHECK(clock.DecorTime() == Catch::Approx(9.5f));

    // Jump to beat 5 and verify deterministic forced time override.
    clock.JumpToBeat(5);
    CHECK(clock.ShotTime() == Catch::Approx(24.5f));
    CHECK(clock.CurrentBeat() == 5);

    clock.SetForcedTime(38.25f);
    clock.Tick(2.0f, false);
    CHECK(clock.ShotTime() == Catch::Approx(38.25f));
    CHECK(clock.CurrentBeat() == 7);

    clock.SetDecorLockToShot(true);
    CHECK(clock.DecorTime() == Catch::Approx(38.25f));
}

TEST_CASE("FCameraRail interpolates positions, orientations, fov and easing smoothly", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FCameraRail rail;
    const glm::quat q0 = glm::angleAxis(glm::radians(0.0f), glm::vec3(0, 1, 0));
    const glm::quat q1 = glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 1, 0));
    const glm::quat q2 = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0));

    rail.SetKeys({
        {10.0f, {20.0f, 10.0f, -40.0f}, q2, 52.0f, 80.0f, 0.0f, EKeyEase::EaseOut},
        {0.0f,  {0.0f, 2.0f, 0.0f},     q0, 38.0f, 15.0f, 0.0f, EKeyEase::Linear},
        {5.0f,  {10.0f, 6.0f, -20.0f},  q1, 44.0f, 40.0f, 0.0f, EKeyEase::EaseInOut},
    });

    REQUIRE(rail.KeyCount() == 3);
    CHECK(rail.Duration() == Catch::Approx(10.0f));

    const FCameraSample s0 = rail.Sample(0.0f);
    CHECK(s0.Position.x == Catch::Approx(0.0f));
    CHECK(s0.FovDeg == Catch::Approx(38.0f));

    const FCameraSample s1 = rail.Sample(5.0f);
    CHECK(s1.Position.x == Catch::Approx(10.0f).margin(1e-3f));
    CHECK(s1.Position.z == Catch::Approx(-20.0f).margin(1e-3f));
    CHECK(s1.FovDeg == Catch::Approx(44.0f));

    const FCameraSample sMid = rail.Sample(2.5f);
    CHECK(sMid.Position.x > 3.5f);
    CHECK(sMid.Position.x < 6.5f);
    CHECK(sMid.FovDeg > 38.0f);
    CHECK(sMid.FovDeg < 44.0f);
    CHECK(glm::length(sMid.Rotation) == Catch::Approx(1.0f).margin(1e-4f));

    // Straight evenly-timed keys fly at constant speed: an interior key must not brake the camera
    // (the old per-segment smoothstep stopped the long take dead at every key).
    CHECK(rail.SpeedAt(5.0f) == Catch::Approx(rail.SpeedAt(2.5f)).epsilon(0.02));
    CHECK(rail.SpeedAt(2.5f) == Catch::Approx(glm::length(glm::vec3(10.0f, 4.0f, -20.0f)) / 5.0f).epsilon(0.02));
    // The last key asks to settle ("out"): the camera comes to rest exactly at the end.
    CHECK(rail.SpeedAt(10.0f) == Catch::Approx(0.0f).margin(1e-3f));

    CHECK(FCameraRail::ParseEase("inout") == EKeyEase::EaseInOut);
    CHECK(FCameraRail::ApplyEase(0.5f, EKeyEase::EaseIn) == Catch::Approx(0.25f));
    CHECK(FCameraRail::ApplyEase(0.5f, EKeyEase::EaseOut) == Catch::Approx(0.75f));
}

TEST_CASE("FCameraRail keeps long-take velocity continuous across uneven keys", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    // Ground-to-sky style rail: spans grow from metres to hundreds of metres, key spacing uneven,
    // heading turns in yaw then pitch.
    const glm::quat qa = glm::angleAxis(glm::radians(0.0f), glm::vec3(0, 1, 0));
    const glm::quat qb = glm::angleAxis(glm::radians(30.0f), glm::vec3(0, 1, 0));
    const glm::quat qc = qb * glm::angleAxis(glm::radians(25.0f), glm::vec3(1, 0, 0));
    const glm::quat qd = qc * glm::angleAxis(glm::radians(20.0f), glm::vec3(1, 0, 0));

    FCameraRail rail;
    rail.SetKeys({
        {0.0f, {0.0f, 2.0f, 0.0f}, qa, 40.0f, 20.0f, 0.0f, EKeyEase::Linear},
        {1.5f, {6.0f, 3.0f, -12.0f}, qb, 42.0f, 20.0f, 0.0f, EKeyEase::Linear},
        {4.0f, {20.0f, 20.0f, -45.0f}, qc, 46.0f, 20.0f, 0.0f, EKeyEase::Linear},
        {5.0f, {36.0f, 45.0f, -90.0f}, qd, 48.0f, 20.0f, 0.0f, EKeyEase::Linear},
        {7.5f, {60.0f, 160.0f, -260.0f}, qd, 50.0f, 20.0f, 0.0f, EKeyEase::Linear},
    });
    REQUIRE(rail.KeyCount() == 5);

    // Speed is continuous across every interior key and never collapses toward a stop there.
    for (float tk : {1.5f, 4.0f, 5.0f})
    {
        const float before = rail.SpeedAt(tk - 1.0e-3f);
        const float after = rail.SpeedAt(tk + 1.0e-3f);
        CHECK(before > 0.5f);
        CHECK(after == Catch::Approx(before).epsilon(0.03));
    }

    // The camera keeps flying for the whole rail (no mid-rail stop) and hits every key exactly.
    for (int i = 1; i < 300; ++i)
    {
        const float t = 7.5f * static_cast<float>(i) / 300.0f;
        CHECK(rail.SpeedAt(t) > 0.5f);
        CHECK(glm::length(rail.Sample(t).Rotation) == Catch::Approx(1.0f).margin(1e-4f));
    }
    const FCameraSample atKey = rail.Sample(4.0f);
    CHECK(glm::length(atKey.Position - glm::vec3(20.0f, 20.0f, -45.0f)) < 1.0e-2f);
    CHECK(std::abs(glm::dot(atKey.Rotation, qc)) == Catch::Approx(1.0f).margin(1e-4f));

    // Angular velocity is continuous across a key: equal small steps either side turn by the
    // same amount.
    const float dt = 0.02f;
    const glm::quat r0 = rail.Sample(4.0f - dt).Rotation;
    const glm::quat r1 = rail.Sample(4.0f).Rotation;
    const glm::quat r2 = rail.Sample(4.0f + dt).Rotation;
    const float turnBefore = glm::angle(glm::normalize(glm::conjugate(r0) * r1));
    const float turnAfter = glm::angle(glm::normalize(glm::conjugate(r1) * r2));
    CHECK(turnAfter == Catch::Approx(turnBefore).epsilon(0.08).margin(1e-4f));
}

TEST_CASE("FConvoySystem::EvaluateConvoyPose is pure and monotonic along authored heading", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    const glm::vec3 start(-48.0f, 0.0f, 172.0f);
    const glm::quat rot(1.0f, 0.0f, 0.0f, 0.0f); // +X eastbound mining lane
    const std::vector<Runtime::TerrainComponent*> noTerrain;

    constexpr float speed = 8.0f;
    const FConvoyPose p0 = FConvoySystem::EvaluateConvoyPose(start, rot, speed, 0.0f, noTerrain);
    const FConvoyPose p1 = FConvoySystem::EvaluateConvoyPose(start, rot, speed, 1.0f, noTerrain);
    const FConvoyPose p10 = FConvoySystem::EvaluateConvoyPose(start, rot, speed, 10.0f, noTerrain);
    const FConvoyPose p10Repeat = FConvoySystem::EvaluateConvoyPose(start, rot, speed, 10.0f, noTerrain);
    const FConvoyPose pSlow = FConvoySystem::EvaluateConvoyPose(start, rot, 5.0f, 10.0f, noTerrain);
    const FConvoyPose pParked = FConvoySystem::EvaluateConvoyPose(start, rot, 0.0f, 10.0f, noTerrain);
    const FConvoyPose pLate = FConvoySystem::EvaluateConvoyPose(start, rot, speed, 120.0f, noTerrain);

    // Already rolling when the shot opens: constant cruise speed from t = 0, no spin-up.
    CHECK(p0.DistanceTraveled == Catch::Approx(0.0f));
    CHECK(p1.DistanceTraveled == Catch::Approx(speed));
    CHECK(p10.DistanceTraveled == Catch::Approx(10.0f * speed));
    CHECK(p10.Position.x > p0.Position.x);
    CHECK(p10.Position.x == Catch::Approx(p10Repeat.Position.x));
    CHECK(p10.Position.z == Catch::Approx(p10Repeat.Position.z));
    CHECK(pSlow.DistanceTraveled < p10.DistanceTraveled);
    CHECK(pParked.DistanceTraveled == Catch::Approx(0.0f));
    CHECK(pParked.Position.x == Catch::Approx(p0.Position.x));
    CHECK(pLate.DistanceTraveled == Catch::Approx(FConvoySystem::kMaxTravelMeters));
}

TEST_CASE("FDrivetrainState enforces SnowRunner DiffLock gear interlock (Low/Reverse only)", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FDrivetrainState dt{};
    CHECK(dt.Gear == EGearMode::Auto);
    CHECK_FALSE(dt.DiffLock);

    // Auto / High / Neutral must reject DiffLock.
    std::string reason;
    CHECK_FALSE(dt.TryToggleDiffLock(&reason));
    CHECK_FALSE(dt.DiffLock);
    CHECK_FALSE(reason.empty());

    dt.SetGear(EGearMode::High);
    CHECK_FALSE(dt.TryToggleDiffLock(&reason));
    CHECK_FALSE(dt.DiffLock);

    dt.SetGear(EGearMode::Neutral);
    CHECK_FALSE(dt.TryToggleDiffLock(&reason));
    CHECK_FALSE(dt.DiffLock);

    // Low allows DiffLock; shifting out to Auto automatically disengages DiffLock.
    dt.SetGear(EGearMode::Low);
    CHECK(dt.TryToggleDiffLock(&reason));
    CHECK(dt.DiffLock);

    dt.SetGear(EGearMode::Auto);
    CHECK_FALSE(dt.DiffLock);

    // Reverse also allows DiffLock.
    dt.SetGear(EGearMode::Reverse);
    CHECK(dt.TryToggleDiffLock(&reason));
    CHECK(dt.DiffLock);

    // Neutral blocks engine drive throttle.
    dt.SetGear(EGearMode::Neutral);
    bool rev = false;
    const FNextVehicleInput neutralOut = dt.BuildPhysicsInput({1.0f, 0.0f, 0.5f, false}, 0.0f, true, rev);
    CHECK(neutralOut.throttle == Catch::Approx(0.0f));
}

TEST_CASE("FSurfaceQuery classifies 4 arctic surface states and physical parameters", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    CHECK(FSurfaceQuery::ClassifyTerrain(Runtime::TerrainComponent::kFlagRoad, 6, false) == ESurfaceType::PackedRoad);
    CHECK(FSurfaceQuery::ClassifyTerrain(Runtime::TerrainComponent::kFlagPad, 5, false) == ESurfaceType::PackedRoad);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 6, true) == ESurfaceType::BlackIce);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 4, false) == ESurfaceType::BlackIce);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 5, false) == ESurfaceType::ShallowSnow);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 6, false) == ESurfaceType::DeepSnow);

    const FArcticSurfaceSpec road = FSurfaceQuery::ParamsFor(ESurfaceType::PackedRoad);
    const FArcticSurfaceSpec ice = FSurfaceQuery::ParamsFor(ESurfaceType::BlackIce);
    const FArcticSurfaceSpec shallow = FSurfaceQuery::ParamsFor(ESurfaceType::ShallowSnow);
    const FArcticSurfaceSpec deep = FSurfaceQuery::ParamsFor(ESurfaceType::DeepSnow);

    // Black ice has the lowest lateral traction; deep snow has the highest drag & -0.22 m wheel sink.
    CHECK(ice.LateralFriction < deep.LateralFriction);
    CHECK(ice.LateralFriction < 0.30f);
    CHECK(deep.ViscousDragPerWheel > shallow.ViscousDragPerWheel);
    CHECK(shallow.ViscousDragPerWheel > road.ViscousDragPerWheel);
    CHECK(deep.VisualSinkMeters == Catch::Approx(0.22f));
    CHECK(road.VisualSinkMeters == Catch::Approx(0.0f));
}

TEST_CASE("FTransporterVehicle::MapWheelNodesToSlots matches scrambled 8x8 wheels spatially", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    // Deliberately scrambled order of the 8 wheel local positions (engine space: +X forward, -Z left, +Z right).
    const std::vector<glm::vec3> scrambled = {
        {-3.80f, 0.85f,  1.55f}, // expected slot 7 (axle 3 right)
        { 1.55f, 0.85f, -1.55f}, // expected slot 2 (axle 1 left)
        { 3.80f, 0.85f,  1.55f}, // expected slot 1 (axle 0 right)
        {-1.55f, 0.85f, -1.55f}, // expected slot 4 (axle 2 left)
        { 3.80f, 0.85f, -1.55f}, // expected slot 0 (axle 0 left)
        {-3.80f, 0.85f, -1.55f}, // expected slot 6 (axle 3 left)
        {-1.55f, 0.85f,  1.55f}, // expected slot 5 (axle 2 right)
        { 1.55f, 0.85f,  1.55f}, // expected slot 3 (axle 1 right)
    };
    const auto map = FTransporterVehicle::MapWheelNodesToSlots(scrambled);
    CHECK(map[0] == 4);
    CHECK(map[1] == 2);
    CHECK(map[2] == 1);
    CHECK(map[3] == 7);
    CHECK(map[4] == 3);
    CHECK(map[5] == 6);
    CHECK(map[6] == 5);
    CHECK(map[7] == 0);
}

TEST_CASE("FWinchSystem clamps pull force to <= 1.4*m*g and holds taut arrestor load", "[Unit][NextWandering]")
{
    using namespace NextWandering;

    const float massKg = 16500.0f;
    const float safetyCap = 1.4f * massKg * 9.81f;

    // Reeling with huge nominal maxForce must still clamp strictly under 1.4 * m * g.
    const glm::vec3 pull = FWinchSystem::ComputeWinchForce(
        {0.0f, 1.0f, 0.0f}, {15.0f, 2.0f, 0.0f}, {0.0f, 0.0f, 0.0f},
        15.0f, true, massKg, 999999.0f, 18000.0f);
    CHECK(glm::length(pull) <= safetyCap + 1.0f);
    CHECK(pull.x > 0.0f);

    // Passive taut cable exerts zero force when slack, and pulls back when stretched past lockedLength.
    const glm::vec3 slack = FWinchSystem::ComputeWinchForce(
        {0.0f, 1.0f, 0.0f}, {10.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f},
        12.0f, false, massKg, 195000.0f, 18000.0f);
    CHECK(glm::length(slack) == Catch::Approx(0.0f));

    const glm::vec3 taut = FWinchSystem::ComputeWinchForce(
        {0.0f, 1.0f, 0.0f}, {14.0f, 1.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
        12.0f, false, massKg, 195000.0f, 18000.0f);
    CHECK(taut.x > 50000.0f);
    CHECK(glm::length(taut) <= safetyCap + 1.0f);
}

TEST_CASE("FFlintMission tracks shock integrity, tanker refuel zone and relay delivery", "[Unit][NextWandering]")
{
    using namespace NextWandering;

    FLevelIndex idx{};
    idx.HasRelayPad = true;
    idx.RelayPadPos = {0.0f, 0.0f, -320.0f};
    idx.HasFuelTanker = true;
    idx.FuelTankerPos = {82.0f, 0.0f, -58.0f};

    FFlintMission mission;
    mission.Bind(idx);
    CHECK(mission.Integrity() == Catch::Approx(100.0f));
    CHECK_FALSE(mission.Delivered());

    // Prime velocity then simulate hard shock (> 16 m/s^2).
    mission.Update(0.05f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -10.0f}, 10.0f, 0.8f);
    const auto shock = mission.Update(0.05f, {0.0f, 0.0f, -0.5f}, {0.0f, 0.0f, 0.0f}, 0.0f, 0.8f);
    CHECK(shock.TookShockDamage);
    CHECK(mission.Integrity() < 100.0f);

    // Park near South-route fuel tanker -> refuels.
    const auto refuel = mission.Update(0.1f, {80.0f, 0.0f, -56.0f}, {0.0f, 0.0f, 0.0f}, 0.2f, 0.5f);
    CHECK(refuel.Refueling);
    CHECK(refuel.RefuelLiters > 0.0f);

    // Arrive at Forward Relay Pad #3 -> completes delivery.
    const auto deliver = mission.Update(0.1f, {2.0f, 0.0f, -318.0f}, {0.0f, 0.0f, 0.0f}, 0.5f, 0.7f);
    CHECK(deliver.JustDelivered);
    CHECK(mission.Delivered());
}
