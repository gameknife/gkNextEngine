#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"

#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    struct FConvoyPose
    {
        glm::vec3 Position{0.0f};
        glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
        float DistanceTraveled = 0.0f;
    };

    // Pure-function convoy motion f(shotTime) for the 8x8 CN171-11 transporters
    // and the underground portal blast gate. Any driven vehicle temporarily detaches
    // by index and snaps seamlessly back to f(shotTime) on ReturnToShot.
    class FConvoySystem
    {
    public:
        // Furthest a transporter rolls along its authored heading before it parks.
        static constexpr float kMaxTravelMeters = 200.0f;

        // The convoy is already rolling when the shot opens: each transporter cruises at its
        // own constant speed (SCAD `speed`, 0 = parked) from t = 0, so the camera can track it
        // at a steady pace, and stops once it has covered kMaxTravelMeters.
        static FConvoyPose EvaluateConvoyPose(const glm::vec3& basePos, const glm::quat& baseRot,
                                              float cruiseSpeed, float shotTimeSeconds,
                                              const std::vector<Runtime::TerrainComponent*>& terrains);

        void Bind(const FLevelIndex& index, float wheelRadius);
        void Clear();

        // Update all non-detached transporters and portal gate as pure functions of shotTime. With
        // useParked (roaming), trucks the player has parked stay where they were left instead.
        void Update(float shotTimeSeconds, int detachedIndex = -1, bool useParked = false, int towed = -1);
        void TrackTow(int index, const FConvoyPose& pose);

        // Leave a transporter at a play pose; it keeps that pose while roaming, the film ignores it.
        void Park(int index, const FConvoyPose& pose);
        bool IsParked(int index) const;

        // Snap a specific transporter (and its 8 wheels) cleanly back to f(shotTime).
        void RestoreTransporter(int index, float shotTimeSeconds);

        size_t Count() const { return entries_.size(); }
        const FTransporterNodeSet* GetTransporter(int index) const;
        FConvoyPose CurrentPose(int index) const;
        int FindNearestTransporter(const glm::vec3& worldPos, float maxDistance, float& outDistance) const;

    private:
        struct FWheelBind
        {
            std::shared_ptr<Assets::Node> Node;
            glm::vec3 LocalPos{0.0f};
            glm::quat LocalRot{1.0f, 0.0f, 0.0f, 0.0f};
        };

        struct FConvoyEntry
        {
            FTransporterNodeSet Nodes;
            std::vector<FWheelBind> Wheels;
            FConvoyPose Pose{};
            bool Parked = false;
            FConvoyPose ParkedPose{};
        };

        void ApplyPoseToEntry(FConvoyEntry& entry, const FConvoyPose& pose) const;

        std::vector<FConvoyEntry> entries_;
        std::vector<Runtime::TerrainComponent*> terrains_;
        std::shared_ptr<Assets::Node> portalGate_;
        glm::vec3 portalGateBase_{0.0f};
        float wheelRadius_ = 0.80f;
    };
}
