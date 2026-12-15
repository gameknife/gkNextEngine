#include <catch2/catch_all.hpp>
#include "TestCommon.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Runtime/Components/PhysicsComponent.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Gameplay/Character/NextCharacterController.h"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"
#include <glm/gtc/epsilon.hpp>
#include <glm/gtc/quaternion.hpp>

// Note: TestCommon.hpp provides EngineTestFixture and the necessary CreateGameInstance implementation

TEST_CASE_METHOD(EngineTestFixture, "Physical Simulation of Static Body Visibility", "[GPU][Integration][Physics]") {
    
    // Engine is already started by Fixture constructor
    // engine_ and options_ are available
    
    auto physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);
    
    SECTION("Static Node Collision Toggles") {
        // 1. Create Static Floor
        // Using CreateBoxBody directly to bypass MeshShape dependency in unit test environment
        glm::vec3 floorPos(0, -1, 0);
        auto bodyId = physics->CreateBoxBody(floorPos, glm::vec3(10, 1, 10), NextMotionType::Static);
        
        auto floorNode = Assets::Node::CreateNode("Floor", floorPos, glm::quat(1,0,0,0), glm::vec3(1), 0);
        
        // Setup Physics
        auto physComp = std::make_shared<Runtime::PhysicsComponent>();
        physComp->BindPhysicsBody(bodyId);
        floorNode->AddComponent(physComp);
        
        // Setup RenderComponent (though not strictly needed for physics test, good for completeness)
        auto renderComp = std::make_shared<Runtime::RenderComponent>();
        floorNode->AddComponent(renderComp);

        // SCENARIO 1: Body Active (Default collision)
        {
            physics->SetBodyActive(bodyId, true);
            renderComp->SetVisible(true); // Visual only now
            
            glm::vec3 ballPos(0, 5, 0);
            auto ballBodyId = physics->CreateSphereBody(ballPos, 1.0f, NextMotionType::Dynamic);
            
            Simulate(120);
            
            auto* bodyInfo = physics->GetBody(ballBodyId);
            REQUIRE(bodyInfo != nullptr);
            // Ball should rest on floor (approx Y = 0.5)
            CHECK(bodyInfo->position.y > -0.5f); 
            CHECK(bodyInfo->position.y < 1.0f);
            physics->RemoveBody(ballBodyId);
        }

        // SCENARIO 2: Body Inactive (No Collision)
        {
            physics->SetBodyActive(bodyId, false);
            renderComp->SetVisible(false);
            
            glm::vec3 ballPos(0, 5, 0);
            auto ballBodyId = physics->CreateSphereBody(ballPos, 1.0f, NextMotionType::Dynamic);
            
            Simulate(120);
            
            auto* bodyInfo = physics->GetBody(ballBodyId);
            REQUIRE(bodyInfo != nullptr);
            // Ball should fall through the invisible floor
            CHECK(bodyInfo->position.y < -1.0f);
            physics->RemoveBody(ballBodyId);
        }
        
        physics->RemoveBody(bodyId);
    }
}

