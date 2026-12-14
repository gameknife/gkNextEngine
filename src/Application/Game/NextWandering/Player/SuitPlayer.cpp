#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Player/SuitPlayer.hpp"

#include "Engine/Assets/Core/Model.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/PhysicsComponent.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Engine/Runtime/Scene/SceneBuilder.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Gameplay/Rig/RigInstance.h"
#include "Gameplay/Rig/RigPoseOps.h"
#include "Modules/ScadLoader/FScadRig.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

namespace NextWandering
{
    namespace
    {
        constexpr const char* kSuitRigPath = "assets/scad/characters/we_suit.scad";
        constexpr float kParkedY = -1000.0f;
        constexpr float kPi = 3.14159265f;
        const glm::vec3 kAxisX(1.0f, 0.0f, 0.0f);
        const glm::vec3 kAxisY(0.0f, 1.0f, 0.0f);
        const glm::vec3 kAxisZ(0.0f, 0.0f, 1.0f);

        // The suit fabric (the rig's tint placeholder): nw.suitColor picks one.
        const glm::vec3 kFabricRed(0.55f, 0.06f, 0.045f);
        const glm::vec3 kFabricWhite(0.78f, 0.79f, 0.80f);

        // Gait speeds match the clips' authored speeds (we_suit.scad GAIT_*), so the feet plant at 1x.
        constexpr float kWalkSpeed = 1.4f;
        constexpr float kJogSpeed = 3.2f;
        constexpr float kSprintSpeed = 5.4f;

        // A heavy suit: slow to get going, slower still to wind up a sprint, quick-ish to brake.
        constexpr float kGroundAcceleration = 14.0f;
        constexpr float kSprintAcceleration = 8.0f;
        constexpr float kGroundDeceleration = 18.0f;
        constexpr float kAirAcceleration = 2.5f;
        constexpr float kGravity = -15.0f;
        constexpr float kJumpSpeed = 4.8f;
        constexpr float kVelocitySmoothingSeconds = 0.05f;
        constexpr float kFallGraceSeconds = 0.15f;

        constexpr float kJumpUpSeconds = 0.26f;
        constexpr float kJumpDownSeconds = 0.40f;
        constexpr float kJumpFadeSeconds = 0.08f;

        // The body turns toward where it is going, at a capped rate that drops with speed.
        constexpr float kBodyYawFollowSeconds = 0.10f;
        constexpr float kTurnRateWalkDegrees = 420.0f;
        constexpr float kTurnRateSprintDegrees = 220.0f;

        constexpr float kMoveThreshold = 0.15f;
        constexpr float kDirectionSmoothingSeconds = 0.08f;
        constexpr float kLocomotionFadeSeconds = 0.14f;
        constexpr float kMinPlayRate = 0.7f;
        constexpr float kMaxPlayRate = 1.3f;

        // Whole-body lean into acceleration (NextDayz survivor values).
        constexpr float kLeanRollPerMps2 = 0.9f;
        constexpr float kLeanPitchPerMps2 = 0.55f;
        constexpr float kLeanMaxRollDegrees = 9.0f;
        constexpr float kLeanMaxPitchDegrees = 7.0f;
        constexpr float kLeanSpring = 70.0f;
        constexpr float kLeanDamping = 12.0f;

        // Head look toward where the camera looks.
        constexpr float kLookMaxYawDegrees = 75.0f;
        constexpr float kLookMaxPitchDegrees = 25.0f;
        constexpr float kLookTorsoShare = 0.25f;
        constexpr float kLookSmoothingSeconds = 0.22f;

        // Camera.
        constexpr float kFocusHeight = 1.5f;
        constexpr float kFocusSmoothingSeconds = 0.12f;
        constexpr float kArmProbeRadius = 0.2f;
        constexpr float kArmProbePadding = 0.05f;
        constexpr float kArmReturnSpeed = 5.0f;
        constexpr float kSprintPullBack = 0.7f;
        constexpr float kSprintFovKick = 6.0f;
        constexpr float kBaseFov = 56.0f;
        constexpr float kMinEyeAboveGround = 0.4f;

        struct FSurfaceFeel
        {
            float Speed = 1.0f;
            float Acceleration = 1.0f;
            float Deceleration = 1.0f;
            float Sink = 0.0f; // how far the boots sink, metres
        };

        FSurfaceFeel SurfaceFeel(ESurfaceType surface)
        {
            switch (surface)
            {
            case ESurfaceType::PackedRoad: return {1.0f, 1.0f, 1.0f, 0.0f};
            case ESurfaceType::Gravel: return {0.91f, 0.86f, 0.85f, 0.01f};
            case ESurfaceType::BareIce: return {0.96f, 0.48f, 0.34f, 0.0f};
            case ESurfaceType::BlackIce: return {0.95f, 0.30f, 0.18f, 0.0f};
            case ESurfaceType::DeepSnow: return {0.72f, 0.70f, 1.20f, 0.08f};
            case ESurfaceType::ShallowSnow:
            default: return {0.92f, 0.90f, 1.0f, 0.03f};
            }
        }

