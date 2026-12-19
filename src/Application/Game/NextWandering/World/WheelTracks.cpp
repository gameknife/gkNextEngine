#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/WheelTracks.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Components/TerrainBiome.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Scene/SceneBuilder.hpp"
#include "Modules/ScadLoader/FScadShared.h"

#include <limits>

namespace NextWandering
{
    namespace
    {
        constexpr size_t maxRidges = 60000;
        constexpr size_t maxRidgesPerTile = 140;
        constexpr size_t maxRidgeTiles = 8192;
        constexpr float ridgeTileSize = 4.0f;
        constexpr float ridgeFadeStart = 72.0f;
        constexpr float ridgeDistance = 112.0f;
        constexpr float ridgeSpacing = 0.32f;
        // Each piece reaches this far past both of its ends: a tapered tip, or the overlap that
        // carries an open joint into the next piece across a slight bend.
        constexpr float ridgeOverlap = 0.30f;
        constexpr float maxRidgeLength = 1.55f;
        // How far two pieces overlap across an open joint. Place pads every piece by half of
        // ridgeOverlap past each end; open ends are pulled back so only this much is shared. The
        // lumpy meshes hold their joint section flat over their outer 15%, which this stays within
        // for any piece length.
        constexpr float jointOverlap = 0.04f;
        // The free ends of a berm line rise out of the ground over a run that scales with the
        // berm's height, not with the length of the piece that happens to end there.
        constexpr float rampPerHeight = 5.0f;
        constexpr float rampMin = 0.8f;
        constexpr float rampMax = 2.6f;
        // How far a ramp's full-height end tucks into the piece it continues.
        constexpr float rampSeat = 0.05f;
        // A ramp shorter than this is not worth drawing; the end keeps the piece's short tip.
        constexpr float rampShortest = 0.4f;
        // A ramp stops short of other berms on the ground ahead of it, keeping this much clear.
        constexpr float rampClearance = 0.12f;
        // Shape kinds: 0..3 are pieces (bit 0 = open at From, bit 1 = open at To), 4 and 5 ramps
        // rising towards To and towards From. Each kind comes in bermNoiseVariants lumpy copies.
        constexpr uint8_t rampAtFrom = 4;
        constexpr uint8_t rampAtTo = 5;
        constexpr size_t bermShapeKinds = 6;
        // A joint between two pieces sits at one of these levels (height and width scale), shared
        // by both pieces, so a berm line rises and falls through its joints instead of pinching
        // back to one section at every one of them.
        constexpr std::array bermLevelHeight{0.80f, 1.0f, 1.2f};
        constexpr std::array bermLevelWidth{0.88f, 1.0f, 1.12f};

        // Deterministic noise for the lumpy copies of each shape.
        float BermHash(uint32_t seed, uint32_t a, uint32_t b = 0)
        {
            uint32_t h = seed * 0x9E3779B1u ^ (a + 0x7F4A7C15u) * 0x85EBCA77u ^ (b + 0x165667B1u) * 0xC2B2AE3Du;
            h ^= h >> 15;
            h *= 0x2C1B3C6Du;
            h ^= h >> 12;
            h *= 0x297A2D39u;
            h ^= h >> 15;
            return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0xFFFFFF) * 2.0f - 1.0f;
        }

        // Smooth 1D value noise in [-1, 1] along a berm, one feature per unit of u.
        float BermNoise(uint32_t seed, uint32_t channel, float u)
        {
            const float cell = std::floor(u);
            const auto i = static_cast<uint32_t>(static_cast<int32_t>(cell) + 1024);
            const float t = glm::smoothstep(0.0f, 1.0f, u - cell);
            return glm::mix(BermHash(seed, channel * 4099u + i), BermHash(seed, channel * 4099u + i + 1), t);
        }
        void SmoothNormals(std::vector<Assets::Vertex>& vertices, const std::vector<uint32_t>& indices)
        {
            for (size_t i = 0; i < indices.size(); i += 3)
            {
                auto& a = vertices[indices[i]];
                auto& b = vertices[indices[i + 1]];
                auto& c = vertices[indices[i + 2]];
                const auto normal = glm::cross(b.Position - a.Position, c.Position - a.Position);
                a.Normal += normal;
                b.Normal += normal;
                c.Normal += normal;
            }
            for (auto& v : vertices)
                v.Normal = glm::normalize(v.Normal);
        }

        // Wheel-local coordinates: XY in tyre radii, Z in full tyre widths. Both edges
        // tuck inside the rubber, even where the shoulder curves away from the sidewall.
        Assets::Model BuildTyreSnow()
        {
            constexpr uint32_t segments = 72;
            constexpr std::array radii{0.69f, 0.76f, 0.82f, 0.88f, 0.91f};
            constexpr std::array depths{0.42f, 0.52f, 0.55f, 0.50f, 0.34f};
            constexpr uint32_t columns = radii.size();
            std::vector<Assets::Vertex> vertices;
            std::vector<uint32_t> indices;
            for (uint32_t i = 0; i < segments; ++i)
            {
                const float angle = glm::two_pi<float>() * i / segments;
                const glm::vec3 radial(std::cos(angle), std::sin(angle), 0.f);
                // Recess patches into the rubber so even a full load breaks up around the rim.
                const float thickness = 0.045f * BermHash(17, i) - 0.11f * std::max(0.f, BermNoise(11, 2, i * 0.26f));
                for (uint32_t j = 0; j < columns; ++j)
                {
                    auto& v = vertices.emplace_back(Assets::Vertex{});
                    v.Position = radial * radii[j];
                    v.Position.z = depths[j] + thickness + 0.015f * BermHash(29, i, j);
                    v.Tangent = {-radial.y, radial.x, 0.f, 1.f};
                    v.TexCoord = {radial.x * radii[j], radial.y * radii[j]};
                    if (j + 1 < columns)
                    {
                        const uint32_t a = i * columns + j;
                        const uint32_t b = ((i + 1) % segments) * columns + j;
                        indices.insert(indices.end(), {a, a + 1, b, b, a + 1, b + 1});
                    }
                }
            }
            SmoothNormals(vertices, indices);
            return Assets::Model::CreateFromGeometry("nw_tyre_crust", std::move(vertices), std::move(indices), true);
        }

        // A new piece continues its chain when it starts this close to the chain's open joint.
        constexpr float jointSnap = 0.22f;
        // Two chains of the same berm line meet where a wheel catches up with the track the axle
        // ahead started: a chain end reaches this far along the line for the other chain's free end,
        // snapping onto it when within jointSnap and laying a short bridging piece beyond that.
        constexpr float joinReach = 1.40f;
        constexpr float joinLateral = 0.20f;
        constexpr float joinOverlap = 0.35f;
        constexpr float joinCosine = 0.97f;
        // Adjacent axles and reverse passes can drift sideways within the same wheel path.
        constexpr float parallelRidgeCosine = 0.86f;
        constexpr float axleClearance = 9.0f; // 7.6 m axle span plus the tire footprint and ridge ends

        glm::vec2 TrackXZ(glm::vec3 p) { return {p.x, p.z}; }

        uint64_t RidgeTileKey(glm::ivec2 tile)
        {
            return (static_cast<uint64_t>(static_cast<uint32_t>(tile.x)) << 32) | static_cast<uint32_t>(tile.y);
        }

        glm::ivec2 RidgeTileAt(glm::vec2 p) { return glm::ivec2(glm::floor(p / ridgeTileSize)); }

        // Section 0 is a whole piece, section i + 1 the i-th of up to four slices (FRidge::maxSections).
        uint64_t DrawableId(uint64_t ridgeId, size_t section) { return ridgeId * (4 + 1) + section; }
        // The ramp at one end of a drawable, in its own id space.
        uint64_t RampId(uint64_t drawableId, bool atTo) { return (1ull << 63) | (drawableId << 1) | (atTo ? 1u : 0u); }

        // Shared cross-section of pieces and ramps: z across with -z facing the rut, and the height
        // of each column as a fraction of the crest (negative = skirt buried below the ground line).
        constexpr std::array ridgeAcross{-0.5f, -0.40f, -0.30f, -0.20f, -0.10f, 0.0f, 0.10f, 0.20f, 0.30f, 0.40f, 0.5f};
        constexpr std::array ridgeProfile{-0.36f, 0.06f, 0.46f, 0.82f, 0.98f, 1.0f, 0.91f, 0.70f, 0.42f, 0.13f, -0.36f};

