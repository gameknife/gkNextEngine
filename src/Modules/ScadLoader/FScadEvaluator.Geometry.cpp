// FScadEvaluator.Geometry.cpp — 3D primitives, 2D profile collection,
// extrusions and instance-argument resolution for the SCAD evaluator.
#include "Modules/ScadLoader/FScadEvaluator.Detail.h"

namespace Assets::Scad::EvalDetail
{
    namespace
    {
        glm::dmat4 EulerRotation(const glm::dvec3& degrees)
        {
            glm::dmat4 rotation(1.0);
            rotation = glm::rotate(rotation, degrees.z * kDeg2Rad, glm::dvec3(0, 0, 1));
            rotation = glm::rotate(rotation, degrees.y * kDeg2Rad, glm::dvec3(0, 1, 0));
            return glm::rotate(rotation, degrees.x * kDeg2Rad, glm::dvec3(1, 0, 0));
        }

        void AppendTransformedTriangles(const TriSoup& source, const glm::dmat4& xform, bool flipWinding,
                                        TriSoup& destination)
        {
            for (size_t i = 0; i + 2 < source.size(); i += 3)
            {
                destination.emplace_back(xform * glm::dvec4(source[i], 1.0));
                destination.emplace_back(xform * glm::dvec4(source[i + (flipWinding ? 2 : 1)], 1.0));
                destination.emplace_back(xform * glm::dvec4(source[i + (flipWinding ? 1 : 2)], 1.0));
            }
        }

        // Ground prints of the detailed terrain look, by terrain material name.
        // Low-contrast, posterized modulation: the flat-shaded facets keep the
        // low-poly read, the print adds the grain of grass, earth, stone.
        void ApplyTerrainPrint(const std::string& materialName, ScadMaterialProperties& material)
        {
            struct FGroundPrint
            {
                const char* print; // a tex_<print>() of gk_texgraph.scad
                float scale;
                uint32_t seed;
                float relief = 0.7f; // Softer than object prints at grazing angles.
                float roughness = 1.0f;
                float ior = -1.0f;
            };
            static const std::map<std::string, FGroundPrint, std::less<>> table = {
                {"terrain_grass", {"meadow", 9.0f, 1}},
                {"terrain_grass_dark", {"meadow", 9.0f, 2}},
                {"terrain_dry_grass", {"meadow", 9.0f, 3}},
                {"terrain_sand", {"dirt", 4.0f, 4}},
                {"terrain_rock", {"rock", 6.0f, 5}},
                {"terrain_rock_high", {"rock", 6.0f, 6}},
                {"terrain_snow", {"snow", 7.0f, 15}},
                {"terrain_bed", {"gravel", 3.0f, 7}},
                {"terrain_road", {"dirt", 5.0f, 8}},       // ploughland and farmyards
                {"terrain_pad", {"stone", 1.6f, 9}},       // cobbled squares and yards
                {"terrain_road_verge", {"dirt", 4.0f, 10}},
                {"terrain_road_asphalt", {"asphalt", 6.0f, 11}},
                {"terrain_road_gravel", {"gravel", 2.5f, 12}},
                {"terrain_road_track", {"dirt", 3.5f, 13}},
                {"terrain_road_strip", {"meadow", 6.0f, 14}},
                // polar palette (NextWandering): crust, powder, bare ice, moraine
                {"terrain_snow_crust", {"snow_crust", 12.0f, 16, 0.7f, 0.98f, 1.31f}},
                {"terrain_snow_deep", {"snow", 9.0f, 17}},
                // The effective IOR lifts black ice's neutral Fresnel reflection under the overcast sky.
                {"terrain_ice", {"black_ice", 22.0f, 18, 0.72f, 0.86f, 1.68f}},
                {"terrain_ice_bed", {"polar_ice", 24.0f, 19, 0.62f, 0.88f, 1.62f}},
                {"terrain_moraine", {"moraine", 5.4f, 20, 1.06f, 0.98f, 1.46f}},
                {"terrain_road_snow", {"haul_concrete", 12.0f, 21, 0.86f, 0.94f, 1.48f}},
                {"terrain_haul_yard", {"haul_yard", 12.0f, 23, 0.86f, 0.94f, 1.48f}},
                {"terrain_water", {"lake_ice", 38.0f, 22, 0.38f, 0.76f, 1.78f}},
            };
            const auto found = table.find(materialName);
            if (found == table.end()) return;
            // Resolved per call (the library caches the graph), so editing the
            // print library reaches the terrain on the next rebuild.
            std::string error;
            const FGroundPrint& print = found->second;
            auto texture = MakeTexturePrint(print.print, error);
            if (!texture)
            {
                SPDLOG_WARN("SCAD: terrain print {}: {}", print.print, error);
                return;
            }
            texture->scale = print.scale;
            texture->seed = print.seed;
            texture->relief = print.relief;
            material.texture = std::move(texture);
            material.roughness = print.roughness;
            material.style.ior = print.ior;
        }
    }

