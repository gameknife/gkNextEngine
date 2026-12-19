#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>

namespace NextWandering
{
    namespace
    {
        constexpr float kAxleX[4] = {3.80f, 1.55f, -1.55f, -3.80f};
        constexpr float scoutHalfWheelbase = 1.76f;
        constexpr float scoutMaxSteerDeg = 37.f;
        constexpr float kHalfTrackZ = 1.55f;

        float MoveTowards(float current, float target, float maxDelta)
        {
            const float delta = target - current;
            if (std::abs(delta) <= maxDelta)
            {
                return target;
            }
            return current + std::copysign(maxDelta, delta);
        }
    }

    // ---- FDrivetrainState ----

    bool FDrivetrainState::IsDiffLockAllowed() const
    {
        return Gear == EGearMode::Low || Gear == EGearMode::Reverse;
    }

    void FDrivetrainState::SetGear(EGearMode next)
    {
        Gear = next;
        if (!IsDiffLockAllowed())
        {
            DiffLock = false;
        }
    }

    void FDrivetrainState::ToggleAwd()
    {
        Awd = !Awd;
    }

    bool FDrivetrainState::TryToggleDiffLock(std::string* outReason)
    {
        if (!IsDiffLockAllowed())
        {
            DiffLock = false;
            if (outReason)
            {
                *outReason = "差速锁仅限低速 L 或倒挡 R 开启";
            }
            return false;
        }
        DiffLock = !DiffLock;
        if (outReason)
        {
            *outReason = DiffLock ? "差速锁已锁止 (DIFF LOCK)" : "差速锁已断开";
        }
        return true;
    }

    const char* FDrivetrainState::GearShortName() const
    {
        if (Parked) return "P";
        switch (Gear)
        {
        case EGearMode::Reverse: return "R";
        case EGearMode::Neutral: return "N";
        case EGearMode::Low:     return "L";
        case EGearMode::Auto:    return "A";
        case EGearMode::High:    return "H";
        default:                 return "A";
        }
    }

    const char* FDrivetrainState::GearCode() const
    {
        if (Parked) return "P";
        switch (Gear)
        {
        case EGearMode::Reverse: return "R";
        case EGearMode::Neutral: return "N";
        case EGearMode::Low:     return "L";
        case EGearMode::Auto:    return "A";
        case EGearMode::High:    return "H";
        default:                 return "A";
        }
    }

    FNextVehicleInput FDrivetrainState::BuildPhysicsInput(const FDriveInput& input, float forwardSpeed,
                                                          bool hasFuel, bool& outEffectiveReverse,
                                                          bool holdBrakeToStop) const
    {
        FNextVehicleInput out{};
        out.steer = std::clamp(input.Steer, -1.0f, 1.0f);
        out.handbrake = input.Handbrake ? 1.0f : 0.0f;
        outEffectiveReverse = false;

        if (Parked)
        {
            out.handbrake = 1.f;
            out.brake = 1.f;
            return out;
        }
        if (!hasFuel || Gear == EGearMode::Neutral)
        {
            out.throttle = 0.0f;
            out.brake = std::clamp(input.Brake, 0.0f, 1.0f);
            return out;
        }

        const float thr = std::clamp(input.Throttle, 0.0f, 1.0f);
        const float brk = std::clamp(input.Brake, 0.0f, 1.0f);

        switch (Gear)
        {
        case EGearMode::Low:
        {
            // Crawling gear: metered low-end torque to grip mud/snow without spinning out, capped at ~22 km/h,
            // with progressive downhill engine braking when overspeeding on steep slopes.
            const float cap = 6.2f;
            const float limitScale = forwardSpeed > cap ? 0.0f : std::clamp((cap - forwardSpeed) / 1.5f, 0.25f, 1.0f);
            out.throttle = thr * 0.78f * limitScale;
            const float overspeed = std::max(0.0f, forwardSpeed - cap);
            const float engineBrake = std::clamp(overspeed * 0.28f, 0.0f, 0.65f);
            out.brake = std::max(brk, engineBrake);
            break;
        }
        case EGearMode::High:
        {
            // High range: strong cruising torque up to 22 m/s, softer from standstill.
            const float stallScale = std::clamp(0.45f + std::abs(forwardSpeed) * 0.12f, 0.45f, 1.0f);
            const float cap = 22.0f;
            out.throttle = forwardSpeed > cap ? 0.0f : thr * stallScale;
            out.brake = brk;
            break;
        }
        case EGearMode::Reverse:
        {
            outEffectiveReverse = true;
            const float cap = -6.0f;
            const float revInput = std::max(thr, brk);
            if (forwardSpeed > 0.5f)
            {
                out.throttle = 0.0f;
                out.brake = revInput;
            }
            else
            {
                out.throttle = forwardSpeed < cap ? 0.0f : -revInput * 0.72f;
                out.brake = 0.0f;
            }
            break;
        }
        case EGearMode::Auto:
        default:
        {
            if (thr > 0.05f && forwardSpeed < -0.35f)
            {
                // Braking out of reverse before accelerating forward.
                out.throttle = 0.0f;
                out.brake = thr;
            }
            else if (brk > 0.05f && thr < 0.05f)
            {
                if (!holdBrakeToStop && forwardSpeed <= 0.35f)
                {
                    outEffectiveReverse = true;
                    out.throttle = forwardSpeed < -6.5f ? 0.0f : -brk * 0.72f;
                    out.brake = 0.0f;
                }
                else
                {
                    // Pure service braking until stopped and S is released.
                    out.throttle = 0.0f;
                    out.brake = brk;
                }
            }
            else
            {
                const float cap = 17.5f;
                out.throttle = forwardSpeed > cap ? 0.0f : thr;
                out.brake = brk;
            }
            break;
        }
        }
        if (outEffectiveReverse && input.HitchAngle >= 0.f)
        {
            // Creeping backwards leaves enough time to correct a long trailer. Forward
            // drive stays unrestricted so the driver can pull a folded rig straight.
            const float risk = glm::smoothstep(48.f, 62.f, input.HitchAngle);
            const float limit = glm::mix(2.4f, 1.1f, glm::smoothstep(10.f, 48.f, input.HitchAngle));
            const float overspeed = -forwardSpeed - limit;
            out.throttle *= (1.f - risk) * (1.f - glm::smoothstep(-0.7f, 0.f, overspeed));
            out.brake = std::max({out.brake, risk * 0.8f, std::clamp(overspeed, 0.f, 0.5f)});
        }
        return out;
    }

