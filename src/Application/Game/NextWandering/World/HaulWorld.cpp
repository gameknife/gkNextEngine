#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/HaulWorld.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Engine/Utilities/FileHelper.hpp"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>

namespace NextWandering
{
    namespace
    {
        // CN171 hopper in hull space (SCAD local: x forward, z up): 4 slots from the cab backwards.
        constexpr float kBedFrontX = 0.62f;
        constexpr float kSlotLength = 1.37f;
        constexpr float kBedFloorZ = 1.79f;
        // Structures that are not there yet are parked this far below the map (colliders included).
        constexpr float kHiddenDepth = 400.0f;

        void CollectBodies(const Assets::Scene& scene, const std::shared_ptr<Assets::Node>& node, NextPhysics* physics,
                           std::vector<std::pair<NextBodyID, FNextPhysicsBody>>& out)
        {
            if (!node)
            {
                return;
            }
            if (const NextBodyID bid = scene.FindNodePhysicsBody(*node); !bid.IsInvalid() && physics)
            {
                if (const FNextPhysicsBody* body = physics->GetBody(bid))
                {
                    out.emplace_back(bid, *body);
                }
            }
            for (const std::shared_ptr<Assets::Node>& child : node->Children())
            {
                CollectBodies(scene, child, physics, out);
            }
        }

        void SetWorldPose(const std::shared_ptr<Assets::Node>& node, const glm::vec3& pos, const glm::quat& rot)
        {
            if (const Assets::Node* parent = node->GetParent())
            {
                const glm::quat parentRot = parent->WorldRotation();
                const glm::quat inv = glm::inverse(parentRot);
                node->SetTranslation(inv * (pos - parent->WorldTranslation()));
                node->SetRotation(glm::normalize(inv * rot));
            }
            else
            {
                node->SetTranslation(pos);
                node->SetRotation(rot);
            }
            node->RecalcTransform(true);
        }

        // SCAD local offset (x east/forward, y north/left) -> engine local (x, 0, -y).
        glm::vec3 ScadOffset(float x, float y, float z = 0.0f)
        {
            return {x, z, -y};
        }
    }

    bool FHaulWorld::LoadContracts(const std::string& assetPath)
    {
        std::vector<uint8_t> bytes;
        if (!Utilities::Package::FPackageFileSystem::GetInstance().LoadFile(assetPath, bytes))
        {
            SPDLOG_ERROR("[NextWandering] contracts '{}' not found", assetPath);
            return false;
        }
        contractsJson_.assign(bytes.begin(), bytes.end());
        std::string error;
        if (!book_.LoadJson(contractsJson_, &error))
        {
            SPDLOG_ERROR("[NextWandering] contracts '{}': {}", assetPath, error);
            contractsJson_.clear();
            return false;
        }
        return true;
    }

    void FHaulWorld::Clear()
    {
        sites_.clear();
        cargo_.clear();
        states_.clear();
        trucks_.clear();
        terrains_.clear();
        relayBeacon_.reset();
        appliedRevision_ = 0;
        hasPrevVel_ = false;
    }

