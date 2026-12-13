#include "Application/Game/NextAstrobot/Player/PlayerRigVisual.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>
#include <spdlog/spdlog.h>

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/PhysicsComponent.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Engine/Runtime/Scene/SceneBuilder.hpp"
#include "Modules/ScadLoader/FScadRig.h"

namespace NextAstrobot
{
    namespace
    {
        // Parked far below the level until the first Update places the rig.
        constexpr float kParkedY = -1000.0f;
        constexpr float kLandClipSeconds = 0.3f;
        // The kit's own blue for the player, so they match the NPC robots around them;
        // the rest are for rescued robots, which read better as a crowd when they are not
        // all the same colour. Same values as kit_astro's ab_BLUE / TEAL / ORANGE / PINK.
        constexpr std::array<glm::vec3, 4> kTintColors{
            glm::vec3{0.08f, 0.30f, 0.66f},
            glm::vec3{0.10f, 0.54f, 0.52f},
            glm::vec3{0.84f, 0.42f, 0.08f},
            glm::vec3{0.84f, 0.44f, 0.55f},
        };

        void SetSubtreeVisible(const std::shared_ptr<Assets::Node>& node, bool visible)
        {
            Assets::NodeUtils::SetVisibleRecursive(node, visible);
        }
    }

    bool FPlayerRigVisual::LoadRig(const std::string& scadPath)
    {
        std::string error;
        std::vector<std::string> warnings;
        hasRig_ = Assets::FScadRigLoader::LoadRig(scadPath, {}, asset_, error, &warnings);
        if (!hasRig_)
        {
            SPDLOG_ERROR("[NextAstrobot] failed to load player rig '{}': {}", scadPath, error);
        }
        for (const std::string& warning : warnings)
        {
            SPDLOG_WARN("[NextAstrobot] rig: {}", warning);
        }
        return hasRig_;
    }

    void FPlayerRigVisual::InjectAssets(std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials)
    {
        if (!hasRig_)
        {
            return;
        }
        partModelIds_.clear();
        partMaterialIds_.clear();
        for (const Assets::FRigPart& part : asset_.parts)
        {
            std::array<uint32_t, 16> sectionMaterials{};
            for (size_t section = 0; section < part.sectionColors.size() && section < sectionMaterials.size();
                 ++section)
            {
                if (!part.sectionTintable[section])
                {
                    sectionMaterials[section] =
                        Assets::SceneBuilder::AddLambertianMaterial(materials, glm::vec3(part.sectionColors[section]));
                }
            }
            partMaterialIds_.push_back(sectionMaterials);
            models.push_back(asset_.partModels[part.modelIndex]);
            partModelIds_.push_back(static_cast<uint32_t>(models.size() - 1));
        }
        tintMaterialIds_.clear();
        for (const glm::vec3& color : kTintColors)
        {
            tintMaterialIds_.push_back(Assets::SceneBuilder::AddLambertianMaterial(materials, color));
        }
        injected_ = true;
    }

    NextGameplay::FRigInstanceDesc FPlayerRigVisual::BaseInstanceDesc() const
    {
        NextGameplay::FRigInstanceDesc desc;
        desc.partModelIds = partModelIds_;
        desc.partMaterialIds = partMaterialIds_;
        return desc;
    }

    Assets::Node* FPlayerRigVisual::BoneNode(std::string_view boneName)
    {
        const int32_t index = asset_.FindBone(boneName);
        if (index < 0 || index >= static_cast<int32_t>(boneNodes_.size()))
        {
            return nullptr;
        }
        return boneNodes_[index];
    }