        // Lays a grid of rows across the shared section, caps the given rows, smooths the normals.
        // crest(row) scales the section's height, narrow(row) its width. A non-zero seed makes the
        // berm lumpy: its crest, width and line wander, and its upper facets are jittered. The
        // wander fades out towards both ends, so a piece still meets its neighbour, or its ramp,
        // on the plain section.
        template <size_t Rows, typename FCrest, typename FNarrow>
        Assets::Model BuildBermModel(const std::string& name, const std::array<float, Rows>& along, FCrest crest,
                                     FNarrow narrow, bool capFirst, bool capLast, uint32_t seed, size_t levelFrom, size_t levelTo)
        {
            constexpr uint32_t columns = static_cast<uint32_t>(ridgeAcross.size());
            // Features per unit length of the mesh (a piece is about 1.2 m, a ramp about 1.4 m).
            constexpr float frequency = 2.3f;
            // Pieces overlap their neighbours across the outer 15% (the padding Place adds); the
            // berm stays plain there, or a dip beside a neighbour's end would show its cap.
            const auto wanderAt = [&](size_t row)
            { return seed == 0 ? 0.0f : glm::smoothstep(0.15f, 0.3f, 0.5f - std::abs(along[row])); };
            // amount 0 lays the plain berm, 1 the lumpy one; both share the topology.
            const auto lay = [&](float amount, std::vector<Assets::Vertex>& vertices, std::vector<uint32_t>& indices)
            {
                for (size_t row = 0; row < Rows; ++row)
                {
                    const float u = (along[row] + 0.5f) * frequency + 0.37f * static_cast<float>(seed);
                    const float wander = amount * wanderAt(row);
                    // From one joint's level to the other's, held flat across both overlaps.
                    const float blend = glm::smoothstep(0.15f, 0.85f, along[row] + 0.5f);
                    const float levelHeight = glm::mix(bermLevelHeight[levelFrom], bermLevelHeight[levelTo], blend);
                    const float levelWidth = glm::mix(bermLevelWidth[levelFrom], bermLevelWidth[levelTo], blend);
                    const float height = crest(row) * levelHeight * (1.0f + 0.30f * wander * BermNoise(seed, 0, u));
                    const float width = narrow(row) * levelWidth * (1.0f + 0.22f * wander * BermNoise(seed, 1, u));
                    const float shift = 0.14f * wander * BermNoise(seed, 2, u * 0.8f);
                    for (size_t col = 0; col < columns; ++col)
                    {
                        const bool upper = ridgeProfile[col] > 0;
                        const float jitter = upper ? 1.0f + 0.10f * wander * BermHash(seed, static_cast<uint32_t>(row), static_cast<uint32_t>(col)) : 1.0f;
                        auto& v = vertices.emplace_back(Assets::Vertex{});
                        v.Position = {along[row], ridgeProfile[col] * (upper ? height * jitter : 1.0f), ridgeAcross[col] * width + shift};
                        v.Tangent = {1.0f, 0.0f, 0.0f, 1.0f};
                        v.TexCoord = {along[row] + 0.5f, ridgeAcross[col] + 0.5f};
                    }
                }
                for (uint32_t row = 0; row + 1 < Rows; ++row)
                {
                    for (uint32_t col = 0; col + 1 < columns; ++col)
                    {
                        const uint32_t a = row * columns + col;
                        const uint32_t b = a + columns;
                        indices.insert(indices.end(), {a, a + 1, b, b, a + 1, b + 1});
                    }
                }
                // Caps over open ends, on their own vertices so the side normals stay smooth.
                const auto addCap = [&](size_t row, bool facesTo)
                {
                    const auto base = static_cast<uint32_t>(vertices.size());
                    auto& center = vertices.emplace_back(Assets::Vertex{});
                    center.Position = {along[row], 0.30f, 0.0f};
                    for (size_t col = 0; col < columns; ++col)
                    {
                        auto& v = vertices.emplace_back(vertices[row * columns + col]);
                        v.Normal = glm::vec3(0.0f);
                    }
                    for (uint32_t col = 0; col < columns; ++col)
                    {
                        const uint32_t p = base + 1 + col;
                        const uint32_t q = base + 1 + (col + 1) % columns;
                        if (facesTo)
                        {
                            indices.insert(indices.end(), {base, p, q});
                        }
                        else
                        {
                            indices.insert(indices.end(), {base, q, p});
                        }
                    }
                };
                if (capFirst)
                {
                    addCap(0, false);
                }
                if (capLast)
                {
                    addCap(Rows - 1, true);
                }
                SmoothNormals(vertices, indices);
            };
            std::vector<Assets::Vertex> vertices;
            std::vector<uint32_t> indices;
            lay(1.0f, vertices, indices);
            // Where a piece overlaps its neighbour the two surfaces coincide; shading them with the
            // plain berm's normals there keeps the lumps from showing a seam at every joint.
            std::vector<Assets::Vertex> plain;
            std::vector<uint32_t> plainIndices;
            lay(0.0f, plain, plainIndices);
            for (size_t i = 0; i < Rows * columns; ++i)
            {
                vertices[i].Normal = glm::normalize(glm::mix(plain[i].Normal, vertices[i].Normal, wanderAt(i / columns)));
            }
            return Assets::Model::CreateFromGeometry(name, std::move(vertices), std::move(indices), true);
        }

        // A berm piece in local space: x along the rut (-0.5 = From, +0.5 = To), y up, z across with
        // -z facing the rut. Rounded crest, steep inner wall, long outer slope, and skirts buried
        // below the ground line so facets under a rigid piece stay hidden. A closed end narrows and
        // sinks into a rounded tip; an open end keeps the whole section, capped, so the next piece in
        // the chain carries it on without a notch.
        Assets::Model BuildRidgeModel(bool openFrom, bool openTo, uint32_t seed, size_t levelFrom, size_t levelTo)
        {
            constexpr std::array along{-0.5f, -0.47f, -0.43f, -0.39f, -0.35f, -0.2625f, -0.175f, -0.0875f, 0.0f,
                                       0.0875f, 0.175f, 0.2625f, 0.35f, 0.39f, 0.43f, 0.47f, 0.5f};
            constexpr std::array tip{0.0f, 0.34f, 0.70f, 0.92f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                                     1.0f, 1.0f, 1.0f, 1.0f, 0.92f, 0.70f, 0.34f, 0.0f};
            constexpr size_t middle = along.size() / 2;
            const auto crest = [&](size_t row)
            {
                const bool open = row < middle ? openFrom : row > middle ? openTo : true;
                return open ? 1.0f : tip[row];
            };
            return BuildBermModel(fmt::format("wheel_track_berm_{}{}_{}_{}{}", openFrom ? 'o' : 'c', openTo ? 'o' : 'c', seed, levelFrom, levelTo),
                                  along, crest, [&](size_t row) { return glm::mix(0.55f, 1.0f, crest(row)); }, openFrom, openTo, seed,
                                  levelFrom, levelTo);
        }