TEST_CASE_METHOD(EngineTestFixture, "Dynamic Physics Offset Uses Local Space", "[GPU][Integration][Physics]") {
    auto physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);

    glm::vec3 meshTranslation(1.25f, 2.5f, -0.75f);
    glm::quat meshRotation = glm::normalize(glm::angleAxis(glm::radians(35.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
    glm::vec3 meshScale(1.0f, 1.0f, 1.0f);
    glm::vec3 localOffset(0.18f, 0.0f, -0.06f);
    glm::vec3 bodyExtent(0.4f, 0.2f, 0.3f);
    glm::vec3 bodyPosition = meshTranslation + meshRotation * (localOffset * meshScale);

    auto bodyId = physics->CreateBoxBody(bodyPosition, meshRotation, bodyExtent, NextMotionType::Dynamic);
    auto node = Assets::Node::CreateNode("DynamicOffsetNode", meshTranslation, meshRotation, meshScale,
                                         engine_->GetScene().GenerateInstanceId());

    auto physComp = std::make_shared<Runtime::PhysicsComponent>();
    physComp->BindPhysicsBody(bodyId);
    physComp->SetMobility(Runtime::ENodeMobility::Dynamic);
    physComp->SetPhysicsOffset(localOffset);
    node->AddComponent(physComp);

    engine_->GetScene().AddNode(node);
    physics->SetBodyTransform(bodyId, bodyPosition + glm::vec3(0.4f, 0.8f, -0.2f), meshRotation, true);
    Simulate(1);

    const FNextPhysicsBody* body = physics->GetBody(bodyId);
    REQUIRE(body != nullptr);
    const glm::vec3 expectedTranslation = body->position - body->rotation * (localOffset * meshScale);
    CHECK(glm::all(glm::epsilonEqual(node->WorldTranslation(), expectedTranslation, 0.0001f)));
    CHECK(glm::abs(glm::dot(node->WorldRotation(), meshRotation)) > 0.9999f);

    engine_->GetScene().RemoveNodeByInstanceId(node->GetInstanceId());
}

TEST_CASE_METHOD(EngineTestFixture, "SetBodyVelocity Reactivates Resting Dynamic Body", "[GPU][Integration][Physics]") {
    auto physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);

    auto floorBodyId = physics->CreateBoxBody(glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(8.0f, 1.0f, 8.0f), NextMotionType::Static);
    auto boxBodyId = physics->CreateBoxBody(glm::vec3(0.0f, 1.5f, 0.0f), glm::quat(1, 0, 0, 0), glm::vec3(0.4f, 0.4f, 0.4f), NextMotionType::Dynamic);

    Simulate(180);

    auto* restingBody = physics->GetBody(boxBodyId);
    REQUIRE(restingBody != nullptr);
    const float restingX = restingBody->position.x;

    physics->SetBodyVelocity(boxBodyId, glm::vec3(1.5f, 0.0f, 0.0f), glm::vec3(0.0f));
    Simulate(30);

    auto* movedBody = physics->GetBody(boxBodyId);
    REQUIRE(movedBody != nullptr);
    CHECK(movedBody->position.x > restingX + 0.05f);

    physics->RemoveBody(boxBodyId);
    physics->RemoveBody(floorBodyId);
}

TEST_CASE_METHOD(EngineTestFixture, "Physics catch-up advances the full fixed-step interval",
                 "[GPU][Integration][Physics][FixedStep]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);

    physics->OnSceneStarted();
    const NextBodyID sphere =
        physics->CreateSphereBody({100.0f, 10.0f, 100.0f}, 0.25f, NextMotionType::Dynamic);

    physics->Tick(4.0 / 60.0);

    const FNextPhysicsBody* body = physics->GetBody(sphere);
    REQUIRE(body != nullptr);
    CHECK(body->position.y < 9.99f);
    CHECK(body->position.y > 9.9f);

    physics->RemoveBody(sphere);
}

TEST_CASE_METHOD(EngineTestFixture, "Async physics publishes only after completion",
                 "[GPU][Integration][Physics][Async]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);

    const NextBodyID bodyId = physics->CreateSphereBody(
        glm::vec3(0.0f, 5.0f, 0.0f), 0.25f, NextMotionType::Dynamic);
    physics->SetBodyVelocity(bodyId, glm::vec3(6.0f, 0.0f, 0.0f), glm::vec3(0.0f));

    const FNextPhysicsBody* publishedBody = physics->GetBody(bodyId);
    REQUIRE(publishedBody != nullptr);
    const glm::vec3 publishedBefore = publishedBody->position;
    physics->KickTick(1.0 / 60.0);
    CHECK(physics->GetBody(bodyId)->position == publishedBefore);

    physics->CompleteTick();
    CHECK(physics->GetBody(bodyId)->position.x > publishedBefore.x);
    physics->RemoveBody(bodyId);
}

TEST_CASE_METHOD(EngineTestFixture, "High render rate keeps physics updates at 60 Hz",
                 "[GPU][Integration][Physics][FixedStep]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);

    physics->OnSceneStarted();
    for (int frame = 0; frame < 240; ++frame)
    {
        physics->Tick(1.0 / 240.0);
    }

    const FNextPhysicsBodyStats stats = physics->GetBodyStats();
    CHECK(stats.updateCalls == 60);
    CHECK(stats.simulatedSteps == 60);
}

TEST_CASE_METHOD(EngineTestFixture, "Rolling sphere settles and enters sleep",
                 "[GPU][Integration][Physics][SphereSleep]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);

    physics->OnSceneStarted();
    const NextBodyID floor =
        physics->CreateBoxBody({0.0f, -0.5f, 0.0f}, {100.0f, 1.0f, 100.0f}, NextMotionType::Static);
    const NextBodyID sphere =
        physics->CreateSphereBody({0.0f, 0.3f, 0.0f}, 0.25f, NextMotionType::Dynamic);
    physics->SetBodyVelocity(sphere, {2.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -8.0f});

    for (int step = 0; step < 600; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }

    const FNextPhysicsDebugState state = physics->GetBodyDebugState(sphere);
    const FNextPhysicsBody* body = physics->GetBody(sphere);
    REQUIRE(state.isValid);
    REQUIRE(body != nullptr);
    CHECK_FALSE(state.isActive);
    CHECK(glm::length(body->velocity) < 0.05f);

    physics->RemoveBody(sphere);
    physics->RemoveBody(floor);
}

TEST_CASE_METHOD(EngineTestFixture, "Dense 3000 sphere pile retains ground contacts",
                 "[GPU][.stress][Integration][Physics][DensePile]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);

    constexpr int countX = 16;
    constexpr int countZ = 16;
    constexpr int countY = 12;
    constexpr float radius = 0.12f;
    constexpr float spacing = radius * 2.01f;
    constexpr float layerHeight = spacing * 0.8164965809f;
    constexpr float rowDepth = spacing * 0.8660254038f;
    constexpr glm::vec3 pileOrigin(30.0f, 0.0f, 30.0f);

    physics->OnSceneStarted();
    const NextBodyID floor =
        physics->CreateBoxBody(pileOrigin + glm::vec3(2.0f, -0.5f, 2.0f),
                               {100.0f, 1.0f, 100.0f}, NextMotionType::Static);

    std::vector<NextBodyID> spheres;
    spheres.reserve(countX * countZ * countY);
    for (int y = 0; y < countY; ++y)
    {
        for (int z = 0; z < countZ; ++z)
        {
            for (int x = 0; x < countX; ++x)
            {
                const float layerOffsetX = (y & 1) != 0 ? spacing * 0.5f : 0.0f;
                const float layerOffsetZ = (y & 1) != 0 ? rowDepth / 3.0f : 0.0f;
                const float rowOffsetX = (z & 1) != 0 ? spacing * 0.5f : 0.0f;
                const glm::vec3 position =
                    pileOrigin + glm::vec3(
                        radius + x * spacing + rowOffsetX + layerOffsetX,
                        radius + y * layerHeight,
                        radius + z * rowDepth + layerOffsetZ);
                spheres.push_back(physics->CreateSphereBody(position, radius, NextMotionType::Dynamic));
            }
        }
    }
    REQUIRE(spheres.size() == 3072);

    for (int step = 0; step < 360; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }

    float minimumY = std::numeric_limits<float>::max();
    for (const NextBodyID sphere : spheres)
    {
        const FNextPhysicsBody* body = physics->GetBody(sphere);
        REQUIRE(body != nullptr);
        minimumY = std::min(minimumY, body->position.y);
    }
    CHECK(minimumY > -radius);

    for (const NextBodyID sphere : spheres)
    {
        physics->RemoveBody(sphere);
    }
    physics->RemoveBody(floor);
}

TEST_CASE_METHOD(EngineTestFixture, "Character stance resize keeps feet anchored and checks headroom",
                 "[GPU][Integration][Physics][Character]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);

    const NextBodyID floor =
        physics->CreateBoxBody({0.0f, -0.5f, 0.0f}, {5.0f, 0.5f, 5.0f}, NextMotionType::Static);

    FCharacterControllerSettings settings;
    settings.height = 1.8f;
    settings.radius = 0.3f;
    settings.initialPosition = {0.0f, 0.02f, 0.0f};

    NextCharacterController controller;
    controller.Create(physics, settings);
    REQUIRE(controller.IsValid());
    CHECK(controller.GetHeight() == Catch::Approx(1.8f));

    const glm::vec3 standingFeet = controller.GetPosition();
    REQUIRE(controller.TrySetHeight(1.0f));
    CHECK(controller.GetHeight() == Catch::Approx(1.0f));
    CHECK(glm::distance(controller.GetPosition(), standingFeet) < 1.0e-4f);
    CHECK_FALSE(controller.TrySetHeight(0.5f));
    CHECK(controller.GetHeight() == Catch::Approx(1.0f));

    const NextBodyID ceiling =
        physics->CreateBoxBody({0.0f, 1.5f, 0.0f}, {2.0f, 0.1f, 2.0f}, NextMotionType::Static);
    CHECK_FALSE(controller.TrySetHeight(1.8f));
    CHECK(controller.GetHeight() == Catch::Approx(1.0f));
    CHECK(glm::distance(controller.GetPosition(), standingFeet) < 1.0e-4f);

    physics->RemoveBody(ceiling);
    REQUIRE(controller.TrySetHeight(1.8f));
    CHECK(controller.GetHeight() == Catch::Approx(1.8f));
    CHECK(glm::distance(controller.GetPosition(), standingFeet) < 1.0e-4f);

    const glm::vec3 scriptedPosition = standingFeet + glm::vec3(0.75f, 0.0f, 0.5f);
    controller.SetPosition(scriptedPosition);
    CHECK(glm::distance(controller.GetPosition(), scriptedPosition) < 1.0e-4f);

    for (int frame = 0; frame < 30; ++frame)
    {
        controller.Update(glm::vec3(1.0f, 0.0f, 0.0f), 2.0f, false, 1.0f / 60.0f);
    }
    CHECK(controller.GetPosition().x > standingFeet.x + 0.5f);

    controller.Destroy();
    physics->RemoveBody(floor);
}

TEST_CASE_METHOD(EngineTestFixture, "Kinematic platform driven every frame in async mode",
                 "[GPU][Integration][Physics][Async][Kinematic]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);
    physics->OnSceneStarted();

    const NextBodyID floor =
        physics->CreateBoxBody({0.0f, -0.5f, 0.0f}, {50.0f, 1.0f, 50.0f}, NextMotionType::Static);
    const NextBodyID platform =
        physics->CreateBoxBody({0.0f, 1.0f, 0.0f}, {4.0f, 0.2f, 4.0f}, NextMotionType::Kinematic);

    std::vector<NextBodyID> spheres;
    for (int i = 0; i < 8; ++i)
    {
        spheres.push_back(physics->CreateSphereBody(
            {-3.5f + static_cast<float>(i), 2.5f, 0.0f}, 0.25f, NextMotionType::Dynamic));
    }

    float time = 0.0f;
    for (int frame = 0; frame < 1200; ++frame)
    {
        time += 1.0f / 60.0f;
        physics->KickTick(1.0 / 60.0);
        physics->MoveKinematicBody(platform,
                                   {0.0f, 1.0f + 0.5f * std::sin(time * 2.0f), 0.0f},
                                   glm::quat(1, 0, 0, 0), 0.01f);
        physics->TryCompleteTick();
    }

    const FNextPhysicsBody* platformBody = physics->GetBody(platform);
    REQUIRE(platformBody != nullptr);
    CHECK(std::isfinite(platformBody->position.y));

    for (const NextBodyID sphere : spheres)
    {
        physics->RemoveBody(sphere);
    }
    physics->RemoveBody(platform);
    physics->RemoveBody(floor);
}

TEST_CASE_METHOD(EngineTestFixture, "Kinematic target remains bounded across catch-up steps",
                 "[GPU][Integration][Physics][FixedStep][Kinematic]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);
    physics->OnSceneStarted();

    const NextBodyID platform =
        physics->CreateBoxBody({0.0f, 1.0f, 0.0f}, {2.0f, 0.2f, 2.0f}, NextMotionType::Kinematic);

    for (int frame = 1; frame <= 60; ++frame)
    {
        const glm::vec3 targetPosition{static_cast<float>(frame) * 0.1f, 1.0f, 0.0f};
        physics->MoveKinematicBody(platform, targetPosition, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                   1.0f / 60.0f);
        physics->Tick(4.0 / 60.0);

        const FNextPhysicsBody* body = physics->GetBody(platform);
        REQUIRE(body != nullptr);
        CHECK(std::isfinite(body->position.x));
        CHECK(std::isfinite(body->position.y));
        CHECK(std::isfinite(body->position.z));
        CHECK(glm::distance(body->position, targetPosition) < 1.0e-3f);
    }

    physics->RemoveBody(platform);
}

TEST_CASE_METHOD(EngineTestFixture, "NaN kinematic target does not corrupt the physics thread",
                 "[GPU][Integration][Physics][Async][Kinematic]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);
    physics->OnSceneStarted();

    const NextBodyID floor =
        physics->CreateBoxBody({0.0f, -0.5f, 0.0f}, {50.0f, 1.0f, 50.0f}, NextMotionType::Static);
    const NextBodyID platform =
        physics->CreateBoxBody({0.0f, 1.0f, 0.0f}, {4.0f, 0.2f, 4.0f}, NextMotionType::Kinematic);
    const NextBodyID sphere =
        physics->CreateSphereBody({0.0f, 2.5f, 0.0f}, 0.25f, NextMotionType::Dynamic);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (int frame = 0; frame < 120; ++frame)
    {
        physics->KickTick(1.0 / 60.0);
        physics->MoveKinematicBody(platform, {nan, 1.0f, 0.0f},
                                   glm::quat(nan, nan, nan, nan), 0.01f);
        physics->CompleteTick();
    }

    const FNextPhysicsBody* sphereBody = physics->GetBody(sphere);
    REQUIRE(sphereBody != nullptr);
    CHECK(std::isfinite(sphereBody->position.y));

    physics->RemoveBody(sphere);
    physics->RemoveBody(platform);
    physics->RemoveBody(floor);
}

TEST_CASE_METHOD(EngineTestFixture, "Wheeled vehicle suspension and drivetrain telemetry", "[GPU][Integration][Physics][Vehicle]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);
    const NextBodyID floor = physics->CreateBoxBody({0.0f, -0.5f, 0.0f}, {40.0f, 0.5f, 12.0f},
                                                    NextMotionType::Static);

    FNextVehicleSettings settings;
    settings.initialPosition = {0.0f, 1.4f, 0.0f};
    settings.centerOfMassOffset = {0.0f, -0.35f, 0.0f};
    settings.frontAntiRollStiffness = 10000.0f;
    settings.rearAntiRollStiffness = 14000.0f;
    settings.engine.maxTorque = 1150.0f;
    constexpr float axleX[] = {2.5f, -0.6f, -1.75f};
    for (int axle = 0; axle < 3; ++axle)
    {
        for (int side = 0; side < 2; ++side)
        {
            FNextWheelSettings wheel;
            wheel.position = {axleX[axle], -0.2f, side ? -1.0f : 1.0f};
            wheel.suspensionMin = 0.15f;
            wheel.suspensionMax = 0.55f;
            wheel.suspensionFrequency = axle == 0 ? 1.3f : 1.6f;
            wheel.suspensionDamping = axle == 0 ? 0.35f : 0.40f;
            wheel.steered = axle == 0;
            wheel.driven = axle != 0;
            settings.wheels.push_back(wheel);
        }
    }

    const NextVehicleID vehicle = physics->CreateWheeledVehicle(settings);
    REQUIRE(vehicle != invalidNextVehicleId);
    Simulate(45);
    physics->SetVehicleDiffLock(vehicle, true);
    physics->SetVehicleAllWheelDrive(vehicle, true);
    physics->SetVehicleInput(vehicle, {0.8f, 0.0f, 0.0f, 0.0f});
    Simulate(120);

    glm::vec3 position; glm::quat rotation;
    REQUIRE(physics->GetVehicleBodyTransform(vehicle, position, rotation));
    CHECK(position.x > 0.25f);
    const glm::vec3 up = rotation * glm::vec3(0.0f, 1.0f, 0.0f);
    CHECK(glm::dot(up, glm::vec3(0.0f, 1.0f, 0.0f)) > 0.7f);

    FNextVehicleTelemetry telemetry;
    REQUIRE(physics->GetVehicleTelemetry(vehicle, telemetry));
    CHECK(telemetry.gear >= 1);
    CHECK(telemetry.rpm > 0.0f);
    CHECK(telemetry.wheelSlip.size() == 6);
    CHECK(telemetry.wheelContact.size() == 6);

    physics->RemoveVehicle(vehicle);
    physics->RemoveBody(floor);

    const glm::quat rampRotation = glm::angleAxis(glm::radians(10.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const NextBodyID ramp = physics->CreateBoxBody({0.0f, 3.0f, 0.0f}, rampRotation, {20.0f, 0.6f, 8.0f},
                                                   NextMotionType::Static);
    settings.initialPosition = {-7.0f, 2.10f, 0.0f};
    settings.initialRotation = rampRotation;
    const NextVehicleID climbingVehicle = physics->CreateWheeledVehicle(settings);
    REQUIRE(climbingVehicle != invalidNextVehicleId);
    physics->SetVehicleInput(climbingVehicle, {0.0f, 0.0f, 1.0f, 1.0f});
    Simulate(45);
    physics->SetVehicleAllWheelDrive(climbingVehicle, true);
    physics->SetVehicleDiffLock(climbingVehicle, true);
    physics->SetVehicleInput(climbingVehicle, {0.9f, 0.0f, 0.0f, 0.0f});
    Simulate(90);
    REQUIRE(physics->GetVehicleBodyTransform(climbingVehicle, position, rotation));
    CHECK(position.x > -6.5f);
    CHECK(glm::dot(rotation * glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f)) > 0.5f);
    physics->RemoveVehicle(climbingVehicle);
    physics->RemoveBody(ramp);
}


TEST_CASE_METHOD(EngineTestFixture, "Off-center force generates torque and 8x8 vehicle applies steerAngleScale",
                 "[GPU][Integration][Physics][Vehicle][Wandering]")
{
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);
    physics->OnSceneStarted();

    const NextBodyID floor =
        physics->CreateBoxBody({0.0f, -0.5f, 0.0f}, {60.0f, 0.5f, 60.0f}, NextMotionType::Static);
    const NextBodyID box =
        physics->CreateBoxBody({0.0f, 1.0f, 0.0f}, {2.0f, 0.5f, 0.5f}, NextMotionType::Dynamic);

    // Pull on the +X tip toward +Z: generates both +Z translation and yaw rotation.
    for (int step = 0; step < 30; ++step)
    {
        const FNextPhysicsBody* state = physics->GetBody(box);
        REQUIRE(state != nullptr);
        const glm::vec3 hookPoint = state->position + state->rotation * glm::vec3(1.8f, 0.0f, 0.0f);
        physics->AddForceAtPosition(box, {0.0f, 0.0f, 12000.0f}, hookPoint);
        physics->Tick(1.0 / 60.0);
    }
    const FNextPhysicsBody* afterPull = physics->GetBody(box);
    REQUIRE(afterPull != nullptr);
    const glm::vec3 rotatedX = afterPull->rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    CHECK(afterPull->position.z > 0.05f);
    CHECK(std::abs(rotatedX.z) > 0.05f);
    physics->RemoveBody(box);

    // 8x8 heavy transporter with dual steered front axles (1.0x and 0.58x Ackermann ratio).
    FNextVehicleSettings settings;
    settings.chassisHalfExtent = {5.8f, 0.9f, 1.65f};
    settings.initialPosition = {0.0f, 2.2f, 0.0f};
    settings.mass = 16000.0f;
    settings.maxSteerAngleDeg = 30.0f;
    settings.engine.maxTorque = 5200.0f;
    constexpr float axleX[4] = {4.2f, 1.8f, -1.8f, -4.2f};
    for (int axle = 0; axle < 4; ++axle)
    {
        for (int side = 0; side < 2; ++side)
        {
            FNextWheelSettings wheel;
            wheel.position = {axleX[axle], -0.4f, side ? -1.75f : 1.75f};
            wheel.radius = 0.8f;
            wheel.width = 0.62f;
            wheel.suspensionMin = 0.20f;
            wheel.suspensionMax = 0.72f;
            wheel.suspensionFrequency = axle < 2 ? 1.15f : 1.35f;
            wheel.suspensionDamping = 0.45f;
            wheel.steered = axle < 2;
            wheel.steerAngleScale = axle == 1 ? 0.58f : 1.0f;
            wheel.driven = axle >= 2;
            settings.wheels.push_back(wheel);
        }
    }
    const NextVehicleID rig = physics->CreateWheeledVehicle(settings);
    REQUIRE(rig != invalidNextVehicleId);
    physics->SetVehicleAllWheelDrive(rig, true);
    physics->SetVehicleInput(rig, {0.2f, 1.0f, 0.0f, 0.0f});
    for (int step = 0; step < 30; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }

    FNextVehicleTelemetry telemetry;
    REQUIRE(physics->GetVehicleTelemetry(rig, telemetry));
    CHECK(telemetry.wheelSlip.size() == 8);
    CHECK(telemetry.wheelContact.size() == 8);

    glm::vec3 pos0, pos1;
    glm::quat rot0, rot1;
    REQUIRE(physics->GetVehicleWheelLocalTransform(rig, 0, pos0, rot0));
    REQUIRE(physics->GetVehicleWheelLocalTransform(rig, 2, pos1, rot1));
    // Measure wheel axle vector (+Z) so wheel spin about Z does not alias steering angle.
    const glm::vec3 axle0 = rot0 * glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 axle1 = rot1 * glm::vec3(0.0f, 0.0f, 1.0f);
    const float steer0 = std::abs(std::atan2(axle0.x, axle0.z));
    const float steer1 = std::abs(std::atan2(axle1.x, axle1.z));
    CHECK(steer0 == Catch::Approx(glm::radians(30.0f)).margin(glm::radians(1.5f)));
    CHECK(steer1 == Catch::Approx(glm::radians(30.0f * 0.58f)).margin(glm::radians(1.5f)));

    physics->RemoveVehicle(rig);
    physics->RemoveBody(floor);
}

TEST_CASE_METHOD(EngineTestFixture, "NextWandering 8x8 heavy truck grips road/shallow snow, stops wheels cleanly, and ramps steering",
                 "[GPU][Integration][Physics][Vehicle][Wandering]")
{
    using namespace NextWandering;
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);
    physics->OnSceneStarted();

    const NextBodyID floor =
        physics->CreateBoxBody({0.0f, -0.5f, 0.0f}, {600.0f, 0.5f, 600.0f}, NextMotionType::Static);

    const FVehicleConfig cfg{};
    const FNextVehicleSettings settings = FTransporterVehicle::BuildVehicleSettings(
        {0.0f, FTransporterVehicle::kChassisOriginHeight + 0.18f, 0.0f},
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f), cfg);
    const NextVehicleID truck = physics->CreateWheeledVehicle(settings);
    REQUIRE(truck != invalidNextVehicleId);
    physics->SetVehicleAllWheelDrive(truck, true);

    auto applySurface = [&](ESurfaceType surface)
    {
        const FArcticSurfaceSpec spec = FSurfaceQuery::ParamsFor(surface);
        for (int w = 0; w < 8; ++w)
        {
            physics->SetVehicleWheelFrictionScale(truck, w, spec.LongitudinalFriction, spec.LateralFriction);
        }
    };

    // Settle suspension on packed road.
    applySurface(ESurfaceType::PackedRoad);
    physics->SetVehicleInput(truck, {0.0f, 0.0f, 0.0f, 1.0f});
    for (int step = 0; step < 30; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }

    // 1. Packed road acceleration: brisk, wheels roll in sync with ground speed (no runaway spin).
    physics->SetVehicleInput(truck, {1.0f, 0.0f, 0.0f, 0.0f});
    for (int step = 0; step < 120; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }
    FNextVehicleTelemetry tel{};
    REQUIRE(physics->GetVehicleTelemetry(truck, tel));
    REQUIRE(tel.wheelAngularVelocity.size() == 8);
    CHECK(tel.forwardSpeed > 4.5f);
    for (int w = 0; w < 8; ++w)
    {
        const float rimSpeed = tel.wheelAngularVelocity[static_cast<size_t>(w)] * cfg.WheelRadius;
        INFO("packed road wheel " << w << " rimSpeed=" << rimSpeed << " fwd=" << tel.forwardSpeed);
        CHECK(std::abs(rimSpeed - tel.forwardSpeed) < 0.75f);
    }

    // 2. Service braking to a full stop, then releasing brake: all 8 wheels must stay stopped.
    physics->SetVehicleInput(truck, {0.0f, 0.0f, 1.0f, 0.0f});
    for (int step = 0; step < 120; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }
    REQUIRE(physics->GetVehicleTelemetry(truck, tel));
    CHECK(std::abs(tel.forwardSpeed) < 0.15f);
    for (int w = 0; w < 8; ++w)
    {
        INFO("braked wheel " << w << " omega=" << tel.wheelAngularVelocity[static_cast<size_t>(w)]);
        CHECK(std::abs(tel.wheelAngularVelocity[static_cast<size_t>(w)]) < 0.08f);
    }

    // Release service brake with zero throttle: idle must NOT spin up any wheel.
    physics->SetVehicleInput(truck, {0.0f, 0.0f, 0.0f, 0.0f});
    for (int step = 0; step < 60; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }
    REQUIRE(physics->GetVehicleTelemetry(truck, tel));
    CHECK(std::abs(tel.forwardSpeed) < 0.15f);
    for (int w = 0; w < 8; ++w)
    {
        INFO("idle-at-rest wheel " << w << " omega=" << tel.wheelAngularVelocity[static_cast<size_t>(w)]);
        CHECK(std::abs(tel.wheelAngularVelocity[static_cast<size_t>(w)]) < 0.08f);
    }

    // 3. Normal off-road shallow snow: ample traction, accelerates cleanly without slipping wildly.
    applySurface(ESurfaceType::ShallowSnow);
    physics->SetVehicleInput(truck, {1.0f, 0.0f, 0.0f, 0.0f});
    for (int step = 0; step < 120; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }
    REQUIRE(physics->GetVehicleTelemetry(truck, tel));
    CHECK(tel.forwardSpeed > 4.5f);
    for (int w = 0; w < 8; ++w)
    {
        const float rimSpeed = tel.wheelAngularVelocity[static_cast<size_t>(w)] * cfg.WheelRadius;
        INFO("shallow snow wheel " << w << " rimSpeed=" << rimSpeed << " fwd=" << tel.forwardSpeed);
        CHECK(std::abs(rimSpeed - tel.forwardSpeed) < 0.90f);
    }

    // 4. Handbrake arrest from speed: all 8 wheels (including steered front axles) clamp to zero spin.
    physics->SetVehicleInput(truck, {0.0f, 0.0f, 0.0f, 1.0f});
    for (int step = 0; step < 120; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }
    REQUIRE(physics->GetVehicleTelemetry(truck, tel));
    CHECK(std::abs(tel.forwardSpeed) < 0.15f);
    for (int w = 0; w < 8; ++w)
    {
        INFO("handbrake wheel " << w << " omega=" << tel.wheelAngularVelocity[static_cast<size_t>(w)]);
        CHECK(std::abs(tel.wheelAngularVelocity[static_cast<size_t>(w)]) < 0.08f);
    }

    // 5. Progressive hydraulic steering ramp: 1 frame barely turns; full lock takes ~0.5 s.
    float steerState = 0.0f;
    steerState = FTransporterVehicle::StepSteering(steerState, 1.0f, 0.0f, 1.0f / 60.0f);
    physics->SetVehicleInput(truck, {0.0f, steerState, 0.0f, 1.0f});
    physics->Tick(1.0 / 60.0);
    REQUIRE(physics->GetVehicleTelemetry(truck, tel));
    REQUIRE(tel.wheelSteerAngle.size() == 8);
    CHECK(std::abs(tel.wheelSteerAngle[0]) < glm::radians(3.0f));
    for (int step = 0; step < 34; ++step)
    {
        steerState = FTransporterVehicle::StepSteering(steerState, 1.0f, 0.0f, 1.0f / 60.0f);
        physics->SetVehicleInput(truck, {0.0f, steerState, 0.0f, 1.0f});
        physics->Tick(1.0 / 60.0);
    }
    REQUIRE(physics->GetVehicleTelemetry(truck, tel));
    CHECK(std::abs(tel.wheelSteerAngle[0]) == Catch::Approx(glm::radians(30.0f)).margin(glm::radians(1.5f)));

    physics->RemoveVehicle(truck);
    physics->RemoveBody(floor);
}