    float FTransporterVehicle::StepSteering(float currentSteer, float targetSteer, float forwardSpeedMs,
                                            float deltaSeconds, float steerRate, float returnRate)
    {
        const float dt = std::max(0.0f, deltaSeconds);
        const float clampedCurrent = std::clamp(currentSteer, -1.0f, 1.0f);
        const float clampedTarget = std::clamp(targetSteer, -1.0f, 1.0f);
        const float speedAbs = std::abs(forwardSpeedMs);

        // Full lock at off-road speeds (<= 6 m/s); gently taper max angle at highway speeds for stability.
        const float highSpeedScale = std::clamp(1.0f - std::max(0.0f, speedAbs - 6.0f) * 0.03f, 0.58f, 1.0f);
        const float effectiveTarget = clampedTarget * highSpeedScale;

        float rate = std::max(0.2f, steerRate);
        if (std::abs(effectiveTarget) > 0.01f)
        {
            // Counter-steering across center is slightly brisker than cranking into full lock.
            if (effectiveTarget * clampedCurrent < -0.01f)
            {
                rate *= 1.5f;
            }
        }
        else
        {
            // Heavy hydraulic steering centers gently at standstill and quicker with caster torque at speed.
            const float baseReturn = std::max(0.2f, returnRate);
            rate = glm::mix(baseReturn, baseReturn + 1.5f, std::clamp(speedAbs / 10.0f, 0.0f, 1.0f));
        }

        return std::clamp(MoveTowards(clampedCurrent, effectiveTarget, rate * dt), -1.0f, 1.0f);
    }

    void FLoadTransfer::Tick(NextPhysics& physics, NextVehicleID id, float dt, float tare, glm::vec3 empty,
                             FPayload payload, glm::vec3 pos, glm::quat rotation)
    {
        const auto bodyId = physics.GetVehicleBodyID(id);
        const auto* body = physics.GetBody(bodyId);
        if (!body) return;
        const auto velocity = body->velocity;
        dt = std::clamp(dt, 0.001f, 0.08f);
        const auto a = Sampled ? (velocity - LastVelocity) / dt : glm::vec3(0);
        LastVelocity = velocity;
        Sampled = true;
        Accel = glm::mix(Accel, glm::clamp(a, glm::vec3(-14.f), glm::vec3(14.f)), 1.f - std::exp(-9.f * dt));
        if (payload.Kg != AppliedKg)
        {
            if (AppliedKg >= 0 || payload.Kg > 0) physics.SetVehicleMass(id, tare + payload.Kg);
            AppliedKg = payload.Kg;
        }
        if (payload.Kg <= 0) return;
        // Jolt scales mass and inertia around the original body centre. Transfer the gravity
        // and inertial moment to the loaded centre with a zero-net-force couple. This keeps
        // wheel mounts, parked poses and the fifth-wheel anchors in their original frame.
        const auto center = payload.Center(tare, empty);
        const auto force = (tare + payload.Kg) * (glm::vec3(0, -9.81f, 0) - Accel);
        physics.AddForceAtPosition(bodyId, force, pos + rotation * center);
        physics.AddForceAtPosition(bodyId, -force, pos + rotation * empty);
    }

    FNextVehicleSettings FTransporterVehicle::BuildVehicleSettings(const glm::vec3& bodyPos, const glm::quat& bodyRot,
                                                                   const FVehicleConfig& cfg, FTruckSetup setup)
    {
        FNextVehicleSettings settings{};
        settings.initialPosition = bodyPos;
        settings.initialRotation = glm::normalize(bodyRot);
        settings.chassisHalfExtent = {5.20f, 0.72f, 1.42f};
        if (setup.Scout()) settings.chassisHalfExtent = {2.55f, 0.67f, 1.05f};
        const float torqueNm = std::max(cfg.MaxTorqueNm, 1200.0f) * setup.TorqueScale() *
                               (setup.Scout() ? 0.29f : setup.Light() ? 0.78f : 1.f);
        settings.mass = setup.Tare(cfg.MassKg);
        settings.maxEngineTorque = torqueNm;
        settings.maxSteerAngleDeg = setup.Scout() ? scoutMaxSteerDeg : cfg.MaxSteerAngleDeg;
        settings.maxPitchRollDegrees = 180.f;
        settings.centerOfMassOffset = setup.EmptyCenter(cfg.CenterOfMassOffset);
        const float rollScale = setup.Scout() ? 0.36f : setup.Light() ? 0.82f : 1.f;
        settings.frontAntiRollStiffness = cfg.FrontAntiRoll * rollScale;
        settings.rearAntiRollStiffness = cfg.RearAntiRoll * rollScale;

        settings.engine.maxTorque = torqueNm;
        settings.engine.minRPM = 650.0f;
        settings.engine.maxRPM = 2600.0f;
        settings.engine.inertia = setup.Scout() ? 0.75f : setup.Light() ? 1.8f : 2.4f;
        if (setup.Scout()) settings.engine.maxRPM = 4200.f;
        settings.engine.angularDamping = 2.2f;
        settings.engine.normalizedTorque = {{0.0f, 0.82f}, {0.22f, 0.96f}, {0.48f, 1.0f},
                                            {0.78f, 0.90f}, {1.0f, 0.55f}};

        // Keep the extra pull below cruising rpm. Peak power falls off sooner in high range.
        if (setup.Heavy)
        {
            settings.engine.normalizedTorque = {{0.0f, 0.82f}, {0.22f, 0.96f}, {0.42f, 1.0f},
                                                {0.62f, 0.84f}, {0.78f, 0.67f}, {1.0f, 0.38f}};
        }
        settings.transmission.automatic = true;
        settings.transmission.gearRatios = {4.20f, 2.75f, 1.85f, 1.30f, 0.95f};
        settings.transmission.reverseRatio = -4.00f;
        settings.transmission.shiftUpRPM = 2150.0f;
        settings.transmission.shiftDownRPM = 1050.0f;
        settings.transmission.clutchStrength = 55.0f;
        settings.transmission.switchTime = 0.22f;
        settings.transmission.clutchReleaseTime = 0.16f;
        settings.transmission.switchLatency = 0.25f;
        settings.transmission.differentialRatio = std::max(1.0f, cfg.DifferentialRatio);

        // Coulomb static-grip curves: non-zero grip at 0 slip/angle prevents alternating-frame wheelspin,
        // standing slope creep, and soap-like low-speed handling, while still falling off past peak traction.
        const std::vector<glm::vec2> longCurve = {
            {0.0f, 1.12f}, {0.08f, 1.22f}, {0.25f, 1.04f}, {0.75f, 0.90f}, {1.50f, 0.82f},
        };
        const std::vector<glm::vec2> latCurve = {
            {0.0f, 1.10f}, {4.0f, 1.20f}, {16.0f, 1.02f}, {35.0f, 0.88f},
        };

        const float secondSteerScale = cfg.SecondAxleSteerScale;
        const float wheelRadius = cfg.WheelRadius > 0.2f ? cfg.WheelRadius : 0.85f;
        const float wheelWidth = cfg.WheelWidth > 0.1f ? cfg.WheelWidth : 0.58f;
        const float wheelInertia = cfg.WheelInertia > 0.5f ? cfg.WheelInertia : 32.0f;
        const float wheelDamping = std::max(0.2f, cfg.WheelAngularDamping);
        const float brakeTorque = cfg.MaxBrakeTorqueNm > 1000.0f ? cfg.MaxBrakeTorqueNm : 24000.0f;
        const float handBrakeTorque = cfg.MaxHandBrakeTorqueNm > 1000.0f ? cfg.MaxHandBrakeTorqueNm : 26000.0f;

        for (int axle = 0; axle < 4; ++axle)
        {
            if ((setup.Light() && axle == 1) || (setup.Scout() && axle != 0 && axle != 3)) continue;
            for (int side = 0; side < 2; ++side)
            {
                FNextWheelSettings w{};
                w.position = {kAxleX[axle], cfg.WheelMountY, side == 0 ? -kHalfTrackZ : kHalfTrackZ};
                if (setup.Scout())
                    w.position = {axle == 0 ? scoutHalfWheelbase : -scoutHalfWheelbase, cfg.WheelMountY - 0.27f, side == 0 ? -1.04f : 1.04f};
                w.radius = setup.Scout() ? scoutWheelRadius : wheelRadius;
                w.width = setup.Scout() ? scoutWheelWidth : wheelWidth;
                w.suspensionMin = cfg.SuspensionMin;
                w.suspensionMax = cfg.SuspensionMax;
                w.suspensionPreload = 0.0f;
                w.suspensionFrequency = axle < 2 ? cfg.FrontSuspensionFrequency : cfg.RearSuspensionFrequency;
                w.suspensionFrequency *= setup.Scout() ? 1.34f : setup.Light() && axle == 0 ? 1.15f : 1.f;
                w.suspensionDamping = setup.Scout() ? cfg.SuspensionDamping : std::max(cfg.SuspensionDamping, 0.85f);
                w.steered = (axle == 0 || axle == 1);
                w.steerAngleScale = (axle == 1) ? secondSteerScale : 1.0f;
                w.driven = (axle >= 2); // Rear 4 wheels driven by default; AWD enables all 8
                w.inertia = setup.Scout() ? 5.5f : wheelInertia;
                w.angularDamping = wheelDamping;
                w.maxBrakeTorque = brakeTorque;
                // Heavy 8x8 air-spring parking brakes clamp all 8 wheels so AWD idle never spins front axles.
                w.maxHandBrakeTorque = handBrakeTorque;
                w.longitudinalFriction = longCurve;
                w.lateralFriction = latCurve;
                settings.wheels.push_back(std::move(w));
            }
        }
        return settings;
    }

