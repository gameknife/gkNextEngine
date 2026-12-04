#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/PhysicsComponent.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Modules/ScadLoader/FScadShared.h"

#include <algorithm>
#include <cmath>

namespace NextWandering
{
    namespace
    {
        bool StartsWith(std::string_view str, std::string_view prefix)
        {
            return str.size() >= prefix.size() && str.compare(0, prefix.size(), prefix) == 0;
        }

        void CollectTransportParts(const std::shared_ptr<Assets::Node>& node, FTransporterNodeSet& out)
        {
            if (!node)
            {
                return;
            }
            const std::string& name = node->GetName();
            if (name == "we_part_chassis" && !out.Chassis)
            {
                out.Chassis = node;
            }
            else if (name == "we_part_flint_core" && !out.FlintCore)
            {
                out.FlintCore = node;
            }
            else if (name == "we_part_wheel")
            {
                out.Wheels.push_back(node);
            }
            for (const std::shared_ptr<Assets::Node>& child : node->Children())
            {
                CollectTransportParts(child, out);
            }
        }

        void CollectPhysicsBodyIdsRecursive(const std::shared_ptr<Assets::Node>& node,
                                            std::unordered_set<uint32_t>& outIds)
        {
            if (!node)
            {
                return;
            }
            if (auto* phys = node->GetComponent<Runtime::PhysicsComponent>())
            {
                const NextBodyID bid = phys->GetPhysicsBody();
                if (!bid.IsInvalid())
                {
                    outIds.insert(bid.Value());
                }
            }
            for (const std::shared_ptr<Assets::Node>& child : node->Children())
            {
                CollectPhysicsBodyIdsRecursive(child, outIds);
            }
        }
    }

    float FLevelIndex::SampleGroundHeight(float worldX, float worldZ, float fallbackY) const
    {
        for (const Runtime::TerrainComponent* terrain : Terrains)
        {
            if (terrain && terrain->HasData() && terrain->ContainsWorld(worldX, worldZ))
            {
                return terrain->SampleHeight(worldX, worldZ);
            }
        }
        return fallbackY;
    }

    FLevelIndex FLevelIndex::Build(Assets::Scene& scene, const std::string& pathName)
    {
        FLevelIndex idx;
        const std::string keyPrefix = "camkey_" + pathName + "_";

        int convoyCounter = 0;
        for (const std::shared_ptr<Assets::Node>& node : scene.Nodes())
        {
            if (!node)
            {
                continue;
            }

            if (auto* terrain = node->GetComponent<Runtime::TerrainComponent>())
            {
                if (terrain->HasData())
                {
                    idx.Terrains.push_back(terrain);
                }
            }

            const std::string& name = node->GetName();
            const Assets::Scad::FMetadata meta = Assets::Scad::ParseScadMetadata(node->GetMetadata());

            if (StartsWith(name, keyPrefix))
            {
                FCameraKey key{};
                key.Time = static_cast<float>(Assets::Scad::MetadataNumber(meta, "t", 0.0));
                key.FovDeg = static_cast<float>(Assets::Scad::MetadataNumber(meta, "fov", 45.0));
                key.Aperture = static_cast<float>(Assets::Scad::MetadataNumber(meta, "aperture", 0.0));
                key.FocalDistance = static_cast<float>(Assets::Scad::MetadataNumber(meta, "focal", 20.0));
                key.Ease = FCameraRail::ParseEase(Assets::Scad::MetadataString(meta, "ease", "linear"));
                key.Position = node->WorldTranslation();
                key.Rotation = glm::normalize(node->WorldRotation());
                idx.CameraKeys.push_back(key);
            }
            else if (name == "we_veh_transport")
            {
                FTransporterNodeSet rig{};
                rig.Id = Assets::Scad::MetadataString(meta, "id", fmt::format("convoy_{}", convoyCounter));
                rig.ConvoyIndex = static_cast<int>(Assets::Scad::MetadataNumber(meta, "slot", convoyCounter));
                rig.Root = node;
                rig.InitialPosition = node->WorldTranslation();
                rig.InitialRotation = glm::normalize(node->WorldRotation());
                CollectTransportParts(node, rig);
                idx.Transporters.push_back(std::move(rig));
                ++convoyCounter;
            }
            else if (name == "we_part_portal_gate" && !idx.PortalGateNode)
            {
                idx.PortalGateNode = node;
                idx.PortalGateBasePos = node->Translation();
            }
            else if (name == "we_part_plume")
            {
                FPlumeNode plume{};
                plume.Node = node;
                plume.BaseScale = node->Scale();
                plume.BaseRotation = node->Rotation();
                plume.Phase = static_cast<float>(idx.Plumes.size()) * 1.37f;
                idx.Plumes.push_back(std::move(plume));
            }
            else if (name == "we_bldg_relay_pad")
            {
                idx.HasRelayPad = true;
                idx.RelayPadPos = node->WorldTranslation();
            }
            else if (name == "we_part_relay_beacon")
            {
                idx.RelayBeaconNode = node;
            }
            else if (name == "we_veh_fuel_tanker")
            {
                idx.HasFuelTanker = true;
                idx.FuelTankerPos = node->WorldTranslation();
                idx.WinchAnchors.push_back({"补给油罐车", node->WorldTranslation() + glm::vec3(0.0f, 1.8f, 0.0f), node});
            }
            else if (name == "we_road_ice_bridge")
            {
                CollectPhysicsBodyIdsRecursive(node, idx.IceBridgeBodyIds);
            }

            if (Assets::Scad::MetadataBool(meta, "winch", false) ||
                name == "we_prop_pylon" || name == "we_prop_light_mast" || name == "we_prop_boulder")
            {
                glm::vec3 anchorPos = node->WorldTranslation() + glm::vec3(0.0f, 2.2f, 0.0f);
                glm::vec3 bmin(0.0f), bmax(0.0f);
                if (Assets::NodeUtils::GetSubtreeWorldBounds(scene, node.get(), bmin, bmax))
                {
                    anchorPos = glm::vec3((bmin.x + bmax.x) * 0.5f,
                                          std::min(bmin.y + 2.4f, (bmin.y + bmax.y) * 0.5f),
                                          (bmin.z + bmax.z) * 0.5f);
                }
                idx.WinchAnchors.push_back({name, anchorPos, node});
            }
        }

        std::sort(idx.CameraKeys.begin(), idx.CameraKeys.end(),
                  [](const FCameraKey& a, const FCameraKey& b) { return a.Time < b.Time; });
        return idx;
    }
}