        // Where a berm line starts or stops: the section rises out of flat ground to full height
        // with no slope at either end, widening ahead of its height so it reads as snow building up
        // beside the tyre rather than a wall growing taller. Open, and capped, at the full end.
        Assets::Model BuildRampModel(bool risesTowardsTo, uint32_t seed, size_t level)
        {
            constexpr size_t rows = 15;
            std::array<float, rows> along{};
            std::array<float, rows> rise{};
            for (size_t row = 0; row < rows; ++row)
            {
                const float t = static_cast<float>(row) / static_cast<float>(rows - 1);
                along[row] = t - 0.5f;
                rise[row] = risesTowardsTo ? t : 1.0f - t;
            }
            return BuildBermModel(fmt::format("wheel_track_berm_{}_{}_{}", risesTowardsTo ? "rise" : "fall", seed, level), along,
                                  [&](size_t row) { return glm::smoothstep(0.0f, 1.0f, rise[row]); },
                                  [&](size_t row) { return glm::mix(0.38f, 1.0f, glm::smoothstep(0.0f, 0.65f, rise[row])); },
                                  !risesTowardsTo, risesTowardsTo, seed, level, level);
        }
    }

    void FWheelTracks::InjectAssets(std::vector<std::shared_ptr<Assets::Node>>& nodes,
                                   std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials, size_t ridgePoolSize)
    {
        for (uint32_t noise = 0; noise < bermNoiseVariants; ++noise)
        {
            const uint32_t seed = noise + 1;
            for (size_t levelFrom = 0; levelFrom < bermLevels; ++levelFrom)
            {
                for (size_t levelTo = 0; levelTo < bermLevels; ++levelTo)
                {
                    for (uint8_t kind = 0; kind < bermShapeKinds; ++kind)
                    {
                        const size_t slot = BermModelSlot(noise, levelFrom, levelTo, kind);
                        if (kind >= rampAtFrom && levelFrom != levelTo)
                        {
                            // A ramp meets its piece at one joint; it only ever needs one level.
                            models_[slot] = models_[BermModelSlot(noise, levelFrom, levelFrom, kind)];
                            continue;
                        }
                        models_[slot] = static_cast<uint32_t>(models.size());
                        models.push_back(kind < rampAtFrom ? BuildRidgeModel((kind & 1u) != 0, (kind & 2u) != 0, seed, levelFrom, levelTo)
                                                           : BuildRampModel(kind == rampAtFrom, seed, levelFrom));
                    }
                }
            }
        }
        const auto makeMaterial = [&](EBermLook look, glm::vec3 color, float roughness, float ior)
        {
            Assets::FSurfaceStyle style{};
            style.ior = ior;
            materials_[static_cast<size_t>(look)] = Assets::SceneBuilder::AddSurfaceMaterial(materials, color, roughness, 0.0f, -1, style);
        };
        makeMaterial(EBermLook::ShallowSnow, {0.78f, 0.81f, 0.86f}, 0.88f, 1.31f);
        makeMaterial(EBermLook::DeepSnow, {0.87f, 0.90f, 0.95f}, 0.89f, 1.31f);
        makeMaterial(EBermLook::Mud, {0.24f, 0.165f, 0.105f}, 0.42f, 1.45f);
        materials_[static_cast<size_t>(EBermLook::None)] = materials_[static_cast<size_t>(EBermLook::ShallowSnow)];
        const auto crustModel = static_cast<uint32_t>(models.size());
        models.push_back(BuildTyreSnow());
        for (size_t i = 0; i < ridgePoolSize + 2 * history_.size(); ++i)
        {
            const bool crust = i >= ridgePoolSize && (i - ridgePoolSize) % 2 == 0;
            const auto node = Assets::SceneBuilder::CreateRenderNode(fmt::format("{}{}", i < ridgePoolSize ? "nw_wheel_ridge_" : "nw_tyre_snow_", i),
                glm::vec3(0.0f), glm::vec3(1.0f), static_cast<uint32_t>(nodes.size()), crust ? crustModel : models_[0],
                materials_[static_cast<size_t>(EBermLook::ShallowSnow)], false, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), false);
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
            else if (node && node->GetName().starts_with("nw_tyre_snow_"))
            {
                snowNodes_.push_back(node);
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
            receiverList_.push_back(receiver);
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
        receiverList_.clear();
        history_.fill({});
        vehicleId_ = invalidNextVehicleId;
        pass_ = 0;
        passDistance_ = 0.0f;
        ridges_.clear();
        ridgeTiles_.clear();
        instances_.clear();
        snowNodes_.clear();
        carriedSnow_.clear();
        snowLoad_ = 0.f;
        recorded_ = false;
        nextRidge_ = 1;
        footprintCount_ = 0;
        strokeCount_ = 0;
        reusedStrokeCount_ = 0;
        cutRidgeCount_ = 0;
        visibleRidges_ = 0;
        trailRidgeCount_ = 0;
        linkedRidgeCount_ = 0;
        trailCount_ = 0;
    }

    EGroundFinish FWheelTracks::FinishAt(const FReceiver& receiver, glm::vec2 position)
    {
        using Runtime::ETerrainBiome;
        const auto& terrain = *receiver.Terrain;
        if (!terrain.ContainsWorld(position.x, position.y))
        {
            return EGroundFinish::None;
        }
        const uint8_t flags = terrain.SurfaceFlags(position.x, position.y);
        const auto biome = static_cast<ETerrainBiome>(terrain.BiomeId(position.x, position.y));
        if (FSurfaceQuery::SampleTerrain(terrain, position.x, position.y) == ESurfaceType::Mud)
        {
            return EGroundFinish::Mud;
        }
        // Frozen channels: the visible surface is the ice sheet over the bed.
        if ((flags & Runtime::TerrainComponent::kFlagWater) != 0 || biome == ETerrainBiome::Bed)
        {
            return EGroundFinish::Ice;
        }
        if (receiver.Mud)
        {
            return EGroundFinish::Mud;
        }
        // Haul roads and yards are concrete slabs under a skin of frost; a road over a snow pad stays
        // a road. Loose snow over a pad keeps packed grip but shows a shallow-snow rut.
        if ((flags & Runtime::TerrainComponent::kFlagRoad) != 0 || biome == ETerrainBiome::Road)
        {
            return EGroundFinish::Concrete;
        }
        if ((flags & Runtime::TerrainComponent::kFlagLooseSnow) != 0)
        {
            return EGroundFinish::ShallowSnow;
        }
        if ((flags & Runtime::TerrainComponent::kFlagPad) != 0 || biome == ETerrainBiome::Pad)
        {
            return biome == ETerrainBiome::Pad ? EGroundFinish::Concrete : EGroundFinish::PackedSnow;
        }
        switch (biome)
        {
        case ETerrainBiome::GrassDark: return EGroundFinish::DeepSnow;
        case ETerrainBiome::Grass:
        case ETerrainBiome::Snow: return EGroundFinish::ShallowSnow;
        case ETerrainBiome::Sand: return EGroundFinish::Gravel;
        case ETerrainBiome::DryGrass:
        case ETerrainBiome::Rock:
        case ETerrainBiome::RockHigh: return EGroundFinish::Ice;
        default: return EGroundFinish::None;
        }
    }

    const FWheelTracks::FReceiver* FWheelTracks::ReceiverAt(glm::vec2 position) const
    {
        // Nested terrains overlap: the detailed inner tile sits on top of the sunken outer one.
        const FReceiver* best = nullptr;
        float bestHeight = -std::numeric_limits<float>::infinity();
        for (const FReceiver& receiver : receiverList_)
        {
            if (receiver.Terrain->ContainsWorld(position.x, position.y))
            {
                const float height = receiver.Terrain->SampleHeight(position.x, position.y);
                if (height > bestHeight)
                {
                    bestHeight = height;
                    best = &receiver;
                }
            }
        }
        return best;
    }

    EGroundFinish FWheelTracks::FinishUnder(const FNextWheelContact& contact, ESurfaceType physicsSurface) const
    {
        if (contact.Body.IsInvalid())
        {
            return EGroundFinish::None;
        }
        const auto found = receivers_.find(contact.Body.Value());
        if (found != receivers_.end())
        {
            const EGroundFinish finish = FinishAt(found->second, TrackXZ(contact.Position));
            if (finish == EGroundFinish::DeepSnow && physicsSurface != ESurfaceType::DeepSnow)
            {
                return EGroundFinish::ShallowSnow; // a firm trail packed through the drift
            }
            if (finish != EGroundFinish::None)
            {
                return finish;
            }
        }
        return FinishForSurface(physicsSurface);
    }

    EGroundFinish FWheelTracks::FinishAtWorld(glm::vec2 position, ESurfaceType fallback) const
    {
        if (const FReceiver* receiver = ReceiverAt(position))
        {
            const EGroundFinish finish = FinishAt(*receiver, position);
            if (finish != EGroundFinish::None)
            {
                return finish;
            }
        }
        return FinishForSurface(fallback);
    }

    void FWheelTracks::LayTrail(const FTrailPath& trail)
    {
        if (!atlas_ || trail.Points.size() < 2 || receiverList_.empty())
        {
            return;
        }
        ++pass_;
        passDistance_ = 0.0f;
        const float age = std::clamp(trail.Age, 0.0f, 1.0f);
        const float wheel = std::clamp(trail.Wheel, 0.2f, 1.4f);
        for (const float lane : {-0.5f * trail.Gauge, 0.5f * trail.Gauge})
        {
            FWheelHistory history{};
            glm::vec2 previous{0.0f};
            float remaining = 0.f;
            if (trail.Bogged)
            {
                for (size_t i = 1; i < trail.Points.size(); ++i)
                    remaining += glm::distance(trail.Points[i - 1], trail.Points[i]);
            }
            for (size_t i = 0; i < trail.Points.size(); ++i)
            {
                const glm::vec2 point = trail.Points[i] + FTrailLanes::Side(trail.Points, i) * lane;
                if (i == 0)
                {
                    previous = point;
                    continue;
                }
                if (trail.Bogged)
                    remaining -= glm::distance(trail.Points[i - 1], trail.Points[i]);
                const glm::vec2 travel = point - previous;
                const float length = glm::length(travel);
                if (length < 1e-3f)
                {
                    continue;
                }
                const glm::vec2 middle = (previous + point) * 0.5f;
                const FReceiver* receiver = ReceiverAt(middle);
                const EGroundFinish finish = receiver ? FinishAt(*receiver, middle) : EGroundFinish::None;
                const FGroundFinishFx& fx = GroundFinishFx(finish);
                if (!receiver || fx.MarkStrength <= 0.0f)
                {
                    history = {};
                    previous = point;
                    continue;
                }
                if (history.Layer != receiver->Layer || history.Finish != finish)
                {
                    history = {};
                    history.Layer = receiver->Layer;
                    history.Finish = finish;
                }
                vehicleAxis_ = travel / length;
                passDistance_ += length;
                // At a failed stop the axles dig two pockets, a wheelbase apart.
                // A through lane stays narrow and easy to distinguish from the dead ends.
                const bool deep = finish == EGroundFinish::DeepSnow;
                const float axle = std::min(remaining, std::abs(remaining - 4.8f));
                const float dig = trail.Bogged && (deep || finish == EGroundFinish::ShallowSnow)
                    ? 1.f - glm::smoothstep(0.25f, 1.45f, axle) : 0.f;
                const float width = wheel * fx.MarkWidth * (1.f - 0.12f * age + 0.55f * dig);
                const bool worn = deep && (trail.Firm || trail.Bogged);
                const auto mark = worn ? GroundFinishFx(EGroundFinish::ShallowSnow).Mark : fx.Mark;
                const float base = fx.MarkStrength * (1.f - 0.45f * age);
                const float strength = deep && trail.Bogged ? base * (0.63f + 0.68f * dig) : base + 0.22f * dig;
                atlas_->Stamp(receiver->Layer, previous, point, width, strength, mark);
                // Repeated attempts flatten old walls except for the piles left at the last stop.
                auto settled = fx;
                if (worn) settled.BermHeight *= trail.Firm ? 0.58f : 0.36f + 0.51f * dig;
                AddBerms(*receiver, history, settled, previous, point, width, 0.25f + 0.75f * dig, age, true);
                previous = point;
            }
        }
        ++trailCount_;
        ++pass_;
        passDistance_ = 0.0f;
    }

    void FWheelTracks::StampBoot(glm::vec2 ankle, glm::vec2 forward)
    {
        const FReceiver* receiver = ReceiverAt(ankle);
        if (!atlas_ || !receiver) return;
        const auto surface = FSurfaceQuery::SampleTerrain(*receiver->Terrain, ankle.x, ankle.y);
        const bool deep = surface == ESurfaceType::DeepSnow;
        if (!deep && surface != ESurfaceType::ShallowSnow) return;

        // Separate heel and forefoot stamps, never connect consecutive steps like a wheel rut.
        const float strength = deep ? 1.0f : 0.79f;
        constexpr auto snow = Assets::FGroundMarkAtlas::EKind::Snow;
        atlas_->Stamp(receiver->Layer, ankle, ankle, 0.18f, strength, snow);
        atlas_->Stamp(receiver->Layer, ankle + forward * 0.13f, ankle + forward * 0.21f, 0.20f, strength, snow);
        ++footprintCount_;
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
        const bool discontinuity = vehicleId_ != vehicle.VehicleId() || poseRevision_ != vehicle.PoseRevision() || bodyTravel > 4.0f;
        if (discontinuity)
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
        const float tyreRadius = vehicle.Setup().Scout() ? FTransporterVehicle::scoutWheelRadius : wheelRadius;
        const float tyreWidth = vehicle.Setup().Scout() ? FTransporterVehicle::scoutWheelWidth : wheelWidth;
        const auto& telemetry = vehicle.Telemetry();
        const int count = vehicle.Setup().Wheels();
        float& carried = carriedSnow_[vehicle.TransporterIndex()];
        const float travel = discontinuity ? 0.f : bodyTravel;
        recorded_ = true;
        for (size_t i = 0; i < snowNodes_.size(); ++i)
        {
            snowNodes_[i]->GetComponent<Runtime::RenderComponent>()->SetVisible(false);
        }
        for (int i = 0; i < count && static_cast<size_t>(i) < telemetry.wheelGround.size(); ++i)
        {
            const auto& contact = telemetry.wheelGround[i];
            if (contact.Body.IsInvalid() || !vehicle.WheelContacts()[i])
            {
                continue;
            }
            const auto finish = FinishUnder(contact, vehicle.WheelSurfaces()[i]);
            const bool deep = finish == EGroundFinish::DeepSnow;
            const float rate = deep ? 0.034f : finish == EGroundFinish::ShallowSnow ? 0.006f : -0.0018f;
            carried = std::clamp(carried + travel * rate / count, 0.f, 1.f);
            if (2 * i + 1 >= static_cast<int>(snowNodes_.size()))
            {
                continue;
            }
            if (deep)
            {
                const float direction = vehicle.ForwardSpeedMs() < 0.f ? -1.f : 1.f;
                const float push = glm::smoothstep(0.02f, 0.65f, std::abs(vehicle.ForwardSpeedMs()));
                if (push > 0.f)
                {
                    auto& wedge = snowNodes_[2 * i + 1];
                    const auto rotation = vehicle.RenderBodyRotation();
                    wedge->SetTransform(contact.Position + rotation * glm::vec3(direction * tyreRadius * 0.81f, -0.03f, 0.f),
                        rotation, {tyreRadius, push * (0.24f + 0.15f * vehicle.WheelRuts()[i]), tyreWidth * 1.6f});
                    wedge->GetComponent<Runtime::RenderComponent>()->SetVisible(true);
                }
            }
        }
        snowLoad_ = carried;
        // Accumulated snow stays on the interpolated tyre even when it loses contact.
        for (int i = 0; carried > 0.04f && i < count && 2 * i < static_cast<int>(snowNodes_.size()); ++i)
        {
            const auto* wheel = vehicle.RenderWheel(i);
            if (!wheel) continue;
            auto rotation = wheel->WorldRotation();
            if (wheel->Translation().z < 0.f)
                rotation *= glm::quat(0.f, 1.f, 0.f, 0.f);
            auto& crust = snowNodes_[2 * i];
            crust->SetTransform(wheel->WorldTranslation(), rotation,
                {tyreRadius, tyreRadius, tyreWidth * glm::mix(0.80f, 1.f, carried)});
            crust->GetComponent<Runtime::RenderComponent>()->SetVisible(true);
        }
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
            // Follow the hub, not the contact point: the contact slides across the tread from frame
            // to frame, which zig-zags the rut and lands each berm on the last stroke's mark.
            const glm::vec2 now = TrackXZ(vehicle.WheelCenters()[i]);
            const EGroundFinish finish = FinishAt(receiver, now);
            const FGroundFinishFx& fx = GroundFinishFx(finish);
            if (fx.MarkStrength <= 0.0f)
            {
                history = {};
                continue;
            }

            const float jump = glm::distance(now, history.Last);
            if (history.Layer != receiver.Layer || history.Finish != finish || jump > 4.0f)
            {
                history = {};
                history.Last = now;
                history.Anchor = now;
                history.Layer = receiver.Layer;
                history.Finish = finish;
                continue;
            }
            history.Last = now;
            // A packed trail through deep snow exposes soil under the tyres, but
            // retain the surrounding drift's geometry for the side walls.
            const auto mark = finish == EGroundFinish::DeepSnow && vehicle.WheelSurfaces()[i] == ESurfaceType::ShallowSnow
                ? GroundFinishFx(EGroundFinish::ShallowSnow).Mark : fx.Mark;
            const float slip = vehicle.WheelSlips()[i];
            const float slipStrength = std::clamp(slip, 0.0f, 1.0f);
            const float rut = vehicle.WheelRuts()[i];
            const float load = std::clamp(vehicle.PayloadKg() / 6500.f, 0.f, 1.f);
            const float strength = fx.MarkStrength + 0.05f * load + 0.07f * slipStrength + 0.15f * rut;
            const float width = wheelWidth * (1.f + 0.30f * rut) * fx.MarkWidth;
            const float length = glm::distance(now, history.Anchor);
            if (length < ridgeSpacing)
            {
                if (jump < 0.04f && slip > 0.55f && i < telemetry.wheelAngularVelocity.size() &&
                    std::abs(telemetry.wheelAngularVelocity[i]) * wheelRadius > 0.6f)
                {
                    atlas_->Stamp(receiver.Layer, now, now, width * 1.12f, std::min(strength + 0.12f, 1.0f), mark);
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
                if (FinishAt(receiver, middle) != finish)
                {
                    EndChains(receiver, history);
                    continue;
                }
                // A probe beyond the last imprint's rounded end distinguishes already rolled
                // snow from a wheel simply continuing to lay its own fresh track.
                const bool reusesRut = atlas_->Sample(receiver.Layer, middle) > 0.55f &&
                    atlas_->Sample(receiver.Layer, end + lead) > 0.55f;
                CutCrossingRidges(receiver.Layer, start, end, width);
                atlas_->Stamp(receiver.Layer, start, end, width, strength, mark);
                if (reusesRut)
                {
                    ++reusedStrokeCount_;
                    EndChains(receiver, history);
                }
                else
                {
                    AddBerms(receiver, history, fx, start, end, width, rut, 0.0f, false);
                }
                ++strokeCount_;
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
                const auto tile = ridgeTiles_.find(RidgeTileKey({x, z}));
                if (tile == ridgeTiles_.end())
                {
                    continue;
                }
                for (const uint32_t index : tile->second)
                {
                    FRidge& ridge = ridges_[index];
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

    void FWheelTracks::AddBerms(const FReceiver& receiver, FWheelHistory& history, const FGroundFinishFx& fx,
                                glm::vec2 from, glm::vec2 to, float width, float rut, float age, bool authored)
    {
        if (fx.Berm == EBermLook::None || atlas_->Sample(receiver.Layer, (from + to) * 0.5f) < 0.20f)
        {
            EndChains(receiver, history);
            return;
        }
        const glm::vec2 tangent = glm::normalize(to - from);
        const glm::vec2 side(-tangent.y, tangent.x);
        // A digging wheel throws up a taller wall; an old trail has slumped lower and wider.
        const FBermStroke stroke{fx.Berm,
            fx.BermHeight * (1.0f + fx.BermRutGain * std::clamp(rut, 0.0f, 1.0f)) * (1.0f - 0.5f * age),
            fx.BermWidth * (1.0f + 0.3f * age), authored};
        const glm::vec2 offset = side * (width * 0.5f + stroke.Width * 0.27f + 0.025f);
        AddBermSpan(receiver, stroke, from + offset, to + offset, false, history.Chains[0], 0);
        AddBermSpan(receiver, stroke, from - offset, to - offset, true, history.Chains[1], 0);
    }

    void FWheelTracks::AddBermSpan(const FReceiver& receiver, const FBermStroke& stroke, glm::vec2 nearPoint,
                                   glm::vec2 farPoint, bool left, FBermChain& chain, int depth)
    {
        // Pieces keep their -z face toward the rut, so a left berm runs against travel: its From is
        // the far point, and the chain's open joint is its From rather than its To.
        const glm::vec2 travel = farPoint - nearPoint;
        const float length = glm::length(travel);
        if (length < 0.02f)
        {
            return;
        }
        const glm::vec2 direction = travel / length;
        const glm::vec2 center = (nearPoint + farPoint) * 0.5f;
        const auto& terrain = *receiver.Terrain;
        if (!terrain.ContainsWorld(nearPoint.x, nearPoint.y) || !terrain.ContainsWorld(farPoint.x, farPoint.y) ||
            GroundFinishFx(FinishAt(receiver, center)).Berm != stroke.Look ||
            atlas_->Sample(receiver.Layer, center) > 0.34f)
        {
            EndChain(receiver, chain, left);
            return;
        }

        uint32_t lastIndex = chain.Ridge < ridges_.size() ? chain.Ridge : noRidge;
        glm::vec3 joint(0.0f);
        if (lastIndex != noRidge)
        {
            const FRidge& last = ridges_[lastIndex];
            joint = left ? last.From : last.To;
            if (last.Layer != receiver.Layer || last.Look != stroke.Look ||
                glm::distance(TrackXZ(joint), nearPoint) > jointSnap)
            {
                EndChain(receiver, chain, left);
                lastIndex = noRidge;
            }
        }
        const bool linked = lastIndex != noRidge;

        // Another berm already covers this spot: a following axle, or a pass along an old rut.
        const glm::ivec2 cell = RidgeTileAt(center);
        for (int z = -1; z <= 1; ++z)
        {
            for (int x = -1; x <= 1; ++x)
            {
                const auto found = ridgeTiles_.find(RidgeTileKey(cell + glm::ivec2(x, z)));
                if (found == ridgeTiles_.end())
                {
                    continue;
                }
                for (const uint32_t index : found->second)
                {
                    const FRidge& old = ridges_[index];
                    if (index == lastIndex || old.Layer != receiver.Layer || old.Look != stroke.Look ||
                        std::abs(glm::dot(vehicleAxis_, old.VehicleAxis)) < parallelRidgeCosine)
                    {
                        continue;
                    }
                    const glm::vec2 a = TrackXZ(old.From);
                    const glm::vec2 b = TrackXZ(old.To);
                    const float oldLength = glm::distance(a, b);
                    const glm::vec2 oldDirection = (b - a) / std::max(oldLength, 1e-5f);
                    const float along = glm::dot(center - a, oldDirection);
                    const float lateral = glm::length(center - a - oldDirection * along);
                    if (along >= -0.06f && along <= oldLength + 0.06f && lateral < 0.48f * std::max(stroke.Width, old.Width))
                    {
                        EndChain(receiver, chain, left);
                        return;
                    }
                }
            }
        }

        const glm::vec3 nearPosition = linked ? joint : glm::vec3(nearPoint.x, terrain.SampleHeight(nearPoint.x, nearPoint.y), nearPoint.y);
        const glm::vec3 farPosition(farPoint.x, terrain.SampleHeight(farPoint.x, farPoint.y), farPoint.y);
        const float midHeight = terrain.SampleHeight(center.x, center.y);
        const glm::vec3 normal = terrain.SampleNormal(center.x, center.y);
        // Skirts are buried about a third of the height deep: more sag than that would show daylight.
        const float tolerance = std::max(0.035f, 0.3f * stroke.Height);

        // Grow the chain's last piece while the line stays straight and the ground flat beneath it.
        if (linked && ridges_[lastIndex].CutSections == 0)
        {
            FRidge& last = ridges_[lastIndex];
            const glm::vec3 lastStart = left ? last.To : last.From;
            const glm::vec2 lastTravel = TrackXZ(joint) - TrackXZ(lastStart);
            const float lastLength = glm::length(lastTravel);
            if (lastLength > 1e-4f && glm::dot(lastTravel / lastLength, direction) > 0.9975f &&
                glm::distance(TrackXZ(lastStart), farPoint) <= maxRidgeLength && glm::dot(normal, last.Normal) > 0.998f)
            {
                const glm::vec3 midPoint = (lastStart + farPosition) * 0.5f;
                if (std::abs(midPoint.y - terrain.SampleHeight(midPoint.x, midPoint.z)) < tolerance &&
                    std::abs(joint.y - glm::mix(lastStart.y, farPosition.y,
                        lastLength / std::max(lastLength + length, 1e-4f))) < tolerance)
                {
                    (left ? last.From : last.To) = farPosition;
                    last.Pass = pass_;
                    last.LastWriteDistance = passDistance_;
                    return;
                }
            }
        }

        // A rigid piece spans its two anchors: split it where the ground bends beneath it.
        if (std::abs((nearPosition.y + farPosition.y) * 0.5f - midHeight) > tolerance && length > 0.25f && depth < 2)
        {
            AddBermSpan(receiver, stroke, nearPoint, center, left, chain, depth + 1);
            AddBermSpan(receiver, stroke, center, farPoint, left, chain, depth + 1);
            return;
        }

        const uint64_t key = RidgeTileKey(cell);
        auto tile = ridgeTiles_.find(key);
        if (ridges_.size() >= maxRidges || (tile == ridgeTiles_.end() && ridgeTiles_.size() >= maxRidgeTiles) ||
            (tile != ridgeTiles_.end() && tile->second.size() >= maxRidgesPerTile))
        {
            EndChain(receiver, chain, left);
            return;
        }
        if (tile == ridgeTiles_.end())
        {
            tile = ridgeTiles_.try_emplace(key).first;
        }

        FRidge ridge{};
        ridge.From = left ? farPosition : nearPosition;
        ridge.To = left ? nearPosition : farPosition;
        ridge.Normal = normal;
        // Ease the wall height along a chain so a rut that deepens does not step at every joint.
        ridge.Height = linked ? glm::mix(ridges_[lastIndex].Height, stroke.Height, 0.35f) : stroke.Height;
        ridge.Width = stroke.Width;
        ridge.VehicleAxis = vehicleAxis_;
        ridge.Layer = receiver.Layer;
        ridge.Look = stroke.Look;
        ridge.Id = nextRidge_++;
        ridge.Pass = pass_;
        ridge.LastWriteDistance = passDistance_;
        ridge.Authored = stroke.Authored;
        const auto index = static_cast<uint32_t>(ridges_.size());
        if (linked)
        {
            (left ? ridge.LinkTo : ridge.LinkFrom) = lastIndex;
            FRidge& last = ridges_[lastIndex];
            (left ? last.LinkFrom : last.LinkTo) = index;
            ++linkedRidgeCount_;
        }
        ridges_.push_back(ridge);
        tile->second.push_back(index);
        chain.Ridge = index;
        if (stroke.Authored)
        {
            ++trailRidgeCount_;
        }
        if (!linked)
        {
            // A chain starting where another stopped short continues it instead of opening a tip.
            JoinFreeEnd(receiver, index, left);
        }
    }

    void FWheelTracks::EndChain(const FReceiver& receiver, FBermChain& chain, bool left)
    {
        if (chain.Ridge < ridges_.size())
        {
            JoinFreeEnd(receiver, chain.Ridge, !left);
        }
        chain.Ridge = noRidge;
    }

    void FWheelTracks::EndChains(const FReceiver& receiver, FWheelHistory& history)
    {
        EndChain(receiver, history.Chains[0], false);
        EndChain(receiver, history.Chains[1], true);
    }

    bool FWheelTracks::JoinFreeEnd(const FReceiver& receiver, uint32_t index, bool atTo)
    {
        const FRidge& piece = ridges_[index];
        if ((atTo ? piece.LinkTo : piece.LinkFrom) != noRidge)
        {
            return false;
        }
        const glm::vec2 end = TrackXZ(atTo ? piece.To : piece.From);
        const glm::vec2 back = TrackXZ(atTo ? piece.From : piece.To);
        const float pieceLength = glm::distance(end, back);
        if (pieceLength < 1e-3f)
        {
            return false;
        }
        const glm::vec2 outward = (end - back) / pieceLength;
        uint32_t best = noRidge;
        bool bestAtTo = false;
        float bestDistance = joinReach;
        float bestAlong = 0.0f;
        // Pieces stay indexed in the tile of their first stroke while extensions grow their ends.
        const glm::ivec2 min = RidgeTileAt(end - (joinReach + maxRidgeLength));
        const glm::ivec2 max = RidgeTileAt(end + (joinReach + maxRidgeLength));
        for (int z = min.y; z <= max.y; ++z)
        {
            for (int x = min.x; x <= max.x; ++x)
            {
                const auto tile = ridgeTiles_.find(RidgeTileKey({x, z}));
                if (tile == ridgeTiles_.end())
                {
                    continue;
                }
                for (const uint32_t other : tile->second)
                {
                    const FRidge& candidate = ridges_[other];
                    if (other == index || other == piece.LinkFrom || other == piece.LinkTo ||
                        candidate.Layer != piece.Layer || candidate.Look != piece.Look)
                    {
                        continue;
                    }
                    // Only a From meets a To: the profile leans toward the rut, so the two pieces
                    // must run the same way for the wall to stay on the same side.
                    const bool candidateAtTo = !atTo;
                    if ((candidateAtTo ? candidate.LinkTo : candidate.LinkFrom) != noRidge)
                    {
                        continue;
                    }
                    const glm::vec2 free = TrackXZ(candidateAtTo ? candidate.To : candidate.From);
                    const glm::vec2 beyond = TrackXZ(candidateAtTo ? candidate.From : candidate.To);
                    const float candidateLength = glm::distance(free, beyond);
                    const glm::vec2 offset = free - end;
                    const float along = glm::dot(offset, outward);
                    const float lateral = glm::length(offset - outward * along);
                    const float distance = glm::length(offset);
                    // The other piece must carry the same line on outward, not lie beside or behind it.
                    if (candidateLength < 1e-3f || distance >= bestDistance || along < -joinOverlap ||
                        lateral > joinLateral || pieceLength + along < 0.15f ||
                        glm::dot(beyond - free, outward) < joinCosine * candidateLength ||
                        glm::dot(beyond - end, outward) < 0.1f)
                    {
                        continue;
                    }
                    best = other;
                    bestAtTo = candidateAtTo;
                    bestDistance = distance;
                    bestAlong = along;
                }
            }
        }
        if (best == noRidge)
        {
            return false;
        }
        const auto& terrain = *receiver.Terrain;
        const glm::vec3 meet = bestAtTo ? ridges_[best].To : ridges_[best].From;
        const float tolerance = std::max(0.035f, 0.3f * piece.Height);
        if (bestAlong <= jointSnap)
        {
            // Close enough, or overlapping, to stretch or trim the piece onto the other's end. It is
            // still rigid, so only while the ground under it stays flat.
            const glm::vec3 midPoint = ((atTo ? piece.From : piece.To) + meet) * 0.5f;
            if (std::abs(midPoint.y - terrain.SampleHeight(midPoint.x, midPoint.z)) > tolerance)
            {
                return false;
            }
            FRidge& joined = ridges_[index];
            (atTo ? joined.To : joined.From) = meet;
            (atTo ? joined.LinkTo : joined.LinkFrom) = best;
            (bestAtTo ? ridges_[best].LinkTo : ridges_[best].LinkFrom) = index;
            ++linkedRidgeCount_;
            return true;
        }

        // Further apart, lay a bridging piece across the gap, unless the gap holds another rut or
        // a different ground: a berm stops where the snow it is made of stops.
        const glm::vec3 start = atTo ? piece.To : piece.From;
        const glm::vec2 center = (TrackXZ(start) + TrackXZ(meet)) * 0.5f;
        const glm::vec3 midPoint = (start + meet) * 0.5f;
        const glm::ivec2 cell = RidgeTileAt(center);
        auto tile = ridgeTiles_.find(RidgeTileKey(cell));
        if (!terrain.ContainsWorld(center.x, center.y) ||
            GroundFinishFx(FinishAt(receiver, center)).Berm != piece.Look ||
            atlas_->Sample(receiver.Layer, center) > 0.34f ||
            std::abs(midPoint.y - terrain.SampleHeight(midPoint.x, midPoint.z)) > tolerance ||
            ridges_.size() >= maxRidges || (tile == ridgeTiles_.end() && ridgeTiles_.size() >= maxRidgeTiles) ||
            (tile != ridgeTiles_.end() && tile->second.size() >= maxRidgesPerTile))
        {
            return false;
        }
        if (tile == ridgeTiles_.end())
        {
            tile = ridgeTiles_.try_emplace(RidgeTileKey(cell)).first;
        }
        FRidge bridge{};
        bridge.From = atTo ? start : meet;
        bridge.To = atTo ? meet : start;
        bridge.LinkFrom = atTo ? index : best;
        bridge.LinkTo = atTo ? best : index;
        bridge.Normal = terrain.SampleNormal(center.x, center.y);
        bridge.Height = 0.5f * (piece.Height + ridges_[best].Height);
        bridge.Width = 0.5f * (piece.Width + ridges_[best].Width);
        bridge.VehicleAxis = piece.VehicleAxis;
        bridge.Layer = piece.Layer;
        bridge.Look = piece.Look;
        bridge.Id = nextRidge_++;
        bridge.Pass = pass_;
        bridge.LastWriteDistance = passDistance_;
        bridge.Authored = piece.Authored;
        const auto bridgeIndex = static_cast<uint32_t>(ridges_.size());
        (atTo ? ridges_[index].LinkTo : ridges_[index].LinkFrom) = bridgeIndex;
        (bestAtTo ? ridges_[best].LinkTo : ridges_[best].LinkFrom) = bridgeIndex;
        if (bridge.Authored)
        {
            ++trailRidgeCount_;
        }
        ridges_.push_back(bridge);
        tile->second.push_back(bridgeIndex);
        linkedRidgeCount_ += 2;
        return true;
    }

    void FWheelTracks::Place(FInstance& instance, const FRidge& ridge, glm::vec3 from, glm::vec3 to, float height,
                             uint8_t variant, uint32_t model) const
    {
        const glm::vec3 segment = to - from;
        const glm::vec3 x = glm::normalize(segment);
        const glm::vec3 z = glm::normalize(glm::cross(x, ridge.Normal));
        const glm::vec3 y = glm::cross(z, x);
        const glm::quat orientation = glm::quat_cast(glm::mat3(x, y, z));
        instance.Node->SetTransform((from + to) * 0.5f - y * 0.007f, orientation,
            {glm::length(segment) + ridgeOverlap, height, ridge.Width});
        // Snow grows in place. Reusing, extending or squashing its mesh must not create a travel
        // vector for the old surface during the scene's next velocity pass.
        instance.Node->TickVelocity();
        auto* render = instance.Node->GetComponent<Runtime::RenderComponent>();
        if (instance.Look != ridge.Look)
        {
            auto slots = render->GetMaterials();
            slots[0] = materials_[static_cast<size_t>(ridge.Look)];
            render->SetMaterials(slots);
            instance.Look = ridge.Look;
        }
        if (instance.Variant != variant || instance.Model != model || render->GetModelId() != model)
        {
            render->SetModelId(model);
            instance.Variant = variant;
            instance.Model = model;
        }
        render->SetVisible(true);
        instance.Height = height;
        instance.From = from;
        instance.To = to;
    }

    size_t FWheelTracks::JointLevel(uint32_t index, bool atTo) const
    {
        // A chain runs From to To, so a joint belongs to the piece whose To end it is: the piece
        // after it reads the same level through its LinkFrom.
        const auto level = [](uint64_t key) { return static_cast<size_t>((key * 0xD6E8FEB86659FD93ull >> 33) % bermLevels); };
        const FRidge& ridge = ridges_[index];
        if (atTo)
        {
            return level(ridge.Id);
        }
        if (ridge.LinkFrom != noRidge && ridges_[ridge.LinkFrom].LinkTo == index)
        {
            return level(ridges_[ridge.LinkFrom].Id);
        }
        return level(ridge.Id * 31 + 17);
    }

    float FWheelTracks::FreeRampRun(uint32_t index, bool atTo, glm::vec3 end, glm::vec3 outward, float run)
    {
        FRidge& ridge = ridges_[index];
        const size_t side = atTo ? 1 : 0;
        if (ridge.RampRevision[side] == ridgeRevision_ && ridge.RampRequest[side] == run)
        {
            return ridge.RampRun[side];
        }
        // The ramp reaches past the end by a little over half its run; walk that stretch and stop
        // before the first other berm it would run into.
        const glm::vec2 start = TrackXZ(end);
        const glm::vec2 out = glm::normalize(glm::vec2(outward.x, outward.z));
        const float reach = 0.55f * run;
        const glm::ivec2 min = RidgeTileAt(glm::min(start, start + out * reach) - (maxRidgeLength + 1.0f));
        const glm::ivec2 max = RidgeTileAt(glm::max(start, start + out * reach) + (maxRidgeLength + 1.0f));
        float clear = reach;
        for (int z = min.y; z <= max.y; ++z)
        {
            for (int x = min.x; x <= max.x; ++x)
            {
                const auto found = ridgeTiles_.find(RidgeTileKey({x, z}));
                if (found == ridgeTiles_.end())
                {
                    continue;
                }
                for (const uint32_t other : found->second)
                {
                    if (other == index || ridges_[other].Layer != ridge.Layer)
                    {
                        continue;
                    }
                    const FRidge& o = ridges_[other];
                    const glm::vec2 a = TrackXZ(o.From);
                    const glm::vec2 b = TrackXZ(o.To);
                    const float limit = 0.5f * o.Width + 0.2f * ridge.Width + rampClearance;
                    for (float d = 0.05f; d < clear; d += 0.1f)
                    {
                        const glm::vec2 p = start + out * d;
                        const glm::vec2 ab = b - a;
                        const float t = glm::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                        if (glm::distance(p, a + t * ab) < limit)
                        {
                            clear = d;
                            break;
                        }
                    }
                }
            }
        }
        ridge.RampRevision[side] = ridgeRevision_;
        ridge.RampRequest[side] = run;
        ridge.RampRun[side] = std::min(run, clear / 0.55f);
        return ridge.RampRun[side];
    }

    void FWheelTracks::UpdateVisuals(glm::vec3 cameraPosition, bool showGeometry)
    {
        if (!recorded_ || !showGeometry)
        {
            for (const auto& node : snowNodes_)
            {
                node->GetComponent<Runtime::RenderComponent>()->SetVisible(false);
            }
        }
        recorded_ = false;
        // Every change to the berms goes through a stroke, a trail, a cut or a join.
        const uint64_t signature = ((ridges_.size() * 1000003ull + strokeCount_) * 1000003ull + reusedStrokeCount_) * 1000003ull +
            cutRidgeCount_ * 7919ull + linkedRidgeCount_ * 104729ull + trailCount_;
        if (signature != ridgeSignature_)
        {
            ridgeSignature_ = signature;
            ++ridgeRevision_;
        }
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
        // Section 0 is a whole piece; section i + 1 is the i-th slice of a piece a wheel cut across.
        struct FCandidate
        {
            uint64_t Id;
            uint32_t Ridge;
            uint32_t Section;
            float DistanceSquared;
        };
        std::vector<FCandidate> candidates;
        const glm::ivec2 min = RidgeTileAt(TrackXZ(cameraPosition) - ridgeDistance);
        const glm::ivec2 max = RidgeTileAt(TrackXZ(cameraPosition) + ridgeDistance);
        for (int z = min.y; z <= max.y; ++z)
        {
            for (int x = min.x; x <= max.x; ++x)
            {
                const auto found = ridgeTiles_.find(RidgeTileKey({x, z}));
                if (found == ridgeTiles_.end())
                {
                    continue;
                }
                for (const uint32_t index : found->second)
                {
                    const FRidge& ridge = ridges_[index];
                    const glm::vec3 offset = (ridge.From + ridge.To) * 0.5f - cameraPosition;
                    const float distanceSquared = glm::dot(offset, offset);
                    if (distanceSquared >= ridgeDistance * ridgeDistance)
                    {
                        continue;
                    }
                    if (ridge.CutSections <= 1)
                    {
                        candidates.push_back({DrawableId(ridge.Id, 0), index, 0, distanceSquared});
                        continue;
                    }
                    // Use the same section boundaries and IDs after the first actual crossing.
                    for (size_t i = 0; i < ridge.CutSections; ++i)
                    {
                        const glm::vec3 a = glm::mix(ridge.From, ridge.To, static_cast<float>(i) / ridge.CutSections);
                        const glm::vec3 b = glm::mix(ridge.From, ridge.To, static_cast<float>(i + 1) / ridge.CutSections);
                        const glm::vec3 delta = (a + b) * 0.5f - cameraPosition;
                        candidates.push_back({DrawableId(ridge.Id, i + 1), index, static_cast<uint32_t>(i + 1), glm::dot(delta, delta)});
                    }
                }
            }
        }
        const auto closer = [](const FCandidate& a, const FCandidate& b)
        {
            return a.DistanceSquared == b.DistanceSquared ? a.Id < b.Id : a.DistanceSquared < b.DistanceSquared;
        };
        const size_t candidateLimit = std::min(candidates.size(), instances_.size() * 2);
        std::partial_sort(candidates.begin(), candidates.begin() + candidateLimit, candidates.end(), closer);
        struct FPlacement
        {
            uint32_t Ridge;
            uint32_t Section;
            glm::vec3 From;
            glm::vec3 To;
            float Height;
            uint8_t Variant;
            uint32_t Model = 0;
        };
        std::unordered_map<uint64_t, FPlacement> wanted;
        wanted.reserve(instances_.size());
        for (size_t i = 0; i < candidateLimit && wanted.size() < instances_.size(); ++i)
        {
            const FCandidate& candidate = candidates[i];
            const FRidge& ridge = ridges_[candidate.Ridge];
            const float fade = 1.0f - glm::smoothstep(ridgeFadeStart, ridgeDistance, std::sqrt(candidate.DistanceSquared));
            const size_t slice = candidate.Section == 0 ? 0 : candidate.Section - 1;
            const float height = ridge.Height * fade * (1.0f - ridge.Wear[slice]);
            if (height <= 0.012f)
            {
                continue;
            }
            FPlacement placement{candidate.Ridge, candidate.Section, ridge.From, ridge.To, height, 0};
            if (candidate.Section != 0)
            {
                placement.From = glm::mix(ridge.From, ridge.To, static_cast<float>(slice) / ridge.CutSections);
                placement.To = glm::mix(ridge.From, ridge.To, static_cast<float>(slice + 1) / ridge.CutSections);
            }
            wanted.emplace(candidate.Id, placement);
        }
        // A joint is open, with no tip on either side, only while the piece across it is drawn too.
        const auto drawn = [&](uint64_t id) { return wanted.find(id) != wanted.end(); };
        const auto neighbourDrawn = [&](uint32_t neighbour, uint32_t self)
        {
            if (neighbour == noRidge)
            {
                return false;
            }
            const FRidge& other = ridges_[neighbour];
            if (other.CutSections <= 1)
            {
                return drawn(DrawableId(other.Id, 0));
            }
            return drawn(DrawableId(other.Id, other.LinkTo == self ? other.CutSections : 1));
        };
        for (auto& [id, placement] : wanted)
        {
            const FRidge& ridge = ridges_[placement.Ridge];
            const size_t sections = std::max<size_t>(ridge.CutSections, 1);
            const size_t slice = placement.Section == 0 ? 0 : placement.Section - 1;
            const bool openFrom = slice > 0 ? drawn(DrawableId(ridge.Id, slice)) : neighbourDrawn(ridge.LinkFrom, placement.Ridge);
            const bool openTo = slice + 1 < sections ? drawn(DrawableId(ridge.Id, slice + 2)) : neighbourDrawn(ridge.LinkTo, placement.Ridge);
            placement.Variant = static_cast<uint8_t>((openFrom ? 1u : 0u) | (openTo ? 2u : 0u));
            // Open ends meet their neighbour, or the next slice, with a slight overlap only.
            const glm::vec3 axis = placement.To - placement.From;
            const float length = glm::length(axis);
            if (length > 1e-3f && (openFrom || openTo))
            {
                const float pull = std::min(0.5f * ridgeOverlap - 0.5f * jointOverlap, (openFrom && openTo ? 0.3f : 0.45f) * length);
                const glm::vec3 step = axis / length * pull;
                placement.From += openFrom ? step : glm::vec3(0.0f);
                placement.To -= openTo ? step : glm::vec3(0.0f);
            }
        }
        visibleRidges_ = wanted.size();

        // Where a berm line ends, the end piece gives way to a ramp that rises out of the ground.
        // The piece is pulled back so the ramp straddles the point the wheel started or stopped
        // pushing snow. Ends cut by a crossing wheel keep their short tip. Nearest first, so a full
        // pool drops the distant ramps, whose ends then keep their tips.
        std::vector<std::pair<uint64_t, FPlacement>> ramps;
        for (size_t i = 0; i < candidateLimit; ++i)
        {
            const uint64_t id = candidates[i].Id;
            const auto found = wanted.find(id);
            if (found == wanted.end())
            {
                continue;
            }
            FPlacement& placement = found->second;
            const FRidge& ridge = ridges_[placement.Ridge];
            const size_t sections = std::max<size_t>(ridge.CutSections, 1);
            const size_t slice = placement.Section == 0 ? 0 : placement.Section - 1;
            const bool fromEnd = slice == 0 && (placement.Variant & 1u) == 0;
            const bool toEnd = slice + 1 == sections && (placement.Variant & 2u) == 0;
            const size_t needed = (fromEnd ? 1 : 0) + (toEnd ? 1 : 0);
            const glm::vec3 axis = placement.To - placement.From;
            const float length = glm::length(axis);
            if (needed == 0 || length < 0.05f)
            {
                continue;
            }
            const glm::vec3 direction = axis / length;
            float run = std::clamp(rampPerHeight * ridge.Height, rampMin, rampMax);
            // A lone short piece is a small mound, not the start of a long line.
            if (ridge.LinkFrom == noRidge && ridge.LinkTo == noRidge && ridge.CutSections <= 1)
            {
                run = std::min(run, std::max(rampShortest, 1.4f * length));
            }
            const float runFrom = fromEnd ? FreeRampRun(placement.Ridge, false, placement.From, -direction, run) : 0.0f;
            const float runTo = toEnd ? FreeRampRun(placement.Ridge, true, placement.To, direction, run) : 0.0f;
            const bool rampFrom = runFrom >= rampShortest;
            const bool rampTo = runTo >= rampShortest;
            const FReceiver* receiver = ridge.Layer >= 1 && ridge.Layer <= receiverList_.size() ? &receiverList_[ridge.Layer - 1] : nullptr;
            const auto addRamp = [&](glm::vec3 end, glm::vec3 outward, float rampRun, bool atTo)
            {
                // How much of the piece's drawn extent the ramp replaces.
                const float cut = std::min(0.45f * rampRun + 0.5f * ridgeOverlap, (rampFrom && rampTo ? 0.3f : 0.45f) * length);
                // The joint is where the piece now stops drawing and the ramp is at full height.
                const glm::vec3 joint = end + (0.5f * ridgeOverlap - cut) * outward;
                glm::vec3 tip = joint + rampRun * outward;
                if (receiver)
                {
                    tip.y = receiver->Terrain->SampleHeight(tip.x, tip.z);
                }
                // Place pads a drawable by half the overlap past both endpoints.
                const glm::vec3 seated = glm::mix(joint, tip, (0.5f * ridgeOverlap - rampSeat) / rampRun);
                const glm::vec3 outer = glm::mix(joint, tip, (rampRun - 0.5f * ridgeOverlap) / rampRun);
                // A ramp runs the same way as its piece so the asymmetric section lines up.
                FPlacement ramp{placement.Ridge, placement.Section, atTo ? seated : outer, atTo ? outer : seated,
                                placement.Height, atTo ? rampAtTo : rampAtFrom};
                ramps.emplace_back(RampId(id, atTo), ramp);
                return end - cut * outward;
            };
            const glm::vec3 from = placement.From;
            const glm::vec3 to = placement.To;
            if (rampFrom && wanted.size() + ramps.size() < instances_.size())
            {
                placement.From = addRamp(from, -direction, runFrom, false);
                placement.Variant |= 1u;
            }
            if (rampTo && wanted.size() + ramps.size() < instances_.size())
            {
                placement.To = addRamp(to, direction, runTo, true);
                placement.Variant |= 2u;
            }
        }
        for (auto& [id, ramp] : ramps)
        {
            wanted.emplace(id, ramp);
        }
        // Each piece keeps one lumpy copy for its life, shared by its slices and ramps, and meets
        // each neighbour at their joint's level. Slices meet each other at the plain level.
        for (auto& [id, placement] : wanted)
        {
            const FRidge& ridge = ridges_[placement.Ridge];
            const size_t sections = std::max<size_t>(ridge.CutSections, 1);
            const size_t slice = placement.Section == 0 ? 0 : placement.Section - 1;
            size_t levelFrom = 1;
            size_t levelTo = 1;
            if (placement.Variant == rampAtFrom || placement.Variant == rampAtTo)
            {
                levelFrom = levelTo = JointLevel(placement.Ridge, placement.Variant == rampAtTo);
            }
            else
            {
                levelFrom = slice == 0 ? JointLevel(placement.Ridge, false) : 1;
                levelTo = slice + 1 == sections ? JointLevel(placement.Ridge, true) : 1;
            }
            const size_t noise = (ridge.Id * 0x9E3779B97F4A7C15ull >> 40) % bermNoiseVariants;
            placement.Model = models_[BermModelSlot(noise, levelFrom, levelTo, placement.Variant)];
        }

        // Keep existing proxy identities stable as the camera moves. Recycle only slots that lost
        // their ridge so nearby snow keeps correct motion vectors through temporal reconstruction.
        for (auto& instance : instances_)
        {
            const auto keep = wanted.find(instance.Ridge);
            if (keep != wanted.end())
            {
                const FPlacement& placement = keep->second;
                if (std::abs(instance.Height - placement.Height) > 0.002f || instance.Variant != placement.Variant ||
                    instance.Model != placement.Model || instance.From != placement.From || instance.To != placement.To)
                {
                    Place(instance, ridges_[placement.Ridge], placement.From, placement.To, placement.Height, placement.Variant,
                          placement.Model);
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
        const auto add = [&](uint64_t id)
        {
            const auto found = wanted.find(id);
            if (found == wanted.end())
            {
                return;
            }
            while (instances_[slot].Ridge != 0)
            {
                ++slot;
            }
            const FPlacement& placement = found->second;
            Place(instances_[slot], ridges_[placement.Ridge], placement.From, placement.To, placement.Height, placement.Variant,
                  placement.Model);
            instances_[slot++].Ridge = id;
            wanted.erase(found);
        };
        for (size_t i = 0; i < candidateLimit && !wanted.empty(); ++i)
        {
            add(candidates[i].Id);
        }
        for (size_t i = 0; i < ramps.size() && !wanted.empty(); ++i)
        {
            add(ramps[i].first);
        }
    }
}