    // ---- FTransporterVehicle ----

    std::array<int, FTransporterVehicle::kWheelCount>
    FTransporterVehicle::MapWheelNodesToSlots(const std::vector<glm::vec3>& localPositions)
    {
        std::array<int, kWheelCount> mapping{};
        mapping.fill(-1);
        std::vector<bool> used(localPositions.size(), false);

        // Shorter rigs omit inner axles. Match in front-to-back order.
        for (int axle = 0; axle < 4; ++axle)
        {
            for (int side = 0; side < 2; ++side)
            {
                const int slot = axle * 2 + side;
                // Engine vehicle space: +X forward, -Z left, +Z right.
                const float x = localPositions.size() == 4 ? (axle == 0 ? scoutHalfWheelbase : -scoutHalfWheelbase)
                              : kAxleX[localPositions.size() == 6 && axle > 0 ? std::min(axle + 1, 3) : axle];
                const glm::vec3 expected(x, 0.85f, side == 0 ? -kHalfTrackZ : kHalfTrackZ);
                float bestDist = std::numeric_limits<float>::max();
                int bestIdx = -1;
                for (size_t i = 0; i < localPositions.size(); ++i)
                {
                    if (used[i])
                    {
                        continue;
                    }
                    const float d = glm::length(localPositions[i] - expected);
                    if (d < bestDist)
                    {
                        bestDist = d;
                        bestIdx = static_cast<int>(i);
                    }
                }
                if (bestIdx >= 0)
                {
                    mapping[slot] = bestIdx;
                    used[static_cast<size_t>(bestIdx)] = true;
                }
            }
        }
        return mapping;
    }

    bool FTransporterVehicle::Enter(NextPhysics* physics, int transporterIndex, const FTransporterNodeSet& rig,
                                    const FConvoyPose& pose, const FVehicleConfig& cfg,
                                    const std::unordered_set<uint32_t>& iceBridgeBodies,
                                    const std::unordered_set<uint32_t>& deckBodies, FTruckSetup setup)
    {
        if (rig.Wheels.size() != static_cast<size_t>(setup.Wheels()))
        {
            SPDLOG_ERROR("[NextWandering] {} has {} wheel nodes; expected {}", rig.Id, rig.Wheels.size(), setup.Wheels());
            return false;
        }
        Exit(physics);
        setup_ = setup;
        transfer_ = {};
        ride_ = rideRate_ = rideOffset_ = glm::vec3(0.f);
        rideRotation_ = glm::quat(1.f, 0.f, 0.f, 0.f);
        payload_ = {};
        deckBodies_ = deckBodies;
        if (!physics || !rig.Root)
        {
            return false;
        }

        transporterIndex_ = transporterIndex;
        nodes_ = rig;
        config_ = cfg;
        iceBridgeBodies_ = iceBridgeBodies;
        fuelCapacity_ = std::max(50.0f, cfg.FuelCapacityL);
        fuelLiters_ = std::clamp(fuelLiters_, 0.0f, fuelCapacity_);
        if (fuelLiters_ <= 1.0f)
        {
            fuelLiters_ = fuelCapacity_;
        }

        // Match the authored wheels to physics slots independently of scene order.
        orderedWheels_.fill(nullptr);
        std::vector<glm::vec3> localWheelPos;
        localWheelPos.reserve(rig.Wheels.size());
        for (const std::shared_ptr<Assets::Node>& w : rig.Wheels)
        {
            localWheelPos.push_back(w ? w->Translation() : glm::vec3(1e5f));
        }
        const std::array<int, kWheelCount> map = MapWheelNodesToSlots(localWheelPos);
        for (int i = 0; i < setup_.Wheels(); ++i)
        {
            if (map[i] >= 0 && static_cast<size_t>(map[i]) < rig.Wheels.size())
            {
                orderedWheels_[i] = rig.Wheels[static_cast<size_t>(map[i])];
            }
        }

        // Spawn chassis body slightly lifted (+0.18 m) so suspension settles cleanly without ground penetration.
        const glm::vec3 up = pose.Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
        bodyPos_ = pose.Position + up * kChassisOriginHeight + glm::vec3(0, 0.18f, 0);
        bodyRot_ = glm::normalize(pose.Rotation);
        renderBodyPos_ = bodyPos_;
        renderBodyRot_ = bodyRot_;

        const FNextVehicleSettings settings = BuildVehicleSettings(bodyPos_, bodyRot_, cfg, setup_);
        vehicleId_ = physics->CreateWheeledVehicle(settings);
        if (vehicleId_ == invalidNextVehicleId)
        {
            SPDLOG_ERROR("[NextWandering] failed to create Jolt 8x8 wheeled vehicle");
            return false;
        }

        drivetrain_ = FDrivetrainState{};
        drivetrain_.Gear = EGearMode::Auto;
        drivetrain_.Awd = true; // Start with AWD engaged for arctic deployment, toggleable via Q
        drivetrain_.DiffLock = false;
        physics->SetVehicleAllWheelDrive(vehicleId_, drivetrain_.Awd);
        physics->SetVehicleDiffLock(vehicleId_, drivetrain_.DiffLock);

        currentSteer_ = 0.0f;
        currentThrottle_ = 0.0f;
        brakeHoldUntilRelease_ = false;
        wheelSurfaces_.fill(ESurfaceType::PackedRoad);
        wheelSlips_.fill(0.0f);
        wheelSinks_.fill(0.0f);
        snowSettle_ = 0.f;
        wheelRuts_.fill(0.f);
        rutDepth_ = 0.f;
        wheelContacts_.fill(false);
        active_ = true;
        ApplyVisuals(physics);

        SPDLOG_INFO("[NextWandering] entered transporter '{}' (id={})", rig.Id, vehicleId_);
        return true;
    }