    void FHaulWorld::Bind(const Assets::Scene& scene, const FLevelIndex& index, NextPhysics* physics)
    {
        Clear();
        if (!contractsJson_.empty())
        {
            book_.LoadJson(contractsJson_, nullptr); // fresh progress for the (re)built scene
        }
        sites_ = index.Sites;
        trucks_ = index.Transporters;
        terrains_ = index.Terrains;
        relayBeacon_ = index.RelayBeaconNode;
        beaconBaseScale_ = relayBeacon_ ? relayBeacon_->Scale() : glm::vec3(1.0f);

        for (const FCargoNode& node : index.Cargo)
        {
            if (!node.Node || !book_.CargoType(node.Type))
            {
                SPDLOG_WARN("[NextWandering] nw_cargo '{}' at '{}' has no cargo definition", node.Type, node.Home);
                continue;
            }
            FCargoBinding binding{};
            binding.Node = node;
            binding.Instance = book_.AddCargoInstance(node.Type, node.Home, node.Index);
            cargo_.push_back(std::move(binding));
        }
        book_.ResetProgress();
        if (!book_.ConvoyCargo().empty())
        {
            for (int t = 0; t < static_cast<int>(trucks_.size()); ++t)
            {
                book_.LoadBulk(t, book_.ConvoyCargo(), book_.ConvoyCargoFrom());
            }
        }
        for (const FSiteDef& def : book_.Sites())
        {
            if (!FindSite(def.Id))
            {
                SPDLOG_WARN("[NextWandering] site '{}' has no nw_site marker in the scene", def.Id);
            }
        }

        for (const FStateNode& state : index.States)
        {
            if (book_.FindContract(state.Contract) < 0)
            {
                SPDLOG_WARN("[NextWandering] nw_state refers to unknown contract '{}'", state.Contract);
                continue;
            }
            FStateBinding binding{};
            binding.State = state;
            std::vector<std::pair<NextBodyID, FNextPhysicsBody>> bodies;
            CollectBodies(scene, state.Node, physics, bodies);
            for (const auto& [bid, body] : bodies)
            {
                binding.Bodies.push_back({bid, body.position, body.rotation});
            }
            states_.push_back(std::move(binding));
        }
        BuildMinimap();
        size_t stateBodies = 0;
        for (const FStateBinding& binding : states_)
        {
            stateBodies += binding.Bodies.size();
        }
        SPDLOG_INFO("[NextWandering] haul map: {} sites, {} cargo props, {} state nodes ({} colliders), {} contracts",
                    sites_.size(), cargo_.size(), states_.size(), stateBodies, book_.Contracts().size());
    }

    const FSiteMarker* FHaulWorld::FindSite(std::string_view id) const
    {
        for (const FSiteMarker& s : sites_)
        {
            if (s.Id == id)
            {
                return &s;
            }
        }
        return nullptr;
    }

    const FSiteMarker* FHaulWorld::SiteAt(const glm::vec3& groundPos) const
    {
        const FSiteMarker* best = nullptr;
        float bestRatio = 1.0f;
        for (const FSiteMarker& s : sites_)
        {
            const float d = glm::length(glm::vec2(groundPos.x - s.Position.x, groundPos.z - s.Position.z));
            const float ratio = d / std::max(1.0f, s.Radius);
            if (ratio <= bestRatio)
            {
                bestRatio = ratio;
                best = &s;
            }
        }
        return best;
    }

    bool FHaulWorld::GarageSpot(glm::vec3& outPos, glm::quat& outRot) const
    {
        const FSiteMarker* garage = FindSite(book_.GarageSite());
        if (!garage)
        {
            return false;
        }
        outPos = garage->Position;
        outRot = garage->Rotation;
        return true;
    }

    FHaulTickResult FHaulWorld::TickDrive(float deltaSeconds, int truck, const glm::vec3& groundPos,
                                          const glm::vec3& velocity, float speedMs, float fuelFraction)
    {
        FHaulTickResult res{};
        const float dt = std::clamp(deltaSeconds, 1.0e-4f, 0.1f);

        if (hasPrevVel_ && book_.HasFragile(truck))
        {
            const float damage = FHaulBook::ShockDamage(glm::length(velocity - prevVel_), dt);
            if (damage >= 0.8f)
            {
                const FHaulResult hit = book_.ApplyShock(truck, damage);
                res.Toast = !hit.Message.empty()
                    ? hit.Message
                    : fmt::format("警告：剧烈撞击！易碎货物完好度 {:.0f}%", book_.FragileIntegrity(truck));
            }
        }
        prevVel_ = velocity;
        hasPrevVel_ = true;

        if (fuelFraction < 0.995f && std::abs(speedMs) < 2.8f)
        {
            if (const FSiteMarker* site = SiteAt(groundPos); site && book_.IsFuelOpen(site->Id))
            {
                res.Refueling = true;
                res.RefuelLiters = 48.0f * dt;
            }
        }
        return res;
    }

    bool FHaulWorld::StateActive(const FStateBinding& binding) const
    {
        return book_.IsDone(binding.State.Contract) == binding.State.WhenDone;
    }

