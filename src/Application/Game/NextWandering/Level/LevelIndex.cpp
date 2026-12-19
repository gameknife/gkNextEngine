#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Modules/ScadLoader/FScadShared.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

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
            if ((name == "we_scout_body" || name == "we_light_body" || name == "we_part_chassis" || name == "fr_body") && !out.Chassis)
            {
                out.Chassis = node;
            }
            else if ((name == "we_scout_box" || name == "we_part_flint_core") && !out.FlintCore)
            {
                out.FlintCore = node;
            }
            else if (name == "we_cab_left") out.CabDoors[0] = node;
            else if (name == "we_cab_right") out.CabDoors[1] = node;
            else if (name == "we_mudflap") out.Mudflaps[node->Translation().z < 0.f ? 0 : 1] = node;
            else if (name == "we_scout_whip") out.Whip.push_back({node, node->Translation()});
            else if (name == "we_parcel_shutter") out.ParcelShutter = node;
            else if (name == "we_rescue_marker") out.RescueMarker = node;
            else if (name == "we_weather_snow") out.Weathering[0] = node;
            else if (name == "we_weather_dirt") out.Weathering[1] = node;
            else if (name == "we_service_repair") out.Modules[0] = node;
            else if (name == "we_service_tank") out.Modules[1] = node;
            else if (name == "we_scout_lamps" || name == "we_aux_lamps") out.Accessories[0] = node;
            else if (name == "we_scout_guard" || name == "we_aux_guard") out.Accessories[1] = node;
            else if (name == "we_scout_rack" || name == "we_aux_rack") out.Accessories[2] = node;
            else if (name == "we_part_saddle") out.Saddle = node;
            else if (name == "we_part_bed_frame")
            {
                out.BedFrame = node;
            }
            else if ((name == "we_part_ore_load" || name == "fr_payload") && !out.OreLoad)
            {
                out.OreLoad = node;
            }
            else if (name == "we_part_ice_studs")
            {
                out.IceStuds.push_back(node);
            }
            else if (name == "we_part_snow_lugs")
            {
                out.SnowLugs.push_back(node);
            }
            else if (name == "we_scout_wheel" || name == "we_part_wheel" || name == "fr_tyre")
            {
                out.Wheels.push_back(node);
            }
            for (const std::shared_ptr<Assets::Node>& child : node->Children())
            {
                CollectTransportParts(child, out);
            }
        }

        // Static scene colliders are owned by the scene (no PhysicsComponent), so ask it.
        void CollectPhysicsBodyIdsRecursive(const Assets::Scene& scene, const std::shared_ptr<Assets::Node>& node,
                                            std::unordered_set<uint32_t>& outIds)
        {
            if (!node)
            {
                return;
            }
            if (const NextBodyID bid = scene.FindNodePhysicsBody(*node); !bid.IsInvalid())
            {
                outIds.insert(bid.Value());
            }
            for (const std::shared_ptr<Assets::Node>& child : node->Children())
            {
                CollectPhysicsBodyIdsRecursive(scene, child, outIds);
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

    const FCloudAnchor* FLevelIndex::FindCloudAnchor(const std::string& kind) const
    {
        for (const FCloudAnchor& anchor : CloudAnchors)
        {
            if (anchor.Kind == kind)
            {
                return &anchor;
            }
        }
        return nullptr;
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
            else if (name == "nw_semi")
            {
                const int i = Assets::Scad::MetadataNumber(meta, "slots", 4) == 5 ? 1 : 0;
                idx.Semi[i].Root = node;
                for (const auto& part : node->Children())
                {
                    if (part->GetName() == "nw_legs") idx.Legs[i] = part;
                    if (part->GetName() == "nw_semi_wheel") idx.Semi[i].Wheels.push_back(part);
                }
            }
            else if (name == "we_veh_transport" || name == "fr_carrier")
            {
                FTransporterNodeSet rig{};
                rig.Id = Assets::Scad::MetadataString(meta, "id", "");
                rig.ExplicitId = !rig.Id.empty();
                if (!rig.ExplicitId) rig.Id = fmt::format("convoy_{}", convoyCounter);
                rig.ConvoyIndex = static_cast<int>(Assets::Scad::MetadataNumber(meta, "slot", convoyCounter));
                rig.CruiseSpeed = std::max(0.0f, static_cast<float>(Assets::Scad::MetadataNumber(meta, "speed", 6.2)));
                rig.Fleet = Assets::Scad::MetadataBool(meta, "fleet", true);
                rig.Root = node;
                rig.InitialPosition = node->WorldTranslation();
                rig.InitialRotation = glm::normalize(node->WorldRotation());
                CollectTransportParts(node, rig);
                std::ranges::sort(rig.Whip, {}, [](const auto& section) { return section.Rest.y; });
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
            else if (name == "we_road_ice_bridge" || name == "nw_bridge_wreck")
            {
                CollectPhysicsBodyIdsRecursive(scene, node, idx.IceBridgeBodyIds);
            }
            else if (name == "nw_site")
            {
                FSiteMarker site{};
                site.Id = Assets::Scad::MetadataString(meta, "id", "");
                site.Kind = Assets::Scad::MetadataString(meta, "kind", "load");
                site.Radius = static_cast<float>(Assets::Scad::MetadataNumber(meta, "r", 15.0));
                site.Position = node->WorldTranslation();
                site.Rotation = glm::normalize(node->WorldRotation());
                if (!site.Id.empty())
                {
                    idx.Sites.push_back(std::move(site));
                }
            }
            else if (name == "nw_trail_line" || name == "nw_dig_line")
            {
                // nw_trail flattens its [[x, y], ...] path into "xy=x0,y0,x1,y1,..." (SCAD local, metres).
                std::vector<glm::vec2> controls;
                const std::string xy = Assets::Scad::MetadataString(meta, "xy", "");
                std::vector<float> values;
                for (size_t begin = 0; begin < xy.size();)
                {
                    const size_t end = std::min(xy.find(',', begin), xy.size());
                    values.push_back(std::strtof(xy.substr(begin, end - begin).c_str(), nullptr));
                    begin = end + 1;
                }
                for (size_t i = 0; i + 1 < values.size(); i += 2)
                {
                    const glm::vec4 world = node->WorldTransform() * glm::vec4(values[i], 0.0f, -values[i + 1], 1.0f);
                    controls.emplace_back(world.x, world.z);
                }
                FTrailPath trail{};
                trail.Gauge = static_cast<float>(Assets::Scad::MetadataNumber(meta, "gauge", trail.Gauge));
                trail.Wheel = static_cast<float>(Assets::Scad::MetadataNumber(meta, "wheel", trail.Wheel));
                trail.Age = static_cast<float>(Assets::Scad::MetadataNumber(meta, "age", trail.Age));
                trail.Bogged = name == "nw_dig_line";
                trail.Firm = !trail.Bogged && Assets::Scad::MetadataBool(meta, "firm", trail.Firm);
                trail.Points = FTrailPath::Smooth(controls, 0.45f);
                if (trail.Points.size() >= 2)
                {
                    idx.Trails.push_back(std::move(trail));
                }
                else
                {
                    SPDLOG_WARN("[NextWandering] nw_trail needs at least two path points, got '{}'", xy);
                }
            }
            else if (name == "nw_cargo")
            {
                FCargoNode cargo{};
                cargo.Type = Assets::Scad::MetadataString(meta, "type", "");
                cargo.Home = Assets::Scad::MetadataString(meta, "home", "");
                cargo.Index = static_cast<int>(Assets::Scad::MetadataNumber(meta, "idx", 0.0));
                cargo.Node = node;
                cargo.Position = node->WorldTranslation();
                cargo.Rotation = glm::normalize(node->WorldRotation());
                idx.Cargo.push_back(std::move(cargo));
            }
            else if (name == "nw_state")
            {
                FStateNode state{};
                state.Contract = Assets::Scad::MetadataString(meta, "contract", "");
                state.Phase = Assets::Scad::MetadataString(meta, "when", "done");
                state.Node = node;
                idx.States.push_back(std::move(state));
            }

            else if (name == "we_sky_cloud_ring" && !idx.CloudRingNode)
            {
                idx.CloudRingNode = node;
            }
            else if (name == "we_mega_nozzle" && !idx.NozzleNode)
            {
                idx.NozzleNode = node;
            }
            else if (name == "we_sky_nozzle_clouds" && !idx.NozzleCloudsNode)
            {
                idx.NozzleCloudsNode = node;
            }
            else if ((name == "we_sky_earth_arc" || name == "wa_earth_layer") && !idx.EarthArcNode)
            {
                idx.EarthArcNode = node;
                if (name == "wa_earth_layer")
                {
                    idx.EarthRadius = static_cast<float>(Assets::Scad::MetadataNumber(meta, "R", idx.EarthRadius));
                }
            }
            else if (name == "wa_cloud_anchor")
            {
                FCloudAnchor anchor{};
                anchor.Kind = Assets::Scad::MetadataString(meta, "kind", "face");
                anchor.Center = node->WorldTranslation();
                anchor.OuterRadius = static_cast<float>(Assets::Scad::MetadataNumber(meta, "outer", anchor.OuterRadius));
                anchor.HalfHeight = static_cast<float>(Assets::Scad::MetadataNumber(meta, "half", anchor.HalfHeight));
                anchor.InnerRadius = static_cast<float>(Assets::Scad::MetadataNumber(meta, "inner", anchor.InnerRadius));
                anchor.EdgeWidth = static_cast<float>(Assets::Scad::MetadataNumber(meta, "edge", anchor.EdgeWidth));
                anchor.Extinction = static_cast<float>(Assets::Scad::MetadataNumber(meta, "ext", anchor.Extinction));
                anchor.NoiseScale = static_cast<float>(Assets::Scad::MetadataNumber(meta, "noise", anchor.NoiseScale));
                idx.CloudAnchors.push_back(std::move(anchor));
            }
            else if (name == "wa_memorial_plaque" && !idx.PlaqueNode)
            {
                idx.PlaqueNode = node;
            }
            else if (name == "we_sky_earth_surface" && !idx.EarthSurfaceNode)
            {
                if (const auto* render = node->GetComponent<Runtime::RenderComponent>();
                    render && render->GetModelId() < scene.Models().size())
                {
                    idx.EarthSurfaceNode = node;
                    idx.EarthSurfaceRadius = scene.Models()[render->GetModelId()].GetLocalAABBMax().y;
                }
            }
            else if (name == "we_sky_earth_clouds" && !idx.EarthCloudsNode)
            {
                idx.EarthCloudsNode = node;
            }
            else if (name == "we_sky_earth_limb" && !idx.EarthLimbNode)
            {
                idx.EarthLimbNode = node;
                idx.EarthRadius = static_cast<float>(Assets::Scad::MetadataNumber(meta, "R", idx.EarthRadius));
                idx.EarthLimbBaseTranslation = node->Translation();
                idx.EarthLimbBaseScale = node->Scale();
            }
            else if (name == "we_sky_sun" && !idx.SunNode)
            {
                idx.SunNode = node;
                idx.SunBaseTranslation = node->Translation();
            }
            else if (name == "we_sky_stars" && !idx.StarsNode)
            {
                idx.StarsNode = node;
            }
            else if (name == "we_sky_station_hero" && !idx.StationHeroNode)
            {
                idx.StationHeroNode = node;
            }

            if (Assets::Scad::MetadataBool(meta, "deck", false))
            {
                CollectPhysicsBodyIdsRecursive(scene, node, idx.DeckBodyIds);
            }
            if (Assets::Scad::MetadataBool(meta, "winch", false) ||
                name == "we_prop_pylon" || name == "we_prop_light_mast" || name == "we_prop_boulder" ||
                name == "we_prop_crane" || name == "we_bldg_conveyor" || name == "nw_winch_post")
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
            if (name == "we_prop_light_mast" || name == "we_prop_light_tower")
            {
                glm::vec3 lampPos = node->WorldTranslation() + glm::vec3(0.0f, 12.5f, 0.0f);
                glm::vec3 bmin(0.0f), bmax(0.0f);
                if (Assets::NodeUtils::GetSubtreeWorldBounds(scene, node.get(), bmin, bmax))
                {
                    lampPos = glm::vec3((bmin.x + bmax.x) * 0.5f, bmax.y - 0.55f, (bmin.z + bmax.z) * 0.5f);
                }
                idx.LightMasts.push_back(lampPos);
            }
        }

        std::sort(idx.CameraKeys.begin(), idx.CameraKeys.end(),
                  [](const FCameraKey& a, const FCameraKey& b) { return a.Time < b.Time; });
        // The map nests terrains: the 1.6 km play terrain sits inside the 4.8 km backdrop, which is sunk
        // below it there. Height and surface lookups take the first terrain that contains a point, so
        // the smallest (most detailed) goes first.
        std::stable_sort(idx.Terrains.begin(), idx.Terrains.end(),
                         [](const Runtime::TerrainComponent* a, const Runtime::TerrainComponent* b)
                         { return a->GetSizeX() * a->GetSizeY() < b->GetSizeX() * b->GetSizeY(); });

        if (idx.SunNode && idx.EarthArcNode)
        {
            const glm::vec3 toSun = idx.SunNode->WorldTranslation() - idx.EarthArcNode->WorldTranslation();
            if (glm::length(toSun) > 1.0f)
            {
                idx.HasSpaceSun = true;
                idx.SpaceSunDirection = glm::normalize(toSun);
            }
        }
        if (idx.StationHeroNode && idx.EarthArcNode)
        {
            const glm::vec3 toStation =
                idx.StationHeroNode->WorldTranslation() - idx.EarthArcNode->WorldTranslation();
            if (glm::length(toStation) > 1.0f)
            {
                idx.HasStationAxis = true;
                idx.StationAxis = glm::normalize(toStation);
            }
        }

        // Collect every renderable node belonging to the ground mining pit / Planetary Engine layer
        // (excluding the layered orbital/deep-space stages and gameplay runtime rigs) so transitioning
        // into stratosphere / deep space hides the ground basin & horizon plane completely.
        auto isManagedStageOrUtility = [&](const Assets::Node* node) -> bool
        {
            for (const Assets::Node* p = node; p != nullptr; p = p->GetParent())
            {
                if (p == idx.CloudRingNode.get() || p == idx.NozzleNode.get() || p == idx.NozzleCloudsNode.get() ||
                    p == idx.EarthArcNode.get() || p == idx.EarthLimbNode.get() ||
                    p == idx.SunNode.get() || p == idx.StarsNode.get() ||
                    p == idx.StationHeroNode.get())
                {
                    return true;
                }
                const std::string& pName = p->GetName();
                if (StartsWith(pName, "we_player_suit") || StartsWith(pName, "we_winch_cable") ||
                    StartsWith(pName, "nw_wheel_ridge_") ||
                    StartsWith(pName, "camkey_") || StartsWith(pName, "campath_"))
                {
                    return true;
                }
            }
            return false;
        };

        for (const std::shared_ptr<Assets::Node>& node : scene.Nodes())
        {
            if (!node || !node->GetComponent<Runtime::RenderComponent>())
            {
                continue;
            }
            if (!isManagedStageOrUtility(node.get()))
            {
                idx.GroundStageNodes.push_back(node);
            }
        }

        auto lanes = std::make_shared<FTrailLanes>();
        for (const FTrailPath& trail : idx.Trails)
        {
            lanes->Add(trail);
        }
        if (!lanes->Empty())
        {
            idx.TrailLanes = std::move(lanes);
        }
        return idx;
    }
}
