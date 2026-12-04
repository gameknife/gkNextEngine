#include <catch2/catch_all.hpp>

#include "Application/Game/NextWandering/Shot/CameraRail.hpp"
#include "Application/Game/NextWandering/Shot/ShotClock.hpp"
#include "Application/Game/NextWandering/World/ConvoySystem.hpp"

#include <cmath>
#include <glm/gtc/quaternion.hpp>

using namespace NextWandering;

TEST_CASE("FShotClock tracks beats, pause, freeze, forced time and decorative time", "[Unit][NextWandering]")
{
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

    // Exact endpoint & interior key matches.
    const FCameraSample s0 = rail.Sample(0.0f);
    CHECK(s0.Position.x == Catch::Approx(0.0f));
    CHECK(s0.FovDeg == Catch::Approx(38.0f));

    const FCameraSample s1 = rail.Sample(5.0f);
    CHECK(s1.Position.x == Catch::Approx(10.0f).margin(1e-3f));
    CHECK(s1.Position.z == Catch::Approx(-20.0f).margin(1e-3f));
    CHECK(s1.FovDeg == Catch::Approx(44.0f));

    // Midpoint at t = 2.5 uses EaseInOut(0.5) = 0.5 -> continuous position & fov.
    const FCameraSample sMid = rail.Sample(2.5f);
    CHECK(sMid.Position.x > 3.5f);
    CHECK(sMid.Position.x < 6.5f);
    CHECK(sMid.FovDeg == Catch::Approx(41.0f));
    CHECK(glm::length(sMid.Rotation) == Catch::Approx(1.0f).margin(1e-4f));

    CHECK(FCameraRail::ParseEase("inout") == EKeyEase::EaseInOut);
    CHECK(FCameraRail::ApplyEase(0.5f, EKeyEase::EaseIn) == Catch::Approx(0.25f));
    CHECK(FCameraRail::ApplyEase(0.5f, EKeyEase::EaseOut) == Catch::Approx(0.75f));
}

TEST_CASE("FConvoySystem::EvaluateConvoyPose is pure and monotonic along the north lane", "[Unit][NextWandering]")
{
    const glm::vec3 start(0.0f, 0.0f, 218.0f);
    const glm::quat rot(1.0f, 0.0f, 0.0f, 0.0f);
    const std::vector<Runtime::TerrainComponent*> noTerrain;

    const FConvoyPose p0 = FConvoySystem::EvaluateConvoyPose(start, rot, 0, 0.0f, noTerrain);
    const FConvoyPose p10 = FConvoySystem::EvaluateConvoyPose(start, rot, 0, 10.0f, noTerrain);
    const FConvoyPose p10Repeat = FConvoySystem::EvaluateConvoyPose(start, rot, 0, 10.0f, noTerrain);
    const FConvoyPose pSlot1 = FConvoySystem::EvaluateConvoyPose(start, rot, 1, 10.0f, noTerrain);

    CHECK(p0.DistanceTraveled == Catch::Approx(0.0f));
    CHECK(p10.DistanceTraveled > 60.0f);
    CHECK(p10.Position.z < p0.Position.z);
    CHECK(p10.Position.x == Catch::Approx(p10Repeat.Position.x));
    CHECK(p10.Position.z == Catch::Approx(p10Repeat.Position.z));
    // Second truck in convoy trails the lead truck cleanly.
    CHECK(pSlot1.DistanceTraveled < p10.DistanceTraveled);
}
