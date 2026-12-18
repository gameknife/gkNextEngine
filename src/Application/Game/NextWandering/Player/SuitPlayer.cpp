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
#include "Modules/ScadLoader/FScadShared.h"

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
        // Carrying a parcel at the chest (hand cargo).
        constexpr float kCarrySpeedScale = 0.78f;
        constexpr float kCarryBaseHeight = 1.0f;     // load base above the boots
        constexpr float kCarryReach = 0.40f;         // load centre ahead of the body
        constexpr float kCarryGripHeight = 0.14f;    // gloves above the base, on the load's sides
        constexpr float kCarryGripHalfWidth = 0.27f;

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
        constexpr float kMovingLandingSeconds = 0.30f;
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

        // Tilt the loaded torso without rotating the planted boots.
        constexpr float kLeanRollPerMps2 = 0.9f;
        constexpr float kLeanPitchPerMps2 = 0.55f;
        constexpr float kLeanMaxRollDegrees = 9.0f;
        constexpr float kLeanMaxPitchDegrees = 7.0f;
        constexpr float kLeanSpring = 70.0f;
        constexpr float kLeanDamping = 15.0f;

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

        bool IsSnow(ESurfaceType surface)
        {
            return surface == ESurfaceType::ShallowSnow || surface == ESurfaceType::DeepSnow;
        }

        FSurfaceFeel SurfaceFeel(ESurfaceType surface)
        {
            switch (surface)
            {
            case ESurfaceType::PackedRoad: return {1.0f, 1.0f, 1.0f, 0.0f};
            case ESurfaceType::Mud: return {0.63f, 0.71f, 0.70f, 0.08f};
            case ESurfaceType::Gravel: return {0.91f, 0.86f, 0.85f, 0.01f};
            case ESurfaceType::BareIce: return {0.96f, 0.48f, 0.34f, 0.0f};
            case ESurfaceType::BlackIce: return {0.95f, 0.30f, 0.18f, 0.0f};
            case ESurfaceType::DeepSnow: return {0.72f, 0.70f, 1.20f, 0.18f};
            case ESurfaceType::ShallowSnow:
            default: return {0.92f, 0.90f, 1.0f, 0.075f};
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
                    constexpr glm::vec3 colors[] = {
                        {0.86f, 0.22f, 0.036f}, {0.94f, 0.58f, 0.05f},
                        {0.12f, 0.38f, 0.65f}, {0.78f, 0.085f, 0.026f}
                    };
                    for (size_t i = 0; i < crewFabric_.size(); ++i)
                    {
                        tinted.sectionColors[sec] = glm::vec4(colors[i], 1.f);
                        crewFabric_[i] = Assets::SceneBuilder::AddRigSectionMaterial(materials, tinted, sec);
                    }
                    hasFabric_ = true;
                }
                mats[sec] = fabricMaterials_[static_cast<size_t>(suitColor_)];
            }
            partMaterialIds_.push_back(mats);
        }
    }

    void FSuitPlayer::OnSceneLoaded(Assets::Scene& scene)
    {
        crew_.clear();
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
        if (!dynamics_.Bind(rigAsset_))
        {
            SPDLOG_WARN("[NextWandering] missing suit spine or equipment anchors, using clip pose");
        }
        pelvisBone_ = rigAsset_.FindBone("bone_pelvis");
        legs_[0] = {rigAsset_.FindBone("bone_thigh_l"), rigAsset_.FindBone("bone_calf_l"), rigAsset_.FindBone("bone_foot_l")};
        legs_[1] = {rigAsset_.FindBone("bone_thigh_r"), rigAsset_.FindBone("bone_calf_r"), rigAsset_.FindBone("bone_foot_r")};
        torsoBone_ = rigAsset_.FindBone("bone_torso");
        headBone_ = rigAsset_.FindBone("bone_head");
        arms_[0] = {rigAsset_.FindBone("bone_upperarm_l"), rigAsset_.FindBone("bone_forearm_l"), rigAsset_.FindBone("bone_hand_l")};
        arms_[1] = {rigAsset_.FindBone("bone_upperarm_r"), rigAsset_.FindBone("bone_forearm_r"), rigAsset_.FindBone("bone_hand_r")};

        animator_.SetLoopBlend(baseLayer_, {{locomotionClips_[0], 1.0f}}, "locomotion", 1.0f, 0.0f);
        animator_.Update(0.0f);
        BindCrew(scene);
        scene.MarkDirty();
    }

    void FSuitPlayer::BindCrew(Assets::Scene& scene)
    {
        if (!locomotionClips_[0] || !hasFabric_) return;

        // Instantiate appends to scene.Nodes(), so collect the authored anchors first.
        std::vector<Assets::Node*> anchors;
        for (const auto& node : scene.Nodes())
        {
            if (node && node->GetName() == "nw_worker") anchors.push_back(node.get());
        }
        crew_.reserve(anchors.size());
        for (auto* anchor : anchors)
        {
            const auto meta = Assets::Scad::ParseScadMetadata(anchor->GetMetadata());
            const auto role = static_cast<size_t>(std::clamp(Assets::Scad::MetadataNumber(meta, "role", 0.0), 0.0, 3.0));
            NextGameplay::FRigInstanceDesc desc{};
            desc.namePrefix = fmt::format("nw_crew_{}", crew_.size());
            desc.partModelIds = partModelIds_;
            desc.partMaterialIds = partMaterialIds_;
            for (size_t i = 0; i < rigAsset_.parts.size(); ++i)
            {
                const auto& tint = rigAsset_.parts[i].sectionTintable;
                auto& materials = desc.partMaterialIds[i];
                for (size_t section = 0; section < tint.size() && section < materials.size(); ++section)
                {
                    if (tint[section]) materials[section] = crewFabric_[role];
                }
            }
            std::vector<Assets::Node*> bones;
            auto root = NextGameplay::FRigInstance::Instantiate(scene, rigAsset_, desc, bones);
            if (!root) continue;
            // Reparenting removes a child from the anchor. Iterate a snapshot.
            const auto accessories = anchor->Children();
            for (const auto& kit : accessories)
            {
                const auto& name = kit->GetName();
                if (name != "nw_shoulder_mic" && name != "nw_wrist_display") continue;
                const int socket = rigAsset_.FindBone(name == "nw_shoulder_mic" ? "bone_yoke" : "bone_forearm_l");
                if (socket >= 0) kit->SetParent(bones[socket]->shared_from_this());
            }
            root->SetParent(anchor->shared_from_this());
            Assets::NodeUtils::SetRayCastVisibleRecursive(root, false);
            auto& worker = crew_.emplace_back();
            worker.Anchor = anchor;
            std::vector<Assets::Node*> parts(rigAsset_.parts.size());
            CollectPartNodes(root.get(), parts);
            if (!parts.empty()) worker.Body = parts.front();
            worker.Action = Assets::Scad::MetadataString(meta, "action", "radio");
            worker.Time = worker.Action == "wave" || worker.Action == "guide" ? 0.f :
                static_cast<float>(crew_.size()) * 1.71f;
            worker.Dynamics.Bind(rigAsset_);
            worker.Animator.Bind(&rigAsset_, std::move(bones), anchor);
            const auto layer = worker.Animator.CreateLayer("idle", NextGameplay::ERigLayerBlendMode::Override,
                NextGameplay::FRigBoneMask::FullBody(rigAsset_));
            worker.Animator.SetLoopBlend(layer, {{locomotionClips_[0], 1.f}}, "idle",
                                         0.92f + 0.08f * std::sin(worker.Time), 0.f);
            PoseWorker(worker, 0.f);
        }
    }

    void FSuitPlayer::UpdateCrew(float dt, glm::vec3 eye)
    {
        for (auto& worker : crew_)
        {
            const auto* body = worker.Body ? worker.Body->GetComponent<Runtime::RenderComponent>() : nullptr;
            if (body && !body->GetVisible()) continue;
            worker.Time += dt;
            const auto offset = worker.Anchor->WorldTranslation() - eye;
            if (glm::dot(offset, offset) > 85.f * 85.f) continue;
            PoseWorker(worker, dt);
            scene_->MarkTransformDirty();
        }
    }

    void FSuitPlayer::PoseWorker(FWorker& worker, float dt)
    {
        worker.Animator.Evaluate(dt);
        auto& pose = worker.Animator.MutablePose();
        auto& transforms = worker.Transforms;
        NextGameplay::ComputeRigComponentTransforms(rigAsset_, pose, transforms);
        const float t = worker.Time;
        const float cycle = std::fmod(t, 7.6f);
        const float task = glm::smoothstep(0.3f, 1.15f, cycle) * (1.f - glm::smoothstep(4.4f, 5.3f, cycle));
        const bool panel = worker.Action == "panel";
        const bool inspect = worker.Action == "inspect";
        const bool cab = worker.Action == "cab";
        const bool radio = worker.Action == "radio";
        const float lean = (panel ? 0.15f : inspect ? 0.24f : 0.04f) * task;
        NextGameplay::RotateRigBoneInComponentSpace(rigAsset_, pose, transforms, torsoBone_,
            glm::angleAxis(lean, kAxisX), 1.f);
        glm::vec3 look(0.55f * std::sin(t * 0.84f), 0.04f, 1.f);
        if (panel || inspect || radio) look.y -= task * (radio ? 0.27f : 0.62f);
        if (cab) look.x *= 1.8f;
        worker.Dynamics.LookAt(rigAsset_, pose, transforms, dt, look, 1.f);
        worker.Dynamics.Update(rigAsset_, pose, transforms, dt, 0.f, glm::vec3(0));

        // Wrist targets in the same body frame as the player's carrying pose.
        // The pole keeps each elbow outside the pack and clear of the respirator.
        const auto reach = [&](int side, glm::vec3 target, float weight, float elbowHeight = -0.45f)
        {
            const auto& arm = arms_[side];
            if (arm.upper < 0 || arm.lower < 0 || arm.hand < 0) return;
            const auto shoulder = NextGameplay::RigBonePosition(transforms, arm.upper);
            const glm::vec3 pole = shoulder + glm::vec3(side == 0 ? 0.45f : -0.45f, elbowHeight, -0.12f);
            NextGameplay::SolveRigTwoBoneIK(rigAsset_, pose, transforms, arm.upper, arm.lower, arm.hand,
                                           target, pole, weight);
        };
        if (panel)
        {
            // Brace at the display and press alternating keys with the other glove.
            const float tap = glm::smoothstep(0.25f, 0.95f, std::cos(5.f * t));
            reach(0, {0.24f, 1.35f, 0.45f}, 0.45f + 0.55f * task);
            reach(1, {-0.12f + 0.06f * std::cos(2.5f * t), 1.23f, 0.34f + 0.11f * tap}, task);
        }
        else if (radio)
        {
            reach(1, {-0.226f, 1.39f, 0.255f}, task);
        }
        else if (inspect)
        {
            // Check the left wrist unit, then raise the head to survey the span.
            reach(0, {0.09f, 1.21f, 0.37f}, task);
            reach(1, {-0.07f, 1.27f + 0.035f * std::sin(6.f * t), 0.36f}, task);
        }
        else if (cab)
        {
            for (int side = 0; side < 2; ++side)
                reach(side, {side == 0 ? 0.21f : -0.21f, 1.15f, 0.42f}, 1.f);
        }
        else if (worker.Action == "wave")
        {
            reach(0, {0.47f + 0.13f * std::sin(6.f * t), 1.83f, 0.17f}, task, 0.06f);
        }
        else if (worker.Action == "guide")
        {
            // One arm marks the lane edge, the other beckons the driver forward.
            const float sweep = 0.5f + 0.5f * std::sin(t * 3.2f);
            reach(0, {0.72f, 1.38f, 0.18f}, task);
            reach(1, {-0.33f, 1.31f + 0.36f * sweep, 0.52f - 0.32f * sweep}, task);
        }
        worker.Animator.Apply();
    }

    void FSuitPlayer::OnSceneUnloaded()
    {
        // The rig asset and the injected model / material ids survive the reload; only scene handles go.
        crew_.clear();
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
        bootPlanted_ = {};
        snowLift_ = 0.0f;
        visualSink_ = 0.0f;
        jumpPhase_ = EFootJump::None;
        movingLanding_ = false;
        jumpElapsed_ = 0.0f;
        airTime_ = 0.0f;
        moveDirection_ = glm::vec2(0.0f, 1.0f);
        dynamics_.Reset();
        lean_ = glm::vec2(0.0f);
        leanVelocity_ = glm::vec2(0.0f);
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
        EndReach();
        carry_ = false;
        carryBlend_ = 0.0f;
        PlaceVisual();
    }

    const Assets::FRigClip* FSuitPlayer::AccessClip(const char* name) const
    {
        return animator_.IsBound() ? rigAsset_.FindClip(name) : nullptr;
    }

    void FSuitPlayer::PoseMenuDriver(float time, float dt, glm::vec3 eye, glm::vec3 feet)
    {
        if (!worldNode_ || !animator_.IsBound() || torsoBone_ < 0 || headBone_ < 0) return;

        // Only the visual rig is live here. Keep the boots planted in the idle clip.
        const float yaw = glm::radians(21.0f);
        worldNode_->Translation() = feet;
        worldNode_->Rotation() = glm::angleAxis(yaw, kAxisY);
        worldNode_->RecalcTransform(true);
        animator_.Evaluate(dt);
        auto& pose = animator_.MutablePose();
        NextGameplay::ComputeRigComponentTransforms(rigAsset_, pose, transforms_);
        const float breath = std::sin(time * 1.65f);
        NextGameplay::RotateRigBoneInComponentSpace(rigAsset_, pose, transforms_, torsoBone_,
            glm::angleAxis(-0.21f + 0.012f * breath, kAxisX) * glm::angleAxis(0.07f, kAxisZ), 1.f);

        // Alternate short and long pauses. Aim in suit space, including the camera dolly.
        const float cycle = std::fmod(time, 21.0f);
        const auto glance = [cycle](float start, float hold)
        {
            const float t = cycle - start;
            return glm::smoothstep(0.f, 0.72f, t) * (1.f - glm::smoothstep(hold, hold + 1.1f, t));
        };
        const glm::vec3 toLens = glm::angleAxis(-yaw, kAxisY) * (eye - feet) -
                                 NextGameplay::RigBonePosition(transforms_, headBone_);
        const glm::vec3 rest(-0.48f + 0.13f * std::sin(time * 0.72f), -0.20f + 0.04f * breath, 1.f);
        const float attention = glance(2.8f, 2.25f) + glance(13.7f, 1.56f);
        dynamics_.LookAt(rigAsset_, pose, transforms_, dt, glm::mix(rest, glm::normalize(toLens), attention), 1.f);
        dynamics_.Update(rigAsset_, pose, transforms_, dt, yaw, glm::vec3(0));

        // Stack the forearms vertically and tuck each glove under the opposite sleeve.
        for (int side = 0; side < 2; ++side)
        {
            const auto& arm = arms_[side];
            if (arm.upper < 0 || arm.lower < 0 || arm.hand < 0) continue;
            const float sign = side == 0 ? 1.f : -1.f;
            const glm::vec3 shoulder = NextGameplay::RigBonePosition(transforms_, arm.upper);
            const glm::vec3 wrist(-sign * 0.16f - 0.03f, 1.235f + sign * 0.073f + 0.007f * breath, 0.19f);
            const glm::vec3 pole = shoulder + glm::vec3(sign * 0.40f, -0.58f, 0.23f);
            NextGameplay::SolveRigTwoBoneIK(rigAsset_, pose, transforms_, arm.upper, arm.lower, arm.hand, wrist, pole);
        }
        animator_.Apply();
        scene_->MarkTransformDirty();
    }
    void FSuitPlayer::BeginAccess()
    {
        // Scripted contact points take over from the capsule until both feet are clear.
        controller_.Destroy();
        active_ = true;
        bootPlanted_ = {};
        snowLift_ = 0.0f;
        visualSink_ = 0.0f;
        velocity_ = glm::vec3(0);
        dynamics_.Reset();
    }

    void FSuitPlayer::PoseAccess(const Assets::FRigClip& clip, float phase, glm::vec3 position, float yaw, float dt, const FCabGrips& grips, float torsoYaw)
    {
        position_ = position;
        bodyYaw_ = yaw;
        animName_ = clip.name;
        const float fade = clip.name.starts_with("exit") || phase >= 1.f ? 0.0f : 0.10f;
        animator_.SetManualBlend(baseLayer_, {{&clip, 1.0f}}, phase, fade);
        animator_.Evaluate(dt);
        auto& pose = animator_.MutablePose();
        NextGameplay::ComputeRigComponentTransforms(rigAsset_, pose, transforms_);
        // Twist above the pelvis before solving the gloves, leaving both boots on the rungs.
        if (torsoBone_ >= 0 && torsoYaw != 0.f)
            NextGameplay::RotateRigBoneInComponentSpace(rigAsset_, pose, transforms_, torsoBone_,
                                                         glm::angleAxis(torsoYaw, kAxisY), 1.f);
        dynamics_.Update(rigAsset_, pose, transforms_, dt, yaw, glm::vec3(0));
        for (size_t i = 0; i < grips.size(); ++i)
        {
            const auto& arm = arms_[i];
            if (grips[i].weight <= 0 || arm.upper < 0 || arm.lower < 0 || arm.hand < 0) continue;
            const auto shoulder = NextGameplay::RigBonePosition(transforms_, arm.upper);
            const auto target = glm::angleAxis(-yaw, kAxisY) * (grips[i].target - position);
            const auto pole = shoulder + glm::vec3(i == 0 ? 0.40f : -0.40f, -0.48f, -0.16f);
            NextGameplay::SolveRigTwoBoneIK(rigAsset_, pose, transforms_, arm.upper, arm.lower, arm.hand,
                                            target, pole, grips[i].weight);
        }
        PlaceVisual();
        animator_.Apply();
    }

    void FSuitPlayer::PoseDriver(const Assets::FRigClip& clip, glm::vec3 base, glm::quat rotation, glm::vec3 seat)
    {
        // The pose stays fixed relative to the dashboard. Only move the root with the suspension.
        if (!active_ || animName_ != clip.name)
        {
            active_ = true;
            visualSink_ = 0.f;
            FCabGrips wheel{};
            for (size_t i = 0; i < wheel.size(); ++i)
                wheel[i] = {glm::vec3(0.50f, seat.y + 0.86f, i == 0 ? -0.216f : 0.216f), 1.f};
            PoseAccess(clip, 1.f, glm::vec3(0), glm::radians(90.f), 0.016f, wheel);
        }
        seat.y = 0;
        worldNode_->Translation() = base + rotation * seat;
        worldNode_->Rotation() = rotation * glm::angleAxis(glm::radians(90.f), kAxisY);
        worldNode_->RecalcTransform(true);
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
        UpdateCamera(dt, world);
        const bool animated = baseLayer_ != NextGameplay::invalidRigLayerHandle && animator_.IsBound();
        if (animated)
        {
            UpdateAnimation(dt);
            animator_.Evaluate(dt);
            UpdateProcedural(dt, world);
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

    glm::vec3 FSuitPlayer::CarryPosition() const
    {
        // Base of the load: in front of the chest, just under where the gloves grip its sides.
        const auto chest = position_ - glm::vec3(0.0f, visualSink_, 0.0f) +
               glm::angleAxis(bodyYaw_, kAxisY) * glm::vec3(0.0f, kCarryBaseHeight, kCarryReach);
        return glm::mix(chest, parcelTarget_, reach_);
    }

    glm::quat FSuitPlayer::CarryRotation() const
    {
        return glm::angleAxis(bodyYaw_, kAxisY);
    }

    void FSuitPlayer::UpdateMovement(float dt, const FFootInput& rawInput, const FFootWorld& world)
    {
        // Arms full: no running, no jumping, shorter steps.
        FFootInput input = rawInput;
        if (carry_)
        {
            input.Sprint = false;
            input.Jump = false;
        }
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
        if (IsSnow(surface_))
        {
            input.Walk = true;
            input.Sprint = false;
        }

        // Camera-relative intent. yaw = 0 looks toward -Z.
        const glm::vec3 camForward(-std::sin(cameraYaw_), 0.0f, -std::cos(cameraYaw_));
        const glm::vec3 camRight(std::cos(cameraYaw_), 0.0f, -std::sin(cameraYaw_));
        glm::vec3 moveDir = camForward * input.Forward + camRight * input.Right;
        if (reaching_)
        {
            moveDir = (stance_ - position_) * glm::vec3(1, 0, 1);
            if (glm::length(moveDir) < 0.045f) moveDir = glm::vec3(0);
            input.Walk = true;
            input.Jump = false;
        }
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
        float speed = gaitSpeed * feel.Speed * (carry_ ? kCarrySpeedScale : 1.0f);
        if (reaching_) speed = std::min(speed, moveLen * 8.f);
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
            // Latch at contact so braking during recovery cannot restart a standing landing.
            movingLanding_ = phase == EFootJump::Down && Speed() > 1.5f;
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
                    const float length = movingLanding_ ? kMovingLandingSeconds : kJumpDownSeconds;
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
        if (reaching_)
        {
            const auto dir = parcelTarget_ - position_;
            bodyYaw_ += WrapAngle(std::atan2(dir.x, dir.z) - bodyYaw_) * Smoothing(dt, 0.075f);
            return;
        }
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
        if ((jumpPhase_ == EFootJump::Up && jumpUp_) || (jumpPhase_ == EFootJump::Down && !movingLanding_ && jumpDown_))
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
        // Split snow drag between cadence and stride length. Keep the planted foot
        // moving backwards at ground speed, including when carrying a load.
        const float tempo = surface_ == ESurfaceType::DeepSnow ? 0.82f :
                            surface_ == ESurfaceType::ShallowSnow ? 0.94f : 1.0f;
        const float blendSpeed = IsSnow(surface_) ? std::min(speed / tempo, kWalkSpeed) : speed;
        const std::array<float, 4> gaitWeights = SpeedWeights(blendSpeed, kWalkSpeed, kJogSpeed, kSprintSpeed);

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
            playRate = tempo * cadence / cadenceWeight * overspeed * dominant->clip->duration;
        }
        animator_.SetLoopBlend(baseLayer_, std::move(samples), "locomotion", playRate,
                               movingLanding_ ? kJumpFadeSeconds : kLocomotionFadeSeconds);
        nameOf();
    }

    void FSuitPlayer::UpdateProcedural(float dt, const FFootWorld& world)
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
        // Resume the stride on contact. Absorb the load through the knees while
        // keeping both boots at the blended gait's positions and pitches.
        float compression = 0.0f;
        const bool inSnow = onGround_ && IsSnow(surface_);
        const bool striding = inSnow && (jumpPhase_ == EFootJump::None || movingLanding_);
        const float effort = striding ? glm::smoothstep(0.04f, 0.68f, glm::length(planar)) : 0.0f;
        const float lift = surface_ == ESurfaceType::DeepSnow ? 0.25f : 0.13f;
        snowLift_ += (lift * effort - snowLift_) * Smoothing(dt, 0.09f);
        if (!onGround_) snowLift_ = 0.0f;
        if (!inSnow) bootPlanted_ = {};
        if ((movingLanding_ || crouch_ > 0.f || inSnow || snowLift_ > 0.001f) && valid(pelvisBone_))
        {
            constexpr float peak = 0.095f;
            compression = glm::smoothstep(0.0f, peak, jumpElapsed_) *
                          (1.0f - glm::smoothstep(peak, kMovingLandingSeconds, jumpElapsed_));
            if (!movingLanding_) compression = 0.f;
            const glm::vec3 drop = kAxisY * (0.085f * compression + 0.49f * crouch_);
            const glm::vec3 pelvis = NextGameplay::RigBonePosition(transforms_, pelvisBone_);
            NextGameplay::SetRigBoneComponentPosition(asset, pose, transforms_, pelvisBone_, pelvis - drop);
            // we_suit GAIT_WALK plants left at phase 0, right at 0.5, for 64% of a cycle.
            const float phase = animator_.NormalizedTime(baseLayer_);
            for (size_t i = 0; i < legs_.size(); ++i)
            {
                const FLegBones& leg = legs_[i];
                if (!valid(leg.thigh) || !valid(leg.calf) || !valid(leg.foot))
                {
                    continue;
                }
                glm::vec3 ankle = NextGameplay::RigBonePosition(transforms_, leg.foot) + drop;
                const float step = glm::fract(phase + 0.5f * static_cast<float>(i));
                const float swing = glm::clamp((step - 0.64f) / 0.36f, 0.0f, 1.0f);
                const float arc = std::sin(kPi * swing);
                ankle.y += snowLift_ * arc * arc;

                const bool planted = inSnow && (effort == 0.0f || step < 0.64f);
                if (planted && !bootPlanted_[i] && world.StampBoot)
                {
                    const glm::vec3 foot = position_ + glm::angleAxis(bodyYaw_, kAxisY) * ankle;
                    world.StampBoot({foot.x, foot.z}, {bodyForward.x, bodyForward.z});
                }
                bootPlanted_[i] = planted;
                if (drop.y == 0.0f && snowLift_ * arc < 0.001f) continue;
                const glm::quat pitch = NextGameplay::RigBoneRotation(transforms_, leg.foot);
                const glm::vec3 pole = NextGameplay::RigBonePosition(transforms_, leg.calf) + kAxisZ;
                NextGameplay::SolveRigTwoBoneIK(asset, pose, transforms_, leg.thigh, leg.calf, leg.foot, ankle, pole);
                NextGameplay::SetRigBoneComponentRotation(asset, pose, transforms_, leg.foot, pitch);
            }
        }

        const glm::quat lean = glm::angleAxis(glm::radians(lean_.x), kAxisZ) *
                               glm::angleAxis(glm::radians(lean_.y + 34.0f * snowLift_ + 7.0f * compression + 46.f * crouch_), kAxisX);
        if (valid(torsoBone_))
        {
            NextGameplay::RotateRigBoneInComponentSpace(asset, pose, transforms_, torsoBone_, lean);
        }
        if (valid(headBone_))
        {
            NextGameplay::RotateRigBoneInComponentSpace(asset, pose, transforms_, headBone_, glm::inverse(lean), 0.7f);
        }

        // Carry: both gloves on the sides of the load, elbows out and down. Fades in and out so picking
        // up and putting down read as a motion, not a snap.
        carryBlend_ += ((carry_ || reach_ > 0.f ? 1.0f : 0.0f) - carryBlend_) * Smoothing(dt, 0.12f);
        if (carryBlend_ > 0.01f)
        {
            for (int side = 0; side < 2; ++side)
            {
                const FArmBones& arm = arms_[static_cast<size_t>(side)];
                if (!valid(arm.upper) || !valid(arm.lower) || !valid(arm.hand))
                {
                    continue;
                }
                const float x = side == 0 ? 1.0f : -1.0f; // component +X is the suit's left
                const glm::vec3 shoulder = NextGameplay::RigBonePosition(transforms_, arm.upper);
                const auto load = glm::inverse(CarryRotation()) * (CarryPosition() - position_ + kAxisY * visualSink_);
                const auto grip = load + glm::vec3(x * kCarryGripHalfWidth, kCarryGripHeight, 0);
                const glm::vec3 pole = shoulder + glm::vec3(x * 0.45f, -0.55f, -0.2f);
                NextGameplay::SolveRigTwoBoneIK(asset, pose, transforms_, arm.upper, arm.lower, arm.hand, grip, pole,
                                                carryBlend_);
            }
        }

        // Use the actual view after camera collision and ground clearance.
        const glm::vec3 direction = glm::angleAxis(-bodyYaw_, kAxisY) * (cameraTarget_ - cameraEye_);
        const float sprintness = glm::clamp((Speed() - kJogSpeed) / (kSprintSpeed - kJogSpeed), 0.0f, 1.0f);
        const float attention = (1.0f - 0.6f * sprintness) * (jumpPhase_ == EFootJump::None ? 1.0f : 0.5f);
        dynamics_.LookAt(asset, pose, transforms_, dt, direction, attention);
        // Solve the neck hose after the helmet has turned.
        dynamics_.Update(asset, pose, transforms_, dt, bodyYaw_, velocity_);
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