    GeomList Evaluator::MakeTransformedGeom(TriSoup soup, const glm::dvec4& color, bool hasColor, TriSoup normals)
    {
        if (soup.empty())
            return {};
        ColoredSoup cs;
        cs.color = color;
        cs.hasColor = hasColor;
        if (!materialPropertiesStack_.empty())
        {
            cs.material = materialPropertiesStack_.back();
        }
        if (hasColor && !materialNameStack_.empty())
        {
            cs.materialName = materialNameStack_.back();
        }
        cs.groupName = CurrentGroupLabel();
        cs.groupInstanceId = CurrentGroupInstanceId();
        if (!creaseStack_.empty())
        {
            cs.shading.smoothAngleDegrees = creaseStack_.back();
        }
        if (!aoStack_.empty())
        {
            cs.shading.aoStrength = aoStack_.back().x;
            cs.shading.aoGround = aoStack_.back().y;
        }
        cs.soup = std::move(soup);
        cs.normals = std::move(normals);
        GeomList out;
        out.push_back(std::move(cs));
        return out;
    }

    GeomList Evaluator::MakeGeom(TriSoup&& objSpace, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor,
                                 const TriSoup* objNormals)
    {
        if (objSpace.empty())
        {
            return {};
        }
        TriSoup soup;
        soup.reserve(objSpace.size());
        const bool flipWinding = glm::determinant(glm::dmat3(xform)) < 0.0;
        AppendTransformedTriangles(objSpace, xform, flipWinding, soup);

        TriSoup normals;
        if (objNormals && objNormals->size() == objSpace.size())
        {
            // Normals follow the inverse transpose, so they stay perpendicular
            // under non-uniform scale and keep pointing out through a mirror.
            const glm::dmat3 normalMatrix = glm::transpose(glm::inverse(glm::dmat3(xform)));
            const auto carry = [&normalMatrix](const glm::dvec3& n)
            {
                const glm::dvec3 m = normalMatrix * n;
                const double length = glm::length(m);
                return length > 1e-12 ? m / length : glm::dvec3(0.0);
            };
            normals.reserve(objNormals->size());
            for (size_t i = 0; i + 2 < objNormals->size(); i += 3)
            {
                normals.push_back(carry((*objNormals)[i]));
                normals.push_back(carry((*objNormals)[i + (flipWinding ? 2 : 1)]));
                normals.push_back(carry((*objNormals)[i + (flipWinding ? 1 : 2)]));
            }
        }
        return MakeTransformedGeom(std::move(soup), color, hasColor, std::move(normals));
    }