    void FHaulWorld::PlaceCargo(FCargoBinding& binding, bool film)
    {
        (void)film;
        const FCargoInstance& inst = book_.Instances()[static_cast<size_t>(binding.Instance)];
        const std::shared_ptr<Assets::Node>& node = binding.Node.Node;
        switch (inst.Where)
        {
        case ECargoLocation::Depot:
            SetWorldPose(node, binding.Node.Position, binding.Node.Rotation);
            break;
        case ECargoLocation::Delivered:
        {
            const FSiteMarker* site = FindSite(inst.Site);
            if (!site)
            {
                break;
            }
            const int col = inst.DropIndex % 3;
            const int row = inst.DropIndex / 3;
            glm::vec3 pos = site->Position +
                site->Rotation * ScadOffset(site->Radius * 0.55f + row * 3.4f, (col - 1) * 3.6f);
            for (const Runtime::TerrainComponent* terrain : terrains_)
            {
                if (terrain && terrain->HasData() && terrain->ContainsWorld(pos.x, pos.z))
                {
                    pos.y = terrain->SampleHeight(pos.x, pos.z);
                    break;
                }
            }
            SetWorldPose(node, pos, site->Rotation);
            break;
        }
        case ECargoLocation::Truck:
        {
            if (inst.Truck < 0 || static_cast<size_t>(inst.Truck) >= trucks_.size())
            {
                break;
            }
            const std::shared_ptr<Assets::Node>& hull = trucks_[static_cast<size_t>(inst.Truck)].FlintCore;
            if (!hull)
            {
                break;
            }
            // Slot of this prop: walk the bay in load order.
            int slot = 0;
            int slots = 1;
            for (const FBayItem& item : book_.Bay(inst.Truck))
            {
                const FCargoTypeDef* def = book_.CargoType(item.Type);
                const int n = def ? def->Slots : 1;
                if (item.Instance == binding.Instance)
                {
                    slots = n;
                    break;
                }
                slot += n;
            }
            const float centreX = kBedFrontX - kSlotLength * (static_cast<float>(slot) + 0.5f * static_cast<float>(slots));
            const glm::quat hullRot = hull->WorldRotation();
            SetWorldPose(node, hull->WorldTranslation() + hullRot * ScadOffset(centreX, 0.0f, kBedFloorZ), hullRot);
            break;
        }
        }
    }

    void FHaulWorld::UpdateVisuals(Assets::Scene& scene, NextPhysics* physics, bool film, bool groundVisible,
                                   bool forceVisibility, float deltaSeconds)
    {
        const bool changed = forceVisibility || book_.Revision() != appliedRevision_ || film != appliedFilm_ ||
                             groundVisible != appliedGround_;

        // Props riding on a truck follow it every frame; the rest only move when their state changes.
        for (FCargoBinding& binding : cargo_)
        {
            const FCargoInstance& inst = book_.Instances()[static_cast<size_t>(binding.Instance)];
            if (changed || inst.Where == ECargoLocation::Truck)
            {
                PlaceCargo(binding, film);
            }
        }

        if (changed)
        {
            for (FCargoBinding& binding : cargo_)
            {
                const FCargoInstance& inst = book_.Instances()[static_cast<size_t>(binding.Instance)];
                const bool visible = groundVisible && !(film && inst.Where == ECargoLocation::Truck);
                Assets::NodeUtils::SetVisibleRecursive(binding.Node.Node, visible);
            }
            for (size_t t = 0; t < trucks_.size(); ++t)
            {
                if (trucks_[t].OreLoad)
                {
                    const bool loaded = film || book_.BayHas(static_cast<int>(t), book_.ConvoyCargo());
                    Assets::NodeUtils::SetVisibleRecursive(trucks_[t].OreLoad, groundVisible && loaded);
                }
            }
            for (FStateBinding& binding : states_)
            {
                const bool active = StateActive(binding);
                Assets::NodeUtils::SetVisibleRecursive(binding.State.Node, groundVisible && active);
                if (binding.Applied != (active ? 1 : 0) && physics)
                {
                    for (const FBodyHome& body : binding.Bodies)
                    {
                        const glm::vec3 pos = active ? body.Position : body.Position - glm::vec3(0.0f, kHiddenDepth, 0.0f);
                        physics->SetBodyTransform(body.Body, pos, body.Rotation, true);
                    }
                }
                binding.Applied = active ? 1 : 0;
            }
            scene.MarkDirty();
            appliedRevision_ = book_.Revision();
            appliedFilm_ = film;
            appliedGround_ = groundVisible;
        }

        // Relay beacon: surges once per beacon contract delivered.
        if (relayBeacon_)
        {
            int level = 0;
            for (const std::string& id : book_.BeaconContracts())
            {
                level += book_.IsDone(id) ? 1 : 0;
            }
            const glm::vec3 target = beaconBaseScale_ * (glm::vec3(1.0f) + static_cast<float>(level) * glm::vec3(0.65f, 2.8f, 0.65f));
            const glm::vec3 current = relayBeacon_->Scale();
            if (glm::length(current - target) > 1.0e-3f)
            {
                relayBeacon_->SetScale(glm::mix(current, target, std::min(1.0f, deltaSeconds * 3.0f)));
                relayBeacon_->RecalcTransform(true);
            }
        }
    }

