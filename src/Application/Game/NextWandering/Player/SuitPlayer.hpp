#pragma once

#include "Engine/Assets/AssetsFwd.hpp"
#include "Engine/Assets/Data/RigAsset.hpp"
#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Player/SuitDynamics.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"
#include "Gameplay/Character/NextCharacterController.h"
#include "Gameplay/Rig/RigLayeredAnimator.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>

class NextPhysics;

namespace Runtime
{
    class TerrainComponent;
}

namespace NextWandering
{
    struct FFootInput
    {
        float Forward = 0.0f; // -1..+1, camera relative
        float Right = 0.0f;   // -1..+1
        bool Sprint = false;  // Shift
        bool Walk = false;    // Ctrl
        bool Jump = false;    // pressed this frame
    };

    // What the suit reads from the world each frame.
    struct FFootWorld
    {
        const std::vector<Runtime::TerrainComponent*>* Terrains = nullptr;
        const std::unordered_set<uint32_t>* IceBridgeBodies = nullptr;
        const std::unordered_set<uint32_t>* DeckBodies = nullptr;
        std::function<void(glm::vec2 ankle, glm::vec2 forward)> StampBoot;
        // Distance to the first scene hit along a ray. The suit itself is not ray-cast visible.
        std::function<std::optional<float>(const glm::vec3& origin, const glm::vec3& direction, float maxDistance)>
            RayCast;
        // Work-area rectangle in engine XZ; the suit stops at its edge and warns inside the margin.
        glm::vec2 BoundsMin{-770.0f, -640.0f};
        glm::vec2 BoundsMax{770.0f, 770.0f};
        float BoundsWarningMargin = 60.0f;
    };

    enum class EFootGait : uint8_t
    {
        Idle,
        Walk,
        Jog,
        Sprint,
    };

    enum class EFootJump : uint8_t
    {
        None,
        Up,
        Air,
        Down,
    };

    // The on-foot character: the we_suit.scad rig and its 3C. Movement integrates a velocity toward the
    // input (heavy suit: slow to start, slow to stop, slippery on ice, slowed by deep snow); the body
    // turns toward where it is going at a limited rate, and the animation reads the measured velocity in
    // the body frame, so a sharp turn shows side and back steps instead of a pivot. A procedural pass
    // leans the body into acceleration and turns the head toward where the camera looks. The camera arm
    // retracts in front of anything between the suit and the lens.
    class FSuitPlayer final
    {
    public:
        void InjectRigAssets(std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials);
        void OnSceneLoaded(Assets::Scene& scene);
        void OnSceneUnloaded();
        void PoseMenuDriver(float time, float dt, glm::vec3 eye, glm::vec3 feet);
        void UpdateCrew(float dt, glm::vec3 eye);
        size_t CrewCount() const { return crew_.size(); }

        void Spawn(NextPhysics* physics, const glm::vec3& worldFootPos, float yawRad);
        void Despawn();
        const Assets::FRigClip* AccessClip(const char* name) const;
        void BeginAccess();
        struct FCabGrip
        {
            glm::vec3 target{0};
            float weight = 0;
        };
        using FCabGrips = std::array<FCabGrip, 2>;
        void PoseAccess(const Assets::FRigClip& clip, float phase, glm::vec3 position, float yaw, float dt,
                        const FCabGrips& grips, float torsoYaw = 0.f);
        void PoseDriver(const Assets::FRigClip& clip, glm::vec3 base, glm::quat rotation, glm::vec3 seat);

        void AddLookDelta(float deltaX, float deltaY);
        void AdjustZoom(float wheelDelta);
        // "red" (default) or "white": the suit fabric. Takes effect immediately on a spawned suit.
        void SetSuitColor(std::string_view name);

        void Update(float deltaSeconds, const FFootInput& input, const FFootWorld& world);

        FCameraSample BuildCameraSample() const;

        bool IsActive() const { return active_; }

        // Something held in both arms at the chest: no sprint or jump, a slower stride, arms locked on the
        // load. CarryPose is where the load's base sits (bottom centre, +X across the chest).
        void ReachParcel(glm::vec3 target, glm::vec3 stance, float reach, float crouch)
        {
            reaching_ = true;
            parcelTarget_ = target;
            stance_ = stance;
            reach_ = reach;
            crouch_ = crouch;
        }
        void EndReach() { reaching_ = false; reach_ = crouch_ = 0.f; }
        void SetCarry(bool carrying) { carry_ = carrying; }
        bool Carrying() const { return carry_; }
        glm::vec3 CarryPosition() const;
        glm::quat CarryRotation() const;
        glm::vec3 Position() const { return position_; }
        float CameraYaw() const { return cameraYaw_; }
        float Yaw() const { return bodyYaw_; }
        bool IsNearBoundary() const { return nearBoundary_; }

        // State for HUD and agent queries.
        EFootGait Gait() const { return gait_; }
        EFootJump Jump() const { return jumpPhase_; }
        float Speed() const { return glm::length(glm::vec2(velocity_.x, velocity_.z)); }
        bool OnGround() const { return onGround_; }
        float VisualSink() const { return visualSink_; }
        ESurfaceType Surface() const { return surface_; }
        float CameraArm() const { return cameraArm_; }
        const std::string& AnimName() const { return animName_; }
        const char* SuitColorName() const { return suitColor_ == 1 ? "white" : "red"; }
        static const char* GaitName(EFootGait gait);
        static const char* JumpName(EFootJump jump);