        float WrapAngle(float radians)
        {
            return std::remainder(radians, 2.0f * kPi);
        }

        // Fraction of the way to close in `dt` for an exponential follow with time constant `seconds`.
        float Smoothing(float dt, float seconds)
        {
            return 1.0f - std::exp(-dt / std::max(seconds, 1.0e-3f));
        }

        glm::vec3 MoveTowards(const glm::vec3& from, const glm::vec3& to, float maxStep)
        {
            const glm::vec3 delta = to - from;
            const float distance = glm::length(delta);
            return distance <= maxStep || distance < 1.0e-5f ? to : from + delta * (maxStep / distance);
        }

        // idle / walk / run / sprint weights for a speed between the authored anchors.
        std::array<float, 4> SpeedWeights(float speed, float a, float b, float c)
        {
            if (speed <= 0.0f)
            {
                return {1.0f, 0.0f, 0.0f, 0.0f};
            }
            if (speed < a)
            {
                const float t = speed / a;
                return {1.0f - t, t, 0.0f, 0.0f};
            }
            if (speed < b)
            {
                const float t = (speed - a) / (b - a);
                return {0.0f, 1.0f - t, t, 0.0f};
            }
            if (speed < c)
            {
                const float t = (speed - b) / (c - b);
                return {0.0f, 0.0f, 1.0f - t, t};
            }
            return {0.0f, 0.0f, 0.0f, 1.0f};
        }

        // FRigInstance names part nodes "<prefix>/<bone>__part<N>".
        int PartIndexFromName(const std::string& name)
        {
            const size_t at = name.rfind("__part");
            if (at == std::string::npos)
            {
                return -1;
            }
            const char* digits = name.c_str() + at + 6;
            char* end = nullptr;
            const long index = std::strtol(digits, &end, 10);
            return end != digits && *end == '\0' ? static_cast<int>(index) : -1;
        }

        void CollectPartNodes(Assets::Node* node, std::vector<Assets::Node*>& parts)
        {
            if (!node)
            {
                return;
            }
            const int index = PartIndexFromName(node->GetName());
            if (index >= 0 && static_cast<size_t>(index) < parts.size())
            {
                parts[static_cast<size_t>(index)] = node;
            }
            for (const std::shared_ptr<Assets::Node>& child : node->Children())
            {
                CollectPartNodes(child.get(), parts);
            }
        }

        const std::unordered_set<uint32_t> kNoBodies;

        constexpr std::array<const char*, 13> kLocomotionClipNames = {
            "idle",
            "walk_f", "walk_b", "walk_l", "walk_r",
            "run_f", "run_b", "run_l", "run_r",
            "sprint_f", "sprint_b", "sprint_l", "sprint_r",
        };
    }

    const char* FSuitPlayer::GaitName(EFootGait gait)
    {
        switch (gait)
        {
        case EFootGait::Walk: return "walk";
        case EFootGait::Jog: return "jog";
        case EFootGait::Sprint: return "sprint";
        case EFootGait::Idle:
        default: return "idle";
        }
    }

    const char* FSuitPlayer::JumpName(EFootJump jump)
    {
        switch (jump)
        {
        case EFootJump::Up: return "up";
        case EFootJump::Air: return "air";
        case EFootJump::Down: return "down";
        case EFootJump::None:
        default: return "none";
        }
    }

    void FSuitPlayer::InjectRigAssets(std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials)
    {
        partModelIds_.clear();
        partMaterialIds_.clear();
        hasFabric_ = false;

        if (!rigLoaded_)
        {
            std::string error;
            std::vector<std::string> warnings;
            const Assets::ScadRigLoadOptions opts{};
            if (!Assets::FScadRigLoader::LoadRig(kSuitRigPath, opts, rigAsset_, error, &warnings))
            {
                SPDLOG_WARN("[NextWandering] failed to load suit rig '{}': {}", kSuitRigPath, error);
                return;
            }
            rigLoaded_ = true;
            for (const std::string& warning : warnings)
            {
                SPDLOG_WARN("[NextWandering] suit rig: {}", warning);
            }
            SPDLOG_INFO("[NextWandering] loaded suit rig '{}' ({} bones, {} parts, {} clips)", kSuitRigPath,
                        rigAsset_.bones.size(), rigAsset_.parts.size(), rigAsset_.clips.size());
        }

        partModelIds_.reserve(rigAsset_.parts.size());
        partMaterialIds_.reserve(rigAsset_.parts.size());
        for (const Assets::FRigPart& part : rigAsset_.parts)
        {
            models.push_back(rigAsset_.partModels[static_cast<size_t>(part.modelIndex)]);
            partModelIds_.push_back(static_cast<uint32_t>(models.size() - 1));

            std::array<uint32_t, 16> mats{};
            for (size_t sec = 0; sec < part.sectionColors.size() && sec < mats.size(); ++sec)
            {
                const bool tintable = sec < part.sectionTintable.size() && part.sectionTintable[sec];
                if (!tintable)
                {
                    mats[sec] = Assets::SceneBuilder::AddRigSectionMaterial(materials, part, sec);
                    continue;
                }
                // Every fabric section shares the same surface, so one red and one white material
                // serve the whole suit and a colour change is a material id swap.
                if (!hasFabric_)
                {
                    Assets::FRigPart tinted = part;
                    tinted.sectionColors[sec] = glm::vec4(kFabricRed, 1.0f);
                    fabricMaterials_[0] = Assets::SceneBuilder::AddRigSectionMaterial(materials, tinted, sec);
                    tinted.sectionColors[sec] = glm::vec4(kFabricWhite, 1.0f);
                    fabricMaterials_[1] = Assets::SceneBuilder::AddRigSectionMaterial(materials, tinted, sec);
                    hasFabric_ = true;
                }
                mats[sec] = fabricMaterials_[static_cast<size_t>(suitColor_)];
            }
            partMaterialIds_.push_back(mats);
        }
    }