    bool FTransporterVehicle::Refit(NextPhysics* physics, FTruckSetup setup)
    {
        if (!physics || !active_) return false;
        if (setup.Heavy != setup_.Heavy)
        {
            // Engine curves belong to the Jolt constraint. Swap at rest while the workshop
            // owns the pause, keeping the original vehicle if allocation fails.
            const auto replacement = physics->CreateWheeledVehicle(BuildVehicleSettings(bodyPos_, bodyRot_, config_, setup));
            if (replacement == invalidNextVehicleId) return false;
            physics->RemoveVehicle(vehicleId_);
            vehicleId_ = replacement;
            transfer_ = {};
            physics->SetVehicleAllWheelDrive(vehicleId_, drivetrain_.Awd);
            physics->SetVehicleDiffLock(vehicleId_, drivetrain_.DiffLock);
            telemetry_ = {};
            currentThrottle_ = currentSteer_ = forwardSpeed_ = 0.0f;
            ++poseRevision_;
        }
        setup_ = setup;
        return true;
    }

    void FTransporterVehicle::Exit(NextPhysics* physics)
    {
        bend_ = bendRate_ = glm::vec4(0.f);
        if (active_) PoseAttachments();
        ++poseRevision_;
        telemetry_.wheelGround.clear();
        if (physics && vehicleId_ != invalidNextVehicleId)
        {
            physics->RemoveVehicle(vehicleId_);
        }
        vehicleId_ = invalidNextVehicleId;
        active_ = false;
        transporterIndex_ = -1;
        forwardSpeed_ = 0.0f;
        currentSteer_ = 0.0f;
        currentThrottle_ = 0.0f;
        brakeHoldUntilRelease_ = false;
        fuelBurnLPerMin_ = 0.0f;
    }

    NextBodyID FTransporterVehicle::BodyId(NextPhysics* physics) const
    {
        if (!active_ || !physics || vehicleId_ == invalidNextVehicleId)
        {
            return NextBodyID();
        }
        return physics->GetVehicleBodyID(vehicleId_);
    }

    void FTransporterVehicle::SetGear(EGearMode gear)
    {
        drivetrain_.SetGear(gear);
    }

    void FTransporterVehicle::ShiftUp()
    {
        const int g = std::min(static_cast<int>(drivetrain_.Gear) + 1, static_cast<int>(EGearMode::High));
        drivetrain_.SetGear(static_cast<EGearMode>(g));
    }

    void FTransporterVehicle::ShiftDown()
    {
        const int g = std::max(static_cast<int>(drivetrain_.Gear) - 1, static_cast<int>(EGearMode::Reverse));
        drivetrain_.SetGear(static_cast<EGearMode>(g));
    }

    void FTransporterVehicle::ToggleAwd()
    {
        drivetrain_.ToggleAwd();
    }

    bool FTransporterVehicle::TryToggleDiffLock(std::string* outReason)
    {
        return drivetrain_.TryToggleDiffLock(outReason);
    }

    void FTransporterVehicle::Recover(NextPhysics* physics, const glm::vec3& groundPos, const glm::quat& rot)
    {
        ++poseRevision_;
        telemetry_.wheelGround.clear();
        if (!active_ || !physics || vehicleId_ == invalidNextVehicleId)
        {
            return;
        }
        transfer_.Sampled = false;
        bend_ = bendRate_ = glm::vec4(0.f);
        ride_ = rideRate_ = rideOffset_ = glm::vec3(0.f);
        wheelSinks_.fill(0.f);
        snowSettle_ = 0.f;
        rideRotation_ = glm::quat(1.f, 0.f, 0.f, 0.f);
        transfer_.Accel = {};
        const glm::vec3 lifted = groundPos + glm::vec3(0.0f, kChassisOriginHeight + 0.45f, 0.0f);
        physics->SetVehicleBodyTransform(vehicleId_, lifted, glm::normalize(rot));
        if (const NextBodyID bid = physics->GetVehicleBodyID(vehicleId_); !bid.IsInvalid())
        {
            physics->SetBodyVelocity(bid, glm::vec3(0.0f), glm::vec3(0.0f));
        }
        bodyPos_ = lifted;
        bodyRot_ = glm::normalize(rot);
        renderBodyPos_ = bodyPos_;
        renderBodyRot_ = bodyRot_;
        currentSteer_ = 0.0f;
        currentThrottle_ = 0.0f;
        brakeHoldUntilRelease_ = false;
        ApplyVisuals(physics);
    }

    void FTransporterVehicle::Refuel(float liters)
    {
        fuelLiters_ = std::clamp(fuelLiters_ + liters, 0.0f, fuelCapacity_);
    }

    void FTransporterVehicle::SetFuel(float liters)
    {
        fuelLiters_ = std::clamp(liters, 0.0f, fuelCapacity_);
    }

