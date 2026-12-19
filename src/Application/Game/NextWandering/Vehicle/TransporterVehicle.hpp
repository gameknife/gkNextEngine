#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
#include "Application/Game/NextWandering/World/ConvoySystem.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include "Application/Game/NextWandering/Vehicle/TruckSetup.hpp"

#include "Application/Game/NextWandering/World/RutField.hpp"
#include "Application/Game/NextWandering/World/TrailPath.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    enum class EGearMode : uint8_t
    {
        Reverse = 0,
        Neutral = 1,
        Low = 2,
        Auto = 3,
        High = 4,
    };

    struct FDriveInput
    {
        float Throttle = 0.0f; // 0..1
        float Brake = 0.0f;    // 0..1
        float Steer = 0.0f;    // -1 (left) .. +1 (right)
        bool Handbrake = false;
        float HitchAngle = -1.f; // degrees, negative when uncoupled
        float ServiceBrake = 0.f; // braking only, never engages Auto reverse
    };

    // Pure transfer-case state machine (tested directly in Catch2 unit tests).
    struct FDrivetrainState
    {
        EGearMode Gear = EGearMode::Auto;
        bool Awd = false;
        bool DiffLock = false;
        bool Parked = false;

        void SetGear(EGearMode next);
        void ToggleAwd();
        // DiffLock is strictly interlocked to Low / Reverse gears only (SnowRunner rule).
        bool TryToggleDiffLock(std::string* outReason = nullptr);
        bool IsDiffLockAllowed() const;

        const char* GearShortName() const;
        const char* GearCode() const;

        FNextVehicleInput BuildPhysicsInput(const FDriveInput& input, float forwardSpeed,
                                            bool hasFuel, bool& outEffectiveReverse,
                                            bool holdBrakeToStop = false) const;
    };

    // Variable payload on an existing body. Do not rebuild a live articulated joint.
    struct FLoadTransfer
    {
        float AppliedKg = -1.f;
        glm::vec3 LastVelocity{0.f};
        glm::vec3 Accel{0.f};
        bool Sampled = false;

        void Tick(NextPhysics& physics, NextVehicleID id, float dt, float tare, glm::vec3 empty,
                  FPayload payload, glm::vec3 pos, glm::quat rotation);
    };

    class FTransporterVehicle final
    {
    public:
        static constexpr int kWheelCount = 8;
        static constexpr float kChassisOriginHeight = 1.45f; // physics center height above wheel-bottom ground plane

        // Deterministic spatial nearest-neighbor matching of 8 wheel local coordinates to Jolt slots 0..7
        // (4 axles front->rear, left (-Z) then right (+Z) per axle).
        static std::array<int, kWheelCount> MapWheelNodesToSlots(const std::vector<glm::vec3>& localPositions);

        // Rate-limited hydraulic steering step with speed-dependent max-angle taper and self-centering.
        static float StepSteering(float currentSteer, float targetSteer, float forwardSpeedMs, float deltaSeconds,
                                  float steerRate = 2.0f, float returnRate = 1.7f);

        // Builds the Jolt 8x8 heavy-transporter settings from config (exposed for physics integration tests).
        static FNextVehicleSettings BuildVehicleSettings(const glm::vec3& bodyPos, const glm::quat& bodyRot,
                                                         const FVehicleConfig& cfg, FTruckSetup setup = {});

        bool Enter(NextPhysics* physics, int transporterIndex, const FTransporterNodeSet& rig,
                   const FConvoyPose& pose, const FVehicleConfig& cfg,
                   const std::unordered_set<uint32_t>& iceBridgeBodies,
                   const std::unordered_set<uint32_t>& deckBodies = {}, FTruckSetup setup = {});
        bool Refit(NextPhysics* physics, FTruckSetup setup);
        FTruckSetup Setup() const { return setup_; }
        void Exit(NextPhysics* physics);

        void Tick(float deltaSeconds, NextPhysics* physics, const std::vector<Runtime::TerrainComponent*>& terrains,
                  const FDriveInput& input, bool infiniteFuel, bool winchReeling = false);

        void Recover(NextPhysics* physics, const glm::vec3& groundPos, const glm::quat& rot);
        void Refuel(float liters);
        void SetFuel(float liters);
        void SetExpedition(bool enabled) { expedition_ = enabled; }
        void SetDamage(float damage) { damage_ = damage; }
        // Bay occupancy 0..1: a loaded truck burns more fuel and ploughs deeper snow.
        void SetCargoLoad(float load, FPayload payload, float towedKg)
        {
            cargoLoad_ = load;
            towedKg_ = towedKg;
            payload_ = payload;
        }
        float PayloadKg() const { return payload_.Kg; }
        float MassKg() const { return setup_.Tare(config_.MassKg) + payload_.Kg; }
        glm::vec3 LoadCenter() const { return payload_.Center(setup_.Tare(config_.MassKg), setup_.EmptyCenter(config_.CenterOfMassOffset)); }
        glm::vec3 BodyAcceleration() const { return glm::conjugate(bodyRot_) * transfer_.Accel; }
        bool Overturned() const { return (bodyRot_ * glm::vec3(0, 1, 0)).y < 0.38f; }
        glm::vec3 RideMotion() const { return ride_; }
        float CargoLoad() const { return cargoLoad_; }

        void SetGear(EGearMode gear);
        void TogglePark() { drivetrain_.Parked = !drivetrain_.Parked; }
        void ShiftUp();
        void ShiftDown();
        void ToggleAwd();
        bool TryToggleDiffLock(std::string* outReason = nullptr);

        bool IsActive() const { return active_; }
        int TransporterIndex() const { return transporterIndex_; }
        NextVehicleID VehicleId() const { return vehicleId_; }
        NextBodyID BodyId(NextPhysics* physics) const;

        glm::vec3 BodyPosition() const { return bodyPos_; }
        glm::quat BodyRotation() const { return bodyRot_; }
        glm::vec3 GroundPosition() const { return bodyPos_ - bodyRot_ * glm::vec3(0.0f, kChassisOriginHeight, 0.0f); }
        glm::vec3 RenderBodyPosition() const { return renderBodyPos_; }
        glm::quat RenderBodyRotation() const { return renderBodyRot_; }
        glm::vec3 RenderGroundPosition() const
        {
            return renderBodyPos_ - renderBodyRot_ * glm::vec3(0.0f, kChassisOriginHeight, 0.0f);
        }
        float ForwardSpeedMs() const { return forwardSpeed_; }
        float SpeedKmh() const { return std::abs(forwardSpeed_) * 3.6f; }
        void ClearRuts() { ruts_ = {}; }
        // Lanes of firm authored trails: deep snow inside them drives like packed crust.
        void SetTrailLanes(std::shared_ptr<const FTrailLanes> lanes) { trailLanes_ = std::move(lanes); }
        float RutDepth() const { return rutDepth_; }
        const auto& WheelRuts() const { return wheelRuts_; }
        float CurrentSteer() const { return currentSteer_; }
        float Throttle() const { return std::abs(currentThrottle_); }
        float Rpm() const { return telemetry_.rpm; }
        float FuelLiters() const { return fuelLiters_; }
        float FuelCapacity() const { return fuelCapacity_; }
        float FuelBurnLPerMin() const { return fuelBurnLPerMin_; }
        float Brake() const { return brake_; }
        bool HandbrakeActive() const { return handbrakeActive_; }
        const FDrivetrainState& Drivetrain() const { return drivetrain_; }

        ESurfaceType DominantSurface() const { return dominantSurface_; }
        const std::array<ESurfaceType, kWheelCount>& WheelSurfaces() const { return wheelSurfaces_; }
        const std::array<float, kWheelCount>& WheelSlips() const { return wheelSlips_; }
        const std::array<float, kWheelCount>& WheelSinks() const { return wheelSinks_; }
        const std::array<bool, kWheelCount>& WheelContacts() const { return wheelContacts_; }
        // Wheel hub centres in world space as of the last tick. Unlike the contact point, which
        // slides across the tread as the tyre rolls over facets, a hub follows a smooth path.
        const std::array<glm::vec3, kWheelCount>& WheelCenters() const { return wheelCenters_; }
        const Assets::Node* RenderWheel(int slot) const { return orderedWheels_[slot].get(); }
        static constexpr float scoutWheelRadius = 0.578f;
        static constexpr float scoutWheelWidth = 0.394f;
        const FNextVehicleTelemetry& Telemetry() const { return telemetry_; }
        uint32_t PoseRevision() const { return poseRevision_; }

        // Body-space winch hook points (front bumper, rear hitch, left rail, right rail).
        static glm::vec3 HookOffset(int hookIndex, bool scout);
        glm::vec3 WinchHookWorldPos(int hookIndex) const;
        glm::vec3 RenderWinchHookWorldPos(int hookIndex) const;
        static const char* WinchHookName(int hookIndex);
        static constexpr int kWinchHookCount = 4;

    private:
        void ApplyVisuals(NextPhysics* physics) const;
        void TickAttachments(float dt);
        void PoseAttachments() const;
        // Left/right flap hinges, then fore-aft and lateral antenna bend (radians).
        glm::vec4 bend_{0.f}, bendRate_{0.f};

        FPayload payload_;
        FLoadTransfer transfer_;
        // Visual secondary suspension: pitch, roll (radians), vertical travel (m).
        glm::vec3 ride_{0.f}, rideRate_{0.f};
        glm::quat rideRotation_{1.f, 0.f, 0.f, 0.f};
        glm::vec3 rideOffset_{0.f};
        float snowSettle_ = 0.f;
        FTruckSetup setup_;
        bool expedition_ = false;
        float damage_ = 0.f;
        bool active_ = false;
        uint32_t poseRevision_ = 0;
        int transporterIndex_ = -1;
        NextVehicleID vehicleId_ = invalidNextVehicleId;
        FTransporterNodeSet nodes_{};
        std::array<std::shared_ptr<Assets::Node>, kWheelCount> orderedWheels_{};
        std::unordered_set<uint32_t> iceBridgeBodies_;
        std::unordered_set<uint32_t> deckBodies_;
        float cargoLoad_ = 0.0f;
        float towedKg_ = 0.f;
        FVehicleConfig config_{};

        FDrivetrainState drivetrain_{};
        FNextVehicleTelemetry telemetry_{};
        glm::vec3 bodyPos_{0.0f};
        glm::quat bodyRot_{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 renderBodyPos_{0.0f};
        glm::quat renderBodyRot_{1.0f, 0.0f, 0.0f, 0.0f};
        float forwardSpeed_ = 0.0f;
        float currentSteer_ = 0.0f;
        float brake_ = 0.0f;
        float currentThrottle_ = 0.0f;
        bool brakeHoldUntilRelease_ = false;
        bool handbrakeActive_ = false;

        float fuelLiters_ = 320.0f;
        float fuelCapacity_ = 320.0f;
        float fuelBurnLPerMin_ = 0.0f;

        ESurfaceType dominantSurface_ = ESurfaceType::PackedRoad;
        std::array<ESurfaceType, kWheelCount> wheelSurfaces_{};
        std::array<float, kWheelCount> wheelSlips_{};
        FRutField ruts_;
        std::shared_ptr<const FTrailLanes> trailLanes_;
        float rutDepth_ = 0.f;
        std::array<float, kWheelCount> wheelRuts_{};
        std::array<float, kWheelCount> wheelSinks_{};
        std::array<bool, kWheelCount> wheelContacts_{};
        std::array<glm::vec3, kWheelCount> wheelCenters_{};
    };
}