    void FSuitPlayer::OnSceneLoaded(Assets::Scene& scene)
    {
        scene_ = nullptr;
        worldNode_.reset();
        boneNodes_.clear();
        partNodes_.clear();
        animator_ = NextGameplay::FRigLayeredAnimator{};
        baseLayer_ = NextGameplay::invalidRigLayerHandle;
        if (!rigLoaded_ || partModelIds_.empty())
        {
            return;
        }
        scene_ = &scene;

        worldNode_ = Assets::Node::CreateNode("we_player_suit", glm::vec3(0.0f, kParkedY, 0.0f),
                                              glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::vec3(1.0f),
                                              scene.GenerateInstanceId());
        auto physics = std::make_shared<Runtime::PhysicsComponent>();
        physics->SetMobility(Runtime::ENodeMobility::Dynamic);
        worldNode_->AddComponent(physics);
        scene.AddNode(worldNode_);

        NextGameplay::FRigInstanceDesc desc{};
        desc.namePrefix = "we_player_suit";
        desc.partModelIds = partModelIds_;
        desc.partMaterialIds = partMaterialIds_;
        std::shared_ptr<Assets::Node> rigRoot = NextGameplay::FRigInstance::Instantiate(scene, rigAsset_, desc, boneNodes_);
        if (rigRoot)
        {
            rigRoot->SetParent(worldNode_);
        }
        worldNode_->RecalcTransform(true);

        partNodes_.assign(rigAsset_.parts.size(), nullptr);
        CollectPartNodes(worldNode_.get(), partNodes_);
        ApplySuitColor();
        // The camera arm and the ground probes look past the suit.
        Assets::NodeUtils::SetRayCastVisibleRecursive(worldNode_, false);

        animator_.Bind(&rigAsset_, boneNodes_, worldNode_.get());
        baseLayer_ = animator_.CreateLayer("base", NextGameplay::ERigLayerBlendMode::Override,
                                           NextGameplay::FRigBoneMask::FullBody(rigAsset_));
        for (size_t i = 0; i < kLocomotionClipNames.size(); ++i)
        {
            locomotionClips_[i] = rigAsset_.FindClip(kLocomotionClipNames[i]);
            if (!locomotionClips_[i])
            {
                SPDLOG_WARN("[NextWandering] suit rig has no '{}' clip", kLocomotionClipNames[i]);
            }
        }
        jumpUp_ = rigAsset_.FindClip("jump_up");
        jumpAir_ = rigAsset_.FindClip("jump_air_loop");
        jumpDown_ = rigAsset_.FindClip("jump_down");
        rootBone_ = rigAsset_.FindBone("root");
        torsoBone_ = rigAsset_.FindBone("torso");
        headBone_ = rigAsset_.FindBone("head");

        animator_.SetLoopBlend(baseLayer_, {{locomotionClips_[0], 1.0f}}, "locomotion", 1.0f, 0.0f);
        animator_.Update(0.0f);
        scene.MarkDirty();
    }

    void FSuitPlayer::OnSceneUnloaded()
    {
        // The rig asset and the injected model / material ids survive the reload; only scene handles go.
        Despawn();
        animator_ = NextGameplay::FRigLayeredAnimator{};
        baseLayer_ = NextGameplay::invalidRigLayerHandle;
        boneNodes_.clear();
        partNodes_.clear();
        worldNode_.reset();
        scene_ = nullptr;
    }

    void FSuitPlayer::SetSuitColor(std::string_view name)
    {
        const int color = name == "white" ? 1 : 0;
        if (color == suitColor_)
        {
            return;
        }
        suitColor_ = color;
        ApplySuitColor();
    }

    void FSuitPlayer::ApplySuitColor()
    {
        if (!hasFabric_ || !scene_)
        {
            return;
        }
        const uint32_t fabric = fabricMaterials_[static_cast<size_t>(suitColor_)];
        for (size_t partIndex = 0; partIndex < partNodes_.size() && partIndex < rigAsset_.parts.size(); ++partIndex)
        {
            Assets::Node* node = partNodes_[partIndex];
            Runtime::RenderComponent* render = node ? node->GetComponent<Runtime::RenderComponent>() : nullptr;
            if (!render)
            {
                continue;
            }
            const Assets::FRigPart& part = rigAsset_.parts[partIndex];
            std::array<uint32_t, 16> materials = render->GetMaterials();
            for (size_t sec = 0; sec < part.sectionTintable.size() && sec < materials.size(); ++sec)
            {
                if (part.sectionTintable[sec])
                {
                    materials[sec] = fabric;
                }
            }
            render->SetMaterials(materials);
        }
        scene_->MarkDirty();
    }