    void FTransporterVehicle::Tick(float deltaSeconds, NextPhysics* physics,
                                   const std::vector<Runtime::TerrainComponent*>& terrains,
                                   const FDriveInput& input, bool infiniteFuel, bool winchReeling)
    {
        if (!active_ || !physics || vehicleId_ == invalidNextVehicleId)
        {
            return;
        }
        const float dt = std::clamp(deltaSeconds, 1.0e-4f, 0.08f);

        physics->GetVehicleTelemetry(vehicleId_, telemetry_);
        physics->GetVehicleBodyTransform(vehicleId_, bodyPos_, bodyRot_);
        renderBodyPos_ = bodyPos_;
        renderBodyRot_ = bodyRot_;
        physics->GetVehicleInterpolatedBodyTransform(vehicleId_, renderBodyPos_, renderBodyRot_);
        transfer_.Tick(*physics, vehicleId_, dt, setup_.Tare(config_.MassKg), setup_.EmptyCenter(config_.CenterOfMassOffset),
                       payload_, bodyPos_, bodyRot_);
        forwardSpeed_ = telemetry_.forwardSpeed;
        handbrakeActive_ = input.Handbrake;

        physics->SetVehicleAllWheelDrive(vehicleId_, drivetrain_.Awd);
        physics->SetVehicleDiffLock(vehicleId_, drivetrain_.DiffLock);

        // Lock out instant Auto-reverse while the player is holding S to brake from forward travel.
        if (drivetrain_.Gear == EGearMode::Auto)
        {
            if (input.Brake <= 0.05f)
            {
                brakeHoldUntilRelease_ = false;
            }
            else if (forwardSpeed_ > 0.35f)
            {
                brakeHoldUntilRelease_ = true;
            }
        }
        else
        {
            brakeHoldUntilRelease_ = false;
        }

        currentSteer_ = StepSteering(currentSteer_, input.Steer, forwardSpeed_, dt,
                                     config_.SteerRate, config_.SteerReturnRate);
        if (setup_.Scout())
        {
            // Bicycle model: a = v^2 * tan(steer) / wheelbase. Keep full lock below ~6 m/s
            // and leave small steering corrections untouched on the faster approaches.
            constexpr float lateralAccel = 7.5f;
            const float angle = std::atan2(lateralAccel * 2.f * scoutHalfWheelbase, forwardSpeed_ * forwardSpeed_);
            const float limit = angle / glm::radians(scoutMaxSteerDeg);
            currentSteer_ = std::clamp(currentSteer_, -limit, limit);
        }

        // Preserve full low-speed lock. At road speeds limit lateral acceleration
        // before a high-grip shoulder can trip a laden truck.
        const float load = std::clamp(payload_.Kg / 3250.f, 0.f, 1.f);
        if (!setup_.Scout())
        {
            const float lateral = (setup_.Light() ? 6.0f : 5.2f) - 0.9f * load;
            const float wheelbase = kAxleX[0] - kAxleX[3];
            const float limit = std::atan2(lateral * std::abs(wheelbase), forwardSpeed_ * forwardSpeed_) /
                                glm::radians(std::max(1.f, config_.MaxSteerAngleDeg));
            currentSteer_ = std::clamp(currentSteer_, -limit, limit);
        }
        bool effectiveReverse = false;
        const bool hasFuel = infiniteFuel || fuelLiters_ > 0.01f;
        FNextVehicleInput physInput =
            drivetrain_.BuildPhysicsInput(input, forwardSpeed_, hasFuel, effectiveReverse, brakeHoldUntilRelease_);

        if (input.ServiceBrake > 0.f)
        {
            physInput.throttle = 0.f;
            physInput.brake = std::max(physInput.brake, input.ServiceBrake);
        }
        const bool low = drivetrain_.Gear == EGearMode::Low;
        const auto response = FHaulResponse::FromMass(setup_.Tare(config_.MassKg), payload_.Kg, towedKg_);
        if (physInput.throttle > 0.f)
        {
            const float uphill = (bodyRot_ * glm::vec3(1, 0, 0)).y;
            physInput.throttle *= response.Pull(uphill, low);
            const float cruise = response.CruiseMs;
            physInput.throttle *= 1.f - glm::smoothstep(cruise - 1.25f, cruise, forwardSpeed_);
        }
        physInput.steer = currentSteer_;

        // Smooth diesel throttle ramp on press, immediate cut on release or brake.
        if (physInput.brake > 0.05f || physInput.handbrake > 0.05f || std::abs(physInput.throttle) < 1.0e-3f)
        {
            currentThrottle_ = 0.0f;
        }
        else
        {
            if (currentThrottle_ * physInput.throttle < 0.0f)
            {
                currentThrottle_ = 0.0f;
            }
            currentThrottle_ = MoveTowards(currentThrottle_, physInput.throttle, (setup_.Scout() ? 3.5f : setup_.Light() ? 2.6f : 1.9f) * (1.f - 0.52f * response.Burden) * dt);
        }
        physInput.throttle = currentThrottle_ * (1.f - damage_ * 0.0065f);

        // Gentle stationary auto-hold once coasted to a stop with no throttle (not on black ice, not while winching).
        if (std::abs(physInput.throttle) < 1.0e-3f && physInput.brake < 0.05f && physInput.handbrake < 0.05f &&
            !winchReeling && std::abs(forwardSpeed_) < 0.25f && dominantSurface_ != ESurfaceType::BlackIce && dominantSurface_ != ESurfaceType::BareIce)
        {
            physInput.brake = 0.35f;
        }

        brake_ = physInput.brake;
        physics->SetVehicleInput(vehicleId_, physInput);

        // Per-wheel arctic surface sampling, friction scaling, snow drag & visual wheel sink.
        std::array<int, static_cast<size_t>(ESurfaceType::Count)> surfaceCounts{};
        float totalDragForce = 0.0f;
        float rutDrag = 0.f;
        float deepest = 0.f;
        const float range = low ? (drivetrain_.DiffLock ? 0.09f : expedition_ ? 0.16f : 0.28f) :
            effectiveReverse ? 0.35f : drivetrain_.Gear == EGearMode::High ? 3.8f : 0.40f;
        const float tyre = setup_.Tire == ETire::Snow ? 0.48f : setup_.Tire == ETire::Studded ? 1.3f : 1.f;
        float avgSlip = 0.0f;
        float maxFuelPenalty = 1.0f;
        int deepSnowWheelCount = 0;
        int touchingWheels = 0;
        const float wheelRadius = setup_.Scout() ? scoutWheelRadius : (config_.WheelRadius > 0.2f ? config_.WheelRadius : 0.85f);
        const float sinkBlend = std::min(1.f, dt * 6.f);
        float snowCover = 0.f;

        for (int i = 0; i < setup_.Wheels(); ++i)
        {
            glm::vec3 wLocalPos(kAxleX[i / 2], -0.60f, (i % 2 == 0) ? -kHalfTrackZ : kHalfTrackZ);
            glm::quat wLocalRot(1.0f, 0.0f, 0.0f, 0.0f);
            physics->GetVehicleWheelLocalTransform(vehicleId_, i, wLocalPos, wLocalRot);

            const glm::vec3 wWorldPos = bodyPos_ + bodyRot_ * wLocalPos;
            const NextBodyID contactBody = static_cast<size_t>(i) < telemetry_.wheelGround.size()
                ? telemetry_.wheelGround[static_cast<size_t>(i)].Body : NextBodyID{};
            // A wheel off the ground keeps the surface it last touched and does not vote: sampling the
            // terrain below it would read a gully floor through a bridge deck.
            const bool touching = !contactBody.IsInvalid();
            ESurfaceType surface =
                touching ? FSurfaceQuery::SampleWheel(terrains, contactBody, wWorldPos, iceBridgeBodies_, &deckBodies_)
                         : wheelSurfaces_[i];
            // Trucks before this one packed the drift inside an authored trail's lanes.
            if (touching && surface == ESurfaceType::DeepSnow && trailLanes_ &&
                trailLanes_->OnLane({wWorldPos.x, wWorldPos.z}))
            {
                surface = ESurfaceType::ShallowSnow;
            }
            const FArcticSurfaceSpec params = setup_.Contact(surface);

            wheelSurfaces_[i] = surface;
            if (touching)
            {
                ++surfaceCounts[static_cast<size_t>(surface)];
                ++touchingWheels;
            }

            const bool inContact =
                i < static_cast<int>(telemetry_.wheelContact.size()) ? telemetry_.wheelContact[static_cast<size_t>(i)] : true;
            wheelContacts_[i] = inContact;
            float spinMs = 0.f;
            float slip =
                i < static_cast<int>(telemetry_.wheelSlip.size()) ? std::abs(telemetry_.wheelSlip[static_cast<size_t>(i)]) : 0.0f;
            if (i < static_cast<int>(telemetry_.wheelAngularVelocity.size()))
            {
                const float rimSpeed = telemetry_.wheelAngularVelocity[static_cast<size_t>(i)] * wheelRadius;
                const float speedDiff = std::abs(rimSpeed - forwardSpeed_);
                // Wheelspin is excess rim speed, not a locked brake or a lateral skid.
                spinMs = std::max(0.f, std::abs(rimSpeed) - std::abs(forwardSpeed_));
                if (speedDiff < 0.45f)
                {
                    // Suppress low-speed denominator spikes in Jolt's ratio when rim and ground speeds match.
                    slip = std::min(slip, (speedDiff / 0.45f) * 0.4f);
                }
            }
            wheelSlips_[i] = slip;
            avgSlip += slip;
            maxFuelPenalty = std::max(maxFuelPenalty, params.FuelSlipPenalty);

            // Low gear + DiffLock bites into deep snow much more effectively than spinning open diffs in Auto.
            float longScale = params.LongitudinalFriction;
            float latScale = params.LateralFriction;
            const float pressure = std::min(1.f, payload_.Kg / (0.42f * setup_.Tare(config_.MassKg)));
            const bool soft = surface == ESurfaceType::DeepSnow || surface == ESurfaceType::Mud;
            const float loose = soft ? 1.f : surface == ESurfaceType::Gravel ? 0.54f : 0.f;
            // Tyre load sensitivity also limits braking on firm surfaces.
            const float braking = physInput.brake * glm::smoothstep(0.5f, 2.f, std::abs(forwardSpeed_));
            longScale *= 1.f - pressure * (0.07f + loose * 0.09f) - 0.17f * response.Burden * braking;
            latScale *= 1.f - pressure * (0.05f + loose * 0.11f);
            if (soft)
            {
                if (touching) ++deepSnowWheelCount;
                if (drivetrain_.DiffLock && drivetrain_.Gear == EGearMode::Low)
                {
                    longScale *= 1.48f;
                }
                else if (!drivetrain_.Awd)
                {
                    longScale *= 0.72f;
                }
            }
            float rut = 0.f;
            if (touching && inContact && (soft || surface == ESurfaceType::ShallowSnow))
            {
                const float rate = FRutField::DigRate(surface, spinMs, forwardSpeed_, physInput.throttle, range * (drivetrain_.Awd ? 1.f : 1.5f), tyre, pressure);
                const auto& patch = telemetry_.wheelGround[i].Position;
                rut = ruts_.Sample({patch.x, patch.z}, rate * std::clamp(dt, 0.f, 0.08f));
                if (!soft) rut *= 0.40f;
                // Locked axles can pull through a cut made before engaging L.
                // Keep the physical rut for later passes, reduce only its traction cost.
                const bool crawl = expedition_ && low && drivetrain_.Awd && surface == ESurfaceType::DeepSnow;
                const float effectiveRut = rut * (crawl ? (drivetrain_.DiffLock ? 0.36f : 0.76f) : 1.f);
                const float churn = glm::smoothstep(0.f, 0.88f, effectiveRut);
                longScale *= 1.f - 0.965f * churn;
                latScale *= 1.f - 0.62f * churn;
                rutDrag += effectiveRut * effectiveRut;
                deepest = std::max(deepest, rut);
            }
            wheelRuts_[i] = rut;
            physics->SetVehicleWheelFrictionScale(vehicleId_, i, longScale, latScale);

            float targetSink = inContact ? params.VisualSinkMeters * (1.f + 0.32f * pressure) + 0.26f * rut : 0.f;
            if (touching && inContact && (surface == ESurfaceType::ShallowSnow || surface == ESurfaceType::DeepSnow))
            {
                // Loose snow hides the tread above the load-bearing surface. Leave the hub
                // visible even when a loaded truck spins a deep rut on small tyres.
                const float cover = wheelRadius * (surface == ESurfaceType::DeepSnow ? 0.20f : 0.12f);
                const float buried = std::min(targetSink + cover, 0.68f * wheelRadius);
                snowCover += std::max(0.f, buried - targetSink);
                targetSink = buried;
            }
            wheelSinks_[i] = glm::mix(wheelSinks_[i], targetSink, sinkBlend);
            wheelCenters_[i] = wWorldPos;

            if (inContact)
            {
                totalDragForce += params.ViscousDragPerWheel;
            }
        }
        // Follow the mean extra burial with the rendered chassis. ApplyVisuals undoes
        // rideOffset_ for each wheel, so a wheel still on the road keeps its own height.
        snowSettle_ = glm::mix(snowSettle_, snowCover / setup_.Wheels(), sinkBlend);
        avgSlip /= static_cast<float>(setup_.Wheels());
        rutDepth_ = deepest;

        // Soft ground takes precedence once an axle reaches it.
        // Fully airborne keeps the last one.
        if (touchingWheels > 0)
        {
            if (surfaceCounts[static_cast<size_t>(ESurfaceType::Mud)] >= 2)
            {
                dominantSurface_ = ESurfaceType::Mud;
            }
            else if (surfaceCounts[static_cast<size_t>(ESurfaceType::DeepSnow)] >= 2)
            {
                dominantSurface_ = ESurfaceType::DeepSnow;
            }
            else if (surfaceCounts[static_cast<size_t>(ESurfaceType::BlackIce)] >= 2)
            {
                dominantSurface_ = ESurfaceType::BlackIce;
            }
            else if (surfaceCounts[static_cast<size_t>(ESurfaceType::BareIce)] >= 2)
            {
                dominantSurface_ = ESurfaceType::BareIce;
            }
            else if (surfaceCounts[static_cast<size_t>(ESurfaceType::Gravel)] >= 2)
            {
                dominantSurface_ = ESurfaceType::Gravel;
            }
            else if (surfaceCounts[static_cast<size_t>(ESurfaceType::ShallowSnow)] >= 2)
            {
                dominantSurface_ = ESurfaceType::ShallowSnow;
            }
            else
            {
                dominantSurface_ = ESurfaceType::PackedRoad;
            }
        }

        // Apply snow viscous resistance opposing horizontal velocity; SnowRunner feel: Auto without
        // Low+DiffLock bogs heavily in deep snow, while L+AWD+DiffLock crawls steadily through.
        if (const NextBodyID bid = physics->GetVehicleBodyID(vehicleId_); !bid.IsInvalid())
        {
            if (const FNextPhysicsBody* body = physics->GetBody(bid))
            {
                const glm::vec3 horizVel(body->velocity.x, 0.0f, body->velocity.z);
                const float speed = glm::length(horizVel);
                if (speed > 0.001f && rutDrag > 0.f)
                {
                    // Breaking out of a trench costs force at crawling speed too. Bound the
                    // impulse so drag cannot reverse the vehicle in one simulation step.
                    const float resistance = 7.2f * rutDrag / setup_.Wheels();
                    const float decel = std::min(resistance, speed / std::max(0.08f, dt));
                    physics->AddForceToBody(bid, -horizVel * (MassKg() * decel / speed));
                }
                if (speed > 0.12f && totalDragForce > 1.0f)
                {
                    float gearRelief = 1.0f;
                    if (deepSnowWheelCount >= 2)
                    {
                        if (drivetrain_.Gear == EGearMode::Low && drivetrain_.Awd && drivetrain_.DiffLock)
                        {
                            gearRelief = 0.38f;
                        }
                        else if (drivetrain_.Gear == EGearMode::Auto || drivetrain_.Gear == EGearMode::High)
                        {
                            gearRelief = 1.25f;
                        }
                    }
                    // A full axle in a drift should reward low range before lock.
                    if (low && drivetrain_.Awd && !drivetrain_.DiffLock && deepSnowWheelCount >= 2)
                    {
                        gearRelief = 0.69f;
                    }
                    // Ploughing loose drifts on N-017. Scale continuously with
                    // buried wheels, taper near standstill and leave old tracks free.
                    if (expedition_ && !setup_.Scout() && !effectiveReverse)
                    {
                        const float buried = float(surfaceCounts[static_cast<size_t>(ESurfaceType::DeepSnow)]) / setup_.Wheels();
                        const float plough = low ? (drivetrain_.DiffLock ? 0.5f : 1.18f) : 2.9f;
                        const float resistance = plough + 3.5f * glm::smoothstep(2.6f, 4.2f, speed);
                        totalDragForce += MassKg() * buried * resistance * glm::smoothstep(0.f, 1.2f, speed) /
                                          std::max(0.25f, speed / 4.5f);
                    }
                    const float speedFactor = std::clamp(speed / 4.5f, 0.0f, 2.2f);
                    const float loadFactor = 1.0f + 0.3f * std::clamp(cargoLoad_, -0.10f, 1.0f);
                    const glm::vec3 drag =
                        -glm::normalize(horizVel) * (totalDragForce * gearRelief * speedFactor * loadFactor * (setup_.Scout() ? 0.45f : 1.f));
                    physics->AddForceToBody(bid, drag);
                }
            }
        }

        // Fuel consumption (SnowRunner style L/min readout with AWD + slip penalty).
        const float throttleMag = std::abs(physInput.throttle);
        const float awdMult = drivetrain_.Awd ? 1.45f : 1.0f;
        const float diffMult = drivetrain_.DiffLock ? 1.15f : 1.0f;
        const float slipMult = 1.0f + std::clamp(avgSlip, 0.0f, 2.0f) * 0.45f * maxFuelPenalty;
        const float loadMult = 1.0f + 0.35f * std::clamp(cargoLoad_, -0.10f, 1.0f);
        const float burnPerSec =
            (setup_.Scout() ? 0.38f : setup_.Light() ? 0.77f : 1.f) * (0.035f + 0.18f * throttleMag) * awdMult * diffMult * slipMult * loadMult * setup_.FuelScale(std::min(1.0f, throttleMag * (1.0f + 0.5f * std::max(cargoLoad_, 0.0f)))); // ~2..32 L/min
        fuelBurnLPerMin_ = hasFuel ? burnPerSec * 60.0f : 0.0f;
        if (!infiniteFuel)
        {
            fuelLiters_ = std::max(0.0f, fuelLiters_ - burnPerSec * dt);
        }

        if (expedition_)
        {
            // A compliant cab on top of Jolt suspension. Integrate in small steps
            // so crossing a seam at low frame rate cannot wind up the spring.
            const auto a = BodyAcceleration();
            const float load = glm::clamp(payload_.Kg / 6500.f, 0.f, 1.f);
            const float compliance = (setup_.Scout() ? 1.24f : setup_.Light() ? 1.f : 0.78f) + 0.32f * load;
            const float frequency = (setup_.Scout() ? 15.f : setup_.Light() ? 12.f : 10.f) - 1.4f * load;
            const float sink = *std::max_element(wheelSinks_.begin(), wheelSinks_.begin() + setup_.Wheels());
            const float contact = std::count(wheelContacts_.begin(), wheelContacts_.begin() + setup_.Wheels(), true)
                                / static_cast<float>(setup_.Wheels());
            const glm::vec3 limits(0.021f, 0.032f, 0.085f);
            const auto target = glm::clamp(glm::vec3(a.x * 0.0034f, -a.z * 0.005f,
                -a.y * 0.007f - 0.19f * sink - 0.032f * load) * compliance * contact, -limits, limits);
            for (float remaining = dt; remaining > 0.f; remaining -= 0.008f)
            {
                const float step = std::min(remaining, 0.008f);
                rideRate_ += ((target - ride_) * frequency - 1.42f * rideRate_) * frequency * step;
                ride_ = glm::clamp(ride_ + rideRate_ * step, -limits, limits);
            }
            rideRotation_ = glm::angleAxis(ride_.x, glm::vec3(0,0,1)) * glm::angleAxis(ride_.y, glm::vec3(1,0,0));
        }
        rideOffset_ = {0.f, ride_.z - snowSettle_, 0.f};
        renderBodyPos_ += renderBodyRot_ * rideOffset_;
        renderBodyRot_ = renderBodyRot_ * rideRotation_;
        TickAttachments(dt);
        ApplyVisuals(physics);
    }