    private:
        void UpdateMovement(float dt, const FFootInput& input, const FFootWorld& world);
        void UpdateBodyYaw(float dt);
        void UpdateAnimation(float dt);
        void UpdateProcedural(float dt, const FFootWorld& world);
        void UpdateCamera(float dt, const FFootWorld& world);
        void PlaceVisual();
        void ApplySuitColor();
        float GroundHeight(const FFootWorld& world, float x, float z, float fallback) const;

        // Rig asset and injected ids (survive scene reloads).
        bool rigLoaded_ = false;
        Assets::FRigAsset rigAsset_{};
        std::vector<uint32_t> partModelIds_;
        std::vector<std::array<uint32_t, 16>> partMaterialIds_;
        std::array<uint32_t, 2> fabricMaterials_{}; // red, white
        bool hasFabric_ = false;
        int suitColor_ = 0;

        // Share the player's meshes, clips and non-fabric materials. Each worker has
        // independent timing, arm targets and equipment springs.
        struct FWorker
        {
            Assets::Node* Anchor = nullptr;
            Assets::Node* Body = nullptr;
            NextGameplay::FRigLayeredAnimator Animator;
            FSuitDynamics Dynamics;
            std::vector<glm::mat4> Transforms;
            std::string Action;
            float Time = 0.f;
        };
        void BindCrew(Assets::Scene& scene);
        void PoseWorker(FWorker& worker, float dt);
        std::array<uint32_t, 4> crewFabric_{};
        std::vector<FWorker> crew_;

        // Scene instance.
        Assets::Scene* scene_ = nullptr;
        std::shared_ptr<Assets::Node> worldNode_;
        std::vector<Assets::Node*> boneNodes_;
        std::vector<Assets::Node*> partNodes_;
        NextGameplay::FRigLayeredAnimator animator_;
        NextGameplay::FRigLayerHandle baseLayer_ = NextGameplay::invalidRigLayerHandle;
        std::array<const Assets::FRigClip*, 13> locomotionClips_{}; // idle, walk f/b/l/r, run.., sprint..
        const Assets::FRigClip* jumpUp_ = nullptr;
        const Assets::FRigClip* jumpAir_ = nullptr;
        const Assets::FRigClip* jumpDown_ = nullptr;
        struct FLegBones
        {
            int32_t thigh = -1;
            int32_t calf = -1;
            int32_t foot = -1;
        };
        std::array<FLegBones, 2> legs_{};
        FSuitDynamics dynamics_;
        int32_t pelvisBone_ = -1;
        int32_t torsoBone_ = -1;
        int32_t headBone_ = -1;
        struct FArmBones
        {
            int32_t upper = -1;
            int32_t lower = -1;
            int32_t hand = -1;
        };
        std::array<FArmBones, 2> arms_{}; // left, right
        bool reaching_ = false;
        glm::vec3 parcelTarget_{0};
        glm::vec3 stance_{0};
        float reach_ = 0.f;
        float crouch_ = 0.f;
        bool carry_ = false;
        float carryBlend_ = 0.0f;
        std::vector<glm::mat4> transforms_;
        std::string animName_;

        NextCharacterController controller_;
        bool active_ = false;
        bool nearBoundary_ = false;

        // Movement.
        glm::vec3 position_{0.0f};
        glm::vec3 planarVelocity_{0.0f}; // commanded
        float verticalVelocity_ = 0.0f;
        glm::vec3 velocity_{0.0f};       // measured, smoothed: what the animation reads
        glm::vec3 previousVelocity_{0.0f};
        glm::vec3 moveIntent_{0.0f};     // unit input direction (world), zero when idle
        EFootGait gait_ = EFootGait::Idle;
        bool onGround_ = true;
        ESurfaceType surface_ = ESurfaceType::ShallowSnow;
        std::array<bool, 2> bootPlanted_{};
        float snowLift_ = 0.0f;
        float visualSink_ = 0.0f;
        EFootJump jumpPhase_ = EFootJump::None;
        bool movingLanding_ = false;
        float jumpElapsed_ = 0.0f;
        float airTime_ = 0.0f; // off the ground without a jump: a short grace before the fall pose

        // Body and procedural pose.
        float bodyYaw_ = 0.0f;
        glm::vec2 moveDirection_{0.0f, 1.0f}; // smoothed body-frame direction for the blend space
        glm::vec2 lean_{0.0f};                // roll, pitch degrees
        glm::vec2 leanVelocity_{0.0f};

        // Camera.
        float cameraYaw_ = 0.0f;
        float cameraPitch_ = 0.24f;
        float cameraDistance_ = 5.4f;
        float cameraArm_ = 5.4f;
        float cameraFov_ = 56.0f;
        float focusHeight_ = 0.0f;
        glm::vec3 cameraEye_{0.0f};
        glm::vec3 cameraTarget_{0.0f, 0.0f, -1.0f};
    };
}