    void FSuitPlayer::Spawn(NextPhysics* physics, const glm::vec3& worldFootPos, float yawRad)
    {
        Despawn();
        position_ = worldFootPos;
        // yawRad is a view yaw: the camera looks along it, the suit faces the same way.
        cameraYaw_ = yawRad;
        cameraPitch_ = 0.24f;
        bodyYaw_ = WrapAngle(yawRad + kPi);
        planarVelocity_ = glm::vec3(0.0f);
        verticalVelocity_ = 0.0f;
        velocity_ = glm::vec3(0.0f);
        previousVelocity_ = glm::vec3(0.0f);
        moveIntent_ = glm::vec3(0.0f);
        gait_ = EFootGait::Idle;
        onGround_ = true;
        visualSink_ = 0.0f;
        jumpPhase_ = EFootJump::None;
        jumpElapsed_ = 0.0f;
        airTime_ = 0.0f;
        moveDirection_ = glm::vec2(0.0f, 1.0f);
        lean_ = glm::vec2(0.0f);
        leanVelocity_ = glm::vec2(0.0f);
        lookYaw_ = 0.0f;
        lookPitch_ = 0.0f;
        nearBoundary_ = false;

        if (physics)
        {
            FCharacterControllerSettings settings{};
            settings.initialPosition = worldFootPos + glm::vec3(0.0f, 0.15f, 0.0f);
            settings.height = 1.75f;
            settings.radius = 0.36f;
            settings.maxSlopeAngle = 48.0f;
            settings.maxStepHeight = 0.42f;
            controller_.Create(physics, settings);
        }
        active_ = true;

        if (baseLayer_ != NextGameplay::invalidRigLayerHandle)
        {
            animator_.SetLoopBlend(baseLayer_, {{locomotionClips_[0], 1.0f}}, "locomotion", 1.0f, 0.0f);
        }
        PlaceVisual();
        if (scene_)
        {
            // Moving nodes do not refresh the CPU ray-cast BVH, so it still holds the yard machines where the
            // scene was last rebuilt. Refresh it once so the camera arm sees them where they stand now.
            scene_->MarkDirty();
        }

        focusHeight_ = position_.y + kFocusHeight;
        cameraArm_ = cameraDistance_;
        cameraFov_ = kBaseFov;
        const glm::vec3 forward(-std::sin(cameraYaw_), 0.0f, -std::cos(cameraYaw_));
        const glm::vec3 focus(position_.x, focusHeight_, position_.z);
        cameraEye_ = focus + (-forward * std::cos(cameraPitch_) + kAxisY * std::sin(cameraPitch_)) * cameraArm_;
        cameraTarget_ = focus + kAxisY * 0.1f;
    }

    void FSuitPlayer::Despawn()
    {
        controller_.Destroy();
        active_ = false;
        nearBoundary_ = false;
        PlaceVisual();
    }

    void FSuitPlayer::AddLookDelta(float deltaX, float deltaY)
    {
        cameraYaw_ = WrapAngle(cameraYaw_ - deltaX * 0.0045f);
        cameraPitch_ = std::clamp(cameraPitch_ + deltaY * 0.0038f, -0.30f, 1.05f);
    }

    void FSuitPlayer::AdjustZoom(float wheelDelta)
    {
        cameraDistance_ = std::clamp(cameraDistance_ - wheelDelta * 0.6f, 2.4f, 11.0f);
    }

    void FSuitPlayer::Update(float deltaSeconds, const FFootInput& input, const FFootWorld& world)
    {
        if (!active_)
        {
            return;
        }
        const float dt = std::clamp(deltaSeconds, 1.0e-4f, 0.08f);

        UpdateMovement(dt, input, world);
        UpdateBodyYaw(dt);
        const bool animated = baseLayer_ != NextGameplay::invalidRigLayerHandle && animator_.IsBound();
        if (animated)
        {
            UpdateAnimation(dt);
            animator_.Evaluate(dt);
            UpdateProcedural(dt);
        }
        PlaceVisual();
        if (animated)
        {
            animator_.Apply();
        }
        if (scene_)
        {
            scene_->MarkTransformDirty();
        }
        UpdateCamera(dt, world);
    }

    float FSuitPlayer::GroundHeight(const FFootWorld& world, float x, float z, float fallback) const
    {
        if (world.Terrains)
        {
            for (const Runtime::TerrainComponent* terrain : *world.Terrains)
            {
                if (terrain && terrain->HasData() && terrain->ContainsWorld(x, z))
                {
                    return terrain->SampleHeight(x, z);
                }
            }
        }
        return fallback;
    }

