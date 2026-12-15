#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/ConvoySystem.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>

namespace NextWandering
{
    namespace
    {
        float SampleGroundHeight(const std::vector<Runtime::TerrainComponent*>& terrains, float worldX, float worldZ,
                                 float fallbackY)
        {
            for (const Runtime::TerrainComponent* terrain : terrains)
            {
                if (terrain && terrain->HasData() && terrain->ContainsWorld(worldX, worldZ))
                {
                    return terrain->SampleHeight(worldX, worldZ);
                }
            }
            return fallbackY;
        }
    }

    FConvoyPose FConvoySystem::EvaluateConvoyPose(const glm::vec3& basePos, const glm::quat& baseRot,
                                                  float cruiseSpeed, float shotTimeSeconds,
                                                  const std::vector<Runtime::TerrainComponent*>& terrains)
    {
        // Rolls along the authored heading (baseRot * +X) with a gentle S-curve so the lane
        // never reads as a rail.
        const float distance =
            std::min(std::max(0.0f, cruiseSpeed) * std::max(0.0f, shotTimeSeconds), kMaxTravelMeters);

        glm::vec3 baseForward = baseRot * glm::vec3(1.0f, 0.0f, 0.0f);
        baseForward.y = 0.0f;
        if (glm::length(baseForward) < 1.0e-3f)
        {
            baseForward = glm::vec3(1.0f, 0.0f, 0.0f);
        }
        baseForward = glm::normalize(baseForward);
        const glm::vec3 worldUp(0.0f, 1.0f, 0.0f);
        const glm::vec3 baseRight = glm::normalize(glm::cross(baseForward, worldUp));

        auto sampleXZ = [&](float d) -> glm::vec2
        {
            const float lateral = 1.2f * std::sin(d * 0.03f);
            const glm::vec3 p = basePos + baseForward * d + baseRight * lateral;
            return glm::vec2(p.x, p.z);
        };

        const glm::vec2 xz = sampleXZ(distance);
        const float x = xz.x;
        const float z = xz.y;
        const float y = SampleGroundHeight(terrains, x, z, basePos.y);

        // Finite-difference tangent for realistic yaw & gentle terrain pitch.
        const float dAhead = distance + 2.5f;
        const glm::vec2 xzAhead = sampleXZ(dAhead);
        const float xAhead = xzAhead.x;
        const float zAhead = xzAhead.y;
        const float yAhead = SampleGroundHeight(terrains, xAhead, zAhead, basePos.y);

        glm::vec3 forward(xAhead - x, yAhead - y, zAhead - z);
        if (glm::length(forward) < 1.0e-3f)
        {
            forward = baseForward;
        }
        forward = glm::normalize(forward);

        // Transporter local +X is forward (matching kit_wandering & Jolt vehicle forward).
        glm::vec3 right = glm::cross(forward, worldUp);
        if (glm::length(right) < 1.0e-3f)
        {
            right = baseRight;
        }
        else
        {
            right = glm::normalize(right);
        }
        const glm::vec3 up = glm::normalize(glm::cross(right, forward));

        // Columns: +X = forward, +Y = up, +Z = right.
        glm::mat3 basis(forward, up, right);
        return FConvoyPose{glm::vec3(x, y, z), glm::normalize(glm::quat_cast(basis)), distance};
    }

    void FConvoySystem::Bind(const FLevelIndex& index, float wheelRadius)
    {
        Clear();
        terrains_ = index.Terrains;
        portalGate_ = index.PortalGateNode;
        portalGateBase_ = index.PortalGateBasePos;
        wheelRadius_ = std::max(0.2f, wheelRadius);

        entries_.reserve(index.Transporters.size());
        for (const FTransporterNodeSet& rig : index.Transporters)
        {
            FConvoyEntry entry{};
            entry.Nodes = rig;
            for (const std::shared_ptr<Assets::Node>& w : rig.Wheels)
            {
                if (!w)
                {
                    continue;
                }
                entry.Wheels.push_back({w, w->Translation(), w->Rotation()});
            }
            entry.Pose = {rig.InitialPosition, rig.InitialRotation, 0.0f};
            entries_.push_back(std::move(entry));
        }
    }

    void FConvoySystem::Clear()
    {
        entries_.clear();
        terrains_.clear();
        portalGate_.reset();
    }