    void FTransporterVehicle::TickAttachments(float dt)
    {
        // Inertial load in chassis space plus wind pressure. Positive hinge rotation
        // moves a hanging flap forward, but bends an upright whip backwards.
        const auto a = BodyAcceleration();
        const auto gravity = glm::conjugate(bodyRot_) * glm::vec3(0.f, -9.81f, 0.f);
        const float wind = std::clamp(forwardSpeed_ * std::abs(forwardSpeed_) / 225.f, -1.f, 1.f);
        const float flap = 0.053f * (gravity.x - a.x) - 0.32f * wind - 0.018f * a.y;
        const float twist = 0.013f * a.z;
        const glm::vec4 target(flap - twist, flap + twist, 0.062f * a.x + 0.24f * wind + 0.012f * a.y, -0.066f * a.z);
        const float hinge = setup_.Scout() ? 12.f : 8.3f;
        const glm::vec4 omega(hinge, hinge * 1.04f, 10.2f, 10.2f);
        const glm::vec4 damping(0.58f, 0.58f, 0.30f, 0.30f);
        // Limit forward travel before the rubber sweeps into the rear tyre.
        const glm::vec4 lower(-0.68f, -0.68f, -0.52f, -0.52f);
        const glm::vec4 upper(0.13f, 0.13f, 0.52f, 0.52f);
        for (float remaining = dt; remaining > 0.f; remaining -= 0.008f)
        {
            const float step = std::min(remaining, 0.008f);
            bendRate_ += ((glm::clamp(target, lower, upper) - bend_) * omega - damping * bendRate_) * omega * step;
            const auto next = bend_ + bendRate_ * step;
            bend_ = glm::clamp(next, lower, upper);
            bendRate_ = glm::mix(bendRate_, glm::vec4(0.f), glm::notEqual(next, bend_));
        }
    }