    void FSuitPlayer::UpdateMovement(float dt, const FFootInput& input, const FFootWorld& world)
    {
        static const std::vector<Runtime::TerrainComponent*> noTerrains;
        const std::vector<Runtime::TerrainComponent*>& terrains = world.Terrains ? *world.Terrains : noTerrains;
        const bool hasController = controller_.IsValid();
        if (onGround_)
        {
            surface_ = FSurfaceQuery::SampleWheel(
                terrains, hasController ? controller_.GetGroundBodyID() : NextBodyID{}, position_,
                world.IceBridgeBodies ? *world.IceBridgeBodies : kNoBodies, world.DeckBodies);
        }
        const FSurfaceFeel feel = SurfaceFeel(surface_);

        // Camera-relative intent. yaw = 0 looks toward -Z.
        const glm::vec3 camForward(-std::sin(cameraYaw_), 0.0f, -std::cos(cameraYaw_));
        const glm::vec3 camRight(std::cos(cameraYaw_), 0.0f, -std::sin(cameraYaw_));
        glm::vec3 moveDir = camForward * input.Forward + camRight * input.Right;
        const float moveLen = glm::length(moveDir);
        moveIntent_ = moveLen > 1.0e-3f ? moveDir / moveLen : glm::vec3(0.0f);
        const bool moving = moveLen > 1.0e-3f;

        float gaitSpeed = 0.0f;
        if (moving)
        {
            gait_ = input.Walk ? EFootGait::Walk : input.Sprint ? EFootGait::Sprint : EFootGait::Jog;
            gaitSpeed = gait_ == EFootGait::Walk ? kWalkSpeed : gait_ == EFootGait::Sprint ? kSprintSpeed : kJogSpeed;
        }
        else
        {
            gait_ = EFootGait::Idle;
        }
        const float speed = gaitSpeed * feel.Speed;
        const glm::vec3 targetVelocity = moveIntent_ * speed;

        const bool wasOnGround = onGround_;
        const bool jump = input.Jump && wasOnGround &&
                          (jumpPhase_ == EFootJump::None || jumpPhase_ == EFootJump::Down);

        // Integrate toward the target: starting, braking and turning all take time; in the air only a
        // little steering, and letting go keeps the momentum.
        if (wasOnGround)
        {
            const float currentSpeed = glm::length(planarVelocity_);
            const bool braking = speed < currentSpeed - 0.01f || glm::dot(targetVelocity, planarVelocity_) < 0.0f;
            const float rate = braking ? kGroundDeceleration * feel.Deceleration
                               : currentSpeed > kJogSpeed ? kSprintAcceleration * feel.Acceleration
                                                          : kGroundAcceleration * feel.Acceleration;
            planarVelocity_ = MoveTowards(planarVelocity_, targetVelocity, rate * dt);
        }
        else if (speed > 0.0f)
        {
            planarVelocity_ = MoveTowards(planarVelocity_, targetVelocity, kAirAcceleration * dt);
        }

        if (jump)
        {
            verticalVelocity_ = kJumpSpeed;
        }
        else if (wasOnGround)
        {
            verticalVelocity_ = 0.0f;
        }
        else
        {
            verticalVelocity_ += kGravity * dt;
        }

        const glm::vec3 previousPosition = position_;
        if (hasController)
        {
            controller_.UpdateWithVelocity(planarVelocity_ + glm::vec3(0.0f, verticalVelocity_, 0.0f), true, dt);
            position_ = controller_.GetPosition();
            onGround_ = controller_.IsOnGround();
        }
        else
        {
            // No physics (unit tests, a failed controller): slide over the terrain.
            position_ += planarVelocity_ * dt;
            const float ground = GroundHeight(world, position_.x, position_.z, position_.y);
            position_.y = std::max(ground, position_.y + verticalVelocity_ * dt);
            onGround_ = position_.y <= ground + 1.0e-3f && verticalVelocity_ <= 0.0f;
        }
        if (onGround_ && !wasOnGround && !jump)
        {
            verticalVelocity_ = 0.0f;
        }

        // Work-area air wall, with a warning band inside it.
        const glm::vec2 lo = world.BoundsMin;
        const glm::vec2 hi = world.BoundsMax;
        if (position_.x < lo.x || position_.x > hi.x || position_.z < lo.y || position_.z > hi.y)
        {
            position_.x = std::clamp(position_.x, lo.x, hi.x);
            position_.z = std::clamp(position_.z, lo.y, hi.y);
            if (hasController)
            {
                controller_.SetPosition(position_);
            }
        }
        const float inside = std::min(std::min(position_.x - lo.x, hi.x - position_.x),
                                      std::min(position_.z - lo.y, hi.y - position_.z));
        nearBoundary_ = inside < world.BoundsWarningMargin;

        // The animation reads what the body actually did, so walls and stops show up in the legs.
        const glm::vec3 measured = (position_ - previousPosition) / dt;
        previousVelocity_ = velocity_;
        velocity_ = glm::mix(velocity_, measured, Smoothing(dt, kVelocitySmoothingSeconds));

        // Running into a wall eats the speed; glancing contacts keep well over the threshold and slide on.
        const float achievedSpeed = glm::length(glm::vec2(measured.x, measured.z));
        const float commandedSpeed = glm::length(planarVelocity_);
        if (onGround_ && commandedSpeed > 0.5f && achievedSpeed < commandedSpeed * 0.35f)
        {
            planarVelocity_ = glm::vec3(measured.x, 0.0f, measured.z);
        }

        // Jump phases: up (launch), air (loop), down (landing). Walking off a ledge gets a short grace first.
        airTime_ = onGround_ ? 0.0f : airTime_ + dt;
        const auto begin = [this](EFootJump phase)
        {
            jumpPhase_ = phase;
            jumpElapsed_ = 0.0f;
        };
        if (jump)
        {
            begin(EFootJump::Up);
        }
        else
        {
            switch (jumpPhase_)
            {
            case EFootJump::None:
                if (!onGround_ && (verticalVelocity_ > 0.15f || airTime_ > kFallGraceSeconds))
                {
                    begin(verticalVelocity_ > 0.15f ? EFootJump::Up : EFootJump::Air);
                }
                break;
            case EFootJump::Up:
                jumpElapsed_ += dt;
                if (onGround_ && !wasOnGround)
                {
                    begin(EFootJump::Down);
                }
                else if (jumpElapsed_ >= kJumpUpSeconds || verticalVelocity_ <= 0.0f)
                {
                    begin(EFootJump::Air);
                }
                break;
            case EFootJump::Air:
                if (onGround_)
                {
                    begin(EFootJump::Down);
                }
                break;
            case EFootJump::Down:
                if (!onGround_ && airTime_ > kFallGraceSeconds)
                {
                    begin(EFootJump::Air);
                }
                else
                {
                    jumpElapsed_ += dt;
                    // Landing on the move rolls straight into the stride.
                    const float length = Speed() > 1.5f ? kJumpDownSeconds * 0.55f : kJumpDownSeconds;
                    if (jumpElapsed_ >= length)
                    {
                        begin(EFootJump::None);
                    }
                }
                break;
            }
        }

        visualSink_ += ((onGround_ ? feel.Sink : 0.0f) - visualSink_) * Smoothing(dt, 0.15f);
    }

