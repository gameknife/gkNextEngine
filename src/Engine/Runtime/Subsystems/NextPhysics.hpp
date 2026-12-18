#pragma once

#include <glm/glm.hpp>
#include <glm/detail/type_quat.hpp>

#include "Engine/Assets/AssetsFwd.hpp"
#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/Subsystems/CharacterPhysics.hpp"

enum class ENextBodyShape
{
    Box,
    Sphere,
    Capsule,
    Cylinder,
    Cone,
    ConvexHull,
    ConvexDecomposition,
    HeightField,
    Mesh,
    SoftBody
};

struct FNextPhysicsBody
{
    glm::vec3 position;
    glm::quat rotation;
    glm::vec3 velocity;
    ENextBodyShape shape;
    NextBodyID bodyID;
    NextMotionType motionType;
};

struct FNextPhysicsDebugState
{
    NextMotionType motionType = NextMotionType::Static;
    NextObjectLayer objectLayer = NextLayers::NON_MOVING;
    bool isActive = false;
    bool isValid = false;
};

struct FNextPhysicsBodyStats
{
    size_t total = 0;
    size_t dynamic = 0;
    size_t kinematic = 0;
    size_t staticBodies = 0;
    uint64_t updateCalls = 0;
    uint64_t simulatedSteps = 0;
};

using NextVehicleID = uint32_t;
constexpr NextVehicleID invalidNextVehicleId = 0;

struct FNextWheelSettings
{
    glm::vec3 position{0.0f};
    float radius = 0.5f;
    float width = 0.36f;
    float suspensionMin = 0.12f;
    float suspensionMax = 0.42f;
    bool steered = false;
    bool driven = false;
    float steerAngleScale = 1.0f;
    float suspensionFrequency = 1.5f;
    float suspensionDamping = 0.5f;
    float suspensionPreload = 0.0f;
    // Heavy vehicles need wheel inertia and brake torques scaled to their mass/radius;
    // <= 0 (or < 0 for handbrake) preserves the backend's legacy passenger-car defaults.
    float inertia = 0.0f;
    float angularDamping = 0.2f;
    float maxBrakeTorque = 1500.0f;
    float maxHandBrakeTorque = -1.0f;
    std::vector<glm::vec2> longitudinalFriction;
    std::vector<glm::vec2> lateralFriction;
};

struct FNextVehicleEngineSettings
{
    float maxTorque = 0.0f;
    float minRPM = 700.0f;
    float maxRPM = 3000.0f;
    float inertia = 1.0f;
    float angularDamping = 0.2f;
    std::vector<glm::vec2> normalizedTorque{{0.0f, 0.72f}, {0.4f, 1.0f}, {0.72f, 0.82f}, {1.0f, 0.35f}};
};

struct FNextVehicleTransmissionSettings
{
    bool automatic = true;
    std::vector<float> gearRatios{3.8f, 2.4f, 1.55f, 1.0f, 0.72f};
    float reverseRatio = -3.5f;
    float shiftUpRPM = 2600.0f;
    float shiftDownRPM = 1300.0f;
    float clutchStrength = 18.0f;
    float switchTime = 0.5f;
    float clutchReleaseTime = 0.3f;
    float switchLatency = 0.5f;
    float differentialRatio = 3.42f;
};

struct FNextVehicleSettings
{
    glm::vec3 chassisHalfExtent{3.1f, 0.55f, 1.05f};
    float mass = 3500.0f;
    float maxEngineTorque = 900.0f;
    float maxSteerAngleDeg = 32.0f;
    glm::vec3 centerOfMassOffset{0.0f, -0.35f, 0.0f};
    float frontAntiRollStiffness = 0.0f;
    float rearAntiRollStiffness = 0.0f;
    FNextVehicleEngineSettings engine;
    FNextVehicleTransmissionSettings transmission;
    std::vector<FNextWheelSettings> wheels;
    glm::vec3 initialPosition{0.0f, 1.2f, 0.0f};
    glm::quat initialRotation{1.0f, 0.0f, 0.0f, 0.0f};
    float maxPitchRollDegrees = 85.f; // 180 disables the upright constraint.
};

struct FNextVehicleInput
{
    float throttle = 0.0f;
    float steer = 0.0f;
    float brake = 0.0f;
    float handbrake = 0.0f;
};

struct FNextWheelContact
{
    NextBodyID Body;
    glm::vec3 Position{0.0f};
    glm::vec3 Normal{0.0f, 1.0f, 0.0f};
};

struct FNextVehicleTelemetry
{
    int gear = 0;
    float rpm = 0.0f;
    float maxRPM = 0.0f;
    float engineTorque = 0.0f;
    float forwardSpeed = 0.0f;
    std::vector<float> wheelSlip;
    std::vector<bool> wheelContact;
    std::vector<float> wheelAngularVelocity;
    std::vector<float> wheelSteerAngle;
    std::vector<FNextWheelContact> wheelGround;
};

class NextPhysics
{
public:
    GK_NON_COPIABLE(NextPhysics)

    NextPhysics() = default;
    virtual ~NextPhysics() = default;

    virtual void Start() = 0;
    virtual void KickTick(double deltaSeconds) = 0;
    virtual bool TryCompleteTick() = 0;
    virtual void CompleteTick() = 0;
    void Tick(double deltaSeconds)
    {
        CompleteTick();
        KickTick(deltaSeconds);
        CompleteTick();
    }
    virtual void Stop() = 0;
    virtual void SetPaused(bool paused) = 0;
    virtual bool IsPaused() const = 0;
    // Fraction in [0, 1] of the fixed simulation step remaining in the accumulator after the last
    // step, used to interpolate dynamic/vehicle render poses smoothly across non-60Hz display rates.
    virtual float GetInterpolationAlpha() const = 0;
    