    void FTransporterVehicle::PoseAttachments() const
    {
        for (int i = 0; i < 2; ++i)
        {
            if (const auto& flap = nodes_.Mudflaps[i])
                flap->SetRotation(glm::angleAxis(bend_[i], glm::vec3(0, 0, 1)));
        }
        if (nodes_.Whip.empty()) return;
        // Integrate the bent centreline from the fixed socket, keeping each section's length.
        auto joint = nodes_.Whip.front().Rest;
        for (size_t i = 0; i < nodes_.Whip.size(); ++i)
        {
            const auto& section = nodes_.Whip[i];
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(nodes_.Whip.size());
            const auto rotation = glm::quat(glm::vec3(bend_.w, 0.f, bend_.z) * (t * (2.f - t)));
            section.Node->SetTranslation(joint);
            section.Node->SetRotation(rotation);
            if (i + 1 < nodes_.Whip.size())
                joint += rotation * (nodes_.Whip[i + 1].Rest - section.Rest);
        }
    }

    void FTransporterVehicle::ApplyVisuals(NextPhysics* physics) const
    {
        if (!nodes_.Root || !physics || vehicleId_ == invalidNextVehicleId)
        {
            return;
        }
        nodes_.Root->SetTranslation(renderBodyPos_);
        nodes_.Root->SetRotation(renderBodyRot_);
        PoseAttachments();

        // Shift chassis & flint core down by kChassisOriginHeight so the SCAD z=0 visual hull
        // aligns with the bottom of the Jolt suspension wheels.
        const glm::vec3 hullOffset(0.0f, -kChassisOriginHeight, 0.0f);
        const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
        if (nodes_.Chassis)
        {
            nodes_.Chassis->SetTranslation(hullOffset);
            nodes_.Chassis->SetRotation(identity);
        }
        for (const auto& part : nodes_.Accessories)
            if (part) part->SetTranslation(hullOffset);
        for (const auto& part : nodes_.Weathering)
            if (part) part->SetTranslation(hullOffset);
        for (const auto& part : nodes_.Modules)
            if (part) part->SetTranslation(hullOffset);
        if (nodes_.Saddle) nodes_.Saddle->SetTranslation(hullOffset);
        if (nodes_.FlintCore)
        {
            nodes_.FlintCore->SetTranslation(hullOffset);
            nodes_.FlintCore->SetRotation(identity);
        }

        for (int i = 0; i < setup_.Wheels(); ++i)
        {
            const std::shared_ptr<Assets::Node>& wheel = orderedWheels_[i];
            if (!wheel)
            {
                continue;
            }
            glm::vec3 localPos(kAxleX[i / 2], -0.60f, (i % 2 == 0) ? -kHalfTrackZ : kHalfTrackZ);
            glm::quat localRot(1.0f, 0.0f, 0.0f, 0.0f);
            if (physics->GetVehicleInterpolatedWheelLocalTransform(vehicleId_, i, localPos, localRot))
            {
                const auto undoRide = glm::conjugate(rideRotation_);
                wheel->SetTranslation(undoRide * (localPos - rideOffset_ - glm::vec3(0.0f, wheelSinks_[i], 0.0f)));
                wheel->SetRotation(undoRide * localRot);
            }
        }
        nodes_.Root->RecalcTransform(true);
    }

