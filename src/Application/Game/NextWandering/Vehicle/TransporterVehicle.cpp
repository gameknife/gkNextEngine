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
        constexpr float kHalfTrackZ = 1.55f;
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
                                                          bool hasFuel, bool& outEffectiveReverse) const
    {
        FNextVehicleInput out{};
        out.steer = std::clamp(input.Steer, -1.0f, 1.0f);
        out.handbrake = input.Handbrake ? 1.0f : 0.0f;
        outEffectiveReverse = false;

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
            // Crawling gear: rich low-end torque capped gently at 6.8 m/s (~24 km/h).
            const float cap = 6.8f;
            const float limitScale = forwardSpeed > cap ? 0.0f : std::clamp((cap - forwardSpeed) / 1.5f, 0.25f, 1.0f);
            out.throttle = thr * limitScale;
            out.brake = brk;
            break;
        }
        case EGearMode::High:
        {
            // High range: strong cruising torque up to 22 m/s, sluggish from standstill.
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
            // In Jolt WheeledVehicle, negative throttle engages reverse gear.
            const float revInput = std::max(thr, brk);
            out.throttle = forwardSpeed < cap ? 0.0f : -revInput * 0.85f;
            out.brake = (forwardSpeed > 0.6f) ? revInput : 0.0f;
            break;
        }
        case EGearMode::Auto:
        default:
        {
            if (brk > 0.05f && forwardSpeed <= 0.35f && thr < 0.05f)
            {
                outEffectiveReverse = true;
                out.throttle = forwardSpeed < -7.0f ? 0.0f : -brk * 0.75f;
                out.brake = 0.0f;
            }
            else
            {
                const float cap = 16.5f;
                out.throttle = forwardSpeed > cap ? 0.0f : thr;
                out.brake = brk;
            }
            break;
        }
        }
        return out;
    }

    // ---- FTransporterVehicle ----

    std::array<int, FTransporterVehicle::kWheelCount>
    FTransporterVehicle::MapWheelNodesToSlots(const std::vector<glm::vec3>& localPositions)
    {
        std::array<int, kWheelCount> mapping{};
        mapping.fill(-1);
        std::vector<bool> used(localPositions.size(), false);

        for (int axle = 0; axle < 4; ++axle)
        {
            for (int side = 0; side < 2; ++side)
            {
                const int slot = axle * 2 + side;
                // Engine vehicle space: +X forward, -Z left, +Z right.
                const glm::vec3 expected(kAxleX[axle], 0.85f, side == 0 ? -kHalfTrackZ : kHalfTrackZ);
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
                                    const std::unordered_set<uint32_t>& deckBodies)
    {
        Exit(physics);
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

        // Spatial nearest-neighbor pairing of the 8 we_part_wheel nodes (independent of scene order).
        orderedWheels_.fill(nullptr);
        std::vector<glm::vec3> localWheelPos;
        localWheelPos.reserve(rig.Wheels.size());
        for (const std::shared_ptr<Assets::Node>& w : rig.Wheels)
        {
            localWheelPos.push_back(w ? w->Translation() : glm::vec3(1e5f));
        }
        const std::array<int, kWheelCount> map = MapWheelNodesToSlots(localWheelPos);
        for (int i = 0; i < kWheelCount; ++i)
        {
            if (map[i] >= 0 && static_cast<size_t>(map[i]) < rig.Wheels.size())
            {
                orderedWheels_[i] = rig.Wheels[static_cast<size_t>(map[i])];
            }
        }

        // Spawn chassis body slightly lifted (+0.18 m) so suspension settles cleanly without ground penetration.
        const glm::vec3 up = pose.Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
        bodyPos_ = pose.Position + up * (kChassisOriginHeight + 0.18f);
        bodyRot_ = glm::normalize(pose.Rotation);

        FNextVehicleSettings settings{};
        settings.initialPosition = bodyPos_;
        settings.initialRotation = bodyRot_;
        settings.chassisHalfExtent = {5.20f, 0.72f, 1.42f};
        const float torqueNm = std::max(cfg.MaxTorqueNm, 11800.0f);
        settings.mass = cfg.MassKg;
        settings.maxEngineTorque = torqueNm;
        settings.maxSteerAngleDeg = cfg.MaxSteerAngleDeg;
        settings.centerOfMassOffset = {0.0f, -0.48f, 0.0f};
        settings.frontAntiRollStiffness = 2800.0f;
        settings.rearAntiRollStiffness = 3200.0f;

        settings.engine.maxTorque = torqueNm;
        settings.engine.minRPM = 650.0f;
        settings.engine.maxRPM = 2600.0f;
        settings.engine.inertia = 1.6f;
        settings.engine.normalizedTorque = {{0.0f, 0.85f}, {0.20f, 0.96f}, {0.42f, 1.0f},
                                            {0.72f, 0.88f}, {1.0f, 0.45f}};

        settings.transmission.automatic = true;
        settings.transmission.gearRatios = {4.60f, 2.95f, 1.95f, 1.30f, 0.90f};
        settings.transmission.reverseRatio = -4.20f;
        settings.transmission.shiftUpRPM = 2250.0f;
        settings.transmission.shiftDownRPM = 1100.0f;
        settings.transmission.clutchStrength = 26.0f;

        const float secondSteerScale = cfg.SecondAxleSteerScale;
        for (int axle = 0; axle < 4; ++axle)
        {
            for (int side = 0; side < 2; ++side)
            {
                FNextWheelSettings w{};
                w.position = {kAxleX[axle], -0.15f, side == 0 ? -kHalfTrackZ : kHalfTrackZ};
                w.radius = 0.85f;
                w.width = 0.58f;
                w.suspensionMin = 0.20f;
                w.suspensionMax = 0.88f;
                w.suspensionPreload = 0.14f;
                w.suspensionFrequency = 1.25f;
                w.suspensionDamping = 0.65f;
                w.steered = (axle == 0 || axle == 1);
                w.steerAngleScale = (axle == 1) ? secondSteerScale : 1.0f;
                w.driven = (axle >= 2); // Rear 4 wheels driven by default; AWD enables all 8
                settings.wheels.push_back(w);
            }
        }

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

        wheelSurfaces_.fill(ESurfaceType::PackedRoad);
        wheelSlips_.fill(0.0f);
        wheelSinks_.fill(0.0f);
        wheelContacts_.fill(true);
        active_ = true;
        ApplyVisuals(physics);

        SPDLOG_INFO("[NextWandering] entered 8x8 transporter '{}' (id={})", rig.Id, vehicleId_);
        return true;
    }

    void FTransporterVehicle::Exit(NextPhysics* physics)
    {
        if (physics && vehicleId_ != invalidNextVehicleId)
        {
            physics->RemoveVehicle(vehicleId_);
        }
        vehicleId_ = invalidNextVehicleId;
        active_ = false;
        transporterIndex_ = -1;
        forwardSpeed_ = 0.0f;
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
        if (!active_ || !physics || vehicleId_ == invalidNextVehicleId)
        {
            return;
        }
        const glm::vec3 lifted = groundPos + glm::vec3(0.0f, kChassisOriginHeight + 0.45f, 0.0f);
        physics->SetVehicleBodyTransform(vehicleId_, lifted, glm::normalize(rot));
        if (const NextBodyID bid = physics->GetVehicleBodyID(vehicleId_); !bid.IsInvalid())
        {
            physics->SetBodyVelocity(bid, glm::vec3(0.0f), glm::vec3(0.0f));
        }
        bodyPos_ = lifted;
        bodyRot_ = glm::normalize(rot);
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
                                   const FDriveInput& input, bool infiniteFuel)
    {
        if (!active_ || !physics || vehicleId_ == invalidNextVehicleId)
        {
            return;
        }
        const float dt = std::clamp(deltaSeconds, 1.0e-4f, 0.08f);

        physics->GetVehicleTelemetry(vehicleId_, telemetry_);
        physics->GetVehicleBodyTransform(vehicleId_, bodyPos_, bodyRot_);
        forwardSpeed_ = telemetry_.forwardSpeed;
        handbrakeActive_ = input.Handbrake;

        physics->SetVehicleAllWheelDrive(vehicleId_, drivetrain_.Awd);
        physics->SetVehicleDiffLock(vehicleId_, drivetrain_.DiffLock);

        bool effectiveReverse = false;
        const bool hasFuel = infiniteFuel || fuelLiters_ > 0.01f;
        const FNextVehicleInput physInput =
            drivetrain_.BuildPhysicsInput(input, forwardSpeed_, hasFuel, effectiveReverse);
        (void)effectiveReverse;
        physics->SetVehicleInput(vehicleId_, physInput);

        // Per-wheel 4-state arctic surface sampling, friction scaling, snow drag & visual wheel sink.
        std::array<int, 4> surfaceCounts{0, 0, 0, 0};
        float totalDragForce = 0.0f;
        float avgSlip = 0.0f;
        float maxFuelPenalty = 1.0f;
        int deepSnowWheelCount = 0;
        int touchingWheels = 0;

        for (int i = 0; i < kWheelCount; ++i)
        {
            glm::vec3 wLocalPos(kAxleX[i / 2], -0.60f, (i % 2 == 0) ? -kHalfTrackZ : kHalfTrackZ);
            glm::quat wLocalRot(1.0f, 0.0f, 0.0f, 0.0f);
            physics->GetVehicleWheelLocalTransform(vehicleId_, i, wLocalPos, wLocalRot);

            const glm::vec3 wWorldPos = bodyPos_ + bodyRot_ * wLocalPos;
            const NextBodyID contactBody = physics->GetVehicleWheelContactBody(vehicleId_, i);
            // A wheel off the ground keeps the surface it last touched and does not vote: sampling the
            // terrain below it would read a gully floor through a bridge deck.
            const bool touching = !contactBody.IsInvalid();
            const ESurfaceType surface =
                touching ? FSurfaceQuery::SampleWheel(terrains, contactBody, wWorldPos, iceBridgeBodies_, &deckBodies_)
                         : wheelSurfaces_[i];
            const FArcticSurfaceSpec params = FSurfaceQuery::ParamsFor(surface);

            wheelSurfaces_[i] = surface;
            if (touching)
            {
                ++surfaceCounts[static_cast<size_t>(surface)];
                ++touchingWheels;
            }

            const bool inContact =
                i < static_cast<int>(telemetry_.wheelContact.size()) ? telemetry_.wheelContact[static_cast<size_t>(i)] : true;
            wheelContacts_[i] = inContact;
            const float slip =
                i < static_cast<int>(telemetry_.wheelSlip.size()) ? std::abs(telemetry_.wheelSlip[static_cast<size_t>(i)]) : 0.0f;
            wheelSlips_[i] = slip;
            avgSlip += slip;
            maxFuelPenalty = std::max(maxFuelPenalty, params.FuelSlipPenalty);

            // Low gear + DiffLock bites into deep snow much more effectively than spinning open diffs in Auto.
            float longScale = params.LongitudinalFriction;
            float latScale = params.LateralFriction;
            if (surface == ESurfaceType::DeepSnow)
            {
                ++deepSnowWheelCount;
                if (drivetrain_.DiffLock && drivetrain_.Gear == EGearMode::Low)
                {
                    longScale *= 1.48f;
                }
                else if (!drivetrain_.Awd)
                {
                    longScale *= 0.72f;
                }
            }
            physics->SetVehicleWheelFrictionScale(vehicleId_, i, longScale, latScale);

            const float targetSink = inContact ? params.VisualSinkMeters : 0.0f;
            wheelSinks_[i] = glm::mix(wheelSinks_[i], targetSink, std::min(1.0f, dt * 6.0f));

            if (inContact)
            {
                totalDragForce += params.ViscousDragPerWheel;
            }
        }
        avgSlip /= static_cast<float>(kWheelCount);

        // Dominant surface priority: DeepSnow > BlackIce > ShallowSnow > PackedRoad when >=2 wheels are in it.
        // Fully airborne keeps the last one.
        if (touchingWheels > 0)
        {
            if (surfaceCounts[static_cast<size_t>(ESurfaceType::DeepSnow)] >= 2)
            {
                dominantSurface_ = ESurfaceType::DeepSnow;
            }
            else if (surfaceCounts[static_cast<size_t>(ESurfaceType::BlackIce)] >= 2)
            {
                dominantSurface_ = ESurfaceType::BlackIce;
            }
            else if (surfaceCounts[static_cast<size_t>(ESurfaceType::ShallowSnow)] >= 3)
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
                if (speed > 0.12f && totalDragForce > 1.0f)
                {
                    float gearRelief = 1.0f;
                    if (deepSnowWheelCount >= 2)
                    {
                        if (drivetrain_.Gear == EGearMode::Low && drivetrain_.Awd && drivetrain_.DiffLock)
                        {
                            gearRelief = 0.42f;
                        }
                        else if (drivetrain_.Gear == EGearMode::Auto || drivetrain_.Gear == EGearMode::High)
                        {
                            gearRelief = 1.35f;
                        }
                    }
                    const float speedFactor = std::clamp(speed / 4.5f, 0.15f, 2.2f);
                    const float loadFactor = 1.0f + 0.3f * std::clamp(cargoLoad_, 0.0f, 1.0f);
                    const glm::vec3 drag =
                        -glm::normalize(horizVel) * (totalDragForce * gearRelief * speedFactor * loadFactor);
                    physics->AddForceToBody(bid, drag);
                }
            }
        }

        // Fuel consumption (SnowRunner style L/min readout with AWD + slip penalty).
        const float throttleMag = std::abs(physInput.throttle);
        const float awdMult = drivetrain_.Awd ? 1.45f : 1.0f;
        const float diffMult = drivetrain_.DiffLock ? 1.15f : 1.0f;
        const float slipMult = 1.0f + std::clamp(avgSlip, 0.0f, 2.0f) * 0.45f * maxFuelPenalty;
        const float loadMult = 1.0f + 0.35f * std::clamp(cargoLoad_, 0.0f, 1.0f);
        const float burnPerSec =
            (0.035f + 0.18f * throttleMag) * awdMult * diffMult * slipMult * loadMult; // ~2..32 L/min
        fuelBurnLPerMin_ = hasFuel ? burnPerSec * 60.0f : 0.0f;
        if (!infiniteFuel)
        {
            fuelLiters_ = std::max(0.0f, fuelLiters_ - burnPerSec * dt);
        }

        ApplyVisuals(physics);
    }

    void FTransporterVehicle::ApplyVisuals(NextPhysics* physics) const
    {
        if (!nodes_.Root || !physics || vehicleId_ == invalidNextVehicleId)
        {
            return;
        }
        nodes_.Root->SetTranslation(bodyPos_);
        nodes_.Root->SetRotation(bodyRot_);

        // Shift chassis & flint core down by kChassisOriginHeight so the SCAD z=0 visual hull
        // aligns with the bottom of the Jolt suspension wheels.
        const glm::vec3 hullOffset(0.0f, -kChassisOriginHeight, 0.0f);
        const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
        if (nodes_.Chassis)
        {
            nodes_.Chassis->SetTranslation(hullOffset);
            nodes_.Chassis->SetRotation(identity);
        }
        if (nodes_.FlintCore)
        {
            nodes_.FlintCore->SetTranslation(hullOffset);
            nodes_.FlintCore->SetRotation(identity);
        }

        for (int i = 0; i < kWheelCount; ++i)
        {
            const std::shared_ptr<Assets::Node>& wheel = orderedWheels_[i];
            if (!wheel)
            {
                continue;
            }
            glm::vec3 localPos(kAxleX[i / 2], -0.60f, (i % 2 == 0) ? -kHalfTrackZ : kHalfTrackZ);
            glm::quat localRot(1.0f, 0.0f, 0.0f, 0.0f);
            if (physics->GetVehicleWheelLocalTransform(vehicleId_, i, localPos, localRot))
            {
                wheel->SetTranslation(localPos - glm::vec3(0.0f, wheelSinks_[i], 0.0f));
                wheel->SetRotation(localRot);
            }
        }
        nodes_.Root->RecalcTransform(true);
    }

    glm::vec3 FTransporterVehicle::WinchHookWorldPos(int hookIndex) const
    {
        // Local offsets relative to physics chassis body center (hull sits at y = -kChassisOriginHeight).
        static constexpr glm::vec3 kHooks[kWinchHookCount] = {
            {5.98f, 1.12f - kChassisOriginHeight, 0.0f},   // 0: Front bumper
            {-5.70f, 1.16f - kChassisOriginHeight, 0.0f},  // 1: Rear hitch
            {0.20f, 1.48f - kChassisOriginHeight, -1.72f}, // 2: Left rail (engine -Z)
            {0.20f, 1.48f - kChassisOriginHeight, 1.72f},  // 3: Right rail (engine +Z)
        };
        const int idx = ((hookIndex % kWinchHookCount) + kWinchHookCount) % kWinchHookCount;
        return bodyPos_ + bodyRot_ * kHooks[idx];
    }

    const char* FTransporterVehicle::WinchHookName(int hookIndex)
    {
        static constexpr const char* kNames[kWinchHookCount] = {"车头前绞盘", "车尾拖挂钩", "左侧护杠", "右侧护杠"};
        const int idx = ((hookIndex % kWinchHookCount) + kWinchHookCount) % kWinchHookCount;
        return kNames[idx];
    }
}