    void FSuitPlayer::UpdateBodyYaw(float dt)
    {
        if (glm::length(moveIntent_) < 0.5f)
        {
            return;
        }
        const float target = std::atan2(moveIntent_.x, moveIntent_.z);
        const float diff = WrapAngle(target - bodyYaw_);
        const float sprintness = glm::clamp((Speed() - kJogSpeed) / (kSprintSpeed - kJogSpeed), 0.0f, 1.0f);
        float maxRate = glm::radians(glm::mix(kTurnRateWalkDegrees, kTurnRateSprintDegrees, sprintness));
        if (!onGround_)
        {
            maxRate *= 0.35f;
        }
        const float step = std::clamp(diff * Smoothing(dt, kBodyYawFollowSeconds), -maxRate * dt, maxRate * dt);
        bodyYaw_ = WrapAngle(bodyYaw_ + step);
    }

    void FSuitPlayer::UpdateAnimation(float dt)
    {
        const auto nameOf = [this]()
        {
            const Assets::FRigClip* dominant = animator_.DominantClip(baseLayer_);
            animName_ = dominant ? dominant->name : std::string();
        };
        if ((jumpPhase_ == EFootJump::Up && jumpUp_) || (jumpPhase_ == EFootJump::Down && jumpDown_))
        {
            const bool up = jumpPhase_ == EFootJump::Up;
            const float duration = up ? kJumpUpSeconds : kJumpDownSeconds;
            animator_.SetManualBlend(baseLayer_, {{up ? jumpUp_ : jumpDown_, 1.0f}},
                                     glm::clamp(jumpElapsed_ / duration, 0.0f, 1.0f), kJumpFadeSeconds);
            nameOf();
            return;
        }
        if (jumpPhase_ == EFootJump::Air && jumpAir_)
        {
            animator_.SetLoopBlend(baseLayer_, {{jumpAir_, 1.0f}}, "jump_air", 1.0f, kJumpFadeSeconds);
            nameOf();
            return;
        }

        // Blend space over the measured velocity in the body frame: a sharp turn shows side and back steps.
        const glm::vec3 bodyForward(std::sin(bodyYaw_), 0.0f, std::cos(bodyYaw_));
        const glm::vec3 bodyRight(-std::cos(bodyYaw_), 0.0f, std::sin(bodyYaw_));
        const glm::vec2 local(glm::dot(velocity_, bodyRight), glm::dot(velocity_, bodyForward));
        float speed = glm::length(local);
        if (speed < kMoveThreshold)
        {
            speed = 0.0f;
        }
        else
        {
            const glm::vec2 target = local / speed;
            const glm::vec2 blended = glm::mix(moveDirection_, target, Smoothing(dt, kDirectionSmoothingSeconds));
            moveDirection_ = glm::length(blended) > 1.0e-3f ? glm::normalize(blended) : target;
        }

        const float right = std::max(moveDirection_.x, 0.0f);
        const float left = std::max(-moveDirection_.x, 0.0f);
        const float forward = std::max(moveDirection_.y, 0.0f);
        const float backward = std::max(-moveDirection_.y, 0.0f);
        const float directionSum = std::max(right + left + forward + backward, 1.0e-3f);
        const std::array<float, 4> direction = {forward / directionSum, backward / directionSum, left / directionSum,
                                                right / directionSum};
        const std::array<float, 4> gaitWeights = SpeedWeights(speed, kWalkSpeed, kJogSpeed, kSprintSpeed);

        std::vector<NextGameplay::FRigClipBlendSample> samples;
        samples.reserve(locomotionClips_.size());
        samples.push_back({locomotionClips_[0], gaitWeights[0]});
        float cadence = 0.0f;
        float cadenceWeight = 0.0f;
        for (size_t gait = 0; gait < 3; ++gait)
        {
            const float weight = gaitWeights[gait + 1];
            for (size_t dir = 0; dir < 4; ++dir)
            {
                samples.push_back({locomotionClips_[1 + gait * 4 + dir], weight * direction[dir]});
            }
            if (const Assets::FRigClip* clip = locomotionClips_[1 + gait * 4];
                clip && clip->duration > 0.0f && weight > 0.0f)
            {
                cadence += weight / clip->duration;
                cadenceWeight += weight;
            }
        }

        // Past the sprint anchor the clips are sped up, not stretched; the animator advances phase by the
        // dominant clip's duration, so the blended cadence becomes its play rate.
        const float overspeed = glm::clamp(speed > kSprintSpeed ? speed / kSprintSpeed : 1.0f, kMinPlayRate,
                                           kMaxPlayRate);
        const NextGameplay::FRigClipBlendSample* dominant = nullptr;
        for (const NextGameplay::FRigClipBlendSample& sample : samples)
        {
            if (sample.clip && (!dominant || sample.weight > dominant->weight))
            {
                dominant = &sample;
            }
        }
        float playRate = 1.0f;
        if (dominant && dominant->clip->duration > 0.0f && cadenceWeight > 1.0e-3f)
        {
            playRate = cadence / cadenceWeight * overspeed * dominant->clip->duration;
        }
        animator_.SetLoopBlend(baseLayer_, std::move(samples), "locomotion", playRate, kLocomotionFadeSeconds);
        nameOf();
    }

