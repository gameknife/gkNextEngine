#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Vehicle/WinchSystem.hpp"

#include "Engine/Assets/Core/Model.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Engine/Runtime/Scene/SceneBuilder.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>

namespace NextWandering
{
    namespace
    {
        // Unit-length cable box along local X in [-0.5, +0.5], 0.09 m x 0.09 m cross-section.
        Assets::Model BuildCableBoxModel()
        {
            constexpr float hx = 0.5f;
            constexpr float hy = 0.045f;
            constexpr float hz = 0.045f;

            struct FaceDef
            {
                glm::vec3 n;
                glm::vec3 p[4];
            };
            const FaceDef faces[6] = {
                {{0, 0, 1}, {{-hx, -hy, hz}, {hx, -hy, hz}, {hx, hy, hz}, {-hx, hy, hz}}},
                {{0, 0, -1}, {{hx, -hy, -hz}, {-hx, -hy, -hz}, {-hx, hy, -hz}, {hx, hy, -hz}}},
                {{0, 1, 0}, {{-hx, hy, hz}, {hx, hy, hz}, {hx, hy, -hz}, {-hx, hy, -hz}}},
                {{0, -1, 0}, {{-hx, -hy, -hz}, {hx, -hy, -hz}, {hx, -hy, hz}, {-hx, -hy, hz}}},
                {{1, 0, 0}, {{hx, -hy, hz}, {hx, -hy, -hz}, {hx, hy, -hz}, {hx, hy, hz}}},
                {{-1, 0, 0}, {{-hx, -hy, -hz}, {-hx, -hy, hz}, {-hx, hy, hz}, {-hx, hy, -hz}}},
            };

            std::vector<Assets::Vertex> verts;
            std::vector<uint32_t> indices;
            verts.reserve(24);
            indices.reserve(36);
            for (const FaceDef& f : faces)
            {
                const uint32_t base = static_cast<uint32_t>(verts.size());
                const glm::vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
                for (int k = 0; k < 4; ++k)
                {
                    Assets::Vertex v{};
                    v.Position = f.p[k];
                    v.Normal = f.n;
                    v.Tangent = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
                    v.TexCoord = uvs[k];
                    v.MaterialIndex = 0;
                    verts.push_back(v);
                }
                indices.push_back(base + 0);
                indices.push_back(base + 1);
                indices.push_back(base + 2);
                indices.push_back(base + 0);
                indices.push_back(base + 2);
                indices.push_back(base + 3);
            }
            return Assets::Model::CreateFromGeometry("we_winch_cable_mesh", std::move(verts), std::move(indices), true);
        }

        const char* FriendlyAnchorLabel(const std::string& raw)
        {
            if (raw == "nw_winch_post") return "绞盘桩";
            if (raw == "we_prop_pylon") return "高压铁塔";
            if (raw == "we_prop_light_mast") return "极地灯塔";
            if (raw == "we_prop_boulder") return "冰封冻岩";
            if (raw == "we_road_ice_bridge") return "黑冰桥墩";
            return raw.c_str();
        }
    }

    glm::vec3 FWinchSystem::ComputeWinchForce(const glm::vec3& hookPos, const glm::vec3& anchorPos,
                                              const glm::vec3& bodyVelocity, float lockedLength, bool reeling,
                                              float massKg, float maxForceNewtons, float holdDamping)
    {
        const glm::vec3 delta = anchorPos - hookPos;
        const float dist = glm::length(delta);
        if (dist < 1.0e-3f)
        {
            return glm::vec3(0.0f);
        }
        const glm::vec3 dir = delta / dist;
        // Strict physical safety cap: <= 1.4 * m * g prevents Jolt impulse explosions.
        const float safetyCap = 1.4f * std::max(1000.0f, massKg) * 9.81f;
        const float clampedMax = std::min(maxForceNewtons, safetyCap);
        const float velAlong = glm::dot(bodyVelocity, dir);

        if (reeling)
        {
            // Active winch pull toward anchor, gently damped at higher approach speeds.
            const float targetPullSpeed = 2.6f;
            const float speedFactor = std::clamp(1.0f - velAlong / std::max(0.5f, targetPullSpeed * 2.0f), 0.15f, 1.0f);
            const float magnitude = std::clamp(clampedMax * speedFactor, 0.0f, clampedMax);
            return dir * magnitude;
        }

        // Passive taut arrestor cable: holds rig on black-ice slopes once cable goes taut.
        const float stretch = dist - std::max(1.5f, lockedLength);
        if (stretch <= 0.0f)
        {
            return glm::vec3(0.0f);
        }
        const float springN = stretch * 75000.0f;
        const float dampN = std::max(0.0f, -velAlong) * holdDamping;
        const float magnitude = std::clamp(springN + dampN, 0.0f, clampedMax);
        return dir * magnitude;
    }

