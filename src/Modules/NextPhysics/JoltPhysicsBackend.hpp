#pragma once

#include "Engine/Runtime/Subsystems/NextPhysics.hpp"

struct FNextPhysicsContext;

namespace Modules::Physics
{
    class FJoltPhysicsBackend final : public NextPhysics
    {
    public:
        FJoltPhysicsBackend();
        ~FJoltPhysicsBackend() override;

        void Start() override;
        void KickTick(double deltaSeconds) override;
        bool TryCompleteTick() override;
        void CompleteTick() override;
        void Stop() override;
        void SetPaused(bool paused) override;
        bool IsPaused() const override { return paused_; }
        float GetInterpolationAlpha() const override;

        NextBodyID CreateSphereBody(glm::vec3 position, float radius, NextMotionType motionType) override;
        NextBodyID CreateBoxBody(glm::vec3 position, glm::vec3 extent, NextMotionType motionType) override;
        NextBodyID CreateBoxBody(glm::vec3 position, glm::quat rotation, glm::vec3 extent,
                                 NextMotionType motionType) override;
        NextBodyID CreateMeshBody(const NextMeshShapeHandle& meshShape, glm::vec3 position,
                                  glm::quat rotation, glm::vec3 scale, NextMotionType motionType,
                                  NextObjectLayer layer) override;
        NextBodyID CreatePlaneBody(glm::vec3 position, glm::vec3 normal, NextMotionType motionType) override;
        NextMeshShapeHandle CreateMeshShape(Assets::Model& model) override;
        bool CookMeshShape(const NextMeshShapeHandle& meshShape) override;

        void AddForceToBody(NextBodyID bodyID, const glm::vec3& force) override;
        void AddForceAtPosition(NextBodyID bodyID, const glm::vec3& force, const glm::vec3& worldPoint) override;
        void MoveKinematicBody(NextBodyID bodyID, const glm::vec3& position,
                               const glm::quat& rotation, float deltaSeconds) override;
        void SetBodyTransform(NextBodyID bodyID, const glm::vec3& position,
                              const glm::quat& rotation, bool resetVelocity) override;
        void SetBodyVelocity(NextBodyID bodyID, const glm::vec3& linearVelocity,
                             const glm::vec3& angularVelocity) override;
        FNextPhysicsBody* GetBody(NextBodyID bodyID) override;
        FNextPhysicsBodyStats GetBodyStats() const override;
        uint64_t GetAllocatedMemoryBytes() const override;
        FNextPhysicsDebugState GetBodyDebugState(NextBodyID bodyID) const override;
        glm::vec4 GetBodyDebugColor(NextBodyID bodyID) const override;
        void RemoveBody(NextBodyID bodyID) override;
        void SetBodyActive(NextBodyID bodyID, bool active) override;
        void DrawDebugBodies() const override;
        void OnSceneStarted() override;
        void OnSceneDestroyed() override;
        std::unique_ptr<INextCharacterControllerBackend> CreateCharacterController(
            const FCharacterControllerSettings& settings) override;
        NextVehicleID CreateWheeledVehicle(const FNextVehicleSettings& settings) override;
        void RemoveVehicle(NextVehicleID vehicleID) override;
        void SetVehicleInput(NextVehicleID vehicleID, const FNextVehicleInput& input) override;
        void SetVehicleDiffLock(NextVehicleID vehicleID, bool locked) override;
        void SetVehicleAllWheelDrive(NextVehicleID vehicleID, bool enabled) override;
        bool GetVehicleTelemetry(NextVehicleID vehicleID, FNextVehicleTelemetry& telemetry) const override;
        bool GetVehicleBodyTransform(NextVehicleID vehicleID, glm::vec3& position, glm::quat& rotation) override;
        bool GetVehicleInterpolatedBodyTransform(NextVehicleID vehicleID, glm::vec3& position,
                                                 glm::quat& rotation) override;
        bool GetVehicleWheelLocalTransform(NextVehicleID vehicleID, int wheel, glm::vec3& position,
                                           glm::quat& rotation) override;
        bool GetVehicleInterpolatedWheelLocalTransform(NextVehicleID vehicleID, int wheel, glm::vec3& position,
                                                       glm::quat& rotation) override;
        NextBodyID GetVehicleWheelContactBody(NextVehicleID vehicleID, int wheel) override;
        void SetVehicleWheelFrictionScale(NextVehicleID vehicleID, int wheel, float longitudinal,
                                          float lateral) override;
        void SetVehicleBodyTransform(NextVehicleID vehicleID, const glm::vec3& position,
                                     const glm::quat& rotation) override;
        // Local body anchors, angular limits in radians. Removing either vehicle releases the link.
        bool LinkVehicles(NextVehicleID tow, NextVehicleID follower, glm::vec3 hitch, glm::vec3 pin, glm::vec3 angularLimits) override;
        void SetVehicleMass(NextVehicleID id, float kg) override;
        bool OverlapsBox(glm::vec3 center, glm::quat rotation, glm::vec3 halfSize, NextBodyID ignore, NextBodyID other) override;
        NextBodyID GetVehicleBodyID(NextVehicleID vehicleID) const override;

    private:
        struct FPendingBodyState
        {
            NextBodyID id;
            glm::vec3 position;
            glm::quat rotation;
            glm::vec3 velocity;
        };

        struct FKinematicTarget
        {
            NextBodyID id;
            glm::vec3 position;
            glm::quat rotation;
        };

        struct FPendingUpdate
        {
            std::vector<FPendingBodyState> bodies;
            uint32_t errorMask{};
            uint32_t activeBodyCount{};
            uint32_t collisionSteps{};
        };

        NextBodyID AddBodyInternal(FNextPhysicsBody& body);

        std::unique_ptr<FNextPhysicsContext> context_;
        std::unordered_map<NextBodyID, FNextPhysicsBody> bodies_;
        double accumulatedTime_{};
        uint64_t updateCallCount_{};
        uint64_t simulatedStepCount_{};
        uint32_t lastUpdateErrorMask_{};
        uint32_t pendingBodyAddCount_{};
        uint32_t previousActiveRigidBodyCount_{};
        std::vector<NextBodyID> dynamicBodyIds_;
        std::vector<NextBodyID> pendingDynamicBodyIds_;
        std::unordered_map<NextBodyID, FKinematicTarget> pendingKinematicTargets_;
        std::unordered_set<NextBodyID> rejectedKinematicTargets_;
        FPendingUpdate pendingUpdate_;
        bool updatePending_ = false;
        bool updatePublished_ = false;
        bool paused_ = false;
        struct FVehicleData;
        std::unordered_map<NextVehicleID, std::unique_ptr<FVehicleData>> vehicles_;
        NextVehicleID nextVehicleID_ = 1;
    };
}