    void FPlayerRigVisual::OnSceneLoaded(Assets::Scene& scene)
    {
        if (!hasRig_ || !injected_)
        {
            return;
        }
        scene_ = &scene;

        worldNode_ = Assets::Node::CreateNode("astro_player_rig", glm::vec3(0.0f, kParkedY, 0.0f),
                                              glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::vec3(1.0f),
                                              scene.GenerateInstanceId());
        // Dynamic mobility makes the engine re-upload the subtree transform every frame
        // without binding a collider (the character controller owns collision).
        auto physics = std::make_shared<Runtime::PhysicsComponent>();
        physics->SetMobility(Runtime::ENodeMobility::Dynamic);
        worldNode_->AddComponent(physics);
        scene.AddNode(worldNode_);

        NextGameplay::FRigInstanceDesc desc = BaseInstanceDesc();
        desc.namePrefix = "astro_player";
        const uint32_t playerTint = tintMaterialIds_.empty() ? 0 : tintMaterialIds_.front();
        for (size_t partIndex = 0; partIndex < asset_.parts.size(); ++partIndex)
        {
            const Assets::FRigPart& part = asset_.parts[partIndex];
            for (size_t section = 0; section < part.sectionTintable.size() && section < 16; ++section)
            {
                if (part.sectionTintable[section])
                {
                    desc.partMaterialIds[partIndex][section] = playerTint;
                }
            }
        }

        boneNodes_.clear();
        std::shared_ptr<Assets::Node> rigRoot = NextGameplay::FRigInstance::Instantiate(scene, asset_, desc, boneNodes_);
        if (rigRoot)
        {
            rigRoot->SetParent(worldNode_);
            // The rig is a visual only: it must never take part in ground raycasts or it
            // would become its own implicit static collider.
            Assets::NodeUtils::SetRayCastVisibleRecursive(worldNode_, false);
            animator_.Bind(&asset_, boneNodes_, rigRoot.get());
            animator_.Play("idle", 0.0f);
            currentClip_ = "idle";
            bound_ = true;
        }
        jetBones_.clear();
        for (const char* jet : {"bone_jet_l", "bone_jet_r"})
        {
            if (Assets::Node* node = BoneNode(jet))
            {
                jetBones_.push_back(node);
                Assets::NodeUtils::SetVisibleRecursive(node->shared_from_this(), false);
            }
        }
        interruptedPose_.clear();
        interruptedPose_.reserve(boneNodes_.size());
        fadeTime_ = 0.0f;
        wasAirborne_ = false;
        previousSpeed_ = previousVerticalSpeed_ = impact_ = lean_ = bank_ = 0.0f;
        landTimer_ = 0.0f;
    }

    void FPlayerRigVisual::OnSceneUnloaded()
    {
        // Runtime pointers only: the injected models/materials belong to the scene being
        // rebuilt, and clearing them here would throw away the new world's declarations.
        scene_ = nullptr;
        worldNode_.reset();
        boneNodes_.clear();
        jetBones_.clear();
        bound_ = false;
        currentClip_.clear();
    }

    void FPlayerRigVisual::SetVisible(bool visible)
    {
        if (visible_ == visible)
        {
            return;
        }
        visible_ = visible;
        if (worldNode_)
        {
            SetSubtreeVisible(worldNode_, visible);
            // That call is recursive, so showing the rig also shows the thruster beams;
            // the next Update lights them again if the player is still hovering, and one
            // frame without a beam beats one frame of two metre spikes on the ground.
            for (Assets::Node* jet : jetBones_)
            {
                Assets::NodeUtils::SetVisibleRecursive(jet->shared_from_this(), false);
            }
        }
    }