    void FSuitPlayer::UpdateProcedural(float dt)
    {
        const Assets::FRigDefinition& asset = rigAsset_;
        NextGameplay::FRigPose& pose = animator_.MutablePose();
        NextGameplay::ComputeRigComponentTransforms(asset, pose, transforms_);
        const auto valid = [this](int32_t bone)
        {
            return bone >= 0 && bone < static_cast<int32_t>(transforms_.size());
        };

        // Lean into acceleration on a damped spring: bank into turns, rock back on a hard stop.
        const glm::vec3 planar(velocity_.x, 0.0f, velocity_.z);
        const glm::vec3 previous(previousVelocity_.x, 0.0f, previousVelocity_.z);
        const glm::vec3 acceleration = (planar - previous) / dt;
        const glm::vec3 bodyForward(std::sin(bodyYaw_), 0.0f, std::cos(bodyYaw_));
        const glm::vec3 bodyRight(-std::cos(bodyYaw_), 0.0f, std::sin(bodyYaw_));
        glm::vec2 leanTarget(0.0f);
        if (onGround_)
        {
            leanTarget.x = glm::clamp(glm::dot(acceleration, bodyRight) * kLeanRollPerMps2, -kLeanMaxRollDegrees,
                                      kLeanMaxRollDegrees);
            leanTarget.y = glm::clamp(glm::dot(acceleration, bodyForward) * kLeanPitchPerMps2, -kLeanMaxPitchDegrees,
                                      kLeanMaxPitchDegrees);
        }
        const float springDt = std::min(dt, 0.05f);
        leanVelocity_ += (kLeanSpring * (leanTarget - lean_) - kLeanDamping * leanVelocity_) * springDt;
        lean_ += leanVelocity_ * springDt;
        if (valid(rootBone_) && (lean_.x != 0.0f || lean_.y != 0.0f))
        {
            NextGameplay::RotateRigBoneInComponentSpace(
                asset, pose, transforms_, rootBone_,
                glm::angleAxis(glm::radians(lean_.x), kAxisZ) * glm::angleAxis(glm::radians(lean_.y), kAxisX));
        }

        // Head look. Where the camera looks along the body, the head follows its gaze; where it looks back at
        // the suit, the head turns to the lens; in between (looking across) the head stays forward.
        const float along = WrapAngle(cameraYaw_ + kPi - bodyYaw_);
        const float alongWeight = 1.0f - glm::smoothstep(glm::radians(80.0f), glm::radians(110.0f), std::abs(along));
        const float towardWeight = glm::smoothstep(glm::radians(130.0f), glm::radians(160.0f), std::abs(along));
        const float yawLimit = glm::radians(kLookMaxYawDegrees);
        const float pitchLimit = glm::radians(kLookMaxPitchDegrees);
        const float sprintness = glm::clamp((Speed() - kJogSpeed) / (kSprintSpeed - kJogSpeed), 0.0f, 1.0f);
        const float attention = (1.0f - 0.6f * sprintness) * (jumpPhase_ == EFootJump::None ? 1.0f : 0.5f);
        const float yawTarget = (glm::clamp(along, -yawLimit, yawLimit) * alongWeight +
                                 glm::clamp(WrapAngle(along + kPi), -yawLimit, yawLimit) * towardWeight) *
                                attention;
        // Camera pitch 0.24 rad is the resting orbit; the gaze dips as the camera climbs, and looks up at a
        // lens that is above it.
        const float pitchTarget = glm::clamp((cameraPitch_ - 0.24f) * 0.7f * alongWeight -
                                                 std::max(cameraPitch_, 0.0f) * 0.5f * towardWeight,
                                             -pitchLimit, pitchLimit) *
                                  attention;
        lookYaw_ += (yawTarget - lookYaw_) * Smoothing(dt, kLookSmoothingSeconds);
        lookPitch_ += (pitchTarget - lookPitch_) * Smoothing(dt, kLookSmoothingSeconds);
        if (valid(torsoBone_))
        {
            NextGameplay::RotateRigBoneInComponentSpace(asset, pose, transforms_, torsoBone_,
                                                        glm::angleAxis(lookYaw_ * kLookTorsoShare, kAxisY));
        }
        if (valid(headBone_))
        {
            NextGameplay::RotateRigBoneInComponentSpace(
                asset, pose, transforms_, headBone_,
                glm::angleAxis(lookYaw_ * (1.0f - kLookTorsoShare), kAxisY) * glm::angleAxis(lookPitch_, kAxisX));
        }
    }