TEST_CASE_METHOD(EngineTestFixture, "NextWandering rollover is unconstrained after leaving a ledge",
                 "[GPU][Integration][Physics][Vehicle][Wandering]")
{
    using namespace NextWandering;
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);
    physics->OnSceneStarted();
    const auto truck = physics->CreateWheeledVehicle(
        FTransporterVehicle::BuildVehicleSettings({0, 14, 0}, glm::quat(1,0,0,0), {}));
    REQUIRE(truck != invalidNextVehicleId);
    // Start upright, with roll momentum and no ground contact. The old 85 degree
    // cone arrested rotation even in free fall.
    physics->SetBodyVelocity(physics->GetVehicleBodyID(truck), {}, {3.f,0,0});
    float minUp = 1.f;
    for (int step = 0; step < 63; ++step)
    {
        physics->Tick(1.0 / 60.0);
        glm::vec3 position;
        glm::quat rotation;
        REQUIRE(physics->GetVehicleBodyTransform(truck, position, rotation));
        minUp = std::min(minUp, (rotation * glm::vec3(0,1,0)).y);
    }
    CHECK(minUp < -0.8f);
    physics->RemoveVehicle(truck);
}

TEST_CASE_METHOD(EngineTestFixture, "Wheeled vehicle render pose interpolates smoothly across 120Hz and 45Hz frames",
                 "[GPU][Integration][Physics][Vehicle][Wandering]")
{
    using namespace NextWandering;
    auto* physics = engine_->GetPhysicsEngine();
    REQUIRE(physics != nullptr);
    physics->OnSceneStarted();

    const NextBodyID floor =
        physics->CreateBoxBody({0.0f, -0.5f, 0.0f}, {1200.0f, 0.5f, 1200.0f}, NextMotionType::Static);

    const FVehicleConfig cfg{};
    const FNextVehicleSettings settings = FTransporterVehicle::BuildVehicleSettings(
        {0.0f, FTransporterVehicle::kChassisOriginHeight + 0.18f, 0.0f},
        glm::quat(1.0f, 0.0f, 0.0f, 0.0f), cfg);
    const NextVehicleID truck = physics->CreateWheeledVehicle(settings);
    REQUIRE(truck != invalidNextVehicleId);
    physics->SetVehicleAllWheelDrive(truck, true);
    physics->SetVehicleInput(truck, {1.0f, 0.0f, 0.0f, 0.0f});

    // Build steady cruising speed (~6+ m/s) at 60 Hz before switching to non-60Hz frame steps.
    for (int step = 0; step < 150; ++step)
    {
        physics->Tick(1.0 / 60.0);
    }
    FNextVehicleTelemetry tel{};
    REQUIRE(physics->GetVehicleTelemetry(truck, tel));
    REQUIRE(tel.forwardSpeed > 5.0f);

    // 1. 120 Hz frames (alternating 0 and 1 fixed physics steps): interpolated body X and wheel spin
    //    must advance smoothly on EVERY frame, including the 0-physics-step half frames.
    glm::vec3 prevRenderPos{};
    glm::quat prevRenderRot{};
    glm::vec3 prevWheelPos{};
    glm::quat prevWheelRot{};
    REQUIRE(physics->GetVehicleInterpolatedBodyTransform(truck, prevRenderPos, prevRenderRot));
    REQUIRE(physics->GetVehicleInterpolatedWheelLocalTransform(truck, 0, prevWheelPos, prevWheelRot));

    std::vector<float> steps120;
    for (int frame = 0; frame < 20; ++frame)
    {
        physics->Tick(1.0 / 120.0);
        glm::vec3 pos{};
        glm::quat rot{};
        glm::vec3 wPos{};
        glm::quat wRot{};
        REQUIRE(physics->GetVehicleInterpolatedBodyTransform(truck, pos, rot));
        REQUIRE(physics->GetVehicleInterpolatedWheelLocalTransform(truck, 0, wPos, wRot));

        const float dx = pos.x - prevRenderPos.x;
        const float wheelDot = std::clamp(std::abs(glm::dot(prevWheelRot, wRot)), 0.0f, 1.0f);
        const float wheelAngleDelta = 2.0f * std::acos(wheelDot);
        INFO("120Hz frame " << frame << " dx=" << dx << " wheelAngleDelta=" << wheelAngleDelta);
        CHECK(dx > 0.02f);
        CHECK(wheelAngleDelta > 0.02f);
        steps120.push_back(dx);

        prevRenderPos = pos;
        prevRenderRot = rot;
        prevWheelPos = wPos;
        prevWheelRot = wRot;
    }
    const float min120 = *std::min_element(steps120.begin(), steps120.end());
    const float max120 = *std::max_element(steps120.begin(), steps120.end());
    CHECK(max120 < min120 * 1.35f);

    // 2. 45 Hz frames (alternating 1 and 2 fixed physics steps): interpolated displacement stays
    //    strictly monotonic and smooth across single-step and double-step catch-up frames.
    std::vector<float> steps45;
    for (int frame = 0; frame < 18; ++frame)
    {
        physics->Tick(1.0 / 45.0);
        glm::vec3 pos{};
        glm::quat rot{};
        REQUIRE(physics->GetVehicleInterpolatedBodyTransform(truck, pos, rot));
        const float dx = pos.x - prevRenderPos.x;
        INFO("45Hz frame " << frame << " dx=" << dx);
        CHECK(dx > 0.05f);
        steps45.push_back(dx);
        prevRenderPos = pos;
    }
    const float min45 = *std::min_element(steps45.begin(), steps45.end());
    const float max45 = *std::max_element(steps45.begin(), steps45.end());
    CHECK(max45 < min45 * 1.35f);

    // 3. Teleporting via SetVehicleBodyTransform resets interpolation immediately (no smear from old pose).
    physics->Tick(1.0 / 120.0); // leave a non-zero sub-step remainder in the accumulator
    const glm::vec3 warpPos(120.0f, 3.0f, -45.0f);
    const glm::quat warpRot(1.0f, 0.0f, 0.0f, 0.0f);
    physics->SetVehicleBodyTransform(truck, warpPos, warpRot);
    glm::vec3 afterWarpPos{};
    glm::quat afterWarpRot{};
    REQUIRE(physics->GetVehicleInterpolatedBodyTransform(truck, afterWarpPos, afterWarpRot));
    CHECK(glm::distance(afterWarpPos, warpPos) < 1.0e-4f);

    physics->RemoveVehicle(truck);
    physics->RemoveBody(floor);
}