    FHaulDestination FHaulWorld::Destination(int truck, const glm::vec3& groundPos) const
    {
        const auto* here = SiteAt(groundPos);
        return book_.Destination(truck, here ? here->Id : std::string_view{});
    }

    void FHaulWorld::BuildHud(FHaulHud& out, int truck, const glm::vec3& playerGround, bool driving, float speedMs,
                              float maxHaulSpeedMs)
    {
        out.Roaming = true;
        out.Area = book_.Area();
        out.ContractsDone = book_.DoneCount();
        out.ContractsTotal = static_cast<int>(book_.Contracts().size());
        out.RequiredCount = book_.RequiredCount();
        out.RequiredDone = book_.RequiredDone();
        out.Contracts.clear();
        for (int c = 0; c < static_cast<int>(book_.Contracts().size()); ++c)
        {
            const FContractDef& def = book_.Contracts()[static_cast<size_t>(c)];
            FHaulHudContract hc{};
            hc.Id = def.Id;
            hc.Title = def.Title;
            hc.Brief = def.Brief;
            hc.Reward = def.Reward;
            hc.State = book_.State(c);
            hc.Tracked = (c == book_.Tracked());
            for (const FSystemDef& sys : book_.Systems())
            {
                if (sys.Id == def.System)
                {
                    hc.SystemName = sys.Name;
                }
            }
            for (const std::string& req : def.Requires)
            {
                const int r = book_.FindContract(req);
                hc.Requires += (hc.Requires.empty() ? "" : "、") +
                               (r >= 0 ? book_.Contracts()[static_cast<size_t>(r)].Title : req);
            }
            for (size_t t = 0; t < def.Tasks.size(); ++t)
            {
                const FTaskDef& task = def.Tasks[t];
                const int done = std::min(book_.Delivered(c, static_cast<int>(t)), task.Count);
                FHaulHudTask ht{};
                ht.CargoName = book_.CargoName(task.Cargo);
                ht.From = task.From;
                ht.To = task.To;
                ht.FromName = book_.SiteName(task.From);
                ht.ToName = book_.SiteName(task.To);
                ht.Delivered = done;
                ht.Count = task.Count;
                ht.Done = done >= task.Count;
                ht.Text = fmt::format("{} {}/{}  {} 至 {}", ht.CargoName, done, task.Count, ht.FromName, ht.ToName);
                hc.Tasks.push_back(std::move(ht));
            }
            out.Contracts.push_back(std::move(hc));
        }

        out.Systems.clear();
        for (const FSystemDef& sys : book_.Systems())
        {
            FHaulHudSystem hs{sys.Name, sys.Code};
            for (int c = 0; c < static_cast<int>(book_.Contracts().size()); ++c)
            {
                if (book_.Contracts()[static_cast<size_t>(c)].System != sys.Id)
                {
                    continue;
                }
                ++hs.Total;
                hs.Done += book_.State(c) == EContractState::Done ? 1 : 0;
                hs.Started |= book_.State(c) != EContractState::Locked;
            }
            out.Systems.push_back(std::move(hs));
        }

        out.BayCapacity = book_.BayCapacity();
        out.BayUsed = book_.BayUsedSlots(truck);
        out.BayItems.clear();
        for (const FBayItem& item : book_.Bay(truck))
        {
            out.BayItems.push_back(book_.CargoName(item.Type));
        }
        out.HasFragile = book_.HasFragile(truck);
        out.FragileIntegrity = book_.FragileIntegrity(truck);

        out.SiteName.clear();
        out.Prompt.clear();
        out.PromptAction = EHaulAction::None;
        out.PromptReady = false;
        out.PromptActionable = false;
        if (const FSiteMarker* site = SiteAt(playerGround))
        {
            out.SiteName = book_.SiteName(site->Id);
            if (driving && truck >= 0)
            {
                const FHaulResult preview = book_.Interact(truck, site->Id, true);
                const bool stopped = std::abs(speedMs) <= maxHaulSpeedMs;
                out.PromptReady = preview.Ok && stopped;
                std::string message = preview.Message;
                if (message.rfind(out.SiteName + " ", 0) == 0)
                {
                    message.erase(0, out.SiteName.size() + 1); // the banner already names the site
                }
                out.PromptAction = preview.Action;
                out.Prompt = message;
                out.PromptActionable = preview.Ok;
            }
        }

        out.HasTarget = false;
        out.TargetInRange = false;
        const auto destination = Destination(truck, playerGround);
        const auto& stop = destination.Site;
        out.TargetTruck = destination.Carrier;
        out.TargetCargo = destination.Carrier >= 0 ? book_.CargoName(destination.Cargo) : std::string{};
        out.RouteHint.clear();
        if (out.RequiredCount > 0 && !book_.ShiftComplete())
        {
            if (destination.TopUp)
            {
                out.RouteHint = "按 T 再装一件，可一趟送齐";
            }
            else if (stop == "relay3" && !book_.IsDone("west_bridge"))
            {
                out.RouteHint = "沿东谷绕行，经过油罐车后转向西北";
            }
            else if (stop == "warehouse")
            {
                out.RouteHint = "沿矿坑北侧向西，进仓库装两段钢梁";
            }
            else if (stop == "bridge_w")
            {
                out.RouteHint = "沿西线南下，在断桥北岸交付";
            }
            else if (stop == "garage" && book_.IsDone("west_bridge"))
            {
                out.RouteHint = "过钢桥向南，取电池和给养各一件";
            }
            else if (stop == "ridge_obs")
            {
                out.RouteHint = "过钢桥向北，在岔口向西上山";
            }
        }
        if (const FSiteMarker* target = stop.empty() ? nullptr : FindSite(stop))
        {
            out.HasTarget = true;
            out.TargetName = book_.SiteName(stop);
            out.TargetPosition = target->Position;
            out.TargetDistance = glm::length(glm::vec2(target->Position.x - playerGround.x, target->Position.z - playerGround.z));
            out.TargetInRange = out.TargetDistance <= target->Radius;
        }

        out.Sites.clear();
        for (const FSiteMarker& s : sites_)
        {
            FHaulHudSite hs{};
            hs.Id = s.Id;
            hs.Name = book_.SiteName(s.Id);
            hs.Kind = s.Kind;
            if (const FSiteDef* def = book_.Site(s.Id))
            {
                hs.Category = def->Kind;
                hs.Code = def->Code;
                hs.HasFuel = def->Fuel;
                if (const int req = book_.FindContract(def->FuelRequires); req >= 0)
                {
                    hs.FuelRequires = book_.Contracts()[static_cast<size_t>(req)].Title;
                }
            }
            for (int c = 0; c < static_cast<int>(book_.Contracts().size()); ++c)
            {
                const FContractDef& def = book_.Contracts()[static_cast<size_t>(c)];
                const EContractState state = book_.State(c);
                bool dropsHere = false;
                for (size_t ti = 0; ti < def.Tasks.size(); ++ti)
                {
                    const FTaskDef& task = def.Tasks[ti];
                    if (task.From == s.Id && state != EContractState::Done &&
                        std::none_of(hs.Supplies.begin(), hs.Supplies.end(),
                                     [&](const FHaulHudSupply& x) { return x.CargoName == book_.CargoName(task.Cargo); }))
                    {
                        const FCargoTypeDef* type = book_.CargoType(task.Cargo);
                        hs.Supplies.push_back({book_.CargoName(task.Cargo), book_.DepotStock(s.Id, task.Cargo), type && type->Fragile});
                    }
                    if (task.To == s.Id)
                    {
                        dropsHere = true;
                        hs.Demands.push_back({def.Title, book_.CargoName(task.Cargo),
                                              std::min(book_.Delivered(c, static_cast<int>(ti)), task.Count), task.Count, state});
                    }
                }
                if (dropsHere && !def.Reward.empty())
                {
                    hs.Changes.push_back({def.Reward, state == EContractState::Done});
                }
            }
            if (const int c = book_.ContractForSite(s.Id); c >= 0)
            {
                hs.TargetContract = book_.Contracts()[static_cast<size_t>(c)].Id;
                hs.TargetTracked = (c == book_.Tracked());
            }
            hs.Position = s.Position;
            hs.Radius = s.Radius;
            hs.FuelOpen = book_.IsFuelOpen(s.Id);
            hs.Target = (s.Id == stop);
            out.Sites.push_back(std::move(hs));
        }
        out.Minimap = &minimap_;
        out.PlayerPosition = playerGround;
    }

