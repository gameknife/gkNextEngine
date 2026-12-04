#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Player/SuitPlayer.hpp"

#include "Engine/Assets/Core/Model.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Scene/SceneBuilder.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Modules/ScadLoader/FScadRig.h"

#include <algorithm>
#include <cmath>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

namespace NextWandering
{
    namespace
    {
        constexpr const char* kSuitRigPath = "assets/scad/characters/we_suit.scad";
    }

    void FSuitPlayer::InjectRigAssets(std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials)
    {
        partModelIds_.clear();
        partMaterialIds_.clear();

        if (!rigLoaded_)
        {
            std::string error;
            std::vector<std::string> warnings;
            Assets::ScadRigLoadOptions opts{};
            if (Assets::FScadRigLoader::LoadRig(kSuitRigPath, opts, rigAsset_, error, &warnings))
            {
                rigLoaded_ = true;
                SPDLOG_INFO("[NextWandering] loaded suit rig '{}' ({} bones, {} parts, {} clips, {} warnings)",
                            kSuitRigPath, rigAsset_.bones.size(), rigAsset_.parts.size(), rigAsset_.clips.size(),
                            warnings.size());
            }
            else
            {
                SPDLOG_WARN("[NextWandering] failed to load suit rig '{}': {}", kSuitRigPath, error);
                return;
            }
        }

        partModelIds_.reserve(rigAsset_.parts.size());
        partMaterialIds_.reserve(rigAsset_.parts.size());
        for (const Assets::FRigPart& part : rigAsset_.parts)
        {
            models.push_back(rigAsset_.partModels[static_cast<size_t>(part.modelIndex)]);
            partModelIds_.push_back(static_cast<uint32_t>(models.size() - 1));

            std::array<uint32_t, 16> mats{};
            mats.fill(0);
            for (size_t sec = 0; sec < part.sectionColors.size() && sec < mats.size(); ++sec)
            {
                mats[sec] = Assets::SceneBuilder::AddRigSectionMaterial(materials, part, sec);
            }
            partMaterialIds_.push_back(mats);
        }
    }

    void FSuitPlayer::OnSceneLoaded(Assets::Scene& scene)
    {
        visual_.reset();
        if (!rigLoaded_ || partModelIds_.empty())
        {
            return;
        }
        NextGameplay::FRigInstanceDesc desc{};
        desc.namePrefix = "we_player_suit";
        desc.partModelIds = partModelIds_;
        desc.partMaterialIds = partMaterialIds_;
        NextGameplay::Sim::FRigVisualParams params{};
        params.baseWalkSpeed = 3.2f;
        params.sizeJitterRange = 0.0f;
        visual_ = std::make_unique<NextGameplay::Sim::FScadRigVisual>(scene, rigAsset_, desc, 0, params);
        visual_->SetVisible(false);
        scene.MarkDirty();
    }

    void FSuitPlayer::OnSceneUnloaded()
    {
        // Keep rigAsset_ and injected ids intact across reloads; only drop scene-owned handles.
        Despawn();
        visual_.reset();
    }

    void FSuitPlayer::Spawn(NextPhysics* physics, const glm::vec3& worldFootPos, float yawRad)
    {
        Despawn();
        position_ = worldFootPos;
        facingYaw_ = yawRad;
        cameraYaw_ = yawRad;
        cameraPitch_ = 0.24f;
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

        if (visual_)
        {
            visual_->SetVisible(true);
            visual_->SetWorldTransform(position_, facingYaw_);
            visual_->PlayClip("idle", 0.05f);
        }
        active_ = true;
    }

    void FSuitPlayer::Despawn()
    {
        controller_.Destroy();
        if (visual_)
        {
            visual_->SetVisible(false);
        }
        active_ = false;
        nearBoundary_ = false;
    }

    void FSuitPlayer::AddLookDelta(float deltaX, float deltaY)
    {
        cameraYaw_ -= deltaX * 0.0045f;
        cameraPitch_ = std::clamp(cameraPitch_ + deltaY * 0.0038f, -0.30f, 1.05f);
    }