    virtual NextBodyID CreateSphereBody(glm::vec3 position, float radius, NextMotionType motionType) = 0;
    virtual NextBodyID CreateBoxBody(glm::vec3 position, glm::vec3 extent, NextMotionType motionType) = 0;
    virtual NextBodyID CreateBoxBody(glm::vec3 position, glm::quat rotation, glm::vec3 extent,
                                     NextMotionType motionType) = 0;
    virtual NextBodyID CreateMeshBody(const NextMeshShapeHandle& meshShape, glm::vec3 position,
                                      glm::quat rotation, glm::vec3 scale, NextMotionType motionType,
                                      NextObjectLayer layer) = 0;
    virtual NextBodyID CreatePlaneBody(glm::vec3 position, glm::vec3 normal, NextMotionType motionType) = 0;
    virtual NextMeshShapeHandle CreateMeshShape(Assets::Model& model) = 0;
    // Builds the backend's collision representation for a shape produced by CreateMeshShape, and
    // reports whether the result is usable. Both calls only touch the shape itself -- never the
    // physics world -- so a caller holding one handle per model may run them on worker threads.
    // CreateMeshBody cooks on demand anyway; doing it here just moves the cost off the load path.
    virtual bool CookMeshShape(const NextMeshShapeHandle& meshShape) = 0;

    virtual void AddForceToBody(NextBodyID bodyID, const glm::vec3& force) = 0;
    virtual void AddForceAtPosition(NextBodyID bodyID, const glm::vec3& force, const glm::vec3& worldPoint) = 0;

    virtual void MoveKinematicBody(NextBodyID bodyID, const glm::vec3& position,
                                   const glm::quat& rotation, float deltaSeconds) = 0;
    virtual void SetBodyTransform(NextBodyID bodyID, const glm::vec3& position,
                                  const glm::quat& rotation, bool resetVelocity) = 0;
    virtual void SetBodyVelocity(NextBodyID bodyID, const glm::vec3& linearVelocity,
                                 const glm::vec3& angularVelocity) = 0;

    virtual FNextPhysicsBody* GetBody(NextBodyID bodyID) = 0;
    virtual FNextPhysicsBodyStats GetBodyStats() const = 0;
    virtual uint64_t GetAllocatedMemoryBytes() const { return 0; }
    virtual FNextPhysicsDebugState GetBodyDebugState(NextBodyID bodyID) const = 0;
    virtual glm::vec4 GetBodyDebugColor(NextBodyID bodyID) const = 0;
    virtual void RemoveBody(NextBodyID bodyID) = 0;

    virtual void SetBodyActive(NextBodyID bodyID, bool active) = 0;
    virtual void DrawDebugBodies() const = 0;

    virtual void OnSceneStarted() = 0;
    virtual void OnSceneDestroyed() = 0;
    virtual std::unique_ptr<INextCharacterControllerBackend> CreateCharacterController(
        const FCharacterControllerSettings& settings) = 0;
    virtual NextVehicleID CreateWheeledVehicle(const FNextVehicleSettings& settings) = 0;
    virtual void RemoveVehicle(NextVehicleID vehicleID) = 0;
    virtual void SetVehicleInput(NextVehicleID vehicleID, const FNextVehicleInput& input) = 0;
    virtual void SetVehicleDiffLock(NextVehicleID vehicleID, bool locked) = 0;
    virtual void SetVehicleAllWheelDrive(NextVehicleID vehicleID, bool enabled) = 0;
    virtual bool GetVehicleTelemetry(NextVehicleID vehicleID, FNextVehicleTelemetry& telemetry) const = 0;
    virtual bool GetVehicleBodyTransform(NextVehicleID vehicleID, glm::vec3& position, glm::quat& rotation) = 0;
    virtual bool GetVehicleInterpolatedBodyTransform(NextVehicleID vehicleID, glm::vec3& position,
                                                     glm::quat& rotation) = 0;
    virtual bool GetVehicleWheelLocalTransform(NextVehicleID vehicleID, int wheel, glm::vec3& position,
                                               glm::quat& rotation) = 0;
    virtual bool GetVehicleInterpolatedWheelLocalTransform(NextVehicleID vehicleID, int wheel, glm::vec3& position,
                                                           glm::quat& rotation) = 0;
    virtual NextBodyID GetVehicleWheelContactBody(NextVehicleID vehicleID, int wheel) = 0;
    virtual void SetVehicleWheelFrictionScale(NextVehicleID vehicleID, int wheel, float longitudinal,
                                              float lateral) = 0;
    virtual void SetVehicleBodyTransform(NextVehicleID vehicleID, const glm::vec3& position,
                                         const glm::quat& rotation) = 0;
    // Local body anchors, angular limits in radians. Removing either vehicle releases the link.
    virtual bool LinkVehicles(NextVehicleID tow, NextVehicleID follower, glm::vec3 hitch, glm::vec3 pin, glm::vec3 angularLimits) = 0;
    virtual void SetVehicleMass(NextVehicleID id, float kg) = 0;
    virtual bool OverlapsBox(glm::vec3 center, glm::quat rotation, glm::vec3 halfSize, NextBodyID ignore, NextBodyID other) = 0;
    virtual NextBodyID GetVehicleBodyID(NextVehicleID vehicleID) const = 0;
};