TEST_CASE_METHOD(EngineTestFixture, "Scene node proxy upload reflects same-frame transform changes without 1-frame lag",
                 "[GPU][Integration][Scene][Wandering]")
{
    auto findRenderableNode = [](Assets::Scene& scene) -> Assets::Node*
    {
        for (auto* render : scene.Components<Runtime::RenderComponent>())
        {
            if (render && render->GetOwner() && render->IsDrawable())
            {
                return render->GetOwner();
            }
        }
        return nullptr;
    };

    engine_->RequestLoadScene({.filename = "assets/models/playground.glb"});
    Assets::Node* node = nullptr;
    for (int i = 0; i < 1200 && node == nullptr; ++i)
    {
        Simulate(1);
        node = findRenderableNode(engine_->GetScene());
    }
    REQUIRE(node != nullptr);
    Simulate(3);

    Assets::Scene& scene = engine_->GetScene();
    const glm::vec3 beforeWorld = node->WorldTranslation();
    const glm::vec3 delta(2.25f, 0.0f, -1.5f);
    node->SetTranslation(node->Translation() + delta);
    node->RecalcTransform(true);
    const glm::vec3 expectedWorld = node->WorldTranslation();
    scene.MarkTransformDirty();

    // A single frame tick must upload the new transform into the active GPU proxy snapshot.
    Simulate(1);

    const Assets::NodeProxy* matchedProxy = nullptr;
    for (const Assets::NodeProxy& proxy : scene.GetNodeProxies())
    {
        if (proxy.instanceId == node->GetInstanceId())
        {
            matchedProxy = &proxy;
            break;
        }
    }
    REQUIRE(matchedProxy != nullptr);
    const glm::vec3 renderedWorld(matchedProxy->worldTS[3]);
    CHECK(glm::distance(renderedWorld, expectedWorld) < 1.0e-3f);
    const glm::vec3 reprojectedPrev = glm::vec3(matchedProxy->combinedPrevTS * glm::vec4(renderedWorld, 1.0f));
    CHECK(glm::distance(reprojectedPrev, beforeWorld) < 1.0e-3f);
}
