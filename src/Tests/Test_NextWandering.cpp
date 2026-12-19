#include <catch2/catch_all.hpp>

#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
#include "Application/Game/NextWandering/Player/SuitDynamics.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"
#include "Application/Game/NextWandering/Shot/CameraShake.hpp"
#include "Application/Game/NextWandering/Shot/OrbitalMap.hpp"
#include "Application/Game/NextWandering/Shot/ShotClock.hpp"
#include "Application/Game/NextWandering/Shot/ShiftReview.hpp"
#include "Application/Game/NextWandering/Vehicle/DriveMix.hpp"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"
#include "Application/Game/NextWandering/Vehicle/WinchSystem.hpp"
#include "Application/Game/NextWandering/World/ConvoySystem.hpp"
#include "Application/Game/NextWandering/World/GroundFinish.hpp"
#include "Application/Game/NextWandering/World/HaulBook.hpp"
#include "Application/Game/NextWandering/World/RoadGraph.hpp"
#include "Application/Game/NextWandering/World/ShiftStore.hpp"
#include "Application/Game/NextWandering/World/Soundscape.hpp"
#include <fstream>
#include "Application/Game/NextWandering/World/SceneMotion.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"
#include "Application/Game/NextWandering/World/TrailPath.hpp"
#include "Engine/Assets/Core/Model.hpp"
#include "Engine/Assets/Data/Material.hpp"
#include "Engine/Assets/Data/RigAsset.hpp"
#include "Engine/Assets/GPU/GroundMarkAtlas.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Platform/ProcessMemory.hpp"
#include "Engine/Runtime/Scene/SceneBuilder.hpp"
#include "Engine/Utilities/FileHelper.hpp"
#include "Gameplay/Rig/RigLayeredAnimator.h"
#include "Gameplay/Rig/RigPoseOps.h"
#include "Modules/ScadLoader/FScadEvaluator.h"
#include "Modules/ScadLoader/FScadLexer.h"
#include "Modules/ScadLoader/FScadParser.h"
#include "Modules/ScadLoader/FScadRig.h"
#include "Modules/ScadLoader/FScadShared.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

TEST_CASE("Ground marks cross tile seams without leaking to other ground layers", "[Unit][NextWandering]")
{
    Assets::FGroundMarkAtlas atlas;
    CHECK(atlas.Sample(1, {0.0f, 0.0f}) == 0.0f);
    atlas.Stamp(1, {-8.4f, -0.2f}, {-7.6f, -0.2f}, 0.6f, 0.9f, Assets::FGroundMarkAtlas::EKind::Snow);
    CHECK(atlas.TileCount() >= 2);
    CHECK(atlas.Sample(1, {-8.01f, -0.2f}) == Catch::Approx(atlas.Sample(1, {-7.99f, -0.2f})).margin(0.01f));
    CHECK(atlas.Sample(1, {-8.0f, -0.2f}) > 0.8f);
    CHECK(atlas.Sample(1, {-8.0f, 0.5f}) == 0.0f);
    CHECK(atlas.Sample(2, {-8.0f, -0.2f}) == 0.0f);

    atlas.Stamp(1, {-8.0f, -0.2f}, {-8.0f, -0.2f}, 0.6f, 0.3f, Assets::FGroundMarkAtlas::EKind::Snow);
    CHECK(atlas.Sample(1, {-8.0f, -0.2f}) > 0.8f);
    atlas.Stamp(2, {-8.0f, -0.2f}, {-8.0f, -0.2f}, 0.6f, 0.6f, Assets::FGroundMarkAtlas::EKind::Mud);
    CHECK(atlas.Sample(2, {-8.0f, -0.2f}) == Catch::Approx(0.6f).margin(0.01f));
    atlas.Clear();
    CHECK(atlas.TileCount() == 0);
    CHECK(atlas.Sample(1, {-8.0f, -0.2f}) == 0.0f);
}

TEST_CASE("Ground marks keep their strength next to the kind bits", "[Unit][NextWandering]")
{
    using EKind = Assets::FGroundMarkAtlas::EKind;
    Assets::FGroundMarkAtlas atlas;
    // Strength has 6 bits beside the 2-bit kind: every kind stores the same strengths.
    for (const EKind kind : {EKind::Snow, EKind::Mud, EKind::Wet, EKind::Scuff})
    {
        atlas.Clear();
        atlas.Stamp(1, {2.0f, 2.0f}, {2.0f, 2.0f}, 0.8f, 0.33f, kind);
        CHECK(atlas.Sample(1, {2.0f, 2.0f}) == Catch::Approx(0.33f).margin(1.0f / 63.0f));
        atlas.Stamp(1, {2.0f, 2.0f}, {2.0f, 2.0f}, 0.8f, 1.0f, kind);
        CHECK(atlas.Sample(1, {2.0f, 2.0f}) == Catch::Approx(1.0f).margin(1e-4f));
    }
    // A fainter mark of another kind leaves the stronger one in place.
    atlas.Stamp(1, {2.0f, 2.0f}, {2.0f, 2.0f}, 0.8f, 0.4f, EKind::Wet);
    CHECK(atlas.Sample(1, {2.0f, 2.0f}) == Catch::Approx(1.0f).margin(1e-4f));
}

TEST_CASE("Ground finishes give every surface its own spray, mark and berm", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    std::set<std::string> codes;
    for (size_t i = 0; i < static_cast<size_t>(EGroundFinish::Count); ++i)
    {
        codes.insert(GroundFinishFx(static_cast<EGroundFinish>(i)).Code);
    }
    CHECK(codes.size() == static_cast<size_t>(EGroundFinish::Count));

    // Hard ground leaves marks but no berm; only loose snow and mud are pushed aside.
    for (const EGroundFinish hard : {EGroundFinish::Concrete, EGroundFinish::PackedSnow, EGroundFinish::Gravel, EGroundFinish::Ice})
    {
        CHECK(GroundFinishFx(hard).Berm == EBermLook::None);
    }
    CHECK(GroundFinishFx(EGroundFinish::Ice).MarkStrength == 0.0f);
    CHECK(GroundFinishFx(EGroundFinish::Concrete).Mark == Assets::FGroundMarkAtlas::EKind::Wet);
    CHECK(GroundFinishFx(EGroundFinish::Gravel).Mark == Assets::FGroundMarkAtlas::EKind::Scuff);
    CHECK(GroundFinishFx(EGroundFinish::Mud).Mark == Assets::FGroundMarkAtlas::EKind::Mud);
    CHECK(GroundFinishFx(EGroundFinish::Concrete).Spray == ESprayLook::RoadMist);
    CHECK(GroundFinishFx(EGroundFinish::Mud).Spray == ESprayLook::Mud);
    const FGroundFinishFx& shallow = GroundFinishFx(EGroundFinish::ShallowSnow);
    const FGroundFinishFx& deep = GroundFinishFx(EGroundFinish::DeepSnow);
    CHECK(shallow.Mark == Assets::FGroundMarkAtlas::EKind::Mud);
    CHECK(shallow.Berm == EBermLook::ShallowSnow);
    CHECK(deep.Mark == Assets::FGroundMarkAtlas::EKind::Snow);
    CHECK(deep.BermHeight > 2.0f * shallow.BermHeight);
    CHECK(deep.BermWidth > shallow.BermWidth);
    CHECK(GroundFinishFx(EGroundFinish::Mud).BermHeight < shallow.BermHeight);

    CHECK(FinishForSurface(ESurfaceType::PackedRoad) == EGroundFinish::Concrete);
    CHECK(FinishForSurface(ESurfaceType::BlackIce) == EGroundFinish::Ice);
    CHECK(FinishForSurface(ESurfaceType::DeepSnow) == EGroundFinish::DeepSnow);
    CHECK(FinishForSurface(ESurfaceType::Mud) == EGroundFinish::Mud);
    CHECK(FinishForSurface(ESurfaceType::Gravel) == EGroundFinish::Gravel);

    // Spray needs contact, ramps with speed, and loose ground throws it far sooner than a road.
    CHECK(SprayIntensity(EGroundFinish::DeepSnow, 6.0f, 0.0f, 0.0f, false) == 0.0f);
    CHECK(SprayIntensity(EGroundFinish::None, 20.0f, 1.0f, 1.0f, true) == 0.0f);
    CHECK(SprayIntensity(EGroundFinish::DeepSnow, 4.0f, 0.0f, 0.0f, true) >
          SprayIntensity(EGroundFinish::DeepSnow, 1.5f, 0.0f, 0.0f, true));
    CHECK(SprayIntensity(EGroundFinish::DeepSnow, 4.0f, 0.0f, 0.0f, true) > 0.4f);
    CHECK(SprayIntensity(EGroundFinish::Concrete, 4.0f, 0.0f, 0.0f, true) == 0.0f);
    CHECK(SprayIntensity(EGroundFinish::Ice, 30.0f, 0.0f, 0.0f, true) <= 0.25f + 1e-5f);
    CHECK(SprayIntensity(EGroundFinish::Ice, 0.0f, 1.0f, 0.0f, true) > 0.5f);
}

TEST_CASE("Wheel spray emitters pack into the layout the snowfall shader decodes", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    CHECK(PackSprayEmitter(ESprayLook::None, 1.0f, 1.0f, {}) == 0u);
    CHECK(PackSprayEmitter(ESprayLook::Mud, 0.0f, 1.0f, {}) == 0u);

    const uint32_t packed = PackSprayEmitter(ESprayLook::Dust, 0.5f, 0.25f, {-3.8f, 1.55f});
    CHECK((packed & 15u) == static_cast<uint32_t>(ESprayLook::Dust));
    CHECK(static_cast<float>((packed >> 4u) & 63u) / 63.0f == Catch::Approx(0.5f).margin(1.0f / 63.0f));
    CHECK(static_cast<float>((packed >> 10u) & 63u) / 63.0f == Catch::Approx(0.25f).margin(1.0f / 63.0f));
    CHECK(static_cast<float>((packed >> 16u) & 255u) / 16.0f - 8.0f == Catch::Approx(-3.8f).margin(1.0f / 16.0f));
    CHECK(static_cast<float>(packed >> 24u) / 32.0f - 4.0f == Catch::Approx(1.55f).margin(1.0f / 32.0f));

    // Out-of-range positions clamp to the truck footprint instead of wrapping into another field.
    const uint32_t clamped = PackSprayEmitter(ESprayLook::Powder, 2.0f, -1.0f, {40.0f, -40.0f});
    CHECK(((clamped >> 4u) & 63u) == 63u);
    CHECK(((clamped >> 10u) & 63u) == 0u);
    CHECK(((clamped >> 16u) & 255u) == 255u);
    CHECK((clamped >> 24u) == 0u);
}

TEST_CASE("Authored trails smooth into evenly spaced lanes a wheel can ride", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    const std::vector<glm::vec2> controls{{0.0f, 0.0f}, {10.0f, 0.0f}, {20.0f, 5.0f}};
    const std::vector<glm::vec2> points = FTrailPath::Smooth(controls, 0.45f);
    REQUIRE(points.size() > 40);
    CHECK(glm::distance(points.front(), controls.front()) < 1e-4f);
    CHECK(glm::distance(points.back(), controls.back()) < 1e-4f);
    for (size_t i = 1; i + 1 < points.size(); ++i)
    {
        CHECK(glm::distance(points[i - 1], points[i]) == Catch::Approx(0.45f).margin(0.03f));
    }
    // The curve passes through its interior control point.
    float nearest = 1e9f;
    for (const glm::vec2& point : points)
    {
        nearest = std::min(nearest, glm::distance(point, controls[1]));
    }
    CHECK(nearest < 0.3f);

    FTrailPath trail{};
    trail.Points = FTrailPath::Smooth({{0.0f, 0.0f}, {30.0f, 0.0f}}, 0.45f);
    trail.Gauge = 3.0f;
    FTrailLanes lanes;
    lanes.Add(trail);
    REQUIRE_FALSE(lanes.Empty());
    // Lanes sit at +-gauge/2 off the centre line: the wheels ride them, the gap between stays loose.
    CHECK(lanes.OnLane({15.0f, 1.5f}));
    CHECK(lanes.OnLane({15.0f, -1.5f}));
    CHECK(lanes.OnLane({15.0f, 1.5f + 0.5f}));
    CHECK_FALSE(lanes.OnLane({15.0f, 0.0f}));
    CHECK_FALSE(lanes.OnLane({15.0f, 3.5f}));
    CHECK_FALSE(lanes.OnLane({45.0f, 1.5f}));

    FTrailLanes soft;
    trail.Firm = false;
    soft.Add(trail);
    CHECK(soft.Empty());
}

TEST_CASE("NextWandering takes: both long takes load, and a scene path picks its take", "[Unit][NextWandering]")
{
    Utilities::Package::FPackageFileSystem pakSys(Utilities::Package::EPM_OsFile);
    NextWandering::FConfig config;
    REQUIRE(config.Load("assets/configs/nextwandering/gameplay.json"));
    REQUIRE(config.Takes.size() >= 2);

    const int surface = config.FindTake("surface");
    const int antarctic = config.FindTake("antarctic");
    REQUIRE(surface >= 0);
    REQUIRE(antarctic >= 0);
    CHECK(config.FindTake("no-such-take") < 0);

    // --scene may name the file in any path form; only the file name has to match.
    CHECK(config.FindTakeByScene("P:/elsewhere/longtake_antarctic.scad") == antarctic);
    CHECK(config.FindTakeByScene("assets/scad/source/wandering/longtake_surface.scad") == surface);
    CHECK(config.FindTakeByScene("assets/models/playground.glb") < 0);

    // A shift plays the take's level, never its film: the films add the camera path and the
    // film-only layers to the level, and a level is matched only as a level.
    CHECK(config.FindTakeByLevel("assets/scad/source/wandering/n017_level.scad") == surface);
    CHECK(config.FindTakeByLevel("P:/elsewhere/s1_level.scad") == antarctic);
    CHECK(config.FindTakeByLevel("assets/scad/source/wandering/longtake_surface.scad") < 0);
    CHECK(config.FindTakeByScene("assets/scad/source/wandering/s1_level.scad") < 0);
    config.SelectTake(antarctic);
    CHECK(config.TakeScene(true) == "assets/scad/source/wandering/s1_level.scad");
    CHECK(config.TakeScene(false) == "assets/scad/source/wandering/longtake_antarctic.scad");
    config.SelectTake(surface);

    for (const NextWandering::FTakeConfig& take : config.Takes)
    {
        INFO("take " << take.Id);
        CHECK_FALSE(take.ScenePath.empty());
        CHECK_FALSE(take.LevelPath.empty());
        CHECK(take.LevelPath != take.ScenePath);
        CHECK_FALSE(take.Shot.PathName.empty());
        REQUIRE_FALSE(take.Shot.BeatTimes.empty());
        CHECK(take.Shot.BeatTimes.front() == 0.0f);
        CHECK(std::is_sorted(take.Shot.BeatTimes.begin(), take.Shot.BeatTimes.end()));
        CHECK(take.Shot.BeatTimes.back() < take.Shot.DurationSeconds);
    }

    config.SelectTake(antarctic);
    CHECK(config.TakeId() == "antarctic");
    CHECK(config.Shot.PathName == "antarctic");
    CHECK(config.Shot.DurationSeconds == Catch::Approx(78.0f));
    // S-1 spans the basin (~20 m) up to the shaft plateau: only the shaft itself is a fall.
    CHECK_FALSE(config.Bounds.Fallen({40.0f, 22.0f, 440.0f}));          // the base, SCAD (40, -440)
    CHECK_FALSE(config.Bounds.Fallen({-1567.0f, 480.0f, -2534.0f}));    // the icefall on the glacier
    CHECK(config.Bounds.Fallen({0.0f, 300.0f, -4500.0f}));              // below the rim, in the shaft
    CHECK(config.Bounds.InsideDistance({2430.0f, -2420.0f}) > 0.0f);    // the pass hut on the east rim
    config.SelectTake(surface);
    CHECK(config.TakeId() == "surface");
}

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