    void FWinchSystem::InjectCableAsset(std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials)
    {
        models.push_back(BuildCableBoxModel());
        cableModelId_ = static_cast<uint32_t>(models.size() - 1);
        // Bright steel-amber emissive sheen so the taut winch cable reads clearly against arctic snow.
        Assets::FSurfaceStyle style{};
        style.emission = 6.5f;
        cableMaterialId_ = Assets::SceneBuilder::AddSurfaceMaterial(
            materials, glm::vec3(0.95f, 0.76f, 0.28f), 0.35f, 0.75f, -1, style);
        cableAssetInjected_ = true;
    }

    void FWinchSystem::OnSceneLoaded(Assets::Scene& scene)
    {
        cableNode_.reset();
        if (!cableAssetInjected_)
        {
            return;
        }
        cableNode_ = Assets::SceneBuilder::CreateRenderNode(
            "we_winch_cable", glm::vec3(0.0f, -50.0f, 0.0f), glm::vec3(1.0f),
            static_cast<uint32_t>(scene.Nodes().size()), cableModelId_, cableMaterialId_,
            false, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), false);
        cableNode_->GetComponent<Runtime::RenderComponent>()->SetReceiveGI(false);
        scene.AddNode(cableNode_);
        scene.MarkDirty();
    }

    void FWinchSystem::OnSceneUnloaded()
    {
        Detach();
        cableNode_.reset();
    }

    void FWinchSystem::BindAnchors(const std::vector<FWinchAnchor>& anchors, const FWinchConfig& cfg)
    {
        anchors_ = anchors;
        config_ = cfg;
        maxRange_ = std::max(28.0f, cfg.MaxRangeMeters);
        Detach();
    }

    void FWinchSystem::Reset()
    {
        hookIndex_ = 0;
        Detach();
        candidates_.clear();
        bestCandidateIdx_ = -1;
    }

    void FWinchSystem::CycleHook(const FTransporterVehicle& vehicle)
    {
        SelectHook(vehicle, (hookIndex_ + 1) % FTransporterVehicle::kWinchHookCount);
    }

    void FWinchSystem::SelectHook(const FTransporterVehicle& vehicle, int hook)
    {
        hookIndex_ = hook;
        if (attached_)
        {
            // Keep anchor locked while moving attachment hook around the chassis (e.g. side-righting).
            lastHookWorld_ = vehicle.WinchHookWorldPos(hookIndex_);
            lockedLength_ = glm::length(attachedAnchorPos_ - lastHookWorld_);
        }
        RefreshCandidates(vehicle);
    }

    FWinchAnchorCandidate FWinchSystem::Candidate(size_t index, float distance) const
    {
        const auto& anchor = anchors_.at(index);
        return {static_cast<int>(index), FriendlyAnchorLabel(anchor.Label), anchor.WorldPos, distance};
    }

    void FWinchSystem::RefreshCandidates(const FTransporterVehicle& vehicle)
    {
        candidates_.clear();
        bestCandidateIdx_ = -1;
        if (!vehicle.IsActive())
        {
            return;
        }

        const glm::vec3 hookPos = vehicle.WinchHookWorldPos(hookIndex_);
        lastHookWorld_ = hookPos;

        // Preferred pull direction for each body hook point.
        glm::vec3 prefLocal(1.0f, 0.0f, 0.0f);
        if (hookIndex_ == 1) prefLocal = glm::vec3(-1.0f, 0.0f, 0.0f);
        else if (hookIndex_ == 2) prefLocal = glm::vec3(0.0f, 0.0f, -1.0f);
        else if (hookIndex_ == 3) prefLocal = glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 prefDir = glm::normalize(vehicle.BodyRotation() * prefLocal);

        float bestScore = -std::numeric_limits<float>::infinity();
        for (size_t i = 0; i < anchors_.size(); ++i)
        {
            const glm::vec3 delta = anchors_[i].WorldPos - hookPos;
            const float dist = glm::length(delta);
            if (!InRange(dist))
            {
                continue;
            }
            const float align = glm::dot(delta / dist, prefDir);
            const float score = align * 1.4f - (dist / maxRange_) * 0.6f;

            auto cand = Candidate(i, dist);
            cand.IsAttached = attached_ && attachedAnchorIdx_ == static_cast<int>(i);
            const int candIdx = static_cast<int>(candidates_.size());
            candidates_.push_back(std::move(cand));

            if (score > bestScore)
            {
                bestScore = score;
                bestCandidateIdx_ = candIdx;
            }
        }
        if (bestCandidateIdx_ >= 0 && bestCandidateIdx_ < static_cast<int>(candidates_.size()))
        {
            candidates_[static_cast<size_t>(bestCandidateIdx_)].IsSelected = true;
        }
    }

    bool FWinchSystem::TryAttach(const FTransporterVehicle& vehicle, std::string* outStatus)
    {
        RefreshCandidates(vehicle);
        if (bestCandidateIdx_ < 0 || bestCandidateIdx_ >= static_cast<int>(candidates_.size()))
        {
            if (outStatus)
            {
                *outStatus = fmt::format("{:.0f} m 射程内未找到绞盘锚点（靠近电塔/灯柱/冻岩/油罐车）", maxRange_);
            }
            return false;
        }
        const FWinchAnchorCandidate& chosen = candidates_[static_cast<size_t>(bestCandidateIdx_)];
        Attach(vehicle, chosen);
        if (outStatus)
        {
            *outStatus = fmt::format("绞盘已挂钩 [{} -> {} ({:.1f} m)] 按住 [F] 绞收 / [G] 脱钩",
                                     HookName(), attachedLabel_, currentLength_);
        }
        return true;
    }

    void FWinchSystem::Attach(const FTransporterVehicle& vehicle, const FWinchAnchorCandidate& chosen)
    {
        Detach();
        attached_ = true;
        attachedAnchorIdx_ = chosen.AnchorIndex;
        attachedLabel_ = chosen.Label;
        attachedAnchorPos_ = chosen.WorldPos;
        lastHookWorld_ = vehicle.WinchHookWorldPos(hookIndex_);
        lockedLength_ = glm::length(attachedAnchorPos_ - lastHookWorld_);
        currentLength_ = lockedLength_;
        UpdateCableVisual(true, vehicle.RenderWinchHookWorldPos(hookIndex_), attachedAnchorPos_);
    }

    void FWinchSystem::AttachSupport(const FTransporterVehicle& vehicle, glm::vec3 anchor, const std::string& code)
    {
        Detach();
        float nearest = 1e6f;
        for (int i = 0; i < FTransporterVehicle::kWinchHookCount; ++i)
        {
            const float distance = glm::distance(anchor, vehicle.WinchHookWorldPos(i));
            if (distance < nearest)
            {
                nearest = distance;
                hookIndex_ = i;
            }
        }
        support_ = attached_ = true;
        righting_ = vehicle.Overturned();
        previousTilt_ = 0.f;
        attachedLabel_ = code + " · 车队支援";
        attachedAnchorPos_ = anchor;
        lastHookWorld_ = vehicle.WinchHookWorldPos(hookIndex_);
        lockedLength_ = currentLength_ = nearest;
        UpdateCableVisual(true, vehicle.RenderWinchHookWorldPos(hookIndex_), anchor);
    }

    void FWinchSystem::Detach()
    {
        support_ = righting_ = false;
        attached_ = false;
        reeling_ = false;
        attachedAnchorIdx_ = -1;
        attachedLabel_.clear();
        lockedLength_ = 0.0f;
        currentLength_ = 0.0f;
        UpdateCableVisual(false, glm::vec3(0.0f), glm::vec3(0.0f));
    }

    void FWinchSystem::Tick(float deltaSeconds, NextPhysics* physics, const FTransporterVehicle& vehicle, bool reelHeld,
                  const FTransporterVehicle* target, int targetHook)
    {
        if (!vehicle.IsActive())
        {
            if (attached_)
            {
                Detach();
            }
            candidates_.clear();
            bestCandidateIdx_ = -1;
            return;
        }

        RefreshCandidates(vehicle);
        if (!attached_)
        {
            reeling_ = false;
            UpdateCableVisual(false, glm::vec3(0.0f), glm::vec3(0.0f));
            return;
        }

        lastHookWorld_ = vehicle.WinchHookWorldPos(hookIndex_);
        if (target) attachedAnchorPos_ = target->WinchHookWorldPos(targetHook);
        currentLength_ = glm::length(attachedAnchorPos_ - lastHookWorld_);
        if (target && target->Overturned()) righting_ = true;
        reeling_ = reelHeld && (!target || righting_ || currentLength_ > 2.5f);

        if (currentLength_ > maxRange_ * 1.35f || (support_ && !righting_ && currentLength_ < 2.5f))
        {
            Detach();
            return;
        }

        if (reeling_)
        {
            lockedLength_ = std::max(2.5f, std::min(lockedLength_, currentLength_ - config_.ReelSpeedMps * deltaSeconds));
        }

        if (physics)
        {
            const NextBodyID bid = vehicle.BodyId(physics);
            if (!bid.IsInvalid())
            {
                glm::vec3 vel(0.0f);
                if (const FNextPhysicsBody* body = physics->GetBody(bid))
                {
                    vel = body->velocity;
                }
                NextBodyID other;
                if (target)
                {
                    other = target->BodyId(physics);
                    const auto* body = physics->GetBody(other);
                    if (!body)
                    {
                        Detach();
                        return;
                    }
                    vel -= body->velocity;
                }
                // P braces the helper. With two live bodies the casualty is the remote truck.
                const auto& casualty = target ? *target : vehicle;
                const auto casualtyId = target ? other : bid;
                const auto up = casualty.BodyRotation() * glm::vec3(0,1,0);
                if (righting_ && up.y > 0.94f)
                {
                    // Arrest residual roll before releasing the bridle, preserving travel.
                    if (const auto* body = physics->GetBody(casualtyId))
                        physics->SetBodyVelocity(casualtyId, body->velocity, glm::vec3(0.f));
                    righting_ = false;
                    if (support_)
                    {
                        Detach();
                        return;
                    }
                }
                if (righting_ && reeling_)
                {
                    const glm::vec3 vertical(0,1,0);
                    const auto right = casualty.BodyRotation() * glm::vec3(0,0,1);
                    const auto forward = casualty.BodyRotation() * glm::vec3(1,0,0);
                    const auto arm = std::abs(forward.y) > std::abs(right.y) + 0.2f ? forward : right;
                    const float tilt = std::atan2(-arm.y, up.y);
                    const float rate = previousTilt_ == 0.f ? 0.f :
                        std::remainder(tilt - previousTilt_, 6.2831853f) / std::max(0.005f, deltaSeconds);
                    previousTilt_ = tilt;
                    const float moment = casualty.MassKg() * std::clamp(18.f * tilt + 7.f * rate, -26.f, 26.f);
                    const auto lift = vertical * (moment * 0.5f);
                    const auto center = casualty.BodyPosition();
                    const auto lever = glm::normalize(glm::cross(arm, up));
                    const auto offset = glm::cross(vertical, lever);
                    physics->AddForceToBody(casualtyId, vertical * (casualty.MassKg() * 2.5f));
                    physics->AddForceAtPosition(casualtyId, lift, center + offset);
                    physics->AddForceAtPosition(casualtyId, -lift, center - offset);
                }
                else previousTilt_ = 0.f;
                const glm::vec3 force = ComputeWinchForce(
                    lastHookWorld_, attachedAnchorPos_, vel, lockedLength_, reeling_,
                    target ? std::min(vehicle.MassKg(), target->MassKg()) : vehicle.MassKg(),
                    config_.MaxForceNewtons, config_.HoldDamping);
                if (glm::length(force) > 1.0f)
                {
                    const auto tension = righting_ ? force * 0.18f : force;
                    if (target) physics->AddForceAtPosition(other, -tension, attachedAnchorPos_);
                    physics->AddForceAtPosition(bid, tension, lastHookWorld_);
                }
            }
        }

        UpdateCableVisual(true, vehicle.RenderWinchHookWorldPos(hookIndex_),
                          target ? target->RenderWinchHookWorldPos(targetHook) : attachedAnchorPos_);
    }

    void FWinchSystem::UpdateCableVisual(bool visible, const glm::vec3& a, const glm::vec3& b) const
    {
        if (!cableNode_)
        {
            return;
        }
        if (!visible)
        {
            Assets::NodeUtils::SetVisible(cableNode_, false);
            return;
        }
        const glm::vec3 delta = b - a;
        const float len = glm::length(delta);
        if (len < 0.05f)
        {
            Assets::NodeUtils::SetVisible(cableNode_, false);
            return;
        }
        const glm::vec3 mid = (a + b) * 0.5f;
        const glm::vec3 dir = delta / len;
        const glm::quat rot = glm::rotation(glm::vec3(1.0f, 0.0f, 0.0f), dir);
        Assets::NodeUtils::SetVisible(cableNode_, true);
        cableNode_->SetTransform(mid, rot, glm::vec3(len, 1.0f, 1.0f));
    }
}