    void FConvoySystem::ApplyPoseToEntry(FConvoyEntry& entry, const FConvoyPose& pose) const
    {
        entry.Pose = pose;
        if (!entry.Nodes.Root)
        {
            return;
        }
        entry.Nodes.Root->SetTranslation(pose.Position);
        entry.Nodes.Root->SetRotation(pose.Rotation);

        if (entry.Nodes.Chassis)
        {
            entry.Nodes.Chassis->SetTranslation(glm::vec3(0.0f));
            entry.Nodes.Chassis->SetRotation(glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        }
        for (const auto& part : entry.Nodes.Accessories)
            if (part) part->SetTranslation(glm::vec3(0));
        for (const auto& part : entry.Nodes.Weathering)
            if (part) part->SetTranslation(glm::vec3(0));
        for (const auto& part : entry.Nodes.Modules)
            if (part) part->SetTranslation(glm::vec3(0));
        if (entry.Nodes.Saddle) entry.Nodes.Saddle->SetTranslation(glm::vec3(0));
        if (entry.Nodes.FlintCore)
        {
            entry.Nodes.FlintCore->SetTranslation(glm::vec3(0.0f));
            entry.Nodes.FlintCore->SetRotation(glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        }

        // Roll all 8 wheels deterministically around local axle axis (+Z in engine space).
        const float spinAngle = -pose.DistanceTraveled / wheelRadius_;
        const glm::quat spinQuat = glm::angleAxis(spinAngle, glm::vec3(0.0f, 0.0f, 1.0f));
        for (const FWheelBind& wheel : entry.Wheels)
        {
            if (!wheel.Node)
            {
                continue;
            }
            wheel.Node->SetTranslation(wheel.LocalPos);
            wheel.Node->SetRotation(wheel.LocalRot * spinQuat);
        }
        entry.Nodes.Root->RecalcTransform(true);
    }

    void FConvoySystem::Park(int index, const FConvoyPose& pose)
    {
        if (index < 0 || static_cast<size_t>(index) >= entries_.size())
        {
            return;
        }
        FConvoyEntry& entry = entries_[static_cast<size_t>(index)];
        entry.Parked = true;
        entry.ParkedPose = pose;
        ApplyPoseToEntry(entry, pose);
    }

    bool FConvoySystem::IsParked(int index) const
    {
        return index >= 0 && static_cast<size_t>(index) < entries_.size() && entries_[static_cast<size_t>(index)].Parked;
    }

    void FConvoySystem::TrackTow(int index, const FConvoyPose& pose)
    {
        // The live chassis owns the render nodes, including suspension and wheel spin.
        entries_.at(index).Pose = pose;
    }

    void FConvoySystem::Update(float shotTimeSeconds, int detachedIndex, bool useParked, int towed)
    {
        // Blast gate starts partially cracked (3.2 m) so beat 1 already reveals arctic daylight
        // under the heavy steel shutter, then rises smoothly to full clearance over 0..4.5 s.
        if (portalGate_)
        {
            const float openU = std::clamp(shotTimeSeconds / 4.5f, 0.0f, 1.0f);
            const float smoothU = openU * openU * (3.0f - 2.0f * openU);
            const float liftY = 3.2f + smoothU * 7.3f;
            portalGate_->SetTranslation(portalGateBase_ + glm::vec3(0.0f, liftY, 0.0f));
            portalGate_->RecalcTransform(true);
        }

        for (size_t i = 0; i < entries_.size(); ++i)
        {
            if (static_cast<int>(i) == detachedIndex || static_cast<int>(i) == towed)
            {
                continue;
            }
            FConvoyEntry& entry = entries_[i];
            if (useParked && entry.Parked)
            {
                ApplyPoseToEntry(entry, entry.ParkedPose);
                continue;
            }
            const FConvoyPose pose = EvaluateConvoyPose(
                entry.Nodes.InitialPosition, entry.Nodes.InitialRotation,
                entry.Nodes.CruiseSpeed, shotTimeSeconds, terrains_);
            ApplyPoseToEntry(entry, pose);
        }
    }

    void FConvoySystem::RestoreTransporter(int index, float shotTimeSeconds)
    {
        if (index < 0 || static_cast<size_t>(index) >= entries_.size())
        {
            return;
        }
        FConvoyEntry& entry = entries_[static_cast<size_t>(index)];
        const FConvoyPose pose = EvaluateConvoyPose(
            entry.Nodes.InitialPosition, entry.Nodes.InitialRotation,
            entry.Nodes.CruiseSpeed, shotTimeSeconds, terrains_);
        ApplyPoseToEntry(entry, pose);
    }

    const FTransporterNodeSet* FConvoySystem::GetTransporter(int index) const
    {
        if (index < 0 || static_cast<size_t>(index) >= entries_.size())
        {
            return nullptr;
        }
        return &entries_[static_cast<size_t>(index)].Nodes;
    }

    FConvoyPose FConvoySystem::CurrentPose(int index) const
    {
        if (index < 0 || static_cast<size_t>(index) >= entries_.size())
        {
            return {};
        }
        return entries_[static_cast<size_t>(index)].Pose;
    }

    int FConvoySystem::FindNearestTransporter(const glm::vec3& worldPos, float maxDistance, float& outDistance) const
    {
        int bestIdx = -1;
        float bestDist = maxDistance;
        for (size_t i = 0; i < entries_.size(); ++i)
        {
            const float d = glm::length(entries_[i].Pose.Position - worldPos);
            if (d <= bestDist)
            {
                bestDist = d;
                bestIdx = static_cast<int>(i);
            }
        }
        outDistance = bestDist;
        return bestIdx;
    }
}