    void FHaulWorld::BuildMinimap()
    {
        constexpr int kRes = 200;
        minimap_ = {};
        minimap_.Min = mapArea_.Min;
        minimap_.Max = mapArea_.Max;
        minimap_.Resolution = kRes;
        minimap_.Cells.assign(static_cast<size_t>(kRes * kRes), FHaulMinimap::Shallow);
        const glm::vec2 size = minimap_.Max - minimap_.Min;
        for (int r = 0; r < kRes; ++r)
        {
            for (int c = 0; c < kRes; ++c)
            {
                const float x = minimap_.Min.x + (static_cast<float>(c) + 0.5f) * size.x / kRes;
                const float z = minimap_.Min.y + (static_cast<float>(r) + 0.5f) * size.y / kRes;
                const Runtime::TerrainComponent* terrain = nullptr;
                for (const Runtime::TerrainComponent* t : terrains_)
                {
                    if (t && t->HasData() && t->ContainsWorld(x, z))
                    {
                        terrain = t;
                        break;
                    }
                }
                if (!terrain)
                {
                    minimap_.Cells[static_cast<size_t>(r * kRes + c)] = FHaulMinimap::High;
                    continue;
                }
                const float h = terrain->SampleHeight(x, z);
                const ESurfaceType surface = FSurfaceQuery::SampleTerrain(*terrain, x, z);
                uint8_t cell = FHaulMinimap::Shallow;
                if (surface == ESurfaceType::PackedRoad)
                {
                    cell = FHaulMinimap::Road;
                }
                else if (h < mapArea_.PitBelowY &&
                         glm::length(glm::vec2(x, z) - mapArea_.PitCenter) < mapArea_.PitRadius)
                {
                    cell = FHaulMinimap::Pit;
                }
                else if (surface == ESurfaceType::BlackIce)
                {
                    cell = FHaulMinimap::Ice;
                }
                else if (surface == ESurfaceType::DeepSnow)
                {
                    cell = FHaulMinimap::Deep;
                }
                else if (terrain->SampleSlopeDegrees(x, z) > 24.0f)
                {
                    cell = FHaulMinimap::High;
                }
                minimap_.Cells[static_cast<size_t>(r * kRes + c)] = cell;
            }
        }
    }
}