TEST_CASE("FCameraShake is bit-deterministic and strictly silent in space vacuum", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    // Repeated evaluation at the same shotTime must be bit-identical.
    for (float t : {1.5f, 14.8f, 27.5f, 28.9f})
    {
        const FCameraShakeSample a = FCameraShake::EvaluateShot(t, 1.0f);
        const FCameraShakeSample b = FCameraShake::EvaluateShot(t, 1.0f);
        CHECK(a.EulerDeg == b.EulerDeg);
        CHECK(a.FovDeltaDeg == b.FovDeltaDeg);
        CHECK(glm::length(a.EulerDeg) > 0.01f);
        CHECK(glm::length(a.EulerDeg) < 1.25f);
    }

    // Ignition shockwave (28.88 s) spikes higher than normal convoy buffeting.
    const FCameraShakeSample ignition = FCameraShake::EvaluateShot(28.88f, 1.0f);
    CHECK(ignition.FovDeltaDeg > 0.1f);

    // Space vacuum silence: strictly zero at and after 30.5 s.
    for (float t : {30.5f, 31.0f, 38.5f, 50.0f})
    {
        const FCameraShakeSample vacuum = FCameraShake::EvaluateShot(t, 1.0f);
        CHECK(vacuum.EulerDeg.x == 0.0f);
        CHECK(vacuum.EulerDeg.y == 0.0f);
        CHECK(vacuum.EulerDeg.z == 0.0f);
        CHECK(vacuum.FovDeltaDeg == 0.0f);
    }

    // Strength = 0 produces exact zero shake for pixel-level alignment checks.
    const FCameraShakeSample rigid = FCameraShake::EvaluateShot(28.88f, 0.0f);
    CHECK(rigid.EulerDeg == glm::vec3(0.0f));
    CHECK(rigid.FovDeltaDeg == 0.0f);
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

TEST_CASE("FCameraRail split key isolates spatial scale swaps while keeping rotation smooth", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    const glm::quat q0 = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1, 0, 0));
    const glm::quat q1 = glm::angleAxis(glm::radians(-60.0f), glm::vec3(1, 0, 0));
    const glm::quat q2 = glm::angleAxis(glm::radians(-30.0f), glm::vec3(1, 0, 0));

    FCameraRail rail;
    rail.SetKeys({
        {0.0f, {0.0f, 1000.0f, 0.0f},  q0, 50.0f, 100.0f, 0.0f, EKeyEase::Linear},
        {1.0f, {0.0f, 11000.0f, 0.0f}, q0, 50.0f, 100.0f, 0.0f, EKeyEase::Linear},
        {2.0f, {0.0f, 21000.0f, 0.0f}, q1, 48.0f, 100.0f, 0.0f, EKeyEase::Split},
        {3.0f, {0.0f, 21050.0f, -100.0f}, q2, 46.0f, 100.0f, 0.0f, EKeyEase::Linear},
        {4.0f, {0.0f, 21100.0f, -200.0f}, q2, 44.0f, 100.0f, 0.0f, EKeyEase::Linear},
    });
    REQUIRE(FCameraRail::ParseEase("split") == EKeyEase::Split);

    // Ground side keeps flying at ~10000 m/s right up to the split instead of braking toward 112 m/s.
    CHECK(rail.SpeedAt(1.99f) > 9000.0f);
    // Orbital side starts cleanly at ~112 units/s instead of inheriting a 10000 m/s vertical bulge.
    const float orbitalSpeed = glm::length(glm::vec3(0.0f, 50.0f, -100.0f));
    CHECK(rail.SpeedAt(2.01f) == Catch::Approx(orbitalSpeed).epsilon(0.05));
    // Orbital side travels straight along its own line without vertical Catmull-Rom overshoot.
    const FCameraSample midOrbital = rail.Sample(2.5f);
    CHECK(midOrbital.Position.y == Catch::Approx(21025.0f).margin(1.0f));
    CHECK(midOrbital.Position.z == Catch::Approx(-50.0f).margin(1.0f));

    // Rotation stays C1-continuous across the split key.
    const float dt = 0.02f;
    const glm::quat r0 = rail.Sample(2.0f - dt).Rotation;
    const glm::quat r1 = rail.Sample(2.0f).Rotation;
    const glm::quat r2 = rail.Sample(2.0f + dt).Rotation;
    const float turnBefore = glm::angle(glm::normalize(glm::conjugate(r0) * r1));
    const float turnAfter = glm::angle(glm::normalize(glm::conjugate(r1) * r2));
    CHECK(turnBefore > 0.005f);
    CHECK(turnAfter == Catch::Approx(turnBefore).epsilon(0.08).margin(1e-4f));
}

TEST_CASE("FOrbitalMap lifts the ground camera over the whole area and lands back on it", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FOrbitalMap map;
    map.SetArea(glm::vec2(-500.0f), glm::vec2(500.0f), 0.0f);

    // Suit camera in the south-east of the basin, looking north-east and slightly down.
    FCameraSample ground{};
    ground.Position = glm::vec3(180.0f, 4.0f, 260.0f);
    ground.Rotation = glm::quatLookAtRH(glm::normalize(glm::vec3(0.6f, -0.15f, -0.8f)), glm::vec3(0.0f, 1.0f, 0.0f));
    ground.FovDeg = 58.0f;

    const auto same = [](const FCameraSample& a, const FCameraSample& b)
    {
        return glm::length(a.Position - b.Position) < 1.0e-3f && std::abs(glm::dot(a.Rotation, b.Rotation)) > 0.99999f &&
               std::abs(a.FovDeg - b.FovDeg) < 1.0e-3f;
    };
    const auto rollFree = [](const FCameraSample& c)
    {
        return std::abs((c.Rotation * glm::vec3(1.0f, 0.0f, 0.0f)).y) < 1.0e-3f;
    };

    REQUIRE_FALSE(map.IsVisible());
    REQUIRE(same(map.Compose(ground), ground));

    map.Open();
    float lastAltitude = ground.Position.y;
    bool leftEarly = false;
    for (int i = 0; i < 400 && !map.IsSettled(); ++i)
    {
        map.Update(1.0f / 120.0f, {});
        const FCameraSample cam = map.Compose(ground);
        REQUIRE(cam.Position.y >= lastAltitude - 1.0e-3f); // climbs, never dips
        REQUIRE(rollFree(cam));
        lastAltitude = cam.Position.y;
        if (map.Progress() < 0.2f && glm::length(glm::vec2(cam.Position.x - ground.Position.x, cam.Position.z - ground.Position.z)) > 0.5f)
        {
            leftEarly = true;
        }
    }
    CHECK_FALSE(leftEarly); // lifts straight up before travelling
    REQUIRE(map.IsSettled());
    const FCameraSample overview = map.Compose(ground);
    REQUIRE(same(overview, map.MapCamera()));
    CHECK(map.Altitude() > 400.0f);

    // Every corner of the area is in frame at 16:9.
    Assets::Camera engineCam{};
    FCameraRail::FillEngineCamera(overview, engineCam);
    const glm::mat4 viewProj =
        glm::perspectiveRH_NO(glm::radians(overview.FovDeg), 16.0f / 9.0f, 1.0f, 100000.0f) * engineCam.ModelView;
    for (const glm::vec3& corner : {glm::vec3(-500, 0, -500), glm::vec3(500, 0, -500), glm::vec3(500, 0, 500), glm::vec3(-500, 0, 500)})
    {
        const glm::vec4 clip = viewProj * glm::vec4(corner, 1.0f);
        REQUIRE(clip.w > 0.0f);
        CHECK(std::abs(clip.x / clip.w) < 1.0f);
        CHECK(std::abs(clip.y / clip.w) < 1.0f);
    }

    // Closing half-way and reopening is continuous: the camera only depends on the progress.
    map.Close();
    for (int i = 0; i < 40; ++i)
    {
        map.Update(1.0f / 120.0f, {});
    }
    const FCameraSample midway = map.Compose(ground);
    map.Open();
    REQUIRE(same(map.Compose(ground), midway));

    // Fully closed: exactly the live ground camera again, even though the player moved meanwhile.
    map.Close();
    for (int i = 0; i < 400 && map.IsVisible(); ++i)
    {
        map.Update(1.0f / 120.0f, {});
    }
    ground.Position += glm::vec3(12.0f, 0.0f, -5.0f);
    REQUIRE_FALSE(map.IsVisible());
    REQUIRE(same(map.Compose(ground), ground));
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

TEST_CASE("Haul response keeps counting mass beyond one beam and preserves low range pull", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    const auto empty = FHaulResponse::FromMass(16500.f, 0.f, 0.f);
    const auto beam = FHaulResponse::FromMass(16500.f, 3250.f, 0.f);
    const auto flint = FHaulResponse::FromMass(16500.f, 4150.f, 0.f);
    const auto semi = FHaulResponse::FromMass(16500.f, 0.f, FHaulBook::TrailerTare(1) + 6500.f);
    CHECK(FHaulResponse::FromMass(10800.f, 0.f, 0.f).CruiseMs > empty.CruiseMs);
    CHECK(empty.CruiseMs > beam.CruiseMs);
    CHECK(beam.CruiseMs > flint.CruiseMs);
    CHECK(flint.CruiseMs > semi.CruiseMs);
    CHECK(empty.Pull(0.f, false) > flint.Pull(0.f, false));
    CHECK(flint.Pull(0.f, false) > flint.Pull(0.28f, false));
    CHECK(flint.Pull(0.28f, false) > semi.Pull(0.28f, false));
    CHECK(0.78f * semi.Pull(0.28f, true) > semi.Pull(0.28f, false));
}

TEST_CASE("FDrivetrainState holds service brake to a stop in Auto before allowing reverse", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FDrivetrainState dt{};
    dt.SetGear(EGearMode::Auto);
    bool rev = false;

    // While holding S from forward travel down to 0 m/s, brake stays engaged instead of snapping into reverse.
    const FNextVehicleInput heldStop = dt.BuildPhysicsInput({0.0f, 1.0f, 0.0f, false}, 0.0f, true, rev, true);
    CHECK_FALSE(rev);
    CHECK(heldStop.throttle == Catch::Approx(0.0f));
    CHECK(heldStop.brake == Catch::Approx(1.0f));

    // Once S is released and pressed again at rest, reverse engages smoothly.
    const FNextVehicleInput freshReverse = dt.BuildPhysicsInput({0.0f, 1.0f, 0.0f, false}, 0.0f, true, rev, false);
    CHECK(rev);
    CHECK(freshReverse.throttle < -0.5f);
    CHECK(freshReverse.brake == Catch::Approx(0.0f));

    // Pressing W while reversing brakes first instead of spinning tires forward immediately.
    const FNextVehicleInput brakeFromRev = dt.BuildPhysicsInput({1.0f, 0.0f, 0.0f, false}, -2.0f, true, rev, false);
    CHECK_FALSE(rev);
    CHECK(brakeFromRev.throttle == Catch::Approx(0.0f));
    CHECK(brakeFromRev.brake == Catch::Approx(1.0f));
}

TEST_CASE("A loaded articulated rig can creep backwards and pull out of a fold", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FDrivetrainState dt{};
    dt.SetGear(EGearMode::Reverse);
    bool rev = false;
    FDriveInput input{1.f, 0.f, 0.f, false, 0.f};
    CHECK(dt.BuildPhysicsInput(input, 0.f, true, rev).throttle < 0.f);
    CHECK(dt.BuildPhysicsInput(input, -3.f, true, rev).brake > 0.f);
    input.HitchAngle = 62.f;
    auto folded = dt.BuildPhysicsInput(input, -0.5f, true, rev);
    CHECK(folded.throttle == 0.f);
    CHECK(folded.brake > 0.5f);
    dt.SetGear(EGearMode::Auto);
    CHECK(dt.BuildPhysicsInput(input, 0.f, true, rev).throttle > 0.f);
    input.Throttle = 0.f;
    input.Brake = 1.f;
    CHECK(dt.BuildPhysicsInput(input, 0.f, true, rev).throttle == 0.f);
}

TEST_CASE("FTransporterVehicle::StepSteering ramps progressively and centers smoothly", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    // A single frame of full right steer moves only a small fraction of full lock (no instant snap).
    const float afterOneFrame = FTransporterVehicle::StepSteering(0.0f, 1.0f, 0.0f, 1.0f / 60.0f);
    CHECK(afterOneFrame > 0.01f);
    CHECK(afterOneFrame < 0.06f);

    // Holding full lock ramps linearly over ~0.5 s.
    float steer = 0.0f;
    for (int i = 0; i < 15; ++i) // 0.25 s
    {
        steer = FTransporterVehicle::StepSteering(steer, 1.0f, 0.0f, 1.0f / 60.0f);
    }
    CHECK(steer == Catch::Approx(0.5f).margin(0.05f));
    for (int i = 0; i < 20; ++i) // reach full lock by ~0.58 s
    {
        steer = FTransporterVehicle::StepSteering(steer, 1.0f, 0.0f, 1.0f / 60.0f);
    }
    CHECK(steer == Catch::Approx(1.0f).margin(1e-3f));

    // Counter-steering across center is brisker than cranking from neutral.
    const float counterStep = FTransporterVehicle::StepSteering(1.0f, -1.0f, 0.0f, 0.1f);
    const float normalStep = FTransporterVehicle::StepSteering(0.0f, 1.0f, 0.0f, 0.1f);
    CHECK(std::abs(counterStep - 1.0f) > normalStep);

    // Releasing steer returns smoothly to zero, faster at road speed than at standstill.
    const float returnStandstill = FTransporterVehicle::StepSteering(1.0f, 0.0f, 0.0f, 0.1f);
    const float returnAtSpeed = FTransporterVehicle::StepSteering(1.0f, 0.0f, 12.0f, 0.1f);
    CHECK(returnStandstill < 1.0f);
    CHECK(returnStandstill > 0.0f);
    CHECK(returnAtSpeed < returnStandstill);

    // High-speed steering softly limits max lock for stability.
    float hiSpeedSteer = 0.0f;
    for (int i = 0; i < 60; ++i)
    {
        hiSpeedSteer = FTransporterVehicle::StepSteering(hiSpeedSteer, 1.0f, 20.0f, 1.0f / 60.0f);
    }
    CHECK(hiSpeedSteer < 0.70f);
    CHECK(hiSpeedSteer >= 0.57f);
}

TEST_CASE("FSurfaceQuery classifies 4 arctic surface states and physical parameters", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    CHECK(FSurfaceQuery::ClassifyTerrain(Runtime::TerrainComponent::kFlagRoad, 6, false) == ESurfaceType::PackedRoad);
    CHECK(FSurfaceQuery::ClassifyTerrain(Runtime::TerrainComponent::kFlagPad, 5, false) == ESurfaceType::PackedRoad);
    // Painted road / pad biome (the antarctic haul roads and work pads) is packed road too.
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 8, false) == ESurfaceType::PackedRoad);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 9, false) == ESurfaceType::PackedRoad);
    // Wet snow troughs bog down even where a road polyline crosses the channel.
    CHECK(FSurfaceQuery::ClassifyTerrain(Runtime::TerrainComponent::kFlagRoad | Runtime::TerrainComponent::kFlagWater, 6, false) == ESurfaceType::DeepSnow);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 6, true) == ESurfaceType::BlackIce);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 4, false) == ESurfaceType::BlackIce);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 5, false) == ESurfaceType::ShallowSnow);
    // Polar palette land cover: open snowfields and moraine gravel are driveable crust, the painted
    // deep-powder fields bog down, bare lake / glacier ice is slick.
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 6, false) == ESurfaceType::ShallowSnow);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 0, false) == ESurfaceType::ShallowSnow);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 3, false) == ESurfaceType::Gravel);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 1, false) == ESurfaceType::DeepSnow);
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 2, false) == ESurfaceType::BareIce);
    // A road across deep powder or ice is still packed road.
    CHECK(FSurfaceQuery::ClassifyTerrain(Runtime::TerrainComponent::kFlagRoad, 1, false) == ESurfaceType::PackedRoad);
    // River beds (wind-filled troughs and wet channels) are always deep snow.
    CHECK(FSurfaceQuery::ClassifyTerrain(0, 7, false) == ESurfaceType::DeepSnow);

    const FArcticSurfaceSpec road = FSurfaceQuery::ParamsFor(ESurfaceType::PackedRoad);
    const FArcticSurfaceSpec ice = FSurfaceQuery::ParamsFor(ESurfaceType::BlackIce);
    const FArcticSurfaceSpec shallow = FSurfaceQuery::ParamsFor(ESurfaceType::ShallowSnow);
    const FArcticSurfaceSpec deep = FSurfaceQuery::ParamsFor(ESurfaceType::DeepSnow);

    // Packed road & normal shallow snow have ample traction; only local deep snow & black ice slip/bog down.
    CHECK(road.LongitudinalFriction > shallow.LongitudinalFriction);
    CHECK(shallow.LongitudinalFriction >= 0.90f);
    CHECK(deep.LongitudinalFriction < 0.60f);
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


TEST_CASE("NextWandering station windows have no duplicate emitting faces", "[Unit][NextWandering][Scad]")
{
    namespace Scad = Assets::Scad;
    Scad::ScadProgram kit;
    std::string error;
    REQUIRE(Scad::LoadScadProgram("assets/scad/lib/kit_wandering.scad", kit, error));
    std::vector<Scad::Token> tokens;
    Scad::Scope scope;
    REQUIRE(Scad::ScadLexer::Tokenize("we_sky_station_wheel();", tokens, error));
    REQUIRE(Scad::ScadParser::Parse(tokens, scope, error));
    Scad::SceneEvalResult result;
    REQUIRE(Scad::ScadEvaluator::EvaluateScene(scope, kit.modules, kit.functions, {}, result, error));
    REQUIRE(result.roots.size() == 1);
    REQUIRE(result.warningCount == 0);

    using Triangle = std::array<std::array<double, 3>, 3>;
    std::set<Triangle> emittingFaces;
    size_t duplicateCount = 0;
    for (const auto& mesh : result.roots.front().meshes)
    {
        if (mesh.material.style.emission <= 0.0f)
        {
            continue;
        }
        for (size_t i = 0; i + 2 < mesh.tris.size(); i += 3)
        {
            Triangle triangle{};
            for (size_t corner = 0; corner < triangle.size(); ++corner)
            {
                const auto& p = mesh.tris[i + corner];
                triangle[corner] = {p.x, p.y, p.z};
            }
            // Compare the three cyclic vertex orderings of the same front face.
            std::rotate(triangle.begin(), std::min_element(triangle.begin(), triangle.end()), triangle.end());
            duplicateCount += !emittingFaces.insert(triangle).second;
        }
    }
    REQUIRE_FALSE(emittingFaces.empty());
    CHECK(duplicateCount == 0);
}

