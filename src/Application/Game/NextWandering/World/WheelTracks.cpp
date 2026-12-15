#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/WheelTracks.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Components/TerrainBiome.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Scene/SceneBuilder.hpp"
#include "Modules/ScadLoader/FScadShared.h"

namespace NextWandering
{
    namespace
    {
        constexpr size_t ridgePoolSize = 1792;
        constexpr size_t maxRidgesPerTile = 140;
        constexpr size_t maxRidgeTiles = 8192;
        constexpr float ridgeTileSize = 4.0f;
        constexpr float ridgeFadeStart = 72.0f;
        constexpr float ridgeDistance = 112.0f;
        constexpr float ridgeSpacing = 0.32f;
        constexpr float ridgeOverlap = 0.30f;
        constexpr float maxRidgeLength = 1.55f;
        // Adjacent axles and reverse passes can drift sideways within the same wheel path.
        constexpr float parallelRidgeCosine = 0.86f;
        constexpr float axleClearance = 9.0f; // 7.6 m axle span plus the tire footprint and ridge ends

        glm::vec2 TrackXZ(glm::vec3 p) { return {p.x, p.z}; }

        uint64_t RidgeTileKey(glm::ivec2 tile)
        {
            return (static_cast<uint64_t>(static_cast<uint32_t>(tile.x)) << 32) | static_cast<uint32_t>(tile.y);
        }

        glm::ivec2 RidgeTileAt(glm::vec2 p) { return glm::ivec2(glm::floor(p / ridgeTileSize)); }

        Assets::Model BuildRidgeModel()
        {
            // Match the cross-section through the overlap so tall ridges do not show a
            // repeating ramp at each joint. Buried skirts and rounded tips close exposed ends.
            constexpr std::array along{-0.5f, -0.465f, -0.425f, -0.38f, -0.34f, 0.0f, 0.34f, 0.38f, 0.425f, 0.465f, 0.5f};
            constexpr std::array crest{0.0f, 0.25f, 0.73f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.73f, 0.25f, 0.0f};
            constexpr std::array across{-0.5f, -0.33f, -0.16f, 0.04f, 0.22f, 0.38f, 0.5f};
            constexpr std::array profile{-0.39f, 0.04f, 0.57f, 1.0f, 0.74f, 0.29f, -0.39f};
            constexpr uint32_t columns = static_cast<uint32_t>(across.size());
            std::vector<Assets::Vertex> vertices;
            std::vector<uint32_t> indices;
            for (size_t row = 0; row < along.size(); ++row)
            {
                for (size_t col = 0; col < across.size(); ++col)
                {
                    auto& v = vertices.emplace_back(Assets::Vertex{});
                    v.Position = {along[row], profile[col] * (profile[col] > 0 ? crest[row] : 1.0f), across[col]};
                    v.Tangent = {1.0f, 0.0f, 0.0f, 1.0f};
                    v.TexCoord = {along[row] + 0.5f, across[col] + 0.5f};
                }
            }
            for (uint32_t row = 0; row + 1 < along.size(); ++row)
            {
                for (uint32_t col = 0; col + 1 < columns; ++col)
                {
                    const uint32_t a = row * columns + col;
                    const uint32_t b = a + columns;
                    indices.insert(indices.end(), {a, a + 1, b, b, a + 1, b + 1});
                }
            }
            for (size_t i = 0; i < indices.size(); i += 3)
            {
                auto& a = vertices[indices[i]];
                auto& b = vertices[indices[i + 1]];
                auto& c = vertices[indices[i + 2]];
                const glm::vec3 normal = glm::cross(b.Position - a.Position, c.Position - a.Position);
                a.Normal += normal;
                b.Normal += normal;
                c.Normal += normal;
            }
            for (auto& vertex : vertices)
            {
                vertex.Normal = glm::normalize(vertex.Normal);
            }
            return Assets::Model::CreateFromGeometry("wheel_track_snow_ridge", std::move(vertices), std::move(indices), true);
        }
    }