    glm::vec3 FTransporterVehicle::HookOffset(int hookIndex, bool scout)
    {
        static constexpr glm::vec3 hooks[kWinchHookCount] = {
            {5.98f, 1.12f, 0.f}, {-5.70f, 1.16f, 0.f}, {0.20f, 1.48f, -1.72f}, {0.20f, 1.48f, 1.72f}
        };
        const int idx = ((hookIndex % kWinchHookCount) + kWinchHookCount) % kWinchHookCount;
        return hooks[idx] * (scout ? glm::vec3(0.47f, 1.f, 0.65f) : glm::vec3(1.f));
    }

    glm::vec3 FTransporterVehicle::WinchHookWorldPos(int hookIndex) const
    {
        return GroundPosition() + bodyRot_ * HookOffset(hookIndex, setup_.Scout());
    }

    glm::vec3 FTransporterVehicle::RenderWinchHookWorldPos(int hookIndex) const
    {
        return RenderGroundPosition() + renderBodyRot_ * HookOffset(hookIndex, setup_.Scout());
    }

    const char* FTransporterVehicle::WinchHookName(int hookIndex)
    {
        static constexpr const char* kNames[kWinchHookCount] = {"车头前绞盘", "车尾拖挂钩", "左侧护杠", "右侧护杠"};
        const int idx = ((hookIndex % kWinchHookCount) + kWinchHookCount) % kWinchHookCount;
        return kNames[idx];
    }
}