namespace
{
    constexpr const char* kHaulJson = R"({
      "bayCapacity": 4,
      "garage": "garage",
      "convoyCargo": { "type": "flint_bulk", "from": "loader" },
      "cargo": [
        { "id": "flint_bulk", "name": "Flint", "slots": 4, "bulk": true },
        { "id": "flint_core", "name": "Core", "slots": 1, "fragile": true },
        { "id": "girder", "name": "Girder", "slots": 2, "massKg": 3250 },
        { "id": "cable", "name": "Cable", "slots": 1 },
        { "id": "insulator", "name": "Insulator", "slots": 1 }
      ],
      "sites": [
        { "id": "garage", "name": "Garage", "fuel": true },
        { "id": "loader", "name": "Loader" },
        { "id": "warehouse", "name": "Warehouse" },
        { "id": "relay3", "name": "Relay", "fuel": true, "fuelRequires": "first_flint" },
        { "id": "pylon", "name": "Pylon" },
        { "id": "bridge", "name": "Bridge" },
        { "id": "stranded", "name": "Stranded" }
      ],
      "contracts": [
        { "id": "first_flint", "title": "First", "tasks": [ { "cargo": "flint_bulk", "count": 1, "from": "loader", "to": "relay3" } ] },
        { "id": "power", "title": "Power", "tasks": [
            { "cargo": "cable", "count": 1, "from": "warehouse", "to": "pylon" },
            { "cargo": "insulator", "count": 1, "from": "warehouse", "to": "pylon" } ] },
        { "id": "bridge", "title": "Bridge", "tasks": [ { "cargo": "girder", "count": 2, "from": "warehouse", "to": "bridge" } ] },
        { "id": "core", "title": "Core", "requires": ["first_flint"],
          "tasks": [ { "cargo": "flint_core", "count": 1, "from": "stranded", "to": "relay3" } ] }
      ]
    })";

    NextWandering::FHaulBook MakeHaulBook()
    {
        NextWandering::FHaulBook book;
        std::string error;
        REQUIRE(book.LoadJson(kHaulJson, &error));
        book.AddCargoInstance("girder", "warehouse", 0);
        book.AddCargoInstance("girder", "warehouse", 1);
        book.AddCargoInstance("cable", "warehouse", 0);
        book.AddCargoInstance("insulator", "warehouse", 0);
        book.AddCargoInstance("flint_core", "stranded", 0);
        return book;
    }
}

TEST_CASE("FHaulBook gates contracts on prerequisites and unlocks them on completion", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book = MakeHaulBook();
    const int first = book.FindContract("first_flint");
    const int core = book.FindContract("core");
    CHECK(book.State(first) == EContractState::Active);
    CHECK(book.State(core) == EContractState::Locked);
    CHECK_FALSE(book.IsFuelOpen("relay3"));
    CHECK(book.IsFuelOpen("garage"));

    // The convoy starts loaded with bulk flint; unloading it at the relay finishes the first contract.
    book.LoadBulk(0, "flint_bulk", "loader");
    CHECK(book.BayUsedSlots(0) == 4);
    CHECK(book.BayHas(0, "flint_bulk"));
    const FHaulResult preview = book.Interact(0, "relay3", true);
    CHECK(preview.Ok);
    CHECK(preview.Action == EHaulAction::Unload);
    CHECK(book.BayUsedSlots(0) == 4); // dry run changes nothing

    const FHaulResult res = book.Interact(0, "relay3");
    REQUIRE(res.Ok);
    REQUIRE(res.Completed.size() == 1);
    CHECK(res.Completed[0] == "first_flint");
    CHECK(book.State(first) == EContractState::Done);
    CHECK(book.State(core) == EContractState::Active);
    CHECK(book.IsFuelOpen("relay3"));
    CHECK(book.BayUsedSlots(0) == 0);
    CHECK(book.DoneCount() == 1);

    // Wrong site: nothing to unload, nothing to load.
    CHECK_FALSE(book.Interact(0, "pylon").Ok);
}

TEST_CASE("FHaulBook loads what active contracts need, within bay capacity and depot stock", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book = MakeHaulBook();

    // Tracked contract is preferred: track the bridge, the warehouse hands out girders first.
    book.SetTracked(book.FindContract("bridge"));
    FHaulResult r = book.Interact(1, "warehouse");
    REQUIRE(r.Ok);
    CHECK(r.Action == EHaulAction::Load);
    CHECK(book.BayHas(1, "girder"));
    CHECK(book.Interact(1, "warehouse").Ok); // second girder
    CHECK(book.BayUsedSlots(1) == 4);
    CHECK(book.BayLoadFactor(1) == Catch::Approx(1.0f));

    // Full: the power contract's cable does not fit, and a full bay is reported, not emptied.
    r = book.Interact(1, "warehouse");
    CHECK_FALSE(r.Ok);
    CHECK(r.Action == EHaulAction::Load);
    CHECK(book.BayUsedSlots(1) == 4);

    // Both girders delivered complete the bridge; the props are recorded at the site.
    r = book.Interact(1, "bridge");
    REQUIRE(r.Ok);
    CHECK(book.IsDone("bridge"));
    int delivered = 0;
    for (const FCargoInstance& inst : book.Instances())
    {
        if (inst.Type == "girder")
        {
            CHECK(inst.Where == ECargoLocation::Delivered);
            CHECK(inst.Site == "bridge");
            ++delivered;
        }
    }
    CHECK(delivered == 2);

    // Stock is finite: no third girder exists, and the bridge needs none anyway.
    book.SetTracked(book.FindContract("power"));
    CHECK(book.Interact(1, "warehouse").Ok); // cable
    CHECK(book.Interact(1, "warehouse").Ok); // insulator
    r = book.Interact(1, "warehouse", true);
    CHECK(r.Action == EHaulAction::Return); // nothing left to load: T at the depot would return
    CHECK(book.Interact(1, "pylon").Ok);
    CHECK(book.IsDone("power"));
}

TEST_CASE("FHaulBook shift is opt-in and recommends only outstanding jobs", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book;
    const auto load = [&](const std::string& ids)
    {
        return book.LoadJson(std::string("{\"shift\":{\"required\":") + ids + "}," +
                             std::string(kHaulJson).substr(std::string(kHaulJson).find('{') + 1));
    };
    CHECK_FALSE(load("[]"));
    CHECK_FALSE(load(R"(["bridge","bridge"])"));
    CHECK_FALSE(load(R"(["unknown"])"));
    CHECK_FALSE(load(R"(["core"])"));
    REQUIRE(load(R"(["first_flint","bridge"])"));
    CHECK(book.RequiredCount() == 0);
    REQUIRE(book.BeginShift());
    book.AddCargoInstance("girder", "warehouse", 0);
    book.AddCargoInstance("girder", "warehouse", 1);
    book.SetTracked(book.FindContract("bridge"));
    REQUIRE(book.Interact(0, "warehouse").Ok);
    CHECK(book.CanTopUp(0, "warehouse"));
    REQUIRE(book.Interact(0, "warehouse").Ok);
    CHECK_FALSE(book.CanTopUp(0, "warehouse"));
    REQUIRE(book.Interact(0, "bridge").Ok);
    CHECK(book.RequiredDone() == 1);
    CHECK_FALSE(book.ShiftComplete());
    CHECK(book.Tracked() == book.FindContract("first_flint"));
    book.LoadBulk(0, "flint_bulk", "loader");
    REQUIRE(book.Interact(0, "relay3").Ok);
    CHECK(book.ShiftComplete());
    CHECK(book.DoneCount() == 2);
    CHECK(book.Tracked() == book.FindContract("power"));
}

TEST_CASE("North shift review can skip, replay and finish above the station", "[Unit][NextWandering]")
{
    NextWandering::FShiftReview review;
    CHECK_FALSE(review.Open());
    review.ShowReport();
    CHECK(review.Open());
    review.Play();
    review.Advance(2.0f);
    review.ShowReport();
    CHECK_FALSE(review.Playing());
    review.Play();
    CHECK(review.Time == 0.0f);
    const glm::vec3 bridge(-300, -3, -23);
    const glm::vec3 ridge(-598, 23, -196);
    CHECK(glm::distance(review.Camera(bridge, ridge).Position, bridge) < 55.0f);
    for (int i = 0; i < 100; ++i)
    {
        review.Advance(0.1f);
        const auto camera = review.Camera(bridge, ridge);
        CHECK(std::abs(glm::length(camera.Rotation) - 1.0f) < 0.001f);
        CHECK(camera.FocalDistance > 20.0f);
    }
    CHECK_FALSE(review.Playing());
    CHECK(review.Open());
    CHECK(glm::distance(review.Camera(bridge, ridge).Position, ridge) < 55.0f);
}

TEST_CASE("FHaulBook lists the main garage first and every rescue garage once", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook north;
    REQUIRE(north.LoadJson(R"({"cargo":[],"sites":[{"id":"garage"}],"contracts":[]})"));
    CHECK(north.GarageSite() == "garage");
    CHECK(north.Garages() == std::vector<std::string>{"garage"});

    FHaulBook south;
    REQUIRE(south.LoadJson(R"({"garage":"base","garages":["garage","base","garage"],
                                "cargo":[],"sites":[{"id":"base"},{"id":"garage"}],"contracts":[]})"));
    CHECK(south.GarageSite() == "base");
    CHECK(south.Garages() == std::vector<std::string>{"base", "garage"});
    CHECK(south.IsGarage("garage"));
    CHECK_FALSE(south.IsGarage("depot"));
}

TEST_CASE("FRoadGraph joins road ends, crossings and site pads, and keeps gates shut", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    // a --bridge-- c along y = 0, a detour round the north, a crossing road x at x = 50,
    // a spur t whose end stops 6 m short of a, a closure on c. (x stops 67 m from "south": out of
    // a hub's reach for road ends, 40 m past its pad.)
    FRoadGraph graph;
    std::string error;
    REQUIRE(graph.Load(R"({
        "roads": [
            {"name": "a", "label": "西段", "hw": 4, "pts": [[0, 0], [40, 0], [100, 0]]},
            {"name": "b", "label": "桥", "hw": 4, "pts": [[100, 0], [150, 0]], "until": "bridge"},
            {"name": "c", "label": "东段", "hw": 4, "pts": [[150, 0], [200, 0], [250, 0]]},
            {"name": "d", "label": "绕行", "hw": 4, "pts": [[0, 0], [0, 200], [250, 200], [250, 0]]},
            {"name": "x", "label": "横路", "hw": 4, "pts": [[50, -30], [50, 50]]},
            {"name": "t", "label": "支路", "hw": 4, "pts": [[80, -6], [80, -80]]}
        ],
        "sites": [
            {"id": "east", "x": 250, "y": -10, "r": 15},
            {"id": "north", "x": 50, "y": 60, "r": 5},
            {"id": "south", "x": 80, "y": -90, "r": 5}
        ],
        "closures": [{"x": 200, "y": 0, "r": 5, "until": "clear"}]
    })", &error));
    CHECK(error.empty());
    CHECK(graph.HasSite("east"));
    CHECK_FALSE(graph.HasSite("nowhere"));

    std::set<std::string> done;
    const auto isDone = [&](std::string_view id) { return done.contains(std::string(id)); };
    FRoadGraph::FRoute route;

    // The crossing: east along a, left onto x, up to the hub.
    REQUIRE(graph.Route({10, 2}, "north", isDone, route));
    CHECK(route.StartOffset == Catch::Approx(2.0f));
    CHECK(route.Length == Catch::Approx(40.0f + 50.0f + 10.0f).margin(1.0f));
    const FRoadGraph::FTurn turn = FRoadGraph::NextTurn(route, graph);
    REQUIRE(turn.Index > 0);
    CHECK(graph.RoadLabel(turn.Road) == "横路");
    CHECK(turn.Distance == Catch::Approx(40.0f).margin(1.0f));
    CHECK(turn.AngleDeg == Catch::Approx(90.0f).margin(5.0f));

    // The spur's end meets a 6 m away.
    REQUIRE(graph.Route({10, 0}, "south", isDone, route));
    CHECK(route.Length == Catch::Approx(70.0f + 6.0f + 74.0f + 10.0f).margin(1.0f));

    // The bridge is shut: round the north.
    REQUIRE(graph.Route({10, 0}, "east", isDone, route));
    CHECK(route.Length > 600.0f);
    // Built, but the closure still blocks c: still round the north.
    done.insert("bridge");
    REQUIRE(graph.Route({10, 0}, "east", isDone, route));
    CHECK(route.Length > 600.0f);
    // Both: straight across.
    done.insert("clear");
    REQUIRE(graph.Route({10, 0}, "east", isDone, route));
    CHECK(route.Length == Catch::Approx(240.0f + 10.0f).margin(2.0f));

    CHECK_FALSE(graph.Load(R"({"roads": []})", &error));
    CHECK(graph.Empty());
}

TEST_CASE("S-1 road graph reaches every task's sites and goes round by the glacier until the gully bridge",
          "[Unit][NextWandering]")
{
    using namespace NextWandering;
    Utilities::Package::FPackageFileSystem files(Utilities::Package::EPM_OsFile);
    std::vector<uint8_t> bytes;
    REQUIRE(files.LoadFile("assets/configs/nextwandering/contracts_antarctic.json", bytes));
    FHaulBook book;
    REQUIRE(book.LoadJson(std::string(bytes.begin(), bytes.end())));
    REQUIRE(book.RoadsPath() == "assets/configs/nextwandering/roads_antarctic.json");
    REQUIRE(files.LoadFile(book.RoadsPath(), bytes));
    FRoadGraph graph;
    std::string error;
    REQUIRE(graph.Load(std::string(bytes.begin(), bytes.end()), &error));

    const glm::vec2 base(40.0f, -440.0f);
    const auto all = [](std::string_view) { return true; };
    const auto none = [](std::string_view) { return false; };
    FRoadGraph::FRoute route;
    for (const FContractDef& c : book.Contracts())
    {
        for (const FTaskDef& task : c.Tasks)
        {
            for (const std::string& site : {task.From, task.To})
            {
                INFO(c.Id << " -> " << site);
                CHECK(graph.Route(base, site, all, route));
            }
        }
    }

    // The gully bridge (sky road, about (2361, 1993)) carries the route only once it is built.
    const glm::vec2 bridge(2361.0f, 1993.0f);
    const auto crosses = [&](const FRoadGraph::FRoute& r)
    {
        for (size_t i = 1; i < r.Points.size(); ++i)
        {
            const glm::vec2 a = r.Points[i - 1];
            const glm::vec2 d = r.Points[i] - a;
            const float t = std::clamp(glm::dot(bridge - a, d) / std::max(glm::dot(d, d), 1e-4f), 0.0f, 1.0f);
            if (glm::length(bridge - (a + t * d)) < 12.0f) return true;
        }
        return false;
    };
    REQUIRE(graph.Route(base, "pass_hut", all, route));
    CHECK(crosses(route));
    const float skyRoad = route.Length;
    REQUIRE(graph.Route(base, "pass_hut", none, route));
    CHECK_FALSE(crosses(route));
    CHECK(route.Length > skyRoad);
    // The avalanche lies above the slide site: the site itself is reachable from below.
    CHECK(graph.Route(base, "slide", none, route));
}

TEST_CASE("South shift permits relay, reverse order and optional work", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book;
    std::vector<uint8_t> bytes;
    Utilities::Package::FPackageFileSystem files(Utilities::Package::EPM_OsFile);
    REQUIRE(files.LoadFile("assets/configs/nextwandering/contracts_antarctic.json", bytes));
    REQUIRE(book.LoadJson(std::string(bytes.begin(), bytes.end())));
    REQUIRE(book.RequiredCount() == 0);
    REQUIRE(book.BeginShift());
    REQUIRE(book.RequiredCount() == 4);
    REQUIRE(book.Tracked() == book.FindContract("lining_ring"));
    REQUIRE(book.BayUsedSlots(0) == 0);
    for (int i = 0; i < 4; ++i) book.AddCargoInstance("lining", "depot", i);
    for (int i = 0; i < 2; ++i) book.AddCargoInstance("pipe", "depot", i);
    book.AddCargoInstance("transformer", "depot", 0);
    book.AddCargoInstance("cable", "depot", 0);
    const auto supply = [&](int truck, const char* site)
    {
        REQUIRE(book.Interact(truck, "depot").Ok);
        REQUIRE(book.CanTopUp(truck, "depot"));
        REQUIRE(book.Interact(truck, "depot").Ok);
        REQUIRE(book.Interact(truck, site).Ok);
    };
    const auto dump = [&]()
    {
        REQUIRE(book.Interact(0, "loader").Ok);
        CHECK(book.BayUsedSlots(0) == 4);
        CHECK(book.BayHas(0, "muck_bulk"));
        REQUIRE(book.Interact(0, "dump").Ok);
        CHECK(book.BayUsedSlots(0) == 0);
    };
    book.SetTracked(book.FindContract("thaw_heat"));
    supply(0, "thaw");
    CHECK(book.RequiredDone() == 0);
    supply(0, "rim_lift");
    CHECK(book.DepotStock("depot", "lining") == 2);
    supply(0, "substation");
    REQUIRE(book.Tracked() == book.FindContract("muck_first"));
    SECTION("Leave the full truck east and work from another vehicle")
    {
        REQUIRE(book.Interact(0, "loader").Ok);
        book.SetTracked(book.FindContract("lining_second"));
        REQUIRE(book.Interact(1, "depot").Ok);
        REQUIRE(book.Interact(1, "depot").Ok);
        CHECK(book.BayUsedSlots(1) == 4);
        CHECK(book.BayUsedSlots(0) == 4);
        CHECK(book.Destination(0).Carrier == 1);
        REQUIRE(book.Interact(1, "rim_lift").Ok);
        CHECK_FALSE(book.ShiftComplete());
        REQUIRE(book.Interact(0, "dump").Ok);
    }
    SECTION("Finish the second ring first with the same truck")
    {
        book.SetTracked(book.FindContract("lining_second"));
        supply(0, "rim_lift");
        CHECK_FALSE(book.ShiftComplete());
        dump();
    }
    SECTION("Follow the dispatch order")
    {
        dump();
        CHECK_FALSE(book.ShiftComplete());
        CHECK(book.Tracked() == book.FindContract("lining_second"));
        supply(1, "rim_lift");
    }
    CHECK(book.ShiftComplete());
    CHECK(book.RequiredDone() == 4);
    CHECK(book.DoneCount() == 5);
}