    GeomList Evaluator::EvalBoxBatch(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
    {
        const Value boxes = Arg(inst, "boxes", 0);
        if (boxes.type != Value::Type::Vec)
        {
            Warn("gk_box_batch", "gk_box_batch(): expected a list of [position, rotation, scale] entries");
            return {};
        }

        const auto isVec3 = [](const Value& value)
        {
            return value.type == Value::Type::Vec && value.Elements().size() == 3 &&
                   std::all_of(value.Elements().begin(), value.Elements().end(), [](const Value& coordinate)
                   {
                       return coordinate.IsNumber() && std::isfinite(coordinate.num);
                   });
        };
        static const TriSoup unitCube = []()
        {
            TriSoup triangles;
            ScadGeometry::BuildCube(glm::dvec3(1.0), true, triangles);
            return triangles;
        }();
        TriSoup soup;
        soup.reserve(boxes.Elements().size() * unitCube.size());
        for (const Value& box : boxes.Elements())
        {
            if (box.type != Value::Type::Vec || box.Elements().size() != 3 ||
                !std::all_of(box.Elements().begin(), box.Elements().end(), isVec3))
            {
                Warn("gk_box_batch", "gk_box_batch(): expected numeric position, rotation and scale vectors");
                continue;
            }
            glm::dvec3 position, rotation, scale;
            box.Elements()[0].AsVec3(position);
            box.Elements()[1].AsVec3(rotation);
            box.Elements()[2].AsVec3(scale);
            const glm::dmat4 translated = xform * glm::translate(glm::dmat4(1.0), position);
            const glm::dmat4 rotated = translated * EulerRotation(rotation);
            const glm::dmat4 transformed = rotated * glm::scale(glm::dmat4(1.0), scale);
            AppendTransformedTriangles(unitCube, transformed, glm::determinant(glm::dmat3(transformed)) < 0.0, soup);
        }
        return MakeTransformedGeom(std::move(soup), color, hasColor);
    }

    GeomList Evaluator::EvalPrimitive(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
    {
        TriSoup soup;
        const std::string& name = inst.name;
        const double fn = ctx_.GetNumber("$fn", 0.0);
        const double fa = ctx_.GetNumber("$fa", 12.0);
        const double fs = ctx_.GetNumber("$fs", 2.0);

        if (name == "cube")
        {
            const Value sizeVal = Arg(inst, "size", 0);
            glm::dvec3 size(1.0);
            if (sizeVal.IsNumber())
                size = glm::dvec3(sizeVal.num);
            else
                sizeVal.AsVec3(size);
            const bool center = Arg(inst, "center", 1).IsTruthy();
            ScadGeometry::BuildCube(size, center, soup);
        }
        else if (name == "sphere")
        {
            const double r = ResolveRadius(inst, "r", "d", 1.0);
            ScadGeometry::BuildSphere(r, ScadGeometry::Fragments(r, fn, fa, fs), soup);
        }
        else if (name == "cylinder")
        {
            const double h = Arg(inst, "h", 0).AsNumber(1.0);
            double r1 = ResolveRadius(inst, "r1", "d1", -1.0);
            double r2 = ResolveRadius(inst, "r2", "d2", -1.0);
            const double r = ResolveRadius(inst, "r", "d", -1.0);
            if (r1 < 0.0)
                r1 = (r >= 0.0) ? r : 1.0;
            if (r2 < 0.0)
                r2 = (r >= 0.0) ? r : r1;
            const bool center = Arg(inst, "center", -1).IsTruthy();
            const double maxR = std::max(r1, r2);
            ScadGeometry::BuildCylinder(h, r1, r2, center, ScadGeometry::Fragments(maxR, fn, fa, fs), soup);
        }
        else if (name == "polyhedron")
        {
            std::vector<glm::dvec3> points;
            std::vector<std::vector<int>> faces;
            const Value ptsVal = Arg(inst, "points", 0);
            Value facesVal = Arg(inst, "faces", 1);
            if (facesVal.type == Value::Type::Undef)
                facesVal = Arg(inst, "triangles", -1);
            if (ptsVal.type == Value::Type::Vec)
            {
                for (const Value& p : ptsVal.Elements())
                {
                    glm::dvec3 v(0.0);
                    p.AsVec3(v);
                    points.push_back(v);
                }
            }
            if (facesVal.type == Value::Type::Vec)
            {
                for (const Value& f : facesVal.Elements())
                {
                    std::vector<int> face;
                    if (f.type == Value::Type::Vec)
                    {
                        for (const Value& iv : f.Elements())
                        {
                            face.push_back(static_cast<int>(iv.AsNumber(0.0)));
                        }
                    }
                    faces.push_back(std::move(face));
                }
            }
            ScadGeometry::BuildPolyhedron(points, faces, soup);
        }

        return MakeGeom(std::move(soup), xform, color, hasColor);
    }

    GeomList Evaluator::EvalSculpt(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
    {
        const double detail = std::clamp(ctx_.GetNumber("$gk_detail", 1.0), 0.05, 4.0);
        TriSoup soup;
        TriSoup normals;
        if (inst.name == "gk_round_box")
        {
            // gk_round_box(size, r = 0.02, segs = 3, power = 2, center = true)
            const Value sizeVal = Arg(inst, "size", 0);
            glm::dvec3 size(1.0);
            if (sizeVal.IsNumber())
                size = glm::dvec3(sizeVal.num);
            else
                sizeVal.AsVec3(size);
            const double r = Arg(inst, "r", 1).AsNumber(0.02);
            const double segs = Arg(inst, "segs", 2).AsNumber(3.0);
            const double power = Arg(inst, "power", 3).AsNumber(2.0);
            const Value centerVal = Arg(inst, "center", 4);
            const bool center = centerVal.type == Value::Type::Undef || centerVal.IsTruthy();
            if (size.x <= 0.0 || size.y <= 0.0 || size.z <= 0.0)
            {
                Warn("gk_round_box", "gk_round_box(): size must be positive on every axis");
                return {};
            }
            const int arcSegments = std::max(1, static_cast<int>(std::lround(segs * detail)));
            ScadGeometry::BuildRoundBox(size, r, arcSegments, power, center, soup, &normals);
        }
        else
        {
            // gk_sweep(points, radii, fn = 12, cap = "round", twist = 0)
            std::vector<glm::dvec3> points;
            const Value pointsVal = Arg(inst, "points", 0);
            if (pointsVal.IsVec())
            {
                for (const Value& p : pointsVal.Elements())
                {
                    glm::dvec3 v(0.0);
                    if (p.AsVec3(v))
                        points.push_back(v);
                }
            }
            if (points.size() < 2)
            {
                Warn("gk_sweep", "gk_sweep(): needs at least two 3D points");
                return {};
            }
            std::vector<double> radii;
            const Value radiiVal = Arg(inst, "radii", 1);
            if (radiiVal.IsVec())
            {
                for (const Value& v : radiiVal.Elements())
                    radii.push_back(v.AsNumber(0.05));
                if (radii.size() != points.size())
                {
                    Warn("gk_sweep", "gk_sweep(): radii must be a number or one radius per point");
                    radii.resize(points.size(), radii.empty() ? 0.05 : radii.back());
                }
            }
            else
            {
                radii.assign(points.size(), radiiVal.AsNumber(0.05));
            }
            const int sides = std::max(3, static_cast<int>(std::lround(Arg(inst, "fn", 2).AsNumber(12.0) * detail)));
            const Value capVal = Arg(inst, "cap", 3);
            const std::string cap = capVal.type == Value::Type::Str ? capVal.str : std::string("round");
            ScadGeometry::SweepCap capKind = ScadGeometry::SweepCap::Round;
            if (cap == "none")
                capKind = ScadGeometry::SweepCap::None;
            else if (cap == "flat")
                capKind = ScadGeometry::SweepCap::Flat;
            else if (cap != "round")
                Warn("gk_sweep", "gk_sweep(): cap must be \"none\", \"flat\" or \"round\"");
            const double twist = Arg(inst, "twist", 4).AsNumber(0.0);
            ScadGeometry::BuildSweep(points, radii, sides, capKind, twist, detail, soup, &normals);
        }
        return MakeGeom(std::move(soup), xform, color, hasColor, &normals);
    }

    GeomList Evaluator::EvalPuffNormals(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color,
                                        bool hasColor)
    {
        // gk_puff_normals(strength = 0.65, upBias = 0.25) { ... }: the subtree is
        // one soft volume (a crown of overlapping spheres, a shrub). Its normals
        // bend toward the direction from the subtree's bounding-box centre, which
        // erases the dark seams where the parts interpenetrate. The subtree is
        // flattened: the centre only means something for geometry that stays
        // together in one node.
        const double strength = std::clamp(Arg(inst, "strength", 0).AsNumber(0.65), 0.0, 1.0);
        const double upBias = std::clamp(Arg(inst, "upBias", 1).AsNumber(0.25), -2.0, 2.0);
        SuppressSceneNodeGuard suppressGuard(*this);
        GeomList geom = EvalScope(inst.children, xform, color, hasColor);

        glm::dvec3 lo(std::numeric_limits<double>::max());
        glm::dvec3 hi(std::numeric_limits<double>::lowest());
        for (const ColoredSoup& cs : geom)
        {
            for (const glm::dvec3& p : cs.soup)
            {
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
        }
        if (lo.x > hi.x)
        {
            return geom;
        }
        const glm::dvec3 extent = hi - lo;
        const double radius = 0.5 * std::max(extent.x, std::max(extent.y, extent.z));
        if (radius <= 0.0 || strength <= 0.0)
        {
            return geom;
        }
        for (ColoredSoup& cs : geom)
        {
            if (cs.shading.puff)
            {
                continue; // an inner gk_puff_normals keeps its own blob
            }
            cs.shading.puff = true;
            cs.shading.puffCenter = 0.5 * (lo + hi);
            cs.shading.puffRadius = radius;
            cs.shading.puffStrength = static_cast<float>(strength);
            cs.shading.puffUpBias = static_cast<float>(upBias);
        }
        return geom;
    }

    std::shared_ptr<const FTerrainData> Evaluator::TerrainFromValue(const Value& value, const char* where)
    {
        if (value.cacheIdentity != 0)
        {
            auto identityFound = terrainIdentityCache_.find(value.cacheIdentity);
            if (identityFound != terrainIdentityCache_.end())
            {
                return identityFound->second;
            }
        }

        FTerrainSpec spec;
        std::string err;
        std::vector<std::string> warnings;
        if (!ScadTerrain::DecodeSpec(value, spec, err, warnings))
        {
            Warn("terrain", std::string(where) + ": " + err);
            return nullptr;
        }
        for (const std::string& w : warnings)
        {
            Warn("terrain", std::string(where) + ": " + w);
        }

        const std::string key = ScadTerrain::SpecCacheKey(spec);
        auto found = terrainCache_.find(key);
        if (found != terrainCache_.end())
        {
            if (value.cacheIdentity != 0)
            {
                terrainIdentityCache_.emplace(value.cacheIdentity, found->second);
            }
            return found->second;
        }
        std::shared_ptr<const FTerrainData> data = ScadTerrain::Build(spec);
        terrainCache_.emplace(key, data);
        if (value.cacheIdentity != 0)
        {
            terrainIdentityCache_.emplace(value.cacheIdentity, data);
        }
        return data;
    }

    GeomList Evaluator::EvalTerrain(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
    {
        (void)color;
        (void)hasColor;
        std::shared_ptr<const FTerrainData> data = TerrainFromValue(Arg(inst, "spec", 0), "gk_terrain");
        if (!data)
        {
            return {};
        }

        // Optional water surface material, the gk_material() triple for the
        // water slab only: gk_terrain(TERR, water = [colour | undef, roughness,
        // metalness]). It is a rendering choice, not terrain data, so it stays
        // out of TERR (height/info queries and the terrain cache key ignore
        // it). An undef colour keeps the palette's water colour; without the
        // argument the surface keeps its legacy matte material.
        bool hasWaterMaterial = false;
        bool hasWaterColor = false;
        glm::dvec4 waterColor(0.0, 0.0, 0.0, 1.0);
        ScadMaterialProperties waterMaterial;
        const Value waterArg = Arg(inst, "water", -1);
        if (waterArg.IsVec() && !waterArg.Elements().empty())
        {
            hasWaterMaterial = true;
            hasWaterColor = waterArg.Elements()[0].IsVec() && waterArg.Elements()[0].AsVec4(waterColor);
            waterMaterial.explicitParameters = true;
            waterMaterial.roughness = static_cast<float>(
                std::clamp(waterArg.Elements().size() > 1 ? waterArg.Elements()[1].AsNumber(1.0) : 1.0, 0.0, 1.0));
            waterMaterial.metalness = static_cast<float>(
                std::clamp(waterArg.Elements().size() > 2 ? waterArg.Elements()[2].AsNumber(0.0) : 0.0, 0.0, 1.0));
        }
        else if (waterArg.type != Value::Type::Undef)
        {
            Warn("gk_terrain.water", "gk_terrain water must be [colour|undef, roughness, metalness]; ignored");
        }

        // detail = true is the textured look, also a rendering choice outside
        // TERR: ground prints per biome, road beds keep their natural surface,
        // and roads are drawn as smooth draped ribbons instead of a staircase
        // of road-coloured cells. Without it the terrain renders as before.
        const bool detail = Arg(inst, "detail", -1).IsTruthy();
        glm::dvec4 roadPaint(1.0);
        const Value paintArg = Arg(inst, "road_paint", -1);
        const bool paintRoad = paintArg.IsVec() && paintArg.AsVec4(roadPaint);
        const bool snowCover = data->spec.palette == "polar" && Arg(inst, "snow_cover", -1).IsTruthy();

        // Use the same slope at shared vertices, including those on a biome boundary.
        // Position, collision and gameplay biomes still come from the original mesh.
        const bool blend = Arg(inst, "biome_blend", -1).IsTruthy();
        const bool blendRoad = blend && detail && paintRoad && snowCover;
        uint32_t faceBase = 0;
        if (blendRoad && sceneResult_ && suppressSceneNodes_ == 0)
        {
            if (auto* owner = CurrentSceneOwner())
            {
                faceBase = owner->terrainFaceCount;
                owner->terrainFaceCount += static_cast<uint32_t>(data->cellFlags.size() * 2);
            }
        }
        const double cell = glm::length(data->spec.size / glm::dvec2(data->spec.cells)) / std::sqrt(2.0);
        const float width = static_cast<float>(std::clamp(Arg(inst, "blend_width", -1).AsNumber(2.5) / cell, 0.05, 2.0));
        TriSoup terrainNormals;
        const auto gridIndex = [&](int x, int y) { return static_cast<size_t>(y) * data->vertsX + x; };
        if (snowCover || blend)
        {
            terrainNormals.resize(data->verts.size());
            for (int y = 0; y < data->vertsY; ++y)
            {
                for (int x = 0; x < data->vertsX; ++x)
                {
                    const glm::dvec3 dx = data->verts[gridIndex(std::min(x + 1, data->vertsX - 1), y)] -
                                          data->verts[gridIndex(std::max(x - 1, 0), y)];
                    const glm::dvec3 dy = data->verts[gridIndex(x, std::min(y + 1, data->vertsY - 1))] -
                                          data->verts[gridIndex(x, std::max(y - 1, 0))];
                    terrainNormals[gridIndex(x, y)] = glm::normalize(glm::cross(dx, dy));
                }
            }
        }

        GeomList out;
        auto emit = [&](const FTerrainData::ColoredTris& src, bool water, bool decal, const glm::vec4* colorOverride,
                        const char* nameOverride)
        {
            if (src.tris.empty() || (blendRoad && src.materialName == "terrain_road_verge"))
                return;
            TriSoup soup = src.tris; // MakeGeom consumes; cached data stays intact
            const glm::dvec4 surfaceColor = water && hasWaterColor ? waterColor
                                          : colorOverride ? glm::dvec4(*colorOverride) : glm::dvec4(src.color);
            std::string materialName = nameOverride ? std::string(nameOverride) : src.materialName;
            const bool mountainSnow = snowCover && !water && !decal &&
                (materialName == "terrain_snow_crust" || materialName == "terrain_snow_deep" ||
                 materialName == "terrain_snow" || materialName == "terrain_rock" || materialName == "terrain_rock_high");
            TriSoup normals;
            const bool blendLand = blend && !water && !decal && materialName != "terrain_skirt";
            if (mountainSnow || blendLand)
            {
                const glm::dvec2 toGrid = glm::dvec2(data->spec.cells) / data->spec.size;
                normals.reserve(soup.size());
                for (const glm::dvec3& point : soup)
                {
                    // Grid jitter stays within half a cell, so nearest recovers the source vertex.
                    const glm::ivec2 grid(glm::round((glm::dvec2(point) + data->spec.size * 0.5) * toGrid));
                    const glm::ivec2 clamped = glm::clamp(grid, glm::ivec2(0), data->spec.cells);
                    normals.push_back(terrainNormals[gridIndex(clamped.x, clamped.y)]);
                }
                if (mountainSnow) materialName = "terrain_mountain_snow";
            }
            GeomList part = MakeGeom(std::move(soup), xform, surfaceColor, true, (mountainSnow || blendLand) ? &normals : nullptr);
            for (ColoredSoup& cs : part)
            {
                cs.faceted = true;
                if (blendLand) cs.material.biomeBlend = width;
                cs.terrainWater = water;
                cs.terrainDecal = decal;
                if (blendRoad && !src.terrainFaces.empty())
                {
                    cs.terrainFaces = src.terrainFaces;
                    for (auto& face : cs.terrainFaces) face += faceBase;
                }
                if (!src.roadUvs.empty())
                {
                    cs.roadUvs = src.roadUvs;
                    if (glm::determinant(glm::dmat3(xform)) < 0.0)
                        for (size_t i = 0; i + 2 < cs.roadUvs.size(); i += 3)
                            std::swap(cs.roadUvs[i + 1], cs.roadUvs[i + 2]);
                }
                cs.materialName = materialName;
                if (water && hasWaterMaterial)
                {
                    cs.material = waterMaterial;
                }
                else if (mountainSnow)
                {
                    cs.material.mountainSnow = true;
                }
                else if (detail && (!water || data->spec.palette == "polar"))
                {
                    const bool approach = materialName == "terrain_road_approach";
                    if (paintRoad && (approach || materialName == "terrain_road_snow") && !cs.roadUvs.empty())
                    {
                        std::string error;
                        if (auto texture = MakeTexturePrint(approach ? "haul_approach" : "haul_marked", error))
                        {
                            texture->scale = 12.0f;
                            cs.material.decalRepeat = texture->scale;
                            cs.material.roadSnow = snowCover;
                            cs.material.texture = std::move(texture);
                            cs.material.roughness = 0.88f;
                            cs.color = roadPaint;
                            continue;
                        }
                        Warn("gk_terrain.road_paint", error);
                    }
                    ApplyTerrainPrint(approach ? "terrain_road_snow" : materialName, cs.material);
                }
            }
            AppendMove(out, std::move(part));
        };
        for (const FTerrainData::ColoredTris& land : data->landGeom)
        {
            emit(land, false, false, nullptr, nullptr);
        }
        for (const FTerrainData::ColoredTris& bed : data->roadBedGeom)
        {
            if (detail) emit(bed, false, false, nullptr, nullptr);
            else emit(bed, false, false, &data->roadColor, "terrain_road");
        }
        if (detail)
        {
            for (const FTerrainData::ColoredTris& ribbon : data->roadDecalGeom)
            {
                emit(ribbon, false, true, nullptr, nullptr);
            }
        }
        for (const FTerrainData::ColoredTris& water : data->waterGeom)
        {
            emit(water, true, false, nullptr, nullptr);
        }

        // Record the terrain payload for the loader (TerrainComponent). Skip
        // inside CSG evaluation: the geometry gets consumed by the boolean and
        // no longer matches the heightfield.
        if (sceneResult_ && suppressSceneNodes_ == 0)
        {
            SceneTerrain payload;
            payload.data = data;
            payload.xform = xform;
            if (SceneNodeBuild* owner = CurrentSceneOwner())
            {
                payload.ownerInstanceId = owner->instanceId;
            }
            else
            {
                payload.ownerInstanceId = topLevelFallbackInstanceId_;
            }
            sceneResult_->terrains.push_back(std::move(payload));
        }
        return out;
    }

    GeomList Evaluator::EvalLinearExtrude(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color,
                                          bool hasColor)
    {
        const double height = Arg(inst, "height", 0).AsNumber(1.0);
        const bool center = Arg(inst, "center", -1).IsTruthy();
        const double fn = ctx_.GetNumber("$fn", 0.0);

        GeomList out;

        // text() children: shaped via FreeType into their own geometry.
        for (const StmtPtr& cptr : inst.children)
        {
            if (!cptr || cptr->kind != StmtKind::Instance || cptr->name != "text")
                continue;
            const Stmt& child = *cptr;
            if (!ScadText::Available())
            {
                Warn("text", "text() unavailable (no FreeType backend); skipped");
                continue;
            }
            const Value tv = Arg(child, "text", 0);
            const std::string str = (tv.type == Value::Type::Str) ? tv.str : std::string();
            const double tsize = Arg(child, "size", 1).AsNumber(10.0);
            const Value ha = Arg(child, "halign", -1);
            const Value va = Arg(child, "valign", -1);
            const std::string halign = (ha.type == Value::Type::Str) ? ha.str : "left";
            const std::string valign = (va.type == Value::Type::Str) ? va.str : "baseline";
            TriSoup soup;
            if (!str.empty() && ScadText::BuildText(str, tsize, halign, valign, height, center, fn, soup))
            {
                AppendMove(out, MakeGeom(std::move(soup), xform, color, hasColor));
            }
        }

        // 2D shape children (concave + holes + nested transforms) via earcut.
        std::vector<std::vector<glm::dvec2>> contours;
        Collect2D(inst.children, glm::dmat3(1.0), contours);
        if (!contours.empty())
        {
            TriSoup soup;
            if (ScadTess::Available())
            {
                ScadTess::ExtrudeEvenOdd(contours, height, center, soup);
            }
            else
            {
                for (const std::vector<glm::dvec2>& c : contours)
                {
                    ScadGeometry::ExtrudePolygon(c, height, center, soup);
                }
            }
            AppendMove(out, MakeGeom(std::move(soup), xform, color, hasColor));
        }
        return out;
    }

    glm::dmat3 Evaluator::Translate2D(double tx, double ty)
    {
        glm::dmat3 m(1.0);
        m[2] = glm::dvec3(tx, ty, 1.0);
        return m;
    }

    glm::dmat3 Evaluator::Scale2D(double sx, double sy)
    {
        glm::dmat3 m(1.0);
        m[0][0] = sx;
        m[1][1] = sy;
        return m;
    }

    glm::dmat3 Evaluator::Rot2D(double rad)
    {
        const double c = std::cos(rad);
        const double s = std::sin(rad);
        glm::dmat3 m(1.0);
        m[0] = glm::dvec3(c, s, 0.0);
        m[1] = glm::dvec3(-s, c, 0.0);
        return m;
    }

    glm::dvec2 Evaluator::Apply2D(const glm::dmat3& m, const glm::dvec2& p)
    {
        const glm::dvec3 r = m * glm::dvec3(p.x, p.y, 1.0);
        return glm::dvec2(r.x, r.y);
    }

    void Evaluator::Collect2D(const Scope& children, const glm::dmat3& m, std::vector<std::vector<glm::dvec2>>& out)
    {
        DefinitionFrameGuard definitionFrame(*this);
        RegisterLocalDefinitions(children);

        for (const StmtPtr& sp : children)
        {
            if (!sp)
                continue;
            if (sp->kind == StmtKind::Assign)
            {
                ctx_.Set(sp->name, EvalExpr(sp->value));
                continue;
            }
            if (sp->kind != StmtKind::Instance)
                continue;
            const Stmt& c = *sp;
            if (c.modifiers.find('*') != std::string::npos)
                continue;
            std::optional<ContextFrameGuard> specialFrame;
            BindCallSpecialVariables(c, specialFrame);

            if (c.name == "translate")
            {
                glm::dvec3 t(0.0);
                Arg(c, "v", 0).AsVec3(t);
                Collect2D(c.children, m * Translate2D(t.x, t.y), out);
            }
            else if (c.name == "scale")
            {
                glm::dvec3 s(1.0);
                const Value v = Arg(c, "v", 0);
                if (v.IsNumber())
                    s = glm::dvec3(v.num);
                else
                    v.AsVec3(s);
                Collect2D(c.children, m * Scale2D(s.x, s.y), out);
            }
            else if (c.name == "rotate")
            {
                const Value a0 = Arg(c, "a", 0);
                double deg = 0.0;
                if (a0.type == Value::Type::Vec)
                {
                    glm::dvec3 e(0.0);
                    a0.AsVec3(e);
                    deg = e.z;
                }
                else
                    deg = a0.AsNumber(0.0);
                Collect2D(c.children, m * Rot2D(deg * kDeg2Rad), out);
            }
            else if (c.name == "union" || c.name == "group")
            {
                Collect2D(c.children, m, out);
            }
            else if (c.name == "circle")
            {
                const double r = ResolveRadius(c, "r", "d", 1.0);
                const int frag = ScadGeometry::Fragments(r, ctx_.GetNumber("$fn", 0.0), ctx_.GetNumber("$fa", 12.0),
                                                         ctx_.GetNumber("$fs", 2.0));
                std::vector<glm::dvec2> poly;
                poly.reserve(frag);
                for (int i = 0; i < frag; ++i)
                {
                    const double a = 2.0 * kPi * static_cast<double>(i) / static_cast<double>(frag);
                    poly.push_back(Apply2D(m, glm::dvec2(r * std::cos(a), r * std::sin(a))));
                }
                out.push_back(std::move(poly));
            }
            else if (c.name == "square")
            {
                const Value sz = Arg(c, "size", 0);
                glm::dvec2 s(1.0, 1.0);
                if (sz.IsNumber())
                    s = glm::dvec2(sz.num);
                else
                {
                    glm::dvec3 v(1.0);
                    sz.AsVec3(v);
                    s = glm::dvec2(v.x, v.y);
                }
                const bool sc = Arg(c, "center", 1).IsTruthy();
                const glm::dvec2 o = sc ? -s * 0.5 : glm::dvec2(0.0);
                std::vector<glm::dvec2> poly = {Apply2D(m, o), Apply2D(m, glm::dvec2(o.x + s.x, o.y)),
                                                Apply2D(m, glm::dvec2(o.x + s.x, o.y + s.y)),
                                                Apply2D(m, glm::dvec2(o.x, o.y + s.y))};
                out.push_back(std::move(poly));
            }
            else if (c.name == "polygon")
            {
                const Value pts = Arg(c, "points", 0);
                if (pts.type == Value::Type::Vec)
                {
                    std::vector<glm::dvec2> all;
                    all.reserve(pts.Elements().size());
                    for (const Value& p : pts.Elements())
                    {
                        glm::dvec3 v(0.0);
                        p.AsVec3(v);
                        all.push_back(Apply2D(m, glm::dvec2(v.x, v.y)));
                    }
                    const Value paths = Arg(c, "paths", 1);
                    if (paths.type == Value::Type::Vec && !paths.Elements().empty())
                    {
                        // Each path is an index loop into points (outer + holes).
                        for (const Value& path : paths.Elements())
                        {
                            if (path.type != Value::Type::Vec)
                                continue;
                            std::vector<glm::dvec2> ring;
                            for (const Value& iv : path.Elements())
                            {
                                const int idx = static_cast<int>(iv.AsNumber(0.0));
                                if (idx >= 0 && idx < static_cast<int>(all.size()))
                                    ring.push_back(all[idx]);
                            }
                            if (ring.size() >= 3)
                                out.push_back(std::move(ring));
                        }
                    }
                    else if (all.size() >= 3)
                    {
                        out.push_back(std::move(all));
                    }
                }
            }
            else
            {
                StmtPtr found = FindModule(c.name);
                if (found && depth_ < options_.maxRecursionDepth)
                {
                    ++depth_;
                    ctx_.Push();
                    BindParams(found->params, c.args);
                    Collect2D(found->body, m, out);
                    ctx_.Pop();
                    --depth_;
                }
            }
        }
    }

    GeomList Evaluator::EvalRotateExtrude(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color,
                                          bool hasColor)
    {
        const double angle = Arg(inst, "angle", 0).AsNumber(360.0);
        const double fn = ctx_.GetNumber("$fn", 0.0);
        const double fa = ctx_.GetNumber("$fa", 12.0);
        const double fs = ctx_.GetNumber("$fs", 2.0);

        std::vector<std::vector<glm::dvec2>> profiles;
        Collect2D(inst.children, glm::dmat3(1.0), profiles);
        if (profiles.empty())
            return {};

        double maxR = 0.0;
        for (const auto& prof : profiles)
        {
            for (const glm::dvec2& p : prof)
                maxR = std::max(maxR, p.x);
        }
        const int base = ScadGeometry::Fragments(maxR, fn, fa, fs);
        const int segs = (angle >= 359.999)
            ? base
            : std::max(2, static_cast<int>(std::ceil(static_cast<double>(base) * angle / 360.0)));

        TriSoup soup;
        ScadGeometry::BuildRotateExtrude(profiles, angle, segs, soup);
        return MakeGeom(std::move(soup), xform, color, hasColor);
    }

    Value Evaluator::Arg(const Stmt& inst, const char* name, int posIndex)
    {
        for (const CallArg& a : inst.args)
        {
            if (a.name == name)
                return EvalExpr(a.value);
        }
        if (posIndex >= 0)
        {
            int p = 0;
            for (const CallArg& a : inst.args)
            {
                if (!a.name.empty())
                    continue;
                if (p == posIndex)
                    return EvalExpr(a.value);
                ++p;
            }
        }
        return Value();
    }

    double Evaluator::ResolveRadius(const Stmt& inst, const char* rName, const char* dName, double fallback)
    {
        for (const CallArg& a : inst.args)
        {
            if (a.name == rName)
                return EvalExpr(a.value).AsNumber(fallback);
        }
        for (const CallArg& a : inst.args)
        {
            if (a.name == dName)
                return EvalExpr(a.value).AsNumber(fallback * 2.0) * 0.5;
        }
        return fallback;
    }

    glm::dmat4 Evaluator::BuildRotate(const Stmt& inst)
    {
        const Value a0 = Arg(inst, "a", 0);
        if (a0.type == Value::Type::Vec)
        {
            glm::dvec3 deg(0.0);
            a0.AsVec3(deg);
            return EulerRotation(deg);
        }
        if (a0.IsNumber())
        {
            glm::dvec3 axis(0, 0, 1);
            const Value v = Arg(inst, "v", 1);
            if (v.type == Value::Type::Vec)
                v.AsVec3(axis);
            if (glm::dot(axis, axis) < 1e-12)
                axis = glm::dvec3(0, 0, 1);
            return glm::rotate(glm::dmat4(1.0), a0.num * kDeg2Rad, glm::normalize(axis));
        }
        return glm::dmat4(1.0);
    }

    glm::dmat4 Evaluator::BuildMirror(const glm::dvec3& nrm)
    {
        const double len2 = glm::dot(nrm, nrm);
        if (len2 < 1e-12)
            return glm::dmat4(1.0);
        const glm::dvec3 n = nrm / std::sqrt(len2);
        glm::dmat4 m(1.0);
        for (int i = 0; i < 3; ++i)
        {
            for (int j = 0; j < 3; ++j)
            {
                m[j][i] = ((i == j) ? 1.0 : 0.0) - 2.0 * n[i] * n[j];
            }
        }
        return m;
    }

    glm::dmat4 Evaluator::BuildMultmatrix(const Stmt& inst)
    {
        const Value m = Arg(inst, "m", 0);
        if (m.type != Value::Type::Vec)
            return glm::dmat4(1.0);
        glm::dmat4 out(1.0);
        for (size_t row = 0; row < m.Elements().size() && row < 4; ++row)
        {
            const Value& r = m.Elements()[row];
            if (r.type != Value::Type::Vec)
                continue;
            for (size_t col = 0; col < r.Elements().size() && col < 4; ++col)
            {
                out[static_cast<int>(col)][static_cast<int>(row)] = r.Elements()[col].AsNumber(0.0);
            }
        }
        return out;
    }

    bool Evaluator::ResolveColor(const Stmt& inst, glm::dvec4& out)
    {
        const Value c = Arg(inst, "c", 0);
        if (c.type == Value::Type::Vec)
        {
            out = glm::dvec4(0.0, 0.0, 0.0, 1.0);
            c.AsVec4(out);
        }
        else if (c.type == Value::Type::Str)
        {
            out = NamedColor(c.str);
        }
        else
        {
            return false;
        }
        const Value alpha = Arg(inst, "alpha", 1);
        if (alpha.IsNumber())
            out.a = alpha.num;
        return true;
    }

    bool Evaluator::ResolveMaterialColor(const Stmt& inst, glm::dvec4& out)
    {
        const Value c = Arg(inst, "c", 0);
        if (c.type == Value::Type::Vec)
        {
            out = glm::dvec4(0.0, 0.0, 0.0, 1.0);
            c.AsVec4(out);
        }
        else if (c.type == Value::Type::Str)
        {
            out = NamedColor(c.str);
        }
        else
        {
            return false;
        }

        const Value alpha = Arg(inst, "alpha", -1);
        if (alpha.IsNumber())
        {
            out.a = alpha.num;
        }
        return true;
    }

    const ExprPtr& Evaluator::ColorArgExpr(const Stmt& inst) const
    {
        static const ExprPtr empty;
        int positional = 0;
        for (const CallArg& a : inst.args)
        {
            if (a.name == "c")
            {
                return a.value;
            }
            if (a.name.empty())
            {
                if (positional == 0)
                {
                    return a.value;
                }
                ++positional;
            }
        }
        return empty;
    }

    std::string Evaluator::MaterialNameFromExpr(const ExprPtr& expr) const
    {
        if (!expr)
        {
            return "";
        }

        switch (expr->kind)
        {
        case ExprKind::Ident:
        case ExprKind::Str:
            return expr->str;
        case ExprKind::Call:
            return expr->str;
        case ExprKind::Index:
        case ExprKind::Member:
            return expr->list.empty() ? std::string() : MaterialNameFromExpr(expr->list[0]);
        default:
            return "";
        }
    }

    std::string Evaluator::ResolveColorName(const Stmt& inst) const { return MaterialNameFromExpr(ColorArgExpr(inst)); }

    glm::dvec4 Evaluator::NamedColor(const std::string& nameIn)
    {
        std::string n;
        n.reserve(nameIn.size());
        for (char ch : nameIn)
            n.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        if (n == "red")
            return {1, 0, 0, 1};
        if (n == "green")
            return {0, 0.5, 0, 1};
        if (n == "blue")
            return {0, 0, 1, 1};
        if (n == "white")
            return {1, 1, 1, 1};
        if (n == "black")
            return {0, 0, 0, 1};
        if (n == "gray" || n == "grey")
            return {0.5, 0.5, 0.5, 1};
        if (n == "yellow")
            return {1, 1, 0, 1};
        if (n == "orange")
            return {1, 0.65, 0, 1};
        if (n == "brown")
            return {0.65, 0.16, 0.16, 1};
        return {0.78, 0.78, 0.78, 1};
    }
} // namespace Assets::Scad::EvalDetail