    void FWheelTracks::InjectAssets(std::vector<std::shared_ptr<Assets::Node>>& nodes,
                                   std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials)
    {
        const uint32_t model = static_cast<uint32_t>(models.size());
        models.push_back(BuildRidgeModel());
        const auto makeMaterial = [&](EProfile profile, glm::vec3 color, float roughness, float ior)
        {
            Assets::FSurfaceStyle style{};
            style.ior = ior;
            materials_[static_cast<size_t>(profile)] = Assets::SceneBuilder::AddSurfaceMaterial(materials, color, roughness, 0.0f, -1, style);
        };
        makeMaterial(EProfile::ShallowSnow, {0.78f, 0.81f, 0.86f}, 0.88f, 1.31f);
        makeMaterial(EProfile::DeepSnow, {0.87f, 0.90f, 0.95f}, 0.89f, 1.31f);
        makeMaterial(EProfile::Mud, {0.28f, 0.19f, 0.12f}, 0.53f, 1.45f);
        for (size_t i = 0; i < ridgePoolSize; ++i)
        {
            const auto node = Assets::SceneBuilder::CreateRenderNode(fmt::format("nw_wheel_ridge_{}", i),
                glm::vec3(0.0f), glm::vec3(1.0f), static_cast<uint32_t>(nodes.size()), model,
                materials_[static_cast<size_t>(EProfile::ShallowSnow)], false, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), false);
            node->GetComponent<Runtime::RenderComponent>()->SetReceiveGI(false);
            nodes.push_back(node);
        }
    }

    void FWheelTracks::Bind(Assets::Scene& scene, const std::vector<Runtime::TerrainComponent*>& terrains)
    {
        atlas_ = &scene.EditGroundMarks();
        atlas_->Clear();
        for (const auto& node : scene.Nodes())
        {
            if (node && node->GetName().starts_with("nw_wheel_ridge_"))
            {
                instances_.push_back({node});
            }
        }
        uint32_t layer = 0;
        for (auto* terrain : terrains)
        {
            auto* owner = terrain->GetOwner();
            if (!owner || layer == Assets::NODE_PROXY_GROUND_MARK_LAYER_MASK)
            {
                continue;
            }
            bool mud = false;
            for (const Assets::Node* ancestor = owner; ancestor && !mud; ancestor = ancestor->GetParent())
            {
                const auto metadata = Assets::Scad::ParseScadMetadata(ancestor->GetMetadata());
                mud = Assets::Scad::MetadataString(metadata, "track_surface", "") == "mud";
            }
            if (!mud && terrain->GetGridData()->palette != "polar")
            {
                continue;
            }
            const FReceiver receiver{terrain, ++layer, mud};
            const auto registerNode = [&](Assets::Node& node, bool collision)
            {
                if (auto* render = node.GetComponent<Runtime::RenderComponent>())
                {
                    render->SetGroundMarkLayer(receiver.Layer);
                }
                if (collision)
                {
                    const NextBodyID id = scene.FindNodePhysicsBody(node);
                    if (!id.IsInvalid())
                    {
                        receivers_.emplace(id.Value(), receiver);
                    }
                }
            };
            registerNode(*owner, true);
            for (const auto& child : owner->Children())
            {
                if (child->GetName() == owner->GetName() + "__render")
                {
                    registerNode(*child, true);
                }
                else if (child->GetName() == owner->GetName() + "__decals")
                {
                    registerNode(*child, false);
                }
            }
        }
    }

    void FWheelTracks::Clear()
    {
        if (atlas_)
        {
            atlas_->Clear();
        }
        atlas_ = nullptr;
        receivers_.clear();
        history_.fill({});
        vehicleId_ = invalidNextVehicleId;
        pass_ = 0;
        passDistance_ = 0.0f;
        ridges_.clear();
        instances_.clear();
        nextRidge_ = 1;
        strokeCount_ = 0;
        reusedStrokeCount_ = 0;
        cutRidgeCount_ = 0;
        visibleRidges_ = 0;
    }

    FWheelTracks::EProfile FWheelTracks::SurfaceAt(const FReceiver& receiver, glm::vec2 position)
    {
        const auto& terrain = *receiver.Terrain;
        if (!terrain.ContainsWorld(position.x, position.y))
        {
            return EProfile::Off;
        }
        const uint8_t flags = terrain.SurfaceFlags(position.x, position.y);
        const auto biome = static_cast<Runtime::ETerrainBiome>(terrain.BiomeId(position.x, position.y));
        if (FSurfaceQuery::SampleTerrain(terrain, position.x, position.y) == ESurfaceType::Mud) return EProfile::Mud;
        if ((flags & Runtime::TerrainComponent::kFlagWater) != 0 || biome == Runtime::ETerrainBiome::Bed)
        {
            return EProfile::Off;
        }
        if (receiver.Mud)
        {
            return EProfile::Mud;
        }
        // Roads crossing a snow-covered pad stay packed. Only the wheel marks
        // use the loose surface layer, leaving vehicle traction unchanged.
        if ((flags & Runtime::TerrainComponent::kFlagRoad) != 0 || biome == Runtime::ETerrainBiome::Road)
        {
            return EProfile::PackedSnow;
        }
        if ((flags & Runtime::TerrainComponent::kFlagLooseSnow) != 0)
        {
            return EProfile::ShallowSnow;
        }
        if ((flags & Runtime::TerrainComponent::kFlagPad) != 0 || biome == Runtime::ETerrainBiome::Pad)
        {
            return EProfile::PackedSnow;
        }
        if (biome == Runtime::ETerrainBiome::GrassDark)
        {
            return EProfile::DeepSnow;
        }
        if (biome == Runtime::ETerrainBiome::Grass || biome == Runtime::ETerrainBiome::Snow)
        {
            return EProfile::ShallowSnow;
        }
        return EProfile::Off;
    }

    void FWheelTracks::Record(const FTransporterVehicle& vehicle, float wheelWidth, float wheelRadius)
    {
        if (!atlas_ || !vehicle.IsActive())
        {
            vehicleId_ = invalidNextVehicleId;
            return;
        }
        const glm::vec2 bodyPosition = TrackXZ(vehicle.BodyPosition());
        const float bodyTravel = glm::distance(bodyPosition, lastBodyPosition_);
        if (vehicleId_ != vehicle.VehicleId() || poseRevision_ != vehicle.PoseRevision() || bodyTravel > 4.0f)
        {
            history_.fill({});
            vehicleId_ = vehicle.VehicleId();
            poseRevision_ = vehicle.PoseRevision();
            ++pass_;
            passDistance_ = 0.0f;
        }
        else
        {
            passDistance_ += bodyTravel;
        }
        lastBodyPosition_ = bodyPosition;
        const glm::vec2 forward = TrackXZ(vehicle.BodyRotation() * glm::vec3(1.0f, 0.0f, 0.0f));
        if (glm::dot(forward, forward) > 1e-4f)
        {
            vehicleAxis_ = glm::normalize(forward);
        }
        wheelWidth = wheelWidth > 0.1f ? std::min(wheelWidth, 1.40f) : 0.58f;
        wheelRadius = wheelRadius > 0.2f ? wheelRadius : 0.85f;
        const auto& telemetry = vehicle.Telemetry();
        for (size_t i = 0; i < history_.size(); ++i)
        {
            auto& history = history_[i];
            if (i >= telemetry.wheelGround.size())
            {
                history = {};
                continue;
            }
            const FNextWheelContact& contact = telemetry.wheelGround[i];
            const auto found = receivers_.find(contact.Body.Value());
            if (contact.Body.IsInvalid() || found == receivers_.end() || contact.Normal.y < 0.50f)
            {
                history = {};
                continue;
            }
            const FReceiver& receiver = found->second;
            const glm::vec2 now = TrackXZ(contact.Position);
            const EProfile profile = SurfaceAt(receiver, now);
            if (profile == EProfile::Off)
            {
                history = {};
                continue;
            }

            const float jump = glm::distance(now, history.Last);
            if (history.Layer != receiver.Layer || history.Profile != profile || jump > 4.0f)
            {
                history = {now, now, receiver.Layer, profile};
                continue;
            }
            history.Last = now;
            const float slip = vehicle.WheelSlips()[i];
            const float slipStrength = std::clamp(slip, 0.0f, 1.0f);
            const float rut = vehicle.WheelRuts()[i];
            const float strength = (profile == EProfile::PackedSnow ? 0.57f : 0.78f) + 0.07f * slipStrength + 0.15f * rut;
            const auto kind = profile == EProfile::Mud ? Assets::FGroundMarkAtlas::EKind::Mud : Assets::FGroundMarkAtlas::EKind::Snow;
            const float width = wheelWidth * (1.f + 0.30f * rut) * (profile == EProfile::DeepSnow ? 1.60f :
                                               profile == EProfile::ShallowSnow ? 1.35f : 1.0f);
            const float length = glm::distance(now, history.Anchor);
            if (length < ridgeSpacing)
            {
                if (jump < 0.04f && slip > 0.55f && i < telemetry.wheelAngularVelocity.size() &&
                    std::abs(telemetry.wheelAngularVelocity[i]) * wheelRadius > 0.6f)
                {
                    atlas_->Stamp(receiver.Layer, now, now, width * 1.12f, std::min(strength + 0.12f, 1.0f), kind);
                }
                continue;
            }
            const int segments = std::max(1, static_cast<int>(std::ceil(length / 0.54f)));
            const glm::vec2 step = (now - history.Anchor) / static_cast<float>(segments);
            const glm::vec2 lead = glm::normalize(step) * (width * 0.45f);
            for (int j = 0; j < segments; ++j)
            {
                const glm::vec2 start = history.Anchor + step * static_cast<float>(j);
                const glm::vec2 end = start + step;
                const glm::vec2 middle = (start + end) * 0.5f;
                if (SurfaceAt(receiver, middle) == profile)
                {
                    // A probe beyond the last imprint's rounded end distinguishes already rolled
                    // snow from a wheel simply continuing to lay its own fresh track.
                    const bool reusesRut = atlas_->Sample(receiver.Layer, middle) > 0.55f &&
                        atlas_->Sample(receiver.Layer, end + lead) > 0.55f;
                    CutCrossingRidges(receiver.Layer, start, end, width);
                    atlas_->Stamp(receiver.Layer, start, end, width, strength, kind);
                    if (reusesRut)
                    {
                        ++reusedStrokeCount_;
                    }
                    else
                    {
                        AddRidges(receiver, profile, start, end, width);
                    }
                    ++strokeCount_;
                }
            }
            history.Anchor = now;
        }
    }

    void FWheelTracks::CutCrossingRidges(uint32_t layer, glm::vec2 from, glm::vec2 to, float width)
    {
        const glm::vec2 stroke = to - from;
        const float strokeLength = glm::length(stroke);
        const glm::vec2 direction = stroke / strokeLength;
        const float radius = width * 0.5f;
        // A ridge stays indexed in its original tile when a straight extension grows its ends.
        const float reach = radius + maxRidgeLength + ridgeOverlap;
        const glm::ivec2 min = RidgeTileAt(glm::min(from, to) - reach);
        const glm::ivec2 max = RidgeTileAt(glm::max(from, to) + reach);
        for (int z = min.y; z <= max.y; ++z)
        {
            for (int x = min.x; x <= max.x; ++x)
            {
                const auto tile = ridges_.find(RidgeTileKey({x, z}));
                if (tile == ridges_.end())
                {
                    continue;
                }
                for (auto& ridge : tile->second)
                {
                    // Tire contact points wobble over facet edges and can momentarily point across
                    // a ridge while the actual truck is following it. The hull axis is unsigned
                    // so retracing the same line in reverse remains a parallel pass.
                    if (ridge.Layer != layer || std::abs(glm::dot(vehicleAxis_, ridge.VehicleAxis)) >= parallelRidgeCosine ||
                        (ridge.Pass == pass_ && passDistance_ - ridge.LastWriteDistance < axleClearance))
                    {
                        continue;
                    }
                    const glm::vec2 start = TrackXZ(ridge.From);
                    const glm::vec2 segment = TrackXZ(ridge.To) - start;
                    const float ridgeLength = glm::length(segment);
                    if (std::abs(glm::dot(direction, segment / ridgeLength)) >= parallelRidgeCosine)
                    {
                        continue;
                    }
                    const size_t sections = ridge.CutSections != 0 ? ridge.CutSections : std::clamp<size_t>(
                        static_cast<size_t>(std::ceil(ridgeLength / 0.43f)), 1, FRidge::maxSections);
                    for (size_t i = 0; i < sections; ++i)
                    {
                        const glm::vec2 p = start + segment * ((static_cast<float>(i) + 0.5f) / sections);
                        const float along = glm::clamp(glm::dot(p - from, direction), 0.0f, strokeLength);
                        const float distance = glm::distance(p, from + direction * along);
                        const float wear = 1.0f - glm::smoothstep(radius * 0.65f, radius, distance);
                        if (wear <= 0.12f)
                        {
                            continue;
                        }
                        if (ridge.CutSections == 0)
                        {
                            ridge.CutSections = sections;
                            ++cutRidgeCount_;
                        }
                        ridge.Wear[i] = std::max(ridge.Wear[i], wear);
                    }
                }
            }
        }
    }

    void FWheelTracks::AddRidges(const FReceiver& receiver, EProfile profile, glm::vec2 from, glm::vec2 to, float width)
    {
        if (profile == EProfile::PackedSnow || atlas_->Sample(receiver.Layer, (from + to) * 0.5f) < 0.20f)
        {
            return;
        }
        const glm::vec2 tangent = glm::normalize(to - from);
        const glm::vec2 side(-tangent.y, tangent.x);
        const float ridgeWidth = profile == EProfile::DeepSnow ? 1.10f : profile == EProfile::Mud ? 0.24f : 0.75f;
        const float height = profile == EProfile::DeepSnow ? 0.50f : profile == EProfile::Mud ? 0.05f : 0.30f;
        const glm::vec2 offset = side * (width * 0.5f + ridgeWidth * 0.27f + 0.025f);
        const glm::vec2 stagger = tangent * 0.06f;
        AddRidge(receiver, profile, from + offset - stagger, to + offset - stagger, height, ridgeWidth);
        AddRidge(receiver, profile, to - offset + stagger, from - offset + stagger, height, ridgeWidth);
    }

    void FWheelTracks::AddRidge(const FReceiver& receiver, EProfile profile, glm::vec2 from, glm::vec2 to,
                                float height, float width)
    {
        const glm::vec2 center = (from + to) * 0.5f;
        if (SurfaceAt(receiver, center) != profile || atlas_->Sample(receiver.Layer, center) > 0.34f)
        {
            return;
        }
        const glm::vec2 direction = glm::normalize(to - from);
        const glm::ivec2 cell = RidgeTileAt(center);
        FRidge* extension = nullptr;
        bool extendFront = false;
        for (int z = -1; z <= 1; ++z)
        {
            for (int x = -1; x <= 1; ++x)
            {
                const auto found = ridges_.find(RidgeTileKey(cell + glm::ivec2(x, z)));
                if (found == ridges_.end())
                {
                    continue;
                }
                for (FRidge& old : found->second)
                {
                    if (old.Layer != receiver.Layer || old.Profile != profile)
                    {
                        continue;
                    }
                    const glm::vec2 a = TrackXZ(old.From);
                    const glm::vec2 b = TrackXZ(old.To);
                    const float length = glm::distance(a, b);
                    const glm::vec2 oldDirection = (b - a) / length;
                    const float alignment = glm::dot(direction, oldDirection);
                    const bool followsTrack = std::abs(glm::dot(vehicleAxis_, old.VehicleAxis)) >= parallelRidgeCosine;
                    const float along = glm::dot(center - a, oldDirection);
                    const float lateral = glm::length(center - a - oldDirection * along);
                    if (followsTrack && along >= -0.06f && along <= length + 0.06f &&
                        lateral < 0.48f * std::max(width, old.Width))
                    {
                        return;
                    }
                    if (!extension && old.CutSections == 0 && alignment > 0.998f)
                    {
                        const bool joinsFront = glm::distance(to, a) < 0.07f;
                        const bool joinsBack = glm::distance(from, b) < 0.07f;
                        if ((joinsFront && glm::distance(from, b) <= maxRidgeLength) ||
                            (joinsBack && glm::distance(a, to) <= maxRidgeLength))
                        {
                            extension = &old;
                            extendFront = joinsFront;
                        }
                    }
                }
            }
        }
        const auto& terrain = *receiver.Terrain;
        if (!terrain.ContainsWorld(from.x, from.y) || !terrain.ContainsWorld(to.x, to.y))
        {
            return;
        }
        const float y0 = terrain.SampleHeight(from.x, from.y);
        const float y1 = terrain.SampleHeight(to.x, to.y);
        const float mid = terrain.SampleHeight(center.x, center.y);
        // A rigid piece spans its two anchors. Sink its skirts so mild facet changes are hidden.
        if (std::abs((y0 + y1) * 0.5f - mid) > 0.045f)
        {
            return;
        }
        const glm::vec3 normal = terrain.SampleNormal(center.x, center.y);
        if (extension && glm::dot(normal, extension->Normal) > 0.998f)
        {
            const glm::vec3 start = extendFront ? glm::vec3(from.x, y0, from.y) : extension->From;
            const glm::vec3 end = extendFront ? extension->To : glm::vec3(to.x, y1, to.y);
            const glm::vec3 midPoint = (start + end) * 0.5f;
            if (std::abs(midPoint.y - terrain.SampleHeight(midPoint.x, midPoint.z)) < 0.035f)
            {
                extension->From = start;
                extension->To = end;
                extension->Pass = pass_;
                extension->LastWriteDistance = passDistance_;
                return;
            }
        }
        const uint64_t key = RidgeTileKey(cell);
        auto tile = ridges_.find(key);
        if (tile == ridges_.end())
        {
            if (ridges_.size() == maxRidgeTiles)
            {
                return;
            }
            tile = ridges_.try_emplace(key).first;
        }
        if (tile->second.size() == maxRidgesPerTile)
        {
            return;
        }
        tile->second.push_back({{from.x, y0, from.y}, {to.x, y1, to.y}, normal, height, width, vehicleAxis_, receiver.Layer,
                                profile, nextRidge_++, pass_, passDistance_});
    }

    void FWheelTracks::Place(FInstance& instance, const FRidge& ridge, float height) const
    {
        const glm::vec3 segment = ridge.To - ridge.From;
        const glm::vec3 x = glm::normalize(segment);
        const glm::vec3 z = glm::normalize(glm::cross(x, ridge.Normal));
        const glm::vec3 y = glm::cross(z, x);
        const glm::quat orientation = glm::quat_cast(glm::mat3(x, y, z));
        instance.Node->SetTransform((ridge.From + ridge.To) * 0.5f - y * 0.007f, orientation,
            {glm::length(segment) + ridgeOverlap, height, ridge.Width});
        // Snow grows in place. Reusing, extending or squashing its mesh must not create a travel
        // vector for the old surface during the scene's next velocity pass.
        instance.Node->TickVelocity();
        auto* render = instance.Node->GetComponent<Runtime::RenderComponent>();
        if (instance.Profile != ridge.Profile)
        {
            auto slots = render->GetMaterials();
            slots[0] = materials_[static_cast<size_t>(ridge.Profile)];
            render->SetMaterials(slots);
            instance.Profile = ridge.Profile;
        }
        render->SetVisible(true);
        instance.Ridge = ridge.Id;
        instance.Height = height;
        instance.From = ridge.From;
        instance.To = ridge.To;
    }

    void FWheelTracks::UpdateVisuals(glm::vec3 cameraPosition, bool showGeometry)
    {
        if (!showGeometry || !atlas_ || ridges_.empty())
        {
            if (visibleRidges_ != 0)
            {
                for (auto& instance : instances_)
                {
                    if (instance.Ridge != 0)
                    {
                        instance.Node->GetComponent<Runtime::RenderComponent>()->SetVisible(false);
                        instance.Ridge = 0;
                    }
                }
                visibleRidges_ = 0;
            }
            return;
        }
        struct FCandidate
        {
            FRidge Ridge;
            float DistanceSquared;
            float Wear;
        };
        std::vector<FCandidate> candidates;
        const glm::ivec2 min = RidgeTileAt(TrackXZ(cameraPosition) - ridgeDistance);
        const glm::ivec2 max = RidgeTileAt(TrackXZ(cameraPosition) + ridgeDistance);
        for (int z = min.y; z <= max.y; ++z)
        {
            for (int x = min.x; x <= max.x; ++x)
            {
                const auto found = ridges_.find(RidgeTileKey({x, z}));
                if (found == ridges_.end())
                {
                    continue;
                }
                for (const FRidge& ridge : found->second)
                {
                    const glm::vec3 offset = (ridge.From + ridge.To) * 0.5f - cameraPosition;
                    const float distanceSquared = glm::dot(offset, offset);
                    if (distanceSquared < ridgeDistance * ridgeDistance)
                    {
                        FRidge drawable = ridge;
                        drawable.Id = ridge.Id * (FRidge::maxSections + 1);
                        if (ridge.CutSections <= 1)
                        {
                            candidates.push_back({drawable, distanceSquared, ridge.Wear[0]});
                            continue;
                        }
                        // Use the same section boundaries and IDs after the first actual crossing.
                        for (size_t i = 0; i < ridge.CutSections; ++i)
                        {
                            drawable.From = glm::mix(ridge.From, ridge.To, static_cast<float>(i) / ridge.CutSections);
                            drawable.To = glm::mix(ridge.From, ridge.To, static_cast<float>(i + 1) / ridge.CutSections);
                            drawable.Id = ridge.Id * (FRidge::maxSections + 1) + i + 1;
                            const glm::vec3 delta = (drawable.From + drawable.To) * 0.5f - cameraPosition;
                            candidates.push_back({drawable, glm::dot(delta, delta), ridge.Wear[i]});
                        }
                    }
                }
            }
        }
        const auto closer = [](const FCandidate& a, const FCandidate& b)
        {
            return a.DistanceSquared == b.DistanceSquared ? a.Ridge.Id < b.Ridge.Id : a.DistanceSquared < b.DistanceSquared;
        };
        const size_t candidateLimit = std::min(candidates.size(), instances_.size() * 2);
        std::partial_sort(candidates.begin(), candidates.begin() + candidateLimit, candidates.end(), closer);
        struct FPlacement
        {
            const FRidge* Ridge;
            float Height;
        };
        std::unordered_map<uint64_t, FPlacement> wanted;
        wanted.reserve(instances_.size());
        for (size_t i = 0; i < candidateLimit && wanted.size() < instances_.size(); ++i)
        {
            const auto& [piece, distanceSquared, wear] = candidates[i];
            const FRidge* ridge = &piece;
            const float fade = 1.0f - glm::smoothstep(ridgeFadeStart, ridgeDistance, std::sqrt(distanceSquared));
            const float height = ridge->Height * fade * (1.0f - wear);
            if (height > 0.012f)
            {
                wanted.emplace(ridge->Id, FPlacement{ridge, height});
            }
        }
        visibleRidges_ = wanted.size();

        // Keep existing proxy identities stable as the camera moves. Recycle only slots that lost
        // their ridge so nearby snow keeps correct motion vectors through temporal reconstruction.
        for (auto& instance : instances_)
        {
            const auto keep = wanted.find(instance.Ridge);
            if (keep != wanted.end())
            {
                const auto& placement = keep->second;
                if (std::abs(instance.Height - placement.Height) > 0.002f ||
                    instance.From != placement.Ridge->From || instance.To != placement.Ridge->To)
                {
                    Place(instance, *placement.Ridge, placement.Height);
                }
                wanted.erase(keep);
            }
            else if (instance.Ridge != 0)
            {
                instance.Node->GetComponent<Runtime::RenderComponent>()->SetVisible(false);
                instance.Ridge = 0;
            }
        }
        size_t slot = 0;
        for (size_t i = 0; i < candidateLimit && !wanted.empty(); ++i)
        {
            const FRidge* ridge = &candidates[i].Ridge;
            if (const auto add = wanted.find(ridge->Id); add != wanted.end())
            {
                while (instances_[slot].Ridge != 0)
                {
                    ++slot;
                }
                Place(instances_[slot++], *ridge, add->second.Height);
                wanted.erase(add);
            }
        }
    }
}