TEST_CASE("North shift dispatch follows cargo and counts required contracts only", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book;
    std::vector<uint8_t> bytes;
    Utilities::Package::FPackageFileSystem pakSys(Utilities::Package::EPM_OsFile);
    REQUIRE(pakSys.LoadFile("assets/configs/nextwandering/contracts.json", bytes));
    REQUIRE(book.LoadJson(std::string(bytes.begin(), bytes.end())));
    REQUIRE(book.BeginShift());
    REQUIRE(book.RequiredCount() == 3);
    for (int i = 0; i < 2; ++i)
    {
        book.AddCargoInstance("girder", "warehouse", i);
        book.AddCargoInstance("pipe", "warehouse", i);
        book.AddCargoInstance("supply", "oldtown", i);
    }
    const int bridge = book.FindContract("west_bridge");
    const int first = book.FindContract("first_flint");
    book.SetTracked(bridge);

    SECTION("Split loads follow the other truck only when the depot runs out")
    {
        REQUIRE(book.Interact(0, "warehouse").Ok);
        CHECK(book.Destination(0, "warehouse").TopUp);
        CHECK(book.Destination(0, "warehouse").Site == "warehouse");
        CHECK(book.Destination(0).Site == "bridge_w");
        CHECK(book.Destination(1).Site == "warehouse");
        REQUIRE(book.Interact(1, "warehouse").Ok);
        CHECK(book.Destination(1, "warehouse").Site == "bridge_w");
        REQUIRE(book.Interact(1, "bridge_w").Ok);
        CHECK(book.Destination(1).Carrier == 0);
        CHECK(book.Destination(1).Cargo == "girder");
        CHECK(book.Destination(1).Site.empty());
        CHECK(book.Destination(0).Site == "bridge_w");
        CHECK(book.RequiredDone() == 0);
        REQUIRE(book.ReturnTruckCargo(0) == 1);
        CHECK(book.Destination(1).Site == "warehouse");
        CHECK(book.Destination(1).Carrier == -1);
    }

    SECTION("Early bridge does not skip the first delivery")
    {
        REQUIRE(book.Interact(0, "warehouse").Ok);
        REQUIRE(book.Interact(0, "warehouse").Ok);
        REQUIRE(book.Interact(0, "bridge_w").Ok);
        CHECK(book.Tracked() == first);
        book.LoadBulk(1, "flint_bulk", "loader");
        REQUIRE(book.Interact(1, "relay3").Ok);
        CHECK(book.Tracked() == book.FindContract("ridge_station"));
        CHECK(book.RequiredDone() == 2);
        CHECK_FALSE(book.ShiftComplete());
    }

    SECTION("Three side jobs return to the shift without completing it")
    {
        book.AddCargoInstance("cable", "warehouse", 0);
        book.AddCargoInstance("insulator", "warehouse", 0);
        for (const std::string id : {"east_power", "shaft_heat", "oldtown_supply"})
        {
            const int side = book.FindContract(id);
            book.SetTracked(side);
            const auto& task = book.Contracts()[side].Tasks.front();
            REQUIRE(book.Interact(0, task.From).Ok);
            CHECK(book.Tracked() == side);
            REQUIRE(book.Interact(0, task.From).Ok);
            REQUIRE(book.Interact(0, task.To).Ok);
            CHECK(book.IsDone(id));
            CHECK(book.Tracked() == first);
        }
        CHECK(book.DoneCount() == 3);
        CHECK(book.RequiredDone() == 0);
        CHECK_FALSE(book.ShiftComplete());
    }
}

TEST_CASE("FHaulBook keeps ridge and old town supplies separate", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book;
    REQUIRE(book.LoadJson(R"({
        "cargo": [{"id":"supply"}],
        "sites": [{"id":"garage"},{"id":"oldtown"},{"id":"ridge"}],
        "contracts": [
            {"id":"ridge_station","tasks":[{"cargo":"supply","from":"garage","to":"ridge"}]},
            {"id":"oldtown_supply","tasks":[{"cargo":"supply","from":"oldtown","to":"garage","count":2}]}
        ]
    })"));
    book.AddCargoInstance("supply", "garage", 0);
    book.AddCargoInstance("supply", "oldtown", 0);
    book.AddCargoInstance("supply", "oldtown", 1);
    REQUIRE(book.Interact(0, "garage").Ok);
    CHECK(book.Interact(0, "garage", true).Action == EHaulAction::Return);
    CHECK(book.BayUsedSlots(0) == 1);
    CHECK(book.Interact(0, "garage").Action == EHaulAction::Return);
    CHECK(book.Delivered(1, 0) == 0);
    REQUIRE(book.Interact(0, "oldtown").Ok);
    CHECK(book.NextStop(0) == "garage");
    CHECK_FALSE(book.Interact(0, "ridge").Ok);
    REQUIRE(book.Interact(1, "garage").Ok);
    REQUIRE(book.Interact(1, "ridge").Ok);
    REQUIRE(book.Interact(0, "oldtown").Ok);
    REQUIRE(book.Interact(0, "garage").Ok);
    CHECK(book.DoneCount() == 2);
}

TEST_CASE("FHaulBook points the tracked contract at its next pickup or drop", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book = MakeHaulBook();
    book.SetTracked(book.FindContract("power"));
    CHECK(book.NextStop(2) == "warehouse"); // empty bay: go and pick up
    CHECK(book.NextStop(-1) == "warehouse"); // on foot, no truck

    REQUIRE(book.Interact(2, "warehouse").Ok); // cable aboard
    CHECK(book.NextStop(2) == "pylon");       // carry it over before fetching the rest
    REQUIRE(book.Interact(2, "pylon").Ok);
    CHECK(book.NextStop(2) == "warehouse");   // insulator still short
    REQUIRE(book.Interact(2, "warehouse").Ok);
    REQUIRE(book.Interact(2, "pylon").Ok);
    CHECK(book.IsDone("power"));
    CHECK(book.NextStop(2) != "pylon");       // tracking moved on to another active contract
}

TEST_CASE("FHaulBook picks the contract a site card targets and counts depot stock", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book = MakeHaulBook();
    // first_flint is tracked and does not touch the warehouse: the first active contract that does.
    CHECK(book.ContractForSite("warehouse") == book.FindContract("power"));
    CHECK(book.ContractForSite("relay3") == book.FindContract("first_flint"));
    CHECK(book.ContractForSite("garage") == -1);
    // The tracked contract wins when it needs the site too.
    book.SetTracked(book.FindContract("bridge"));
    CHECK(book.ContractForSite("warehouse") == book.FindContract("bridge"));
    // Locked contracts are not offered; finishing a task drops it from the site's offers.
    CHECK(book.ContractForSite("stranded") == -1);

    CHECK(book.DepotStock("warehouse", "girder") == 2);
    CHECK(book.DepotStock("loader", "flint_bulk") == -1);
    REQUIRE(book.Interact(1, "warehouse").Ok); // a girder leaves the depot
    CHECK(book.DepotStock("warehouse", "girder") == 1);
}

TEST_CASE("FHaulBook reads staging-area systems and rejects contracts of unknown systems", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book;
    std::string error;
    REQUIRE(book.LoadJson(R"({"cargo":[{"id":"a"}],"sites":[{"id":"s"}],
        "systems":[{"id":"grid","name":"Grid","code":"EAST GRID"}],
        "contracts":[{"id":"c","system":"grid","tasks":[{"cargo":"a","from":"s","to":"s"}]}]})", &error));
    REQUIRE(book.Systems().size() == 1);
    CHECK(book.Systems()[0].Code == "EAST GRID");
    CHECK(book.Contracts()[0].System == "grid");
    CHECK_FALSE(book.LoadJson(R"({"cargo":[{"id":"a"}],"sites":[{"id":"s"}],
        "contracts":[{"id":"c","system":"nope","tasks":[{"cargo":"a","from":"s","to":"s"}]}]})", &error));
    CHECK(error.find("unknown system") != std::string::npos);
}

TEST_CASE("FHaulBook returns cargo home, and recovery empties the bay", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book = MakeHaulBook();
    book.LoadBulk(0, "flint_bulk", "loader");
    REQUIRE(book.Interact(0, "relay3").Ok); // unlocks the core contract

    // Once the depot has nothing more to hand out, T gives the cargo back.
    REQUIRE(book.Interact(2, "stranded").Ok);
    CHECK(book.Instances()[4].Where == ECargoLocation::Truck);
    CHECK(book.Instances()[4].Truck == 2);
    const FHaulResult back = book.Interact(2, "stranded");
    CHECK(back.Ok);
    CHECK(back.Action == EHaulAction::Return);
    CHECK(book.BayUsedSlots(2) == 0);
    CHECK(book.Instances()[4].Where == ECargoLocation::Depot);

    book.SetTracked(book.FindContract("bridge"));
    REQUIRE(book.Interact(2, "warehouse").Ok);
    book.LoadBulk(2, "flint_bulk", "loader"); // does not fit beside a girder
    CHECK(book.BayUsedSlots(2) == 2);
    CHECK(book.ReturnTruckCargo(2) == 1);
    CHECK(book.BayUsedSlots(2) == 0);
    for (const FCargoInstance& inst : book.Instances())
    {
        CHECK(inst.Where == ECargoLocation::Depot);
    }
}

TEST_CASE("FHaulBook chips fragile cargo on hard knocks and re-stocks it when destroyed", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    CHECK(FHaulBook::ShockDamage(2.0f, 0.016f) == Catch::Approx(0.0f));  // gentle
    CHECK(FHaulBook::ShockDamage(4.0f, 1.0f) == Catch::Approx(0.0f));    // slow change
    CHECK(FHaulBook::ShockDamage(4.0f, 0.05f) == Catch::Approx(12.0f));  // hard knock, capped
    CHECK(FHaulBook::ShockDamage(4.0f, 0.12f) > 0.0f);

    FHaulBook book = MakeHaulBook();
    book.LoadBulk(0, "flint_bulk", "loader");
    REQUIRE(book.Interact(0, "relay3").Ok); // unlocks the core contract

    REQUIRE(book.Interact(0, "stranded").Ok);
    CHECK(book.HasFragile(0));
    CHECK(book.FragileIntegrity(0) == Catch::Approx(100.0f));

    FHaulResult hit = book.ApplyShock(0, 30.0f);
    CHECK(hit.Ok);
    CHECK(book.FragileIntegrity(0) == Catch::Approx(70.0f));
    CHECK(book.HasFragile(0));

    hit = book.ApplyShock(0, 80.0f);
    CHECK(hit.Ok);
    CHECK_FALSE(hit.Message.empty());
    CHECK_FALSE(book.HasFragile(0));
    CHECK(book.FragileIntegrity(0) == Catch::Approx(100.0f));
    const FCargoInstance& core = book.Instances()[4];
    CHECK(core.Where == ECargoLocation::Depot);
    CHECK(core.Integrity == Catch::Approx(100.0f));

    // Shocks on a truck without fragile cargo do nothing.
    CHECK_FALSE(book.ApplyShock(3, 50.0f).Ok);
}

TEST_CASE("FHaulBook rejects contracts that reference unknown cargo, sites or prerequisites", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book;
    std::string error;
    CHECK_FALSE(book.LoadJson(R"({"cargo":[{"id":"a"}],"sites":[{"id":"s"}],
        "contracts":[{"id":"c","tasks":[{"cargo":"b","from":"s","to":"s"}]}]})", &error));
    CHECK(error.find("unknown cargo") != std::string::npos);
    CHECK_FALSE(book.LoadJson(R"({"cargo":[{"id":"a"}],"sites":[{"id":"s"}],
        "contracts":[{"id":"c","requires":["x"],"tasks":[{"cargo":"a","from":"s","to":"s"}]}]})", &error));
    CHECK(error.find("unknown contract") != std::string::npos);
    CHECK_FALSE(book.LoadJson("{ not json", &error));
}

TEST_CASE("FSceneMotion spin, swing and slide are periodic pure functions of time", "[Unit][NextWandering]")
{
    using NextWandering::EMotionKind;
    using NextWandering::FMotionSpec;
    using NextWandering::FSceneMotion;

    // SCAD local axes map to engine axes (x, z, -y).
    CHECK(FSceneMotion::ScadAxis("x") == glm::vec3(1.0f, 0.0f, 0.0f));
    CHECK(FSceneMotion::ScadAxis("y") == glm::vec3(0.0f, 0.0f, -1.0f));
    CHECK(FSceneMotion::ScadAxis("z") == glm::vec3(0.0f, 1.0f, 0.0f));
    CHECK(FSceneMotion::ScadAxis("") == glm::vec3(0.0f, 1.0f, 0.0f));

    // The station wheel is phased so its spokes sit at 90 deg when the camera threads them at 45 s.
    FMotionSpec spin{EMotionKind::Spin, glm::vec3(0.0f, 1.0f, 0.0f), 5.0f, 0.0f, 90.0f - 45.0f * 5.0f};
    CHECK(FSceneMotion::SpinAngleDeg(spin, 45.0f) == Catch::Approx(90.0f).margin(1.0e-3));
    CHECK(FSceneMotion::SpinAngleDeg(spin, 46.0f) == Catch::Approx(95.0f).margin(1.0e-3));
    const float wrapped = FSceneMotion::SpinAngleDeg(spin, 3600.0f);
    CHECK(wrapped >= 0.0f);
    CHECK(wrapped < 360.0f);

    FMotionSpec swing{EMotionKind::Swing, glm::vec3(0.0f, 1.0f, 0.0f), 6.0f, 20.0f, 0.0f};
    CHECK(FSceneMotion::SpinAngleDeg(swing, 0.0f) == Catch::Approx(0.0f).margin(1.0e-4));
    CHECK(FSceneMotion::SpinAngleDeg(swing, 5.0f) == Catch::Approx(6.0f).margin(1.0e-3));
    CHECK(FSceneMotion::SpinAngleDeg(swing, 15.0f) == Catch::Approx(-6.0f).margin(1.0e-3));
    CHECK(FSceneMotion::SpinAngleDeg(swing, 25.0f) == Catch::Approx(6.0f).margin(1.0e-3));

    // A belt's ore pattern repeats every `Period` metres, so the wrapped offset reads as endless flow.
    FMotionSpec slide{EMotionKind::Slide, glm::vec3(1.0f, 0.0f, 0.0f), 3.0f, 2.5f, 0.0f};
    CHECK(FSceneMotion::SlideOffset(slide, 0.5f) == Catch::Approx(1.5f));
    CHECK(FSceneMotion::SlideOffset(slide, 1.0f) == Catch::Approx(0.5f));
    CHECK(FSceneMotion::SlideOffset(spin, 1.0f) == 0.0f);
}

