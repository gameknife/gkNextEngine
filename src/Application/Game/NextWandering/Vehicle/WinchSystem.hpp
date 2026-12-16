#pragma once

#include "Engine/Assets/AssetsFwd.hpp"
#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"

#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

class NextPhysics;

namespace NextWandering
{
    struct FWinchAnchorCandidate
    {
        int AnchorIndex = -1;
        std::string Label;
        glm::vec3 WorldPos{0.0f};
        float Distance = 0.0f;
        bool IsSelected = false;
        bool IsAttached = false;
    };

    class FWinchSystem final
    {
    public:
        // Pure physics solver for unit tests and runtime winch tensioning/reeling.
        // Always clamps pull force <= 1.4 * mass * g to keep off-center righting stable.
        static glm::vec3 ComputeWinchForce(const glm::vec3& hookPos, const glm::vec3& anchorPos,
                                           const glm::vec3& bodyVelocity, float lockedLength, bool reeling,
                                           float massKg, float maxForceNewtons, float holdDamping);

        void InjectCableAsset(std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials);
        void OnSceneLoaded(Assets::Scene& scene);
        void OnSceneUnloaded();

        void BindAnchors(const std::vector<FWinchAnchor>& anchors, const FWinchConfig& cfg);
        void Reset();

        // Cycle active body hook point (front / rear / left / right) and refresh best candidate.
        void CycleHook(const FTransporterVehicle& vehicle);
        // Attach to best in-range anchor (returns false if none within range).
        void AttachSupport(const FTransporterVehicle& vehicle, glm::vec3 anchor, const std::string& code);
        bool HasSupport() const { return attached_ && support_; }
        bool TryAttach(const FTransporterVehicle& vehicle, std::string* outStatus = nullptr);
        void SelectHook(const FTransporterVehicle& vehicle, int hook);
        void Attach(const FTransporterVehicle& vehicle, const FWinchAnchorCandidate& chosen);
        void Detach();

        void Tick(float deltaSeconds, NextPhysics* physics, const FTransporterVehicle& vehicle, bool reelHeld,
                  const FTransporterVehicle* target, int targetHook);

        bool IsAttached() const { return attached_; }
        bool IsReeling() const { return attached_ && reeling_; }
        int HookIndex() const { return hookIndex_; }
        const char* HookName() const { return FTransporterVehicle::WinchHookName(hookIndex_); }
        const std::string& AttachedAnchorLabel() const { return attachedLabel_; }
        float LockedLength() const { return lockedLength_; }
        float CableLength() const { return currentLength_; }
        void SetExtension(float meters) { maxRange_ = std::max(28.f, config_.MaxRangeMeters) + meters; }
        bool InRange(float distance) const { return distance >= 2.2f && distance <= maxRange_; }
        FWinchAnchorCandidate Candidate(size_t index, float distance) const;
        float MaxRange() const { return maxRange_; }
        glm::vec3 HookWorldPos() const { return lastHookWorld_; }
        glm::vec3 AnchorWorldPos() const { return attachedAnchorPos_; }

        const std::vector<FWinchAnchorCandidate>& InRangeCandidates() const { return candidates_; }
        int BestCandidateIndex() const { return bestCandidateIdx_; }

    private:
        void RefreshCandidates(const FTransporterVehicle& vehicle);
        void UpdateCableVisual(bool visible, const glm::vec3& a, const glm::vec3& b) const;

        bool cableAssetInjected_ = false;
        uint32_t cableModelId_ = 0;
        uint32_t cableMaterialId_ = 0;
        std::shared_ptr<Assets::Node> cableNode_;

        std::vector<FWinchAnchor> anchors_;
        FWinchConfig config_{};
        float maxRange_ = 32.0f;

        int hookIndex_ = 0;
        bool support_ = false;
        bool righting_ = false;
        float previousTilt_ = 0.f;
        bool attached_ = false;
        bool reeling_ = false;
        int attachedAnchorIdx_ = -1;
        std::string attachedLabel_;
        glm::vec3 attachedAnchorPos_{0.0f};
        glm::vec3 lastHookWorld_{0.0f};
        float lockedLength_ = 0.0f;
        float currentLength_ = 0.0f;

        std::vector<FWinchAnchorCandidate> candidates_;
        int bestCandidateIdx_ = -1;
    };
}