    void FSuitPlayer::PlaceVisual()
    {
        if (!worldNode_)
        {
            return;
        }
        worldNode_->Translation() =
            active_ ? position_ - glm::vec3(0.0f, visualSink_, 0.0f) : glm::vec3(0.0f, kParkedY, 0.0f);
        worldNode_->Rotation() = glm::angleAxis(bodyYaw_, kAxisY);
        worldNode_->RecalcTransform(true);
        if (scene_)
        {
            scene_->MarkTransformDirty();
        }
    }

    void FSuitPlayer::UpdateCamera(float dt, const FFootWorld& world)
    {
        // The focus follows the body, a touch behind vertically so a jump or a step does not jerk the view.
        focusHeight_ += (position_.y + kFocusHeight - focusHeight_) * Smoothing(dt, kFocusSmoothingSeconds);
        const glm::vec3 focus(position_.x, focusHeight_, position_.z);

        const float sprintness = glm::clamp((Speed() - kJogSpeed) / (kSprintSpeed - kJogSpeed), 0.0f, 1.0f);
        cameraFov_ += (kBaseFov + kSprintFovKick * sprintness - cameraFov_) * Smoothing(dt, 0.35f);
        const float desired = cameraDistance_ + kSprintPullBack * sprintness;

        const glm::vec3 forward(-std::sin(cameraYaw_), 0.0f, -std::cos(cameraYaw_));
        const glm::vec3 direction =
            glm::normalize(-forward * std::cos(cameraPitch_) + kAxisY * std::sin(cameraPitch_));

        // Probe the centre and the corners of the lens: a centre ray alone lets the lens clip a wall while
        // orbiting beside it. Collision always wins at once; the arm only eases back out.
        float clear = desired;
        if (world.RayCast)
        {
            const glm::vec3 right = glm::normalize(glm::cross(direction, kAxisY));
            const glm::vec3 up = glm::normalize(glm::cross(right, direction));
            const float clearance = kArmProbeRadius + kArmProbePadding;
            for (float x : {-1.0f, 0.0f, 1.0f})
            {
                for (float y : {-1.0f, 0.0f, 1.0f})
                {
                    const glm::vec3 origin = focus + (right * x + up * y) * kArmProbeRadius;
                    if (const std::optional<float> hit = world.RayCast(origin, direction, desired + clearance))
                    {
                        clear = std::min(clear, std::max(0.0f, *hit - clearance));
                    }
                }
            }
        }
        cameraArm_ = std::min({clear, cameraArm_ + kArmReturnSpeed * dt, desired});

        glm::vec3 eye = focus + direction * cameraArm_;
        eye.y = std::max(eye.y, GroundHeight(world, eye.x, eye.z, eye.y - 10.0f) + kMinEyeAboveGround);
        cameraEye_ = eye;
        cameraTarget_ = focus + kAxisY * 0.1f;
    }

    FCameraSample FSuitPlayer::BuildCameraSample() const
    {
        const glm::mat4 view = glm::lookAtRH(cameraEye_, cameraTarget_, kAxisY);
        FCameraSample out{};
        out.Position = cameraEye_;
        out.Rotation = glm::normalize(glm::quat_cast(glm::inverse(view)));
        out.FovDeg = cameraFov_;
        out.FocalDistance = std::max(glm::length(cameraTarget_ - cameraEye_), 0.5f);
        out.Aperture = 0.0f;
        return out;
    }
}