TEST_CASE("FSceneMotion samples closed routes with the vehicle heading along the path", "[Unit][NextWandering]")
{
    using NextWandering::FRoute;
    using NextWandering::FSceneMotion;

    // 40 x 20 m loop on flat ground (engine space), counter-clockwise seen from above.
    FRoute route;
    route.Build({glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(40.0f, 0.0f, 0.0f), glm::vec3(40.0f, 0.0f, -20.0f),
                 glm::vec3(0.0f, 0.0f, -20.0f)});
    REQUIRE(route.Length == Catch::Approx(120.0f));
    CHECK(route.PointAt(10.0f).x == Catch::Approx(10.0f));
    CHECK(route.PointAt(130.0f).x == Catch::Approx(10.0f));     // wraps
    CHECK(route.PointAt(-10.0f).z == Catch::Approx(-10.0f));    // wraps backwards onto the last leg
    CHECK(route.PointAt(50.0f).z == Catch::Approx(-10.0f));

    // Mid first leg: centred on the path, local +X along +X, up stays up.
    const NextWandering::FRoutePose pose = FSceneMotion::SampleRoute(route, 20.0f, 8.0f);
    CHECK(pose.Position.x == Catch::Approx(20.0f));
    CHECK(pose.Position.z == Catch::Approx(0.0f).margin(1.0e-4));
    const glm::vec3 fwd = pose.Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 up = pose.Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
    CHECK(fwd.x == Catch::Approx(1.0f).margin(1.0e-4));
    CHECK(up.y == Catch::Approx(1.0f).margin(1.0e-4));

    // Rounding the corner the axles straddle it: heading is diagonal and the body cuts inside.
    const NextWandering::FRoutePose corner = FSceneMotion::SampleRoute(route, 40.0f, 8.0f);
    const glm::vec3 cornerFwd = corner.Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    CHECK(cornerFwd.x == Catch::Approx(std::sqrt(0.5f)).margin(1.0e-3));
    CHECK(cornerFwd.z == Catch::Approx(-std::sqrt(0.5f)).margin(1.0e-3));
    CHECK(corner.Position.x < 40.0f);

    // Climbing a ramp pitches the nose up.
    FRoute ramp;
    ramp.Build({glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(50.0f, 5.0f, 0.0f), glm::vec3(50.0f, 5.0f, -30.0f)});
    const glm::vec3 rampFwd = FSceneMotion::SampleRoute(ramp, 20.0f, 8.0f).Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    CHECK(rampFwd.y == Catch::Approx(0.0995f).margin(1.0e-3));
}

namespace
{
    // Samples one clip into bind-relative offsets, the way the animators do.
    NextGameplay::FRigPose SampleSuitClip(const Assets::FRigAsset& asset, const Assets::FRigClip& clip, float time)
    {
        NextGameplay::FRigPose pose;
        pose.Reset(asset.bones.size());
        for (const Assets::FRigChannel& channel : clip.channels)
        {
            NextGameplay::FRigBonePose& bone = pose.bones[channel.bone];
            if (!channel.position.Keys.empty())
            {
                bone.t = channel.position.Sample(time);
            }
            if (!channel.rotation.Keys.empty())
            {
                bone.r = glm::normalize(channel.rotation.Sample(time));
            }
            if (!channel.scale.Keys.empty())
            {
                bone.s = channel.scale.Sample(time);
            }
        }
        return pose;
    }

    // Lowest corner of the boot sole in rig space (engine Y up, ground at 0, toe toward +Z).
    float SuitSoleHeight(const std::vector<glm::mat4>& transforms, int32_t foot)
    {
        constexpr float halfWidth = 0.09f;
        constexpr float toe = 0.235f;
        constexpr float heel = 0.09f;
        float lowest = 1.0e9f;
        for (const glm::vec3& corner : {glm::vec3(halfWidth, 0.0f, toe), glm::vec3(-halfWidth, 0.0f, toe),
                                        glm::vec3(halfWidth, 0.0f, -heel), glm::vec3(-halfWidth, 0.0f, -heel)})
        {
            lowest = std::min(lowest, glm::vec3(transforms[foot] * glm::vec4(corner, 1.0f)).y);
        }
        return lowest;
    }
}

TEST_CASE("NextWandering palms face inward and gaze tracks the camera forward axis", "[Unit][NextWandering][ScadRig]")
{
    Assets::FRigAsset asset;
    std::string error;
    REQUIRE(Assets::FScadRigLoader::LoadRig("assets/scad/characters/we_suit.scad", Assets::ScadRigLoadOptions{},
                                           asset, error));
    NextWandering::FSuitDynamics dynamics;
    REQUIRE(dynamics.Bind(asset));
    const int left = asset.FindBone("bone_hand_l");
    const int right = asset.FindBone("bone_hand_r");
    REQUIRE(std::min(left, right) >= 0);
    const glm::vec3 forward(0, 0, 1);
    for (const auto& clip : asset.clips)
    {
        CAPTURE(clip.name);
        float inward = 1.0f;
        for (int i = 0; i <= 32; ++i)
        {
            const auto pose = SampleSuitClip(asset, clip, clip.duration * i / 32);
            // Palm normal in the forearm frame, before shoulder and elbow swing.
            inward = std::min({inward, -(pose.bones[left].r * forward).x, (pose.bones[right].r * forward).x});
        }
        CHECK(inward > 0.95f);
    }

    NextGameplay::FRigPose pose;
    std::vector<glm::mat4> transforms;
    const auto look = [&](const glm::vec3& direction, int frames)
    {
        for (int i = 0; i < frames; ++i)
        {
            pose.Reset(asset.bones.size());
            NextGameplay::ComputeRigComponentTransforms(asset, pose, transforms);
            dynamics.LookAt(asset, pose, transforms, 1.0f / 60, direction, 1.0f);
            dynamics.Update(asset, pose, transforms, 1.0f / 60, 0.0f, glm::vec3(0));
        }
    };
    const auto facing = [&](const char* name)
    {
        return NextGameplay::RigBoneRotation(transforms, asset.FindBone(name)) * forward;
    };
    look({1, 0, 1}, 1);
    CHECK(facing("bone_head").x < 0.07f);
    look({1, 0, 1}, 90);
    CHECK(glm::dot(facing("bone_head"), glm::normalize(glm::vec3(1, 0, 1))) > 0.999f);
    CHECK(facing("bone_helmet").x > facing("bone_yoke").x);
    CHECK(facing("bone_yoke").x > 0.1f);
    look({-1, -2, 0}, 90);
    const glm::vec3 side = facing("bone_head");
    CHECK(std::atan2(side.x, side.z) == Catch::Approx(glm::radians(-65.0f)).margin(0.005f));
    CHECK(side.y == Catch::Approx(-std::sin(glm::radians(22.0f))).margin(0.005f));
    look({0, 0, -1}, 90);
    CHECK(facing("bone_head").z > 0.999f);
    CHECK(facing("bone_helmet").z > 0.999f);
}

TEST_CASE("NextWandering cab access clears each sill and returns to ground", "[Unit][NextWandering][ScadRig]")
{
    Assets::FRigAsset asset;
    std::string error;
    REQUIRE(Assets::FScadRigLoader::LoadRig("assets/scad/characters/we_suit.scad", Assets::ScadRigLoadOptions{},
                                           asset, error));
    const int left = asset.FindBone("bone_foot_l");
    const int right = asset.FindBone("bone_foot_r");
    REQUIRE(std::min(left, right) >= 0);
    std::vector<glm::mat4> transforms;
    const std::array<std::pair<const char*, float>, 3> cabs = {{{"", 1.97f}, {"_light", 1.72f}, {"_scout", 0.96f}}};
    for (const auto& [suffix, sill] : cabs)
    {
        for (const bool boarding : {true, false})
        {
            const std::string name = std::string(boarding ? "board" : "exit") + suffix;
            CAPTURE(name);
            const auto* clip = asset.FindClip(name);
            REQUIRE(clip != nullptr);
            CHECK_FALSE(clip->loop);
            CHECK(clip->duration > 1.5f);
            for (const bool end : {false, true})
            {
                const float height = end == boarding ? sill : 0.0f;
                const auto pose = SampleSuitClip(asset, *clip, end ? clip->duration : 0.0f);
                NextGameplay::ComputeRigComponentTransforms(asset, pose, transforms);
                CHECK(std::abs(SuitSoleHeight(transforms, left) - height) < 0.02f);
                CHECK(std::abs(SuitSoleHeight(transforms, right) - height) < 0.02f);
            }
        }
    }
}

TEST_CASE("NextWandering gloves counter the boots on the same stride", "[Unit][NextWandering][ScadRig]")
{
    Assets::FRigAsset asset;
    std::string error;
    REQUIRE(Assets::FScadRigLoader::LoadRig("assets/scad/characters/we_suit.scad", Assets::ScadRigLoadOptions{},
                                           asset, error));
    const int handL = asset.FindBone("bone_hand_l");
    const int handR = asset.FindBone("bone_hand_r");
    const int footL = asset.FindBone("bone_foot_l");
    const int footR = asset.FindBone("bone_foot_r");
    REQUIRE(std::min({handL, handR, footL, footR}) >= 0);

    // Compare opposing pairs in component space. Pair differences cancel
    // common translation and the twice-per-stride vertical loading motion.
    constexpr int samples = 128;
    std::vector<glm::mat4> transforms;
    for (const char* gait : {"walk", "run", "sprint"})
    {
        for (const char* direction : {"_f", "_b", "_l", "_r"})
        {
            const std::string name = std::string(gait) + direction;
            CAPTURE(name);
            const auto* clip = asset.FindClip(name);
            REQUIRE(clip != nullptr);
            const bool lateral = direction[1] == 'l' || direction[1] == 'r';
            const float sign = direction[1] == 'r' ? -1.0f : 1.0f;
            std::array<float, samples> hands{}, feet{};
            float handMean = 0, footMean = 0;
            for (int i = 0; i < samples; ++i)
            {
                auto pose = SampleSuitClip(asset, *clip, clip->duration * i / samples);
                NextGameplay::ComputeRigComponentTransforms(asset, pose, transforms);
                hands[i] = transforms[handR][3].z - transforms[handL][3].z;
                const auto stride = transforms[footL][3] - transforms[footR][3];
                feet[i] = lateral ? sign * stride.x : stride.z;
                handMean += hands[i] / samples;
                footMean += feet[i] / samples;
            }
            float hh = 0, ff = 0, hf = 0;
            int crossings = 0;
            for (int i = 0; i < samples; ++i)
            {
                const float h = hands[i] - handMean;
                const float f = feet[i] - footMean;
                hh += h * h;
                ff += f * f;
                hf += h * f;
                crossings += (h > 0) != (hands[(i + 1) % samples] > handMean);
            }
            const float correlation = hf / std::sqrt(std::max(hh * ff, 1.0e-8f));
            CHECK(crossings == 2);
            CHECK(correlation > 0.98f);
            for (float polarity : {-1.0f, 1.0f})
            {
                const auto less = [polarity](float a, float b) { return polarity * a < polarity * b; };
                const auto h = std::max_element(hands.begin(), hands.end(), less) - hands.begin();
                const auto f = std::max_element(feet.begin(), feet.end(), less) - feet.begin();
                const int offset = static_cast<int>(std::abs(h - f));
                CHECK(std::min(offset, samples - offset) <= samples / 32);
            }
        }
    }
}

TEST_CASE("NextWandering suit spine and equipment follow the harness", "[Unit][NextWandering][ScadRig]")
{
    Assets::FRigAsset asset;
    std::string error;
    REQUIRE(Assets::FScadRigLoader::LoadRig("assets/scad/characters/we_suit.scad", Assets::ScadRigLoadOptions{},
                                           asset, error));
    NextWandering::FSuitDynamics dynamics;
    REQUIRE(dynamics.Bind(asset));
    const int lumbar = asset.FindBone("bone_torso");
    const int chest = asset.FindBone("bone_chest");
    const int yoke = asset.FindBone("bone_yoke");
    const int pack = asset.FindBone("bone_pack");
    const int foot = asset.FindBone("bone_foot_l");
    REQUIRE(foot >= 0);
    CHECK(asset.bones[chest].parent == lumbar);
    CHECK(asset.bones[yoke].parent == chest);
    CHECK(asset.bones[pack].parent == chest);

    NextGameplay::FRigPose rest;
    rest.Reset(asset.bones.size());
    std::vector<glm::mat4> bind, transforms;
    NextGameplay::ComputeRigComponentTransforms(asset, rest, bind);
    float referencePeak = 0.0f;
    for (int fps : {30, 60, 120})
    {
        CAPTURE(fps);
        dynamics.Reset();
        float peak = 0.0f;
        float gap = 0.0f;
        const float dt = 1.0f / fps;
        const glm::quat bend = glm::angleAxis(0.24f, glm::vec3(1, 0, 0));
        for (int i = 0; i <= 2 * fps; ++i)
        {
            auto pose = rest;
            pose.bones[lumbar].r = bend;
            NextGameplay::ComputeRigComponentTransforms(asset, pose, transforms);
            const float t = i * dt;
            const glm::vec3 velocity(0, t < 0.2f ? -3.0f : 0.0f, 0);
            dynamics.Update(asset, pose, transforms, dt, std::min(t, 0.45f), velocity);
            const float travel = glm::length(pose.bones[pack].t);
            peak = std::max(peak, travel);
            if (i == 0 || i == 2 * fps)
            {
                CHECK(travel < 0.0001f);
                CHECK(glm::angle(pose.bones[pack].r) < 0.001f);
                CHECK(glm::angle(pose.bones[lumbar].r) > 0.01f);
                CHECK(glm::angle(pose.bones[chest].r) > 0.01f);
                CHECK(glm::angle(pose.bones[yoke].r) > 0.01f);
                CHECK(glm::abs(glm::dot(NextGameplay::RigBoneRotation(transforms, yoke), bend)) > 0.99999f);
                CHECK(glm::length(transforms[foot][3] - bind[foot][3]) < 0.00001f);
            }
            for (const char* suffix : {"l", "r", "neck"})
            {
                const int hose = asset.FindBone(std::string("bone_hose_") + suffix);
                const int socket = asset.FindBone(std::string("bone_socket_") + suffix);
                const glm::vec4 end = transforms[hose] * glm::inverse(bind[hose]) * bind[socket][3];
                gap = std::max(gap, glm::length(end - transforms[socket][3]));
            }
        }
        CHECK(peak > 0.003f);
        CHECK(peak < 0.025f);
        if (fps == 30)
        {
            referencePeak = peak;
        }
        CHECK(std::abs(peak - referencePeak) < 0.0015f);
        CHECK(gap < 0.00001f);
    }
}

TEST_CASE("NextWandering surface suit rig plants every gait and wears a glass helmet",
          "[Unit][NextWandering][ScadRig]")
{
    Assets::FRigAsset asset;
    std::string error;
    std::vector<std::string> warnings;
    REQUIRE(Assets::FScadRigLoader::LoadRig("assets/scad/characters/we_suit.scad", Assets::ScadRigLoadOptions{},
                                                  asset, error, &warnings));
    for (const std::string& warning : warnings)
    {
        UNSCOPED_INFO("warning: " << warning);
    }
    CHECK(warnings.empty());

    REQUIRE(asset.bones.size() == 26);
    for (const char* bone : {"bone_root", "bone_pelvis", "bone_torso", "bone_head", "bone_upperarm_l", "bone_forearm_l",
                             "bone_hand_l", "bone_upperarm_r", "bone_forearm_r", "bone_hand_r", "bone_thigh_l",
                             "bone_calf_l", "bone_foot_l", "bone_thigh_r", "bone_calf_r", "bone_foot_r"})
    {
        CHECK(asset.FindBone(bone) >= 0);
    }
    for (const char* clip : {"idle", "jump_up", "jump_air_loop", "jump_down"})
    {
        CHECK(asset.FindClip(clip) != nullptr);
    }
    CHECK(asset.FindClip("idle")->loop);
    CHECK(asset.FindClip("jump_air_loop")->loop);
    CHECK_FALSE(asset.FindClip("jump_down")->loop);

    // Every gait direction plants both boots for most of its stance and never sinks a sole.
    const int32_t footL = asset.FindBone("bone_foot_l");
    const int32_t footR = asset.FindBone("bone_foot_r");
    std::vector<glm::mat4> transforms;
    const std::vector<std::pair<std::string, float>> gaits = {{"walk", 0.64f}, {"run", 0.40f}, {"sprint", 0.30f}};
    for (const auto& [prefix, duty] : gaits)
    {
        for (const char* direction : {"_f", "_b", "_l", "_r"})
        {
            const std::string name = prefix + direction;
            const Assets::FRigClip* clip = asset.FindClip(name);
            REQUIRE(clip != nullptr);
            CHECK(clip->loop);
            constexpr int samples = 64;
            float lowest = 1.0e9f;
            int plantedL = 0;
            int plantedR = 0;
            for (int i = 0; i < samples; ++i)
            {
                const NextGameplay::FRigPose pose =
                    SampleSuitClip(asset, *clip, clip->duration * static_cast<float>(i) / samples);
                NextGameplay::ComputeRigComponentTransforms(asset, pose, transforms);
                const float soleL = SuitSoleHeight(transforms, footL);
                const float soleR = SuitSoleHeight(transforms, footR);
                lowest = std::min({lowest, soleL, soleR});
                plantedL += soleL < 0.02f ? 1 : 0;
                plantedR += soleR < 0.02f ? 1 : 0;
            }
            INFO(name << ": lowest sole " << lowest << ", planted L " << plantedL << " R " << plantedR);
            CHECK(lowest > -0.02f);
            CHECK(lowest < 0.02f);
            CHECK(plantedL >= static_cast<int>(samples * duty * 0.7f));
            CHECK(plantedR >= static_cast<int>(samples * duty * 0.7f));
        }
    }
    // Standing and landing keep both boots on the ground, not in it.
    for (const char* name : {"idle", "jump_down"})
    {
        const Assets::FRigClip* clip = asset.FindClip(name);
        REQUIRE(clip != nullptr);
        for (const float t : {0.0f, clip->duration * 0.5f, clip->duration})
        {
            NextGameplay::ComputeRigComponentTransforms(asset, SampleSuitClip(asset, *clip, t), transforms);
            INFO(name << " at " << t);
            CHECK(SuitSoleHeight(transforms, footL) > -0.02f);
            CHECK(SuitSoleHeight(transforms, footR) > -0.02f);
        }
    }

    // The visor turns with the outer helmet.
    const int32_t helmet = asset.FindBone("bone_helmet");
    REQUIRE(helmet >= 0);
    CHECK(asset.bones[helmet].parent == asset.FindBone("bone_yoke"));
    int glassSections = 0;
    int tintableSections = 0;
    std::vector<Assets::FMaterial> materials;
    for (const Assets::FRigPart& part : asset.parts)
    {
        for (size_t section = 0; section < part.sectionColors.size(); ++section)
        {
            tintableSections += part.sectionTintable[section] ? 1 : 0;
            if (part.sectionColors[section].a < 0.99f)
            {
                CHECK(part.bone == helmet);
                CHECK_FALSE(part.castShadows);
                const uint32_t index = Assets::SceneBuilder::AddRigSectionMaterial(materials, part, section);
                CHECK(materials[index].gpuMaterial_.MaterialModel == Assets::Material::Enum::Dielectric);
                ++glassSections;
            }
        }
    }
    CHECK(glassSections == 1);
    CHECK(tintableSections >= 10);

    size_t triangles = 0;
    for (const Assets::Model& model : asset.partModels)
    {
        triangles += model.NumberOfIndices() / 3;
    }
    INFO("suit triangles: " << triangles);
    CHECK(triangles < 14000);
}

