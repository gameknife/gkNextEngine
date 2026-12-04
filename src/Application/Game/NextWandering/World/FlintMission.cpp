#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/FlintMission.hpp"

#include "Engine/Assets/Core/Node.hpp"

#include <algorithm>
#include <cmath>

namespace NextWandering
{
    void FFlintMission::Bind(const FLevelIndex& index)
    {
        hasRelayPad_ = index.HasRelayPad;
        relayPadPos_ = index.RelayPadPos;
        relayBeaconNode_ = index.RelayBeaconNode;
        beaconBaseScale_ = relayBeaconNode_ ? relayBeaconNode_->Scale() : glm::vec3(1.0f);
        hasFuelTanker_ = index.HasFuelTanker;
        fuelTankerPos_ = index.FuelTankerPos;
        Reset();
    }

    void FFlintMission::Reset()
    {
        integrity_ = 100.0f;
        delivered_ = false;
        refuelingNow_ = false;
        elapsedSeconds_ = 0.0f;
        hasPrevVel_ = false;
        prevVel_ = glm::vec3(0.0f);
        if (relayBeaconNode_)
        {
            relayBeaconNode_->SetScale(beaconBaseScale_);
            relayBeaconNode_->RecalcTransform(true);
        }
    }

    FFlintMissionTickResult FFlintMission::Update(float deltaSeconds, const glm::vec3& vehiclePos,
                                                  const glm::vec3& vehicleVelocity, float vehicleSpeedMs,
                                                  float fuelFraction)
    {
        FFlintMissionTickResult res{};
        const float dt = std::clamp(deltaSeconds, 1.0e-4f, 0.1f);
        if (!delivered_)
        {
            elapsedSeconds_ += dt;
        }

        // Flint Core shock integrity monitoring (hard impacts > 28 m/s^2 & >= 3.5 m/s delta-v chip integrity).
        if (hasPrevVel_)
        {
            const float deltaV = glm::length(vehicleVelocity - prevVel_);
            const float accel = deltaV / dt;
            if (accel > 28.0f && deltaV > 3.5f && !delivered_)
            {
                const float dmg = std::min(12.0f, (accel - 28.0f) * 0.35f);
                integrity_ = std::max(0.0f, integrity_ - dmg);
                res.TookShockDamage = dmg >= 0.8f;
            }
        }
        prevVel_ = vehicleVelocity;
        hasPrevVel_ = true;

        // South-route Arctic Fuel Tanker refuel zone (< 16 m, slow/stopped).
        refuelingNow_ = false;
        if (hasFuelTanker_ && fuelFraction < 0.995f)
        {
            const float dFuel = glm::distance(glm::vec2(vehiclePos.x, vehiclePos.z),
                                              glm::vec2(fuelTankerPos_.x, fuelTankerPos_.z));
            if (dFuel < 16.0f && std::abs(vehicleSpeedMs) < 2.8f)
            {
                refuelingNow_ = true;
                res.Refueling = true;
                res.RefuelLiters = 48.0f * dt;
            }
        }

        // Forward Flint Relay Pad #3 delivery check.
        distanceToRelay_ = glm::distance(glm::vec2(vehiclePos.x, vehiclePos.z),
                                         glm::vec2(relayPadPos_.x, relayPadPos_.z));
        if (hasRelayPad_ && !delivered_ && distanceToRelay_ < 18.0f && std::abs(vehicleSpeedMs) < 3.0f)
        {
            delivered_ = true;
            res.JustDelivered = true;
        }

        // Celebrate delivery by surging the relay beacon plume skyward.
        if (relayBeaconNode_ && delivered_)
        {
            const glm::vec3 targetScale = beaconBaseScale_ * glm::vec3(1.65f, 3.8f, 1.65f);
            relayBeaconNode_->SetScale(glm::mix(relayBeaconNode_->Scale(), targetScale, std::min(1.0f, dt * 3.0f)));
            relayBeaconNode_->RecalcTransform(true);
        }

        return res;
    }
}