    void FPlayerRigVisual::Update(const glm::vec3& footPosition, float yaw, ELocomotion state, const glm::vec3& velocity,
                                  float runReferenceSpeed, int punchStage, float deltaSeconds, bool greeting)
    {
        if (!bound_ || !worldNode_)
        {
            return;
        }

        // Bank into a turn around the planted foot. Only the visual rig rolls.
        const float turn = std::sin(yaw - previousYaw_) / std::max(deltaSeconds, 0.001f);
        previousYaw_ = yaw;
        const float horizontalSpeed = std::hypot(velocity.x, velocity.z);
        const float speed = horizontalSpeed / std::max(runReferenceSpeed, 0.1f);
        const float bank = state == ELocomotion::Run ? -0.16f * std::clamp(turn * speed * 0.16f, -1.0f, 1.0f) : 0.0f;
        bank_ = glm::mix(bank_, bank, 1.0f - std::exp(-12.0f * deltaSeconds));
        const float accel = (speed - previousSpeed_) / std::max(deltaSeconds, 0.001f);
        previousSpeed_ = speed;
        const bool grounded = state == ELocomotion::Idle || state == ELocomotion::Run;
        const float leanTarget = grounded ? 0.14f * std::clamp(accel / 7.0f, -1.0f, 1.0f) : 0.0f;
        lean_ = glm::mix(lean_, leanTarget, 1.0f - std::exp(-16.0f * deltaSeconds));

        const bool airborne = state == ELocomotion::Jump || state == ELocomotion::Fall ||
                              state == ELocomotion::Hover;
        if (wasAirborne_ && grounded)
        {
            standingLanding_ = state == ELocomotion::Idle;
            landTimer_ = kLandClipSeconds;
            impact_ = glm::smoothstep(0.5f, 10.0f, -previousVerticalSpeed_);
        }
        else if (!grounded)
        {
            landTimer_ = 0.0f;
        }
        previousVerticalSpeed_ = velocity.y;
        wasAirborne_ = airborne;
        landTimer_ = std::max(0.0f, landTimer_ - deltaSeconds);

        // Compress around the feet, then overshoot once. Keep the stride active on a running landing.
        const float t = 1.0f - landTimer_ / kLandClipSeconds;
        const float spring = std::sin(glm::two_pi<float>() * t) * (1.0f - t) * impact_;
        const float compression = spring * (state == ELocomotion::Run ? 0.19f : 0.085f);
        const glm::vec3 scale(1 + compression * 0.5f, 1 - compression, 1 + compression * 0.5f);
        const auto facing = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
        const auto tilt = glm::angleAxis(bank_, glm::vec3(0, 0, 1)) *
                          glm::angleAxis(lean_ + 0.085f * spring, glm::vec3(1, 0, 0));
        worldNode_->SetTransform(footPosition, facing * tilt, scale);

        const char* clip = "idle";
        float playSpeed = 1.0f;
        // Combat reads as three separate hits only if the clips swap almost instantly; the
        // locomotion fade stays long enough to hide the run/idle seam.
        float fade = 0.12f;
        switch (state)
        {
        case ELocomotion::Idle:
            if (standingLanding_ && landTimer_ > 0.0f && impact_ > 0.15f)
            {
                clip = "land";
                fade = 0.055f;
            }
            break;
        case ELocomotion::Run:
            standingLanding_ = false;
            clip = "run";
            fade = landTimer_ > 0.0f ? 0.08f : 0.13f;
            // The run clip is authored at the config's run speed; scale it with the actual one.
            playSpeed = runReferenceSpeed > 0.1f ? std::clamp(horizontalSpeed / runReferenceSpeed, 0.4f, 1.6f) : 1.0f;
            break;
        case ELocomotion::Skid:
            clip = "skid";
            fade = 0.06f;
            break;
        case ELocomotion::Jump: clip = "jump"; fade = 0.055f; break;
        case ELocomotion::Fall: clip = "fall"; fade = 0.18f; break;
        case ELocomotion::Hover: clip = "hover"; fade = 0.085f; break;
        case ELocomotion::Zip: clip = "zip"; break;
        case ELocomotion::Punch:
            clip = punchStage >= 3 ? "kick" : punchStage == 2 ? "punch2" : "punch";
            fade = 0.05f;
            break;
        case ELocomotion::Dead: clip = "hurt"; break;
        }

        if (greeting)
        {
            clip = "wave";
        }
        if (currentClip_ != clip)
        {
            // On a second switch mid-fade (short hops, air kicks), the previous clip
            // alone is not the pose on screen. Blend from the displayed local transforms.
            interruptedPose_.clear();
            if (fadeTime_ > 0.0f)
            {
                for (const auto* bone : boneNodes_)
                {
                    interruptedPose_.push_back({bone->Translation(), bone->Rotation(), bone->Scale()});
                }
            }
            animator_.Play(clip, interruptedPose_.empty() ? fade : 0.0f);
            fadeTime_ = fadeDuration_ = fade;
            currentClip_ = clip;
        }
        animator_.SetPlaySpeed(playSpeed);
        animator_.Update(deltaSeconds);
        fadeTime_ = std::max(0.0f, fadeTime_ - deltaSeconds);
        if (!interruptedPose_.empty() && fadeTime_ > 0.0f)
        {
            const float w = glm::smoothstep(0.0f, fadeDuration_, fadeTime_);
            for (size_t i = 0; i < boneNodes_.size(); ++i)
            {
                auto& bone = *boneNodes_[i];
                const auto& pose = interruptedPose_[i];
                bone.Translation() = glm::mix(bone.Translation(), pose.translation, w);
                bone.Rotation() = glm::slerp(bone.Rotation(), pose.rotation, w);
                bone.Scale() = glm::mix(bone.Scale(), pose.scale, w);
            }
            worldNode_->RecalcTransform(true);
        }

        // The beams are long enough to reach the ground from a low hover, so they have to
        // be off in every other state - including the frames right after a landing.
        const bool jetsLit = visible_ && state == ELocomotion::Hover;
        for (Assets::Node* jet : jetBones_)
        {
            Assets::NodeUtils::SetVisibleRecursive(jet->shared_from_this(), jetsLit);
        }
    }
}