TEST_CASE("Truck mix follows wheel contact, slip and engine state", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    using Mix = FDriveMix;
    Mix parked(650, 0, 0, true, false, 0);
    parked.AddContact(ESurfaceType::PackedRoad, 0);
    CHECK(parked.Gain[Mix::Idle] > 0);
    CHECK(parked.Gain[Mix::Road] == 0);
    CHECK(parked.Gain[Mix::SkidRoad] == 0);
    parked.AddContact(ESurfaceType::BlackIce, -0.9f);
    CHECK(parked.Gain[Mix::SkidIce] > 0);
    CHECK(parked.Gain[Mix::Ice] == 0);

    Mix truck(2300, 1, 1, true, true, 18);
    CHECK(truck.Gain[Mix::High] > 0);
    CHECK(truck.Gain[Mix::Reel] > 0);
    CHECK(truck.Gain[Mix::Road] == 0);
    truck.AddContact(ESurfaceType::PackedRoad, 0);
    truck.AddContact(ESurfaceType::BlackIce, 0);
    truck.AddContact(ESurfaceType::ShallowSnow, 0);
    truck.AddContact(ESurfaceType::DeepSnow, 0);
    CHECK(truck.Gain[Mix::Road] > 0);
    CHECK(truck.Gain[Mix::Ice] > 0);
    CHECK(truck.Gain[Mix::Snow] > 0);
    CHECK(truck.Gain[Mix::Deep] > truck.Gain[Mix::Snow]);
    const float first = truck.Gain[Mix::Deep];
    truck.AddContact(ESurfaceType::DeepSnow, 0);
    CHECK(truck.Gain[Mix::Deep] == 2 * first);
    Mix coast(1500, 1, 1, false, false, 12);
    CHECK(coast.Gain[Mix::Idle] + coast.Gain[Mix::Pull] + coast.Gain[Mix::High] == 0);
}

TEST_CASE("Truck equipment has surface tradeoffs and survives fleet reordering", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    const FTruckSetup stock{}, snow{true, ETire::Snow}, ice{false, ETire::Studded};
    const auto base = FTransporterVehicle::BuildVehicleSettings({}, {1, 0, 0, 0}, {});
    const auto heavy = FTransporterVehicle::BuildVehicleSettings({}, {1, 0, 0, 0}, {}, snow);
    CHECK(heavy.engine.maxTorque > base.engine.maxTorque);
    CHECK(heavy.engine.normalizedTorque.back().y * heavy.engine.maxTorque <
          base.engine.normalizedTorque.back().y * base.engine.maxTorque);
    CHECK(snow.FuelScale(0) == stock.FuelScale(0));
    CHECK(snow.FuelScale(1) > stock.FuelScale(1));
    for (auto surface : {ESurfaceType::PackedRoad, ESurfaceType::DeepSnow, ESurfaceType::BlackIce, ESurfaceType::ShallowSnow})
    {
        CHECK(stock.Contact(surface).LongitudinalFriction == FSurfaceQuery::ParamsFor(surface).LongitudinalFriction);
        CHECK((snow.Grip(surface) > 1) == (surface == ESurfaceType::DeepSnow || surface == ESurfaceType::ShallowSnow));
        CHECK((ice.Grip(surface) > 1) == (surface == ESurfaceType::BlackIce));
    }
    CHECK(snow.Contact(ESurfaceType::DeepSnow).ViscousDragPerWheel < stock.Contact(ESurfaceType::DeepSnow).ViscousDragPerWheel);
    auto book = MakeHaulBook();
    book.EnableBedSwap();
    REQUIRE(book.FitSetup(0, false, snow));
    REQUIRE(book.FitSetup(1, true, ice));
    book.LoadBulk(0, "flint_bulk", "loader");
    CHECK_FALSE(book.FitSetup(0, true, ice));
    auto state = book.Snapshot({"lead", "spare"});
    REQUIRE(book.Restore(state, {"spare", "lead"}));
    CHECK(book.Setup(1).Heavy);
    CHECK(book.Setup(1).Tire == ETire::Snow);
    CHECK(book.Flatbed(0));
    CHECK(book.Setup(0).Tire == ETire::Studded);
    state["setups"]["lead"]["tires"] = "invalid";
    CHECK_FALSE(book.Restore(state, {"lead", "spare"}));
    CHECK(book.Setup(1).Heavy);
    state.erase("setups");
    REQUIRE(book.Restore(state, {"lead", "spare"}));
    CHECK_FALSE(book.Setup(1).Heavy);
    CHECK(book.Setup(1).Tire == ETire::Road);
    CHECK(book.Flatbed(1));
}

TEST_CASE("Bare rails reject cargo and retain accessories by vehicle ID", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    auto book = MakeHaulBook();
    book.EnableBedSwap();
    FTruckSetup bare;
    bare.Bare = bare.Lamps = bare.Guard = bare.Rack = true;
    CHECK_FALSE(book.FitSetup(0, true, bare));
    REQUIRE(book.FitSetup(0, false, bare));
    CHECK(book.BayCapacity(0) == 0);
    book.LoadBulk(0, "flint_bulk", "loader");
    CHECK(book.Bay(0).empty());
    CHECK_FALSE(book.Interact(0, "loader").Ok);
    const auto saved = book.Snapshot({"lead", "spare"});
    REQUIRE(book.Restore(saved, {"spare", "lead"}));
    CHECK_FALSE(book.Setup(0).Bare);
    const auto parts = book.Setup(1);
    CHECK((parts.Bare && parts.Lamps && parts.Guard && parts.Rack));
    REQUIRE(book.FitBed(1, false));
    CHECK(book.BayCapacity(1) == 2);
    CHECK(book.Setup(1).Rack);
}

TEST_CASE("Work beds retain cargo identity across fitting, partial deliveries and migration", "[Unit][NextWandering]")
{
    const std::vector<std::string> ids{"lead", "spare"};
    auto book = MakeHaulBook();
    book.EnableBedSwap();
    auto restored = book;
    const int bridge = book.FindContract("bridge");

    SECTION("Trailer bears its own mass and the first beam loads the front of the deck")
    {
        book.EnableSemi(2);
        book.SetTracked(bridge);
        REQUIRE(book.FitSetup(0, false, {}, true));
        REQUIRE(book.Couple(0, 1));
        REQUIRE(book.Interact(0, "warehouse").Ok);
        const auto first = book.Payload(book.Semi(1));
        CHECK(first.Kg == 3250.f);
        CHECK(book.Payload(0).Kg == 0.f);
        REQUIRE(book.Interact(0, "warehouse").Ok);
        const auto both = book.Payload(book.Semi(1));
        CHECK(both.Kg == 6500.f);
        CHECK(both.X < first.X);
        CHECK(both.Center(5000.f, {}).y > first.Center(5000.f, {}).y);
        REQUIRE(book.Uncouple(0));
        CHECK(book.Payload(book.Semi(1)).Kg == both.Kg);
        CHECK(book.Payload(0).Kg == 0.f);
    }
    SECTION("All five individual prop IDs survive the four-slot legacy format")
    {
        auto data = nlohmann::json::parse(kHaulJson);
        data["contracts"][1]["tasks"][0]["count"] = 5;
        std::string error;
        REQUIRE(book.LoadJson(data.dump(), &error));
        book.EnableBedSwap();
        book.EnableSemi(2);
        for (int i = 0; i < 5; ++i) book.AddCargoInstance("cable", "warehouse", i);
        restored = book;
        book.SetTracked(book.FindContract("power"));
        REQUIRE(book.FitSetup(0, false, {}, true));
        REQUIRE(book.Couple(0, 1));
        for (int i = 0; i < 5; ++i) REQUIRE(book.Interact(0, "warehouse").Ok);
        REQUIRE(restored.Restore(book.Snapshot(ids), ids));
        CHECK(restored.BayUsedSlots(0) == 5);
        CHECK(restored.ReturnTruckCargo(0) == 5);
        CHECK(restored.DepotStock("warehouse", "cable") == 5);
    }
    SECTION("Trailers own cargo across tractor swaps, parking, recovery and restart")
    {
        book.EnableSemi(2);
        restored.EnableSemi(2);
        REQUIRE(book.FitSetup(0, false, {}, true));
        REQUIRE(book.FitSetup(1, false, {}, true));
        book.SetTracked(bridge);
        CHECK_FALSE(book.Interact(0, "warehouse").Ok);
        REQUIRE(book.Couple(0, 1));
        CHECK_FALSE(book.Couple(0, 0));
        CHECK_FALSE(book.Couple(1, 1));
        CHECK_FALSE(book.FitBed(0, false));
        CHECK_FALSE(book.Interact(0, "loader").Ok);
        for (int i = 0; i < 3; ++i) REQUIRE(book.Interact(0, "warehouse").Ok);
        CHECK(book.BayUsedSlots(0) == 5);
        REQUIRE(book.Uncouple(0));
        CHECK(book.Bay(0).empty());
        CHECK(book.Destination(1).Carrier == 3);
        REQUIRE(restored.Restore(book.Snapshot(ids), ids));
        REQUIRE(restored.Couple(1, 1));
        REQUIRE(restored.Couple(0, 0));
        CHECK(restored.BayCapacity(0) == 4);
        CHECK(restored.BayUsedSlots(1) == 5);
        auto snapshot = restored.Snapshot(ids);
        REQUIRE(book.Restore(snapshot, {"spare", "lead"}));
        CHECK(book.BayUsedSlots(0) == 5);
        REQUIRE(book.Interact(0, "bridge").Ok);
        CHECK(book.BayUsedSlots(0) == 1);
        CHECK(book.ReturnTruckCargo(0) == 1);
        CHECK(book.DepotStock("warehouse", "cable") == 1);
        CHECK(book.IsDone("bridge"));
        snapshot["semiTow"] = {"lead", "lead"};
        CHECK_FALSE(book.Restore(snapshot, ids));
        CHECK(book.IsDone("bridge"));
    }
    SECTION("Two trips, including a restart with one girder delivered")
    {
        book.SetTracked(bridge);
        REQUIRE(book.Interact(0, "warehouse").Ok);
        CHECK(book.BayUsedSlots(0) == 2);
        CHECK(book.BayLoadFactor(0) == 0.5f);
        CHECK_FALSE(book.FitBed(0, true));
        CHECK_FALSE(book.Interact(0, "warehouse").Ok);
        CHECK(book.DepotStock("warehouse", "girder") == 1);
        REQUIRE(book.Interact(0, "bridge").Ok);
        REQUIRE(restored.Restore(book.Snapshot(ids), ids));
        CHECK(restored.Delivered(bridge, 0) == 1);
        CHECK_FALSE(restored.IsDone("bridge"));
        CHECK(restored.Destination(0).Site == "warehouse");
        REQUIRE(restored.FitBed(0, true));
        REQUIRE(restored.Interact(0, "warehouse").Ok);
        REQUIRE(restored.Interact(0, "bridge").Ok);
        CHECK(restored.IsDone("bridge"));
    }
    SECTION("Flatbed refuses bulk and travels with the vehicle")
    {
        REQUIRE(book.FitBed(0, true));
        CHECK_FALSE(book.Interact(0, "loader").Ok);
        CHECK(book.Destination(0).NeedsFrame);
        REQUIRE(book.Interact(1, "loader").Ok);
        CHECK(book.BayUsedSlots(1) == 2);
        CHECK(book.BayLoadFactor(1) == 1);
        auto save = book.Snapshot(ids);
        REQUIRE(restored.Restore(save, {"spare", "lead"}));
        CHECK(restored.Flatbed(1));
        CHECK_FALSE(restored.Flatbed(0));
        save["beds"]["spare"] = "flat";
        CHECK_FALSE(restored.Restore(save, ids));
        save["beds"]["spare"] = "unknown";
        CHECK_FALSE(restored.Restore(save, ids));
        REQUIRE(book.Interact(1, "relay3").Ok);
        REQUIRE(book.Interact(0, "stranded").Ok);
        REQUIRE(book.ApplyShock(0, 20).Ok);
        CHECK(book.FragileIntegrity(0) == 75);
    }
    SECTION("Legacy full bed survives another save until empty")
    {
        auto old = MakeHaulBook();
        old.SetTracked(bridge);
        REQUIRE(old.Interact(0, "warehouse").Ok);
        REQUIRE(old.Interact(0, "warehouse").Ok);
        old.LoadBulk(1, "flint_bulk", "loader");
        REQUIRE(book.Restore(old.Snapshot(ids), ids));
        REQUIRE(restored.Restore(book.Snapshot(ids), ids));
        CHECK(restored.BayUsedSlots(1) == 2);
        CHECK(restored.BayUsedSlots(0) == 4);
        CHECK(restored.LegacyLoad(0));
        CHECK_FALSE(restored.FitBed(0, true));
        CHECK_FALSE(restored.Interact(0, "warehouse").Ok);
        REQUIRE(restored.ReturnAt(0, "warehouse").Ok);
        CHECK(restored.DepotStock("warehouse", "girder") == 2);
        REQUIRE(restored.Interact(0, "warehouse").Ok);
        CHECK(restored.BayCapacity(0) == 2);
        REQUIRE(book.Interact(0, "bridge").Ok);
        CHECK(book.IsDone("bridge"));
        CHECK(book.BayCapacity(0) == 2);
    }
}

TEST_CASE("Haul snapshot replaces initial stock and resolves physical cargo by identity", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    auto book = MakeHaulBook();
    book.LoadBulk(0, "flint_bulk", "loader");
    REQUIRE(book.Interact(0, "relay3").Ok);
    book.SetTracked(book.FindContract("bridge"));
    REQUIRE(book.Interact(0, "warehouse").Ok);
    REQUIRE(book.Interact(0, "bridge").Ok);
    REQUIRE(book.Interact(1, "warehouse").Ok);
    REQUIRE(book.Interact(2, "stranded").Ok);
    REQUIRE(book.ApplyShock(2, 31).Ok);
    const std::vector<std::string> ids{"lead", "second", "third"};
    auto state = book.Snapshot(ids);
    const auto original = state;
    auto restored = MakeHaulBook();
    restored.LoadBulk(0, "flint_bulk", "loader");
    const auto fresh = restored.Snapshot(ids);
    bool valid = false;
    auto targetIds = ids;
    SECTION("Truck order changes, next delivery uses the next drop slot")
    {
        REQUIRE(restored.Restore(state, {"lead", "third", "second"}));
        CHECK(restored.Bay(0).empty());
        CHECK(restored.FragileIntegrity(1) == 69);
        CHECK(restored.BayHas(2, "girder"));
        CHECK(restored.Delivered(restored.FindContract("bridge"), 0) == 1);
        CHECK(restored.Tracked() == restored.FindContract("bridge"));
        REQUIRE(restored.Interact(2, "bridge").Ok);
        CHECK(restored.IsDone("bridge"));
        CHECK(restored.Instances()[1].DropIndex == 1);
        CHECK(restored.DepotStock("warehouse", "girder") == 0);
        valid = true;
    }
    SECTION("Locked task has progress")
    {
        state["tasks"][0][1] = 0;
        state["tasks"][4][1] = 1;
        state["props"][4]["site"] = "relay3";
        state["props"][4]["truck"] = "";
        state["bays"]["third"] = nlohmann::json::array();
    }
    SECTION("Unknown truck") { state["bays"]["missing"] = nlohmann::json::array(); }
    SECTION("Duplicated truck") { targetIds[1] = "lead"; }
    SECTION("Duplicated prop") { state["props"].push_back(original["props"][0]); }
    SECTION("Lost prop") { state["props"].erase(0); }
    SECTION("Same cargo aboard twice") { state["bays"]["second"].push_back(original["bays"]["second"][0]); }
    SECTION("Overloaded") { state["bays"]["third"].push_back({"loader", "flint_bulk", -1}); }
    SECTION("Wrong bulk origin") { state["bays"]["lead"].push_back({"bridge", "flint_bulk", -1}); }
    SECTION("Cloned drop") { state["props"][0]["drop"] = 1; }
    SECTION("Damaged beyond limit") { state["props"][4]["integrity"] = -1; }
    SECTION("False delivery") { state["tasks"][3][1] = 2; }
    SECTION("Duplicate task") { state["tasks"][1] = original["tasks"][0]; }
    SECTION("Unknown target") { state["tracked"] = "missing"; }
    if (!valid)
    {
        CHECK_FALSE(restored.Restore(state, targetIds));
        CHECK(restored.Snapshot(ids) == fresh);
    }
}