    void FSuitPlayer::AdjustZoom(float wheelDelta)
    {
        cameraDistance_ = std::clamp(cameraDistance_ - wheelDelta * 0.6f, 3.2f, 11.0f);
    }

    void FSuitPlayer::Update(float deltaSeconds, const FFootInput& input,
                             const std::vector<Runtime::TerrainComponent*>& terrains, float basinHalfExtent)
    {
        if (!active_)
        {
            return;
        }
        const float dt = std::clamp(deltaSeconds, 1.0e-4f, 0.08f);

        // Camera forward on XZ plane: yaw = 0 faces -Z (north toward Planetary Engine).
        const glm::vec3 camForward(-std::sin(cameraYaw_), 0.0f, -std::cos(cameraYaw_));
        const glm::vec3 camRight(std::cos(cameraYaw_), 0.0f, -std::sin(cameraYaw_));
        glm::vec3 moveDir = camForward * input.Forward + camRight * input.Right;
        const float moveLen = glm::length(moveDir);
        if (moveLen > 1.0e-3f)
        {
            moveDir /= moveLen;
            // ScadRig character faces +Z at yaw=0.
            const float targetYaw = std::atan2(moveDir.x, moveDir.z);
            float diff = std::remainder(targetYaw - facingYaw_, 6.2831853f);
            facingYaw_ += diff * std::min(1.0f, dt * 11.0f);
        }
        else
        {
            moveDir = glm::vec3(0.0f);
        }

        const float speed = input.Sprint ? 5.6f : 3.2f;
        if (controller_.IsValid())
        {
            controller_.Update(moveDir, speed, input.Jump, dt);
            position_ = controller_.GetPosition();
        }
        else
        {
            position_ += moveDir * speed * dt;
            for (const Runtime::TerrainComponent* t : terrains)
            {
                if (t && t->HasData() && t->ContainsWorld(position_.x, position_.z))
                {
                    position_.y = t->SampleHeight(position_.x, position_.z);
                    break;
                }
            }
        }

        // Basin air-wall clamp + 60 m warning margin.
        const float limit = std::max(100.0f, basinHalfExtent);
        const bool clamped = std::abs(position_.x) > limit || std::abs(position_.z) > limit;
        if (clamped)
        {
            position_.x = std::clamp(position_.x, -limit, limit);
            position_.z = std::clamp(position_.z, -limit, limit);
            if (controller_.IsValid())
            {
                controller_.SetPosition(position_);
            }
        }
        const float edgeDist = limit - std::max(std::abs(position_.x), std::abs(position_.z));
        nearBoundary_ = edgeDist < 60.0f;

        if (visual_)
        {
            visual_->SetWorldTransform(position_, facingYaw_);
            if (moveLen > 0.1f)
            {
                visual_->PlayClip(input.Sprint ? "run" : "walk", 0.12f);
                visual_->SetPlaySpeed(input.Sprint ? 1.15f : 1.0f);
            }
            else
            {
                visual_->PlayClip("idle", 0.15f);
                visual_->SetPlaySpeed(1.0f);
            }
            visual_->Tick(dt);
        }
    }

    FCameraSample FSuitPlayer::BuildCameraSample() const
    {
        const glm::vec3 lookTarget = position_ + glm::vec3(0.0f, 1.55f, 0.0f);
        const glm::vec3 forward(-std::sin(cameraYaw_), 0.0f, -std::cos(cameraYaw_));
        const float horiz = std::cos(cameraPitch_) * cameraDistance_;
        const float vert = std::sin(cameraPitch_) * cameraDistance_;
        const glm::vec3 eye = lookTarget - forward * horiz + glm::vec3(0.0f, vert, 0.0f);

        const glm::mat4 view = glm::lookAtRH(eye, lookTarget, glm::vec3(0.0f, 1.0f, 0.0f));
        FCameraSample out{};
        out.Position = eye;
        out.Rotation = glm::normalize(glm::quat_cast(glm::inverse(view)));
        out.FovDeg = 56.0f;
        out.FocalDistance = cameraDistance_;
        out.Aperture = 0.0f;
        return out;
    }
}
