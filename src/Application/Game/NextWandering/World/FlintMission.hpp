#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"

#include <memory>
#include <string>

#include <glm/glm.hpp>

namespace NextWandering
{
    struct FFlintMissionTickResult
    {
        bool Refueling = false;
        float RefuelLiters = 0.0f;
        bool JustDelivered = false;
        bool TookShockDamage = false;
    };

    class FFlintMission final
    {
    public:
        void Bind(const FLevelIndex& index);
        void Reset();

        FFlintMissionTickResult Update(float deltaSeconds, const glm::vec3& vehiclePos,
                                       const glm::vec3& vehicleVelocity, float vehicleSpeedMs,
                                       float fuelFraction);

        float Integrity() const { return integrity_; }
        bool Delivered() const { return delivered_; }
        bool RefuelingNow() const { return refuelingNow_; }
        float ElapsedDriveSeconds() const { return elapsedSeconds_; }
        float DistanceToRelay() const { return distanceToRelay_; }
        glm::vec3 RelayPadPos() const { return relayPadPos_; }
        glm::vec3 FuelTankerPos() const { return fuelTankerPos_; }
        bool HasFuelTanker() const { return hasFuelTanker_; }

    private:
        bool hasRelayPad_ = false;
        glm::vec3 relayPadPos_{0.0f, 0.0f, -320.0f};
        std::shared_ptr<Assets::Node> relayBeaconNode_;
        glm::vec3 beaconBaseScale_{1.0f};

        bool hasFuelTanker_ = false;
        glm::vec3 fuelTankerPos_{82.0f, 0.0f, -58.0f};

        float integrity_ = 100.0f;
        bool delivered_ = false;
        bool refuelingNow_ = false;
        float elapsedSeconds_ = 0.0f;
        float distanceToRelay_ = 0.0f;

        bool hasPrevVel_ = false;
        glm::vec3 prevVel_{0.0f};
    };
}