TEST_CASE("Shift store protects incompatible saves and preserves separate work areas", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    using Status = FShiftStore::EStatus;
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / fmt::format("nw-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());
    REQUIRE(fs::create_directory(root));
    struct Cleanup
    {
        fs::path Dir;
        ~Cleanup() { std::error_code ec; fs::remove_all(Dir, ec); }
    } cleanup{root};
    const auto file = root / "shift.json";
    const auto backup = root / "shift.bak";
    FShiftStore store;
    store.Open(root);
    REQUIRE(store.Status == Status::Empty);
    const nlohmann::json north = {{"active", "north"}, {"book", {{"stranded_core", 1}}}, {"vehicles", {{"north", 133}}}};
    const nlohmann::json south = {{"active", "south"}, {"book", {{"stranded_core", 0}}}, {"vehicles", {{"south", 298}}}};
    REQUIRE(store.Commit("surface", north));
    REQUIRE(store.Commit("antarctic", south));
    store.Open(root);
    REQUIRE(store.Status == Status::Ready);
    CHECK(store.LastTake() == "antarctic");
    REQUIRE(store.Find("surface"));
    REQUIRE(store.Find("antarctic"));
    CHECK(*store.Find("surface") == north);
    CHECK(*store.Find("antarctic") == south);
    SECTION("Torn write falls back and keeps working backup")
    {
        std::ofstream(file) << "{";
        store.Open(root);
        REQUIRE(store.Status == Status::Backup);
        CHECK(store.LastTake() == "surface");
        REQUIRE(store.Commit("antarctic", south));
        store.Open(root);
        CHECK(store.Status == Status::Ready);
        CHECK(store.UseBackup());
        CHECK(store.LastTake() == "surface");
    }
    SECTION("Unverified edits cannot replace a committed area")
    {
        auto corrupted = nlohmann::json::parse(std::ifstream(file));
        corrupted["data"]["last"] = "surface";
        std::ofstream(file) << corrupted;
        store.Open(root);
        CHECK(store.Status == Status::Backup);
        CHECK(store.Find("antarctic") == nullptr);
    }
    SECTION("Neither file is usable")
    {
        std::ofstream(file) << "{";
        std::ofstream(backup) << "x";
        store.Open(root);
        CHECK(store.Status == Status::Invalid);
        CHECK_FALSE(store.Commit("surface", north));
        CHECK(fs::file_size(file) == 1);
        CHECK(fs::file_size(backup) == 1);
    }
    SECTION("Future version wins over old backup")
    {
        std::ofstream(file) << R"({"version":2})";
        store.Open(root);
        CHECK(store.Status == Status::Newer);
        CHECK_FALSE(store.Commit("surface", north));
        CHECK(nlohmann::json::parse(std::ifstream(file))["version"] == 2);
    }
    SECTION("Blocked temp write leaves previous checkpoint and can retry")
    {
        REQUIRE(fs::create_directory(root / "shift.tmp"));
        CHECK_FALSE(store.Commit("surface", north));
        CHECK(store.Status == Status::Failed);
        FShiftStore other;
        other.Open(root);
        CHECK(other.LastTake() == "antarctic");
        REQUIRE(fs::remove(root / "shift.tmp"));
        CHECK(store.Commit("surface", north));
    }
    SECTION("Reset clears saved files and allows a fresh session")
    {
        REQUIRE(fs::exists(file));
        REQUIRE(fs::exists(backup));
        REQUIRE(store.Reset());
        CHECK(store.Status == Status::Empty);
        CHECK(store.Find("surface") == nullptr);
        CHECK(store.Find("antarctic") == nullptr);
        CHECK_FALSE(fs::exists(file));
        CHECK_FALSE(fs::exists(backup));
        FShiftStore reopened;
        reopened.Open(root);
        CHECK(reopened.Status == Status::Empty);
        REQUIRE(store.Commit("surface", north));
        CHECK(store.Status == Status::Ready);
        CHECK(store.LastTake() == "surface");
    }
}

TEST_CASE("N-017 scout patrol recovers two disabled rigs and persists field support", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FHaulBook book;
    std::vector<uint8_t> bytes;
    Utilities::Package::FPackageFileSystem pakSys(Utilities::Package::EPM_OsFile);
    REQUIRE(pakSys.LoadFile("assets/configs/nextwandering/contracts.json", bytes));
    REQUIRE(book.LoadJson(std::string(bytes.begin(), bytes.end())));
    book.EnableBedSwap();
    book.EnableSemi(3);
    book.BeginExpedition(0, 1, 2);
    REQUIRE(book.BeginShift());
    const std::vector<std::string> ids{"scout_04", "light_06", "cn171_stranded"};
    auto reload = [&]()
    {
        auto copy = book;
        REQUIRE(copy.Restore(book.Snapshot(ids), ids));
        book = std::move(copy);
    };
    REQUIRE(book.RequiredCount() == 6);
    REQUIRE(book.Available(0));
    REQUIRE_FALSE(book.Available(1));
    REQUIRE_FALSE(book.Available(2));
    CHECK(book.Damage(1) == 100);
    CHECK_FALSE(book.FitSetup(0, false, {}, true));
    CHECK_FALSE(book.FitSetup(0, true, {}));
    CHECK_FALSE(book.Interact(1, "loader").Ok);
    for (int i = 0; i < 3; ++i)
    {
        const auto settings = FTransporterVehicle::BuildVehicleSettings({}, glm::quat(1,0,0,0), {}, book.Setup(i));
        REQUIRE(settings.wheels.size() == 4 + i * 2);
        CHECK(settings.wheels.front().steered);
        CHECK(settings.wheels.back().driven);
    }
    reload();
    CHECK(book.Destination(0).Site == "breakdown");
    REQUIRE(book.Interact(0, "breakdown").Ok);
    REQUIRE_FALSE(book.Available(1));
    REQUIRE(book.Interact(0, "garage").Ok);
    reload();
    REQUIRE(book.Interact(0, "breakdown").Ok);
    REQUIRE(book.Available(1));
    CHECK(book.Damage(1) == 0);
    CHECK(book.Destination(0).Carrier == 1);
    CHECK_FALSE(book.Interact(0, "loader").Ok);
    REQUIRE(book.Interact(1, "loader").Ok);
    REQUIRE(book.Interact(1, "relay3").Ok);
    CHECK_FALSE(book.Interact(1, "garage").Ok);
    FTruckSetup service{};
    service.Module = EModule::Repair;
    CHECK_FALSE(book.FitSetup(0, false, service));
    REQUIRE(book.FitSetup(1, false, service));
    REQUIRE(book.Interact(1, "garage").Ok);
    book.Hit(0, 52);
    CHECK(book.Supply(1, 0, 0) == 40);
    CHECK(book.Damage(0) == 12);
    CHECK(book.Supply(1, 2, 0) == 0);
    reload();
    CHECK(book.Stock(1) == 60);
    CHECK(book.Setup(1).Repair());
    CHECK(book.Interact(1, "stranded", true).Ok);
    CHECK_FALSE(book.Available(2));
    REQUIRE(book.Interact(1, "stranded").Ok);
    REQUIRE(book.Available(2));
    CHECK(book.Stock(1) == 0);
    CHECK(book.Damage(2) == 0);
    CHECK(book.Destination(1).Carrier == 2);
    CHECK(book.Tracked() == book.FindContract("west_bridge"));
    book.Restock(1);
    CHECK(book.Supply(1, 0, 0) == 12);
    service.Module = EModule::Tank;
    REQUIRE(book.FitSetup(2, false, service));
    CHECK(book.BayCapacity(2) == 0);
    CHECK(book.Supply(2, 1, 136) == 136);
    reload();
    CHECK(book.Stock(2) == 464);
    CHECK(book.Stock(1) == 88);
    CHECK(book.Damage(0) == 0);
    book.ResetProgress();
    CHECK(book.Damage(1) == 100);
    CHECK_FALSE(book.Available(2));
    CHECK(book.BayHas(0, "survey"));
    CHECK(book.LoadJson(std::string(bytes.begin(), bytes.end())));
    CHECK_FALSE(book.Expedition());
    CHECK(book.Setup(0).Wheels() == 8);
}

namespace
{
    NextWandering::FHaulBook LoadNorthBook()
    {
        NextWandering::FHaulBook book;
        std::vector<uint8_t> bytes;
        Utilities::Package::FPackageFileSystem pakSys(Utilities::Package::EPM_OsFile);
        REQUIRE(pakSys.LoadFile("assets/configs/nextwandering/contracts.json", bytes));
        std::string error;
        INFO(error);
        REQUIRE(book.LoadJson(std::string(bytes.begin(), bytes.end()), &error));
        return book;
    }
}

TEST_CASE("N-017 contracts tell one story and every cargo describes itself", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    auto book = LoadNorthBook();
    book.EnableBedSwap();
    book.BeginExpedition(0, 1, 2);
    REQUIRE(book.Expedition());
    REQUIRE(book.BeginShift());
    CHECK(book.RequiredCount() == 6);
    const FStoryDef& story = book.Story();
    CHECK_FALSE(story.Title.empty());
    REQUIRE(story.Prologue.size() >= 3);
    for (const FStoryShot& shot : story.Prologue)
    {
        CHECK_FALSE(shot.Lines.empty());
        CHECK(shot.Seconds >= 4.0f);
    }
    REQUIRE_FALSE(story.Finale.empty());
    REQUIRE_FALSE(story.Epilogue.empty());
    for (const FStoryLine& line : story.Finale)
    {
        CHECK((line.If.empty() || book.FindContract(line.If) >= 0));
    }
    std::set<std::string> handCargo;
    for (const FContractDef& c : book.Contracts())
    {
        INFO(c.Id);
        CHECK_FALSE(c.Chapter.empty());
        CHECK(c.Story.size() > 60);
        CHECK_FALSE(c.DoneRadio.empty());
        for (const FTaskDef& task : c.Tasks)
        {
            const FCargoTypeDef* cargo = book.CargoType(task.Cargo);
            REQUIRE(cargo);
            CHECK_FALSE(cargo->Desc.empty());
            if (cargo->Hand)
            {
                handCargo.insert(cargo->Id);
                CHECK(book.Site(task.To)->Foot);
            }
        }
    }
    CHECK(handCargo == std::set<std::string>{"parcel", "medkit", "lamp", "thermos"});
    const int door = book.FindContract("seventh_door");
    REQUIRE(door >= 0);
    CHECK(book.Contracts()[door].Requires == std::vector<std::string>{"recover_light"});
    CHECK(book.Contracts()[book.FindContract("bell_lamp")].Requires == std::vector<std::string>{"seventh_door"});
    CHECK(book.Contracts()[book.FindContract("oldtown_supply")].Requires == std::vector<std::string>{"recover_heavy"});
    CHECK(book.Contracts()[book.FindContract("first_flint")].Brief.find("LT-06") != std::string::npos);
    // The scout's roof box takes a parcel, never a pallet.
    book.ReturnTruckCargo(0);
    CHECK(book.Fits(0, *book.CargoType("parcel")));
    CHECK_FALSE(book.Fits(0, *book.CargoType("supply")));
}

TEST_CASE("Hand cargo rides to the old town and is walked to a door trucks cannot reach", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    auto book = LoadNorthBook();
    REQUIRE(book.BeginShift());
    const int parcelProp = book.AddCargoInstance("parcel", "garage", 0);
    const int medkitProp = book.AddCargoInstance("medkit", "garage", 0);
    book.AddCargoInstance("lamp", "warehouse", 0);
    const int door = book.FindContract("seventh_door");
    const int bell = book.FindContract("bell_lamp");
    REQUIRE(book.State(door) == EContractState::Active);
    REQUIRE(book.State(bell) == EContractState::Locked);
    // Untracked, the errand stays in the garage however much room the bay has.
    for (int i = 0; i < 8; ++i)
    {
        const FHaulResult other = book.Interact(0, "garage");
        if (!other.Ok || other.Action != EHaulAction::Load) break;
        CHECK_FALSE(book.CargoType(other.Cargo)->Hand);
    }
    CHECK(book.DepotStock("garage", "parcel") == 1);
    CHECK(book.DepotStock("garage", "medkit") == 1);
    for (int i = 0; i < 8 && !book.Bay(0).empty(); ++i)
    {
        REQUIRE(book.ReturnAt(0, "garage").Ok);
    }
    REQUIRE(book.Bay(0).empty());
    book.SetTracked(door);
    const FHaulResult first = book.Interact(0, "garage");
    REQUIRE(first.Ok);
    CHECK(first.Cargo == "parcel");
    REQUIRE(book.Interact(0, "garage").Ok);
    CHECK(book.Destination(0).Site == "door_07");
    CHECK(book.HandPending(0) == 2);

    const FHaulResult byTruck = book.Interact(0, "door_07");
    CHECK_FALSE(byTruck.Ok);
    CHECK(byTruck.Message.find("步行") != std::string::npos);
    const FHaulResult atTown = book.Interact(0, "oldtown");
    CHECK_FALSE(atTown.Ok);
    CHECK(atTown.Message.find(book.SiteName("door_07")) != std::string::npos);

    const int carried = book.HandItem(0);
    REQUIRE(carried == parcelProp);
    CHECK(book.HandTarget(0, carried) == "door_07");
    CHECK_FALSE(book.HandDeliver(0, carried, "door_bell").Ok);
    CHECK_FALSE(book.HandDeliver(0, carried, "oldtown").Ok);
    CHECK(book.HandDeliver(0, carried, "door_07", true).Ok);
    CHECK(book.BayUsedSlots(0) == 2);
    const FHaulResult walked = book.HandDeliver(0, carried, "door_07");
    REQUIRE(walked.Ok);
    CHECK(walked.Completed.empty());
    CHECK(book.BayUsedSlots(0) == 1);
    CHECK(book.Instances()[carried].Where == ECargoLocation::Delivered);
    CHECK(book.Instances()[carried].Site == "door_07");

    // A save in the middle of the walk keeps the delivered parcel at the door and the box aboard.
    const std::vector<std::string> ids{"a", "b", "c"};
    auto copy = book;
    REQUIRE(copy.Restore(book.Snapshot(ids), ids));
    CHECK(copy.Delivered(door, 0) == 1);
    CHECK(copy.HandItem(0) == medkitProp);

    const FHaulResult done = book.HandDeliver(0, book.HandItem(0), "door_07");
    REQUIRE(done.Ok);
    CHECK(done.Completed == std::vector<std::string>{"seventh_door"});
    CHECK(book.Instances()[medkitProp].DropIndex == 1);
    CHECK(book.HandPending(0) == 0);
    REQUIRE(book.State(bell) == EContractState::Active);
    book.SetTracked(bell);
    REQUIRE(book.Interact(1, "warehouse").Ok);
    CHECK(book.HandTarget(1, book.HandItem(1)) == "door_bell");
}

TEST_CASE("A save written before the story restores with the new side work fresh", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    auto book = LoadNorthBook();
    REQUIRE(book.BeginShift());
    for (int i = 0; i < 2; ++i) book.AddCargoInstance("girder", "warehouse", i);
    for (const char* hand : {"parcel", "medkit", "thermos"}) book.AddCargoInstance(hand, "garage", 0);
    book.AddCargoInstance("lamp", "warehouse", 0);
    const int bridge = book.FindContract("west_bridge");
    book.SetTracked(bridge);
    REQUIRE(book.Interact(0, "warehouse").Ok);
    const std::vector<std::string> ids{"a", "b", "c"};
    const std::set<std::string> added{"seventh_door", "bell_lamp", "ridge_tea"};
    const std::set<std::string> addedCargo{"parcel", "medkit", "lamp", "thermos"};
    nlohmann::json old = book.Snapshot(ids);
    nlohmann::json tasks = nlohmann::json::array(), props = nlohmann::json::array();
    for (const auto& task : old["tasks"])
        if (!added.contains(task[0][0].get<std::string>())) tasks.push_back(task);
    for (const auto& prop : old["props"])
        if (!addedCargo.contains(prop["key"][1].get<std::string>())) props.push_back(prop);
    old["tasks"] = tasks;
    old["props"] = props;
    auto restored = LoadNorthBook();
    REQUIRE(restored.BeginShift());
    for (int i = 0; i < 2; ++i) restored.AddCargoInstance("girder", "warehouse", i);
    for (const char* hand : {"parcel", "medkit", "thermos"}) restored.AddCargoInstance(hand, "garage", 0);
    restored.AddCargoInstance("lamp", "warehouse", 0);
    SECTION("New contracts open, their props wait at home")
    {
        REQUIRE(restored.Restore(old, ids));
        CHECK(restored.Tracked() == bridge);
        CHECK(restored.BayHas(0, "girder"));
        CHECK(restored.State(restored.FindContract("seventh_door")) == EContractState::Active);
        CHECK(restored.DepotStock("garage", "parcel") == 1);
        CHECK(restored.DepotStock("warehouse", "lamp") == 1);
    }
    SECTION("A contract the save knows only in part is rejected")
    {
        auto partial = old;
        const nlohmann::json full = book.Snapshot(ids);
        bool found = false;
        for (const auto& task : full["tasks"])
            if (task[0][0] == "seventh_door" && !found)
            {
                partial["tasks"].push_back(task);
                found = true;
            }
        REQUIRE(found);
        CHECK_FALSE(restored.Restore(partial, ids));
    }
    SECTION("An old prop missing from the save is still a lost prop")
    {
        auto lost = old;
        lost["props"].erase(0);
        CHECK_FALSE(restored.Restore(lost, ids));
    }
}

TEST_CASE("Soft ground retains local rut depth and hard surfaces cannot be excavated", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FRutField field;
    const glm::vec2 contact(-12.3f, 1.7f);
    const auto rate = [](ESurfaceType surface, float spin, float speed, float throttle, float gear)
    {
        return FRutField::DigRate(surface, spin, speed, throttle, gear, 1.f, 0.6f);
    };
    const auto snow = ESurfaceType::DeepSnow;
    CHECK(rate(snow, 0, 0, 1, 3) == 0.f);
    CHECK(rate(snow, 5, 0, 0, 3) == 0.f);
    CHECK(rate(snow, 5, 6, 1, 3) == 0.f);
    for (const auto hard : {ESurfaceType::PackedRoad, ESurfaceType::BlackIce, ESurfaceType::BareIce, ESurfaceType::Gravel})
        CHECK(rate(hard, 6, 0, 1, 3) == 0.f);
    const float churn = rate(snow, 5, 0, 1, 1);
    CHECK(rate(ESurfaceType::Mud, 5, 0, 1, 1) > churn);
    CHECK(rate(snow, 5, 0, 1, 0.28f) < churn);
    CHECK(field.Sample(contact) == 0.f);
    for (int i = 0; i < 240; ++i) field.Sample(contact, churn / 60.f);
    CHECK(field.Sample(contact) > 0.8f);
    CHECK(field.Sample(contact + glm::vec2(0.1f, 0)) > 0.7f);
    CHECK(field.Sample(contact + glm::vec2(3, 0)) == 0.f);
    const auto rig = FTransporterVehicle::BuildVehicleSettings({}, {1,0,0,0}, {});
    CHECK(rig.maxPitchRollDegrees == 180.f);
    CHECK(FNextVehicleSettings{}.maxPitchRollDegrees == 85.f);
    CHECK(rig.centerOfMassOffset.y > 0.f);
}

namespace
{
    // Plays nothing: tracks what the soundscape asked for, and lets one-pass sounds run out.
    struct FFakeSoundOut final : NextWandering::ISoundOut
    {
        std::set<std::string> Files;
        std::map<std::string, float> Lengths;
        std::map<std::string, float> Left; // seconds left of a one-pass sound; < 0 loops
        std::map<std::string, float> Volumes;
        std::vector<std::string> Plays;

        bool Exists(const std::string& path) override { return Files.contains(path); }
        float Length(const std::string& path) override
        {
            const auto it = Lengths.find(path);
            return it != Lengths.end() ? it->second : 60.0f;
        }
        bool Playing(const std::string& path) override { return Left.contains(path); }
        void Loop(const std::string& path, float volume) override
        {
            Left[path] = -1.0f;
            Volumes[path] = volume;
        }
        void Play(const std::string& path, float volume, float offset) override
        {
            Left[path] = Length(path) - offset;
            Volumes[path] = volume;
            Plays.push_back(path);
        }
        void Volume(const std::string& path, float volume) override { Volumes[path] = volume; }
        void Stop(const std::string& path) override { Left.erase(path); }
        int PlayCount(const std::string& path) const
        {
            return static_cast<int>(std::count(Plays.begin(), Plays.end(), path));
        }
    };

    void RunSoundscape(NextWandering::FSoundscape& scape, FFakeSoundOut& out,
                       const NextWandering::FSoundscapeInput& in, float seconds)
    {
        for (float t = 0.0f; t < seconds - 1.0e-4f; t += 0.1f)
        {
            scape.Update(0.1f, in, out);
            for (auto it = out.Left.begin(); it != out.Left.end();)
            {
                if (it->second >= 0.0f && (it->second -= 0.1f) <= 0.0f) it = out.Left.erase(it);
                else ++it;
            }
        }
    }

    NextWandering::FSoundscapeConfig TestSoundscape()
    {
        using namespace NextWandering;
        FSoundscapeConfig c;
        c.LocalRoot = "L";
        c.AssetRoot = "A";
        c.Beds = {{"wind", "amb/wind.wav", 0.5f, EAmbienceDrive::Outdoor},
                  {"garage", "amb/garage.wav", 0.6f, EAmbienceDrive::Garage}};
        c.Tracks = {{"calm_a", "m/calm_a.mp3"}, {"calm_b", "m/calm_b.mp3"}, {"story", "m/story.mp3"},
                    {"finale", "m/finale.mp3"}, {"garage", "m/garage.mp3"}};
        c.Moods = {{"calm", {"calm_a", "calm_b"}, 1, 2.0f},
                   {"garage", {"garage"}, 2, 1.0f, true},
                   {"story", {"story"}, 3, 2.0f},
                   {"finale", {"finale"}, 5, 2.0f}};
        c.Stings = {{"contract", "m/sting.mp3", 0.8f, 2}, {"intro", "m/intro.mp3", 0.7f, 1}};
        c.Cues = {{"mainContract", {"contract", ""}}, {"done:x", {"", "story", 5.0f}},
                  {"finale", {"", "finale", 0.0f}}, {"shiftStart", {"intro", "", 0.0f, true}}};
        c.FirstGap = {10.0f, 10.0f};
        c.Gap = {50.0f, 50.0f};
        c.ReturnGap = {20.0f, 20.0f};
        return c;
    }
}

TEST_CASE("NextWandering soundscape config names real moods, stings and contracts", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    Utilities::Package::FPackageFileSystem pakSys(Utilities::Package::EPM_OsFile);
    std::vector<uint8_t> bytes;
    REQUIRE(pakSys.LoadFile("assets/configs/nextwandering/soundscape.json", bytes));
    FSoundscapeConfig config;
    std::string error;
    const bool parsed = FSoundscapeConfig::Parse(std::string(bytes.begin(), bytes.end()), config, error);
    INFO(error);
    REQUIRE(parsed);
    REQUIRE(config.FindMood(config.CalmMood));
    CHECK(config.FindMood(config.CalmMood)->Tracks.size() >= 5);
    CHECK(config.FindMood("finale")->Priority > config.FindMood("story")->Priority);
    CHECK(config.FindMood("story")->Priority > config.FindMood(config.GarageMood)->Priority);
    // The north sample hears only originals: the base wind beds must ship.
    for (const char* bed : {"amb/wind_open.wav", "amb/wind_strong.wav"})
    {
        CHECK(std::any_of(config.Beds.begin(), config.Beds.end(), [&](const auto& b) { return b.File == bed; }));
        CHECK(pakSys.LoadFile(config.AssetRoot + "/" + bed, bytes));
    }

    // Story cues are keyed by contract id: a renamed contract would silently lose its music.
    std::set<std::string> ids;
    for (const char* file : {"assets/configs/nextwandering/contracts.json", "assets/configs/nextwandering/contracts_antarctic.json"})
    {
        REQUIRE(pakSys.LoadFile(file, bytes));
        const auto root = nlohmann::json::parse(bytes.begin(), bytes.end());
        for (const auto& c : root.value("contracts", nlohmann::json::array())) ids.insert(c.at("id").get<std::string>());
        if (root.contains("expedition"))
            for (const auto& c : root["expedition"].value("contracts", nlohmann::json::array())) ids.insert(c.at("id").get<std::string>());
    }
    int storyCues = 0;
    for (const auto& [name, cue] : config.Cues)
    {
        if (!name.starts_with("done:")) continue;
        ++storyCues;
        CHECK(ids.contains(name.substr(5)));
    }
    CHECK(storyCues > 5);
    for (const char* cue : {"prologue", "shiftStart", "contract", "mainContract", "relief", "finale", "epilogue"})
        CHECK(config.Cues.contains(cue));

    SECTION("Typos fail the load instead of going quiet")
    {
        CHECK_FALSE(FSoundscapeConfig::Parse(R"({"ambience":{"beds":[{"id":"w","file":"a.wav","drive":"wnid"}]}})", config, error));
        CHECK(error.find("wnid") != std::string::npos);
        CHECK_FALSE(FSoundscapeConfig::Parse(R"({"music":{"tracks":{"a":"a.mp3"},"moods":{"calm":{"tracks":["b"]}}}})", config, error));
        CHECK_FALSE(FSoundscapeConfig::Parse(
            R"({"music":{"tracks":{"a":"a.mp3"},"moods":{"calm":{"tracks":["a"]}},"cues":{"x":{"sting":"nope"}}}})", config, error));
        CHECK(error.find("nope") != std::string::npos);
    }
}

TEST_CASE("NextWandering soundscape prefers local trial files unless the build ships originals only", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FFakeSoundOut out;
    out.Files = {"L/m/calm_a.mp3", "A/m/calm_a.mp3", "L/m/calm_b.mp3", "A/amb/wind.wav"};
    FSoundscape scape;
    scape.Configure(TestSoundscape(), out, false, 1);
    CHECK(scape.AvailableTracks() == 2);
    CHECK(scape.AvailableBeds() == 1);
    FSoundscapeInput in;
    in.Context = ESoundContext::Field;
    in.Drive[static_cast<size_t>(EAmbienceDrive::Outdoor)] = 1.0f;
    RunSoundscape(scape, out, in, 11.0f);
    REQUIRE(scape.Mood() == "calm");
    CHECK(out.Plays.back().starts_with("L/"));

    scape.Configure(TestSoundscape(), out, true, 1);
    CHECK(scape.AvailableTracks() == 1); // calm_b only exists as a trial file
    out.Plays.clear();
    RunSoundscape(scape, out, in, 11.0f);
    REQUIRE(scape.Mood() == "calm");
    CHECK(out.Plays.back() == "A/m/calm_a.mp3");
}

TEST_CASE("NextWandering music director paces calm tracks and answers story beats", "[Unit][NextWandering]")
{
    using namespace NextWandering;
    FFakeSoundOut out;
    for (const char* f : {"A/m/calm_a.mp3", "A/m/calm_b.mp3", "A/m/story.mp3", "A/m/finale.mp3", "A/m/garage.mp3",
                          "A/m/sting.mp3", "A/m/intro.mp3", "A/amb/wind.wav", "A/amb/garage.wav"})
        out.Files.insert(f);
    for (const char* f : {"A/m/calm_a.mp3", "A/m/calm_b.mp3"}) out.Lengths[f] = 30.0f;
    out.Lengths["A/m/garage.mp3"] = 8.0f;
    out.Lengths["A/m/sting.mp3"] = 5.0f;
    out.Lengths["A/m/finale.mp3"] = 300.0f;
    out.Lengths["A/m/story.mp3"] = 200.0f;
    FSoundscape scape;
    scape.Configure(TestSoundscape(), out, false, 7);
    FSoundscapeInput in;
    in.Context = ESoundContext::Field;
    in.Drive[static_cast<size_t>(EAmbienceDrive::Outdoor)] = 1.0f;

    // The field breathes before the first track; ambience starts at once.
    RunSoundscape(scape, out, in, 9.5f);
    CHECK(scape.Track().empty());
    CHECK(out.Playing("A/amb/wind.wav"));
    CHECK_FALSE(out.Playing("A/amb/garage.wav"));
    RunSoundscape(scape, out, in, 1.0f);
    REQUIRE(scape.Mood() == "calm");
    const std::string first = "A/m/" + scape.Track() + ".mp3";
    RunSoundscape(scape, out, in, 2.5f);
    CHECK(out.Volumes[first] == Catch::Approx(0.5f).margin(0.01f));

    // A radio line pulls the music down; it comes back after.
    in.Voice = true;
    RunSoundscape(scape, out, in, 1.5f);
    CHECK(out.Volumes[first] == Catch::Approx(0.5f * 0.42f).margin(0.01f));
    in.Voice = false;
    RunSoundscape(scape, out, in, 2.0f);
    CHECK(out.Volumes[first] == Catch::Approx(0.5f).margin(0.01f));

    // The track ends; silence for the gap, then the other calm track.
    RunSoundscape(scape, out, in, 26.0f);
    CHECK(scape.Track().empty());
    RunSoundscape(scape, out, in, 46.0f);
    CHECK(scape.Track().empty());
    RunSoundscape(scape, out, in, 3.0f);
    REQUIRE(scape.Mood() == "calm");
    const std::string second = "A/m/" + scape.Track() + ".mp3";
    CHECK(second != first);

    // Stuck: the calm track steps aside and nothing calm starts until it has been over a while.
    in.Trouble = true;
    RunSoundscape(scape, out, in, 3.5f);
    CHECK(scape.Mood().empty());
    CHECK_FALSE(out.Playing(second));
    RunSoundscape(scape, out, in, 30.0f);
    CHECK(scape.Mood().empty());
    in.Trouble = false;
    RunSoundscape(scape, out, in, 18.0f);
    CHECK(scape.Mood().empty());
    RunSoundscape(scape, out, in, 3.0f);
    REQUIRE(scape.Mood() == "calm");
    const std::string calm = "A/m/" + scape.Track() + ".mp3";

    // A finished main job: a sting now, the story track under the closing lines a little later.
    scape.Cue("mainContract");
    scape.Cue("done:x");
    scape.Cue("shiftStart"); // only when silent: a track is playing
    RunSoundscape(scape, out, in, 0.5f);
    CHECK(scape.StingPlaying());
    CHECK(out.PlayCount("A/m/sting.mp3") == 1);
    CHECK(out.PlayCount("A/m/intro.mp3") == 0);
    CHECK(scape.Mood() == "calm");
    RunSoundscape(scape, out, in, 5.0f);
    CHECK(scape.Mood() == "story");
    CHECK_FALSE(scape.StingPlaying());
    RunSoundscape(scape, out, in, 3.5f);
    CHECK_FALSE(out.Playing(calm));

    // The shift's end outranks a story beat; a later story beat does not cut it off.
    scape.Cue("finale");
    RunSoundscape(scape, out, in, 1.0f);
    CHECK(scape.Mood() == "finale");
    scape.Cue("done:x");
    RunSoundscape(scape, out, in, 8.0f);
    CHECK(scape.Mood() == "finale");

    // The garage has its own air and its own tune, looping while the player stays.
    in.Context = ESoundContext::Garage;
    RunSoundscape(scape, out, in, 4.0f);
    CHECK(scape.Mood() == "garage");
    CHECK_FALSE(out.Playing("A/m/finale.mp3"));
    CHECK(out.Playing("A/amb/garage.wav"));
    CHECK(out.Volumes["A/amb/garage.wav"] > 0.4f);
    RunSoundscape(scape, out, in, 6.0f);
    CHECK_FALSE(out.Playing("A/amb/wind.wav"));
    CHECK(out.PlayCount("A/m/garage.mp3") == 2);

    // Back outside the garage tune fades and the field waits before the next calm track.
    in.Context = ESoundContext::Field;
    RunSoundscape(scape, out, in, 2.0f);
    CHECK(scape.Mood().empty());
    CHECK_FALSE(out.Playing("A/m/garage.mp3"));
    RunSoundscape(scape, out, in, 17.0f);
    CHECK(scape.Mood().empty());
    RunSoundscape(scape, out, in, 2.0f);
    CHECK(scape.Mood() == "calm");

    // Turning music off fades it out and keeps it off; ambience carries on.
    in.Music = false;
    RunSoundscape(scape, out, in, 3.0f);
    CHECK(scape.Mood().empty());
    CHECK(std::none_of(out.Left.begin(), out.Left.end(), [](const auto& e) { return e.first.starts_with("A/m/"); }));
    CHECK(scape.AudibleBeds() == 1);

    // Leaving the field (a film take, a load) silences everything.
    in.Music = true;
    in.Context = ESoundContext::Off;
    RunSoundscape(scape, out, in, 5.0f);
    CHECK(out.Left.empty());
    CHECK(scape.AudibleBeds() == 0);
}

TEST_CASE("Process memory query and ground mark CPU memory stats report positive values", "[Unit][NextWandering]")
{
    const NextRenderer::FProcessMemoryStats proc = NextRenderer::QueryProcessMemoryStats();
    CHECK(proc.valid);
    CHECK(proc.workingSetBytes > 0);
    CHECK(proc.peakWorkingSetBytes >= proc.workingSetBytes);
    CHECK(proc.privateBytes > 0);

    Assets::FGroundMarkAtlas atlas;
    const uint64_t baseBytes = atlas.GetCpuMemoryBytes();
    CHECK(baseBytes > 0);
    atlas.Stamp(1, {0.0f, 0.0f}, {2.0f, 0.0f}, 0.6f, 0.8f, Assets::FGroundMarkAtlas::EKind::Snow);
    const uint64_t stampedBytes = atlas.GetCpuMemoryBytes();
    CHECK(stampedBytes > baseBytes);
    atlas.Clear();
    CHECK(atlas.GetCpuMemoryBytes() < stampedBytes);
}
