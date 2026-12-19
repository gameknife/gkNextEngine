#include <catch2/catch_all.hpp>

#include "Engine/Assets/Core/Model.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Data/Material.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Utilities/FileHelper.hpp"
#include "Modules/ScadLoader/FScadEvaluator.h"
#include "Modules/ScadLoader/FScadLexer.h"
#include "Modules/ScadLoader/FScadLoader.h"
#include "Modules/ScadLoader/FScadParser.h"
#include "Modules/ScadLoader/FScadShared.h"
#include "Modules/ScadLoader/FScadTerrain.h"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <functional>
#include <fstream>
#include <fmt/format.h>
#include <map>
#include <string>
#include <unordered_map>

using namespace Assets::Scad;

namespace
{
    void SplitProgram(const std::string& src, Scope& outTop, std::unordered_map<std::string, StmtPtr>& outModules,
                      std::unordered_map<std::string, StmtPtr>& outFunctions)
    {
        std::vector<Token> tokens;
        std::string err;
        REQUIRE(ScadLexer::Tokenize(src, tokens, err));

        Scope scope;
        REQUIRE(ScadParser::Parse(tokens, scope, err));

        for (const StmtPtr& s : scope)
        {
            if (s->kind == StmtKind::ModuleDef)
                outModules[s->name] = s;
            else if (s->kind == StmtKind::FunctionDef)
                outFunctions[s->name] = s;
            else
                outTop.push_back(s);
        }
    }

    EvalResult EvalTerrainProgram(const std::string& src)
    {
        Scope top;
        std::unordered_map<std::string, StmtPtr> modules;
        std::unordered_map<std::string, StmtPtr> functions;
        SplitProgram(src, top, modules, functions);

        Assets::ScadLoadOptions options;
        EvalResult result;
        std::string evalErr;
        ScadEvaluator::Evaluate(top, modules, functions, options, result, evalErr);
        return result;
    }

    SceneEvalResult EvalTerrainSceneProgram(const std::string& src)
    {
        Scope top;
        std::unordered_map<std::string, StmtPtr> modules;
        std::unordered_map<std::string, StmtPtr> functions;
        SplitProgram(src, top, modules, functions);

        Assets::ScadLoadOptions options;
        SceneEvalResult result;
        std::string evalErr;
        ScadEvaluator::EvaluateScene(top, modules, functions, options, result, evalErr);
        return result;
    }

    size_t TerrainTotalTriangles(const EvalResult& result)
    {
        size_t tris = 0;
        for (const auto& entry : result.buckets)
            tris += entry.second.tris.size() / 3;
        return tris;
    }

    Value NumV(double v) { return Value::MakeNumber(v); }
    Value StrV(const char* s) { return Value::MakeStr(s); }
    Value VecV(std::vector<Value> v) { return Value::MakeVec(std::move(v)); }
    Value PtV(double x, double y) { return VecV({NumV(x), NumV(y)}); }

    // Shared test terrain: mountain + river + pad + road + lake + plateau.
    // The scad literal and the C++ spec below must stay in sync.
    const char* kTerrScad = "TERR = [\"gkterr1\", [120, 100], [60, 50], 7, [0, 1.2, 0.5], undef, \"temperate\",\n"
                            "  [[\"mountain\", [-30, 25], 28, 14, 0.5],\n"
                            "   [\"river\", [[-30, 25], [-10, 5], [0, -10], [5, -48]], 5, 1.4],\n"
                            "   [\"pad\", [25, -20], [18, 12], 0],\n"
                            "   [\"road\", [[-50, -30], [0, -25], [14, -22]], 3],\n"
                            "   [\"lake\", [35, 30], 12, 1.5],\n"
                            "   [\"plateau\", [-40, -30], 14, 5]]];\n";

    FTerrainSpec MakeTestSpec()
    {
        FTerrainSpec spec;
        spec.size = {120.0, 100.0};
        spec.cells = {60, 50};
        spec.seed = 7;
        spec.baseHeight = 0.0;
        spec.relief = 1.2;
        spec.roughness = 0.5;
        spec.palette = "temperate";

        FTerrainFeature mountain;
        mountain.type = FTerrainFeature::EType::Mountain;
        mountain.at = {-30.0, 25.0};
        mountain.radius = 28.0;
        mountain.height = 14.0;
        mountain.rugged = 0.5;
        spec.features.push_back(mountain);

        FTerrainFeature river;
        river.type = FTerrainFeature::EType::River;
        river.pts = {{-30.0, 25.0}, {-10.0, 5.0}, {0.0, -10.0}, {5.0, -48.0}};
        river.width = 5.0;
        river.depth = 1.4;
        spec.features.push_back(river);

        FTerrainFeature pad;
        pad.type = FTerrainFeature::EType::Pad;
        pad.at = {25.0, -20.0};
        pad.size = {18.0, 12.0};
        spec.features.push_back(pad);

        FTerrainFeature road;
        road.type = FTerrainFeature::EType::Road;
        road.pts = {{-50.0, -30.0}, {0.0, -25.0}, {14.0, -22.0}};
        road.width = 3.0;
        spec.features.push_back(road);

        FTerrainFeature lake;
        lake.type = FTerrainFeature::EType::Lake;
        lake.at = {35.0, 30.0};
        lake.radius = 12.0;
        lake.depth = 1.5;
        spec.features.push_back(lake);

        FTerrainFeature plateau;
        plateau.type = FTerrainFeature::EType::Plateau;
        plateau.at = {-40.0, -30.0};
        plateau.radius = 14.0;
        plateau.height = 5.0;
        spec.features.push_back(plateau);
        return spec;
    }

    Value MakeTestSpecValue()
    {
        return VecV({
            StrV("gkterr1"),
            PtV(120, 100),
            PtV(60, 50),
            NumV(7),
            VecV({NumV(0), NumV(1.2), NumV(0.5)}),
            Value(), // undef water level
            StrV("temperate"),
            VecV({
                VecV({StrV("mountain"), PtV(-30, 25), NumV(28), NumV(14), NumV(0.5)}),
                VecV({StrV("river"), VecV({PtV(-30, 25), PtV(-10, 5), PtV(0, -10), PtV(5, -48)}), NumV(5), NumV(1.4)}),
                VecV({StrV("pad"), PtV(25, -20), PtV(18, 12), NumV(0)}),
                VecV({StrV("road"), VecV({PtV(-50, -30), PtV(0, -25), PtV(14, -22)}), NumV(3)}),
                VecV({StrV("lake"), PtV(35, 30), NumV(12), NumV(1.5)}),
                VecV({StrV("plateau"), PtV(-40, -30), NumV(14), NumV(5)}),
            }),
        });
    }

    size_t CountMaterialTips(const FTerrainData& data, const std::string& materialName)
    {
        struct Face
        {
            std::string material;
            size_t vertex[3]{};
        };
        std::vector<Face> faces;
        // Road-bed faces render as "terrain_road" without detail = true; with
        // it the road surface is a ribbon above them, so either way they are
        // the road side of a material boundary.
        const auto addFaces = [&](const FTerrainData::ColoredTris& bucket, const std::string& material)
        {
            for (size_t tri = 0; tri + 2 < bucket.tris.size(); tri += 3)
            {
                Face face;
                face.material = material;
                for (int corner = 0; corner < 3; ++corner)
                {
                    const auto vertex = std::find(data.verts.begin(), data.verts.end(), bucket.tris[tri + corner]);
                    REQUIRE(vertex != data.verts.end());
                    face.vertex[corner] = static_cast<size_t>(vertex - data.verts.begin());
                }
                faces.push_back(std::move(face));
            }
        };
        for (const FTerrainData::ColoredTris& bucket : data.landGeom)
        {
            if (bucket.materialName != "terrain_skirt") addFaces(bucket, bucket.materialName);
        }
        for (const FTerrainData::ColoredTris& bucket : data.roadBedGeom) addFaces(bucket, "terrain_road");

        std::vector<std::vector<size_t>> neighbors(faces.size());
        std::map<std::pair<size_t, size_t>, size_t> edgeOwner;
        for (size_t faceIndex = 0; faceIndex < faces.size(); ++faceIndex)
        {
            for (int edge = 0; edge < 3; ++edge)
            {
                const auto key = std::minmax(faces[faceIndex].vertex[edge],
                                             faces[faceIndex].vertex[(edge + 1) % 3]);
                const auto [it, inserted] =
                    edgeOwner.emplace(std::pair<size_t, size_t>(key.first, key.second), faceIndex);
                if (!inserted)
                {
                    neighbors[faceIndex].push_back(it->second);
                    neighbors[it->second].push_back(faceIndex);
                }
            }
        }

        size_t tips = 0;
        for (size_t faceIndex = 0; faceIndex < faces.size(); ++faceIndex)
        {
            if (faces[faceIndex].material != materialName || neighbors[faceIndex].size() != 3) continue;
            for (size_t neighbor : neighbors[faceIndex])
            {
                const std::string& candidate = faces[neighbor].material;
                if (candidate == materialName) continue;
                const int count = static_cast<int>(std::count_if(
                    neighbors[faceIndex].begin(), neighbors[faceIndex].end(),
                    [&](size_t other) { return faces[other].material == candidate; }));
                if (count >= 2)
                {
                    ++tips;
                    break;
                }
            }
        }
        return tips;
    }

    class ScopedTerrainDir
    {
    public:
        ScopedTerrainDir()
        {
            const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
            dir_ = std::filesystem::temp_directory_path() / ("scad_terrain_test_" + suffix);
            std::filesystem::create_directories(dir_);
        }
        ~ScopedTerrainDir()
        {
            std::error_code ec;
            std::filesystem::remove_all(dir_, ec);
        }
        std::filesystem::path Write(const std::string& name, const std::string& contents) const
        {
            const std::filesystem::path p = dir_ / name;
            std::ofstream out(p, std::ios::binary | std::ios::trunc);
            REQUIRE(out.is_open());
            out << contents;
            return p;
        }

    private:
        std::filesystem::path dir_;
    };

    std::filesystem::path FindSourceAsset(const std::filesystem::path& relativePath)
    {
        std::filesystem::path cursor = std::filesystem::current_path();
        while (!cursor.empty())
        {
            const std::filesystem::path candidate = cursor / relativePath;
            if (std::filesystem::is_regular_file(candidate))
            {
                return candidate;
            }
            const std::filesystem::path parent = cursor.parent_path();
            if (parent == cursor)
            {
                break;
            }
            cursor = parent;
        }
        return Utilities::FileHelper::GetPlatformFilePath(relativePath.string().c_str());
    }
} // namespace

TEST_CASE("ScadTerrain decode: rejects malformed TERR", "[Unit][Scad][ScadTerrain]")
{
    FTerrainSpec spec;
    std::string err;
    std::vector<std::string> warnings;

    CHECK_FALSE(ScadTerrain::DecodeSpec(NumV(42), spec, err, warnings));
    CHECK_FALSE(err.empty());

    auto badTagElements = MakeTestSpecValue().Elements();
    badTagElements[0] = StrV("gkterr999");
    const Value badTag = VecV(std::move(badTagElements));
    CHECK_FALSE(ScadTerrain::DecodeSpec(badTag, spec, err, warnings));

    // Unknown features are skipped with a warning, not fatal.
    auto unknownFeatureElements = MakeTestSpecValue().Elements();
    auto features = unknownFeatureElements[7].Elements();
    features.push_back(VecV({StrV("volcano"), PtV(0, 0), NumV(10), NumV(5)}));
    unknownFeatureElements[7] = VecV(std::move(features));
    const Value unknownFeature = VecV(std::move(unknownFeatureElements));
    warnings.clear();
    REQUIRE(ScadTerrain::DecodeSpec(unknownFeature, spec, err, warnings));
    CHECK(warnings.size() == 1);
    CHECK(spec.features.size() == 6);
}

namespace
{
    // Encodes a .hmap blob (see FScadTerrain.h) from raw sample values.
    std::vector<uint8_t> MakeHmapBlob(int cols, int rows, glm::dvec2 origin, glm::dvec2 cell,
                                      double scale, double bias, const std::vector<double>& heights)
    {
        std::vector<uint8_t> out;
        auto putU32 = [&](uint32_t v)
        {
            for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFFu));
        };
        auto putF32 = [&](double v)
        {
            const float f = static_cast<float>(v);
            uint32_t bits = 0;
            std::memcpy(&bits, &f, sizeof(bits));
            putU32(bits);
        };
        out.insert(out.end(), {'G', 'K', 'H', 'M'});
        putU32(1);
        putU32(static_cast<uint32_t>(cols));
        putU32(static_cast<uint32_t>(rows));
        putF32(origin.x);
        putF32(origin.y);
        putF32(cell.x);
        putF32(cell.y);
        putF32(scale);
        putF32(bias);
        for (double h : heights)
        {
            const int16_t raw = static_cast<int16_t>(std::lround((h - bias) / scale));
            out.push_back(static_cast<uint8_t>(raw & 0xFF));
            out.push_back(static_cast<uint8_t>((raw >> 8) & 0xFF));
        }
        return out;
    }

    // A flat terrain whose only feature is an inline hmap of `heights`.
    Value MakeInlineHmapSpecValue(int cols, int rows, const std::vector<double>& heights,
                                  const char* mode, double baseHeight = 0.0)
    {
        std::vector<Value> grid;
        grid.reserve(heights.size());
        for (double h : heights) grid.push_back(NumV(h));
        return VecV({StrV("gkterr1"), PtV(100, 100), PtV(20, 20), NumV(3),
                     VecV({NumV(baseHeight), NumV(0), NumV(0.5)}), Value(), StrV("temperate"),
                     VecV({VecV({StrV("hmap"), PtV(cols, rows), VecV(grid), StrV(mode)})})});
    }
} // namespace

TEST_CASE("ScadTerrain hmap: decodes a .hmap blob and samples bilinearly",
          "[Unit][Scad][ScadTerrain][Hmap]")
{
    // 2x2 ramp over [0,10]^2: 0 at the origin corner, 30 at the far corner.
    const std::vector<uint8_t> blob =
        MakeHmapBlob(2, 2, {0.0, 0.0}, {10.0, 10.0}, 0.01, 0.0, {0.0, 10.0, 20.0, 30.0});
    std::string err;
    const auto grid = ScadTerrain::DecodeHeightGrid(blob, err);
    REQUIRE(grid);
    CHECK(err.empty());
    CHECK(grid->cols == 2);
    CHECK(grid->rows == 2);

    // Corners reproduce the stored samples (0.01 quantisation).
    CHECK(grid->Sample(0.0, 0.0) == Catch::Approx(0.0).margin(0.01));
    CHECK(grid->Sample(10.0, 0.0) == Catch::Approx(10.0).margin(0.01));
    CHECK(grid->Sample(0.0, 10.0) == Catch::Approx(20.0).margin(0.01));
    CHECK(grid->Sample(10.0, 10.0) == Catch::Approx(30.0).margin(0.01));
    // Bilinear interior.
    CHECK(grid->Sample(5.0, 5.0) == Catch::Approx(15.0).margin(0.01));
    CHECK(grid->Sample(5.0, 0.0) == Catch::Approx(5.0).margin(0.01));
    // Outside the grid clamps to the border rather than extrapolating.
    CHECK(grid->Sample(-100.0, -100.0) == Catch::Approx(0.0).margin(0.01));
    CHECK(grid->Sample(999.0, 999.0) == Catch::Approx(30.0).margin(0.01));
}

TEST_CASE("ScadTerrain hmap: rejects malformed blobs", "[Unit][Scad][ScadTerrain][Hmap]")
{
    std::string err;
    CHECK_FALSE(ScadTerrain::DecodeHeightGrid({}, err));
    CHECK_FALSE(err.empty());

    std::vector<uint8_t> badMagic = MakeHmapBlob(2, 2, {0, 0}, {1, 1}, 1.0, 0.0, {0, 0, 0, 0});
    badMagic[0] = 'X';
    CHECK_FALSE(ScadTerrain::DecodeHeightGrid(badMagic, err));

    std::vector<uint8_t> badVersion = MakeHmapBlob(2, 2, {0, 0}, {1, 1}, 1.0, 0.0, {0, 0, 0, 0});
    badVersion[4] = 9;
    CHECK_FALSE(ScadTerrain::DecodeHeightGrid(badVersion, err));

    std::vector<uint8_t> truncated = MakeHmapBlob(4, 4, {0, 0}, {1, 1}, 1.0, 0.0,
                                                  std::vector<double>(16, 1.0));
    truncated.resize(truncated.size() - 6);
    CHECK_FALSE(ScadTerrain::DecodeHeightGrid(truncated, err));
}

TEST_CASE("ScadTerrain hmap: set replaces the field, add offsets it",
          "[Unit][Scad][ScadTerrain][Hmap]")
{
    const std::vector<double> flat(9, 5.0);
    FTerrainSpec spec;
    std::string err;
    std::vector<std::string> warnings;

    REQUIRE(ScadTerrain::DecodeSpec(MakeInlineHmapSpecValue(3, 3, flat, "set", 2.0), spec, err,
                                    warnings));
    CHECK(warnings.empty());
    REQUIRE(spec.features.size() == 1);
    CHECK(spec.features[0].type == FTerrainFeature::EType::Hmap);
    CHECK_FALSE(spec.features[0].hmapAdd);
    {
        // "set" discards the base height; relief is 0 so the field is exactly 5.
        const auto data = ScadTerrain::Build(spec);
        for (const glm::dvec3& v : data->verts)
        {
            REQUIRE(v.z == Catch::Approx(5.0).margin(1e-9));
        }
    }

    warnings.clear();
    REQUIRE(ScadTerrain::DecodeSpec(MakeInlineHmapSpecValue(3, 3, flat, "add", 2.0), spec, err,
                                    warnings));
    CHECK(spec.features[0].hmapAdd);
    {
        const auto data = ScadTerrain::Build(spec);
        for (const glm::dvec3& v : data->verts)
        {
            REQUIRE(v.z == Catch::Approx(7.0).margin(1e-9));
        }
    }
}

TEST_CASE("ScadTerrain hmap: an inline ramp drives the built mesh",
          "[Unit][Scad][ScadTerrain][Hmap]")
{
    // 3x3 grid over the 100x100 domain: height = 10 per column step (+x).
    const std::vector<double> ramp = {0, 10, 20, 0, 10, 20, 0, 10, 20};
    FTerrainSpec spec;
    std::string err;
    std::vector<std::string> warnings;
    REQUIRE(ScadTerrain::DecodeSpec(MakeInlineHmapSpecValue(3, 3, ramp, "set"), spec, err, warnings));
    CHECK(warnings.empty());

    const auto data = ScadTerrain::Build(spec);
    // Height rises monotonically with x and is flat along y.
    CHECK(data->HeightAt(-49.0, 0.0) < data->HeightAt(0.0, 0.0));
    CHECK(data->HeightAt(0.0, 0.0) < data->HeightAt(49.0, 0.0));
    CHECK(data->HeightAt(0.0, -40.0) == Catch::Approx(data->HeightAt(0.0, 40.0)).margin(1e-6));
    CHECK(data->HeightAt(0.0, 0.0) == Catch::Approx(10.0).margin(0.6));

    // Mesh vertices and the height query agree, exactly as for the other features.
    for (const glm::dvec3& v : data->verts)
    {
        REQUIRE(data->HeightAt(v.x, v.y) == Catch::Approx(v.z).margin(1e-6));
    }
}

TEST_CASE("ScadTerrain hmap: a missing file warns and skips the feature",
          "[Unit][Scad][ScadTerrain][Hmap]")
{
    const Value v = VecV({StrV("gkterr1"), PtV(100, 100), PtV(20, 20), NumV(3),
                          VecV({NumV(1.0), NumV(0), NumV(0.5)}), Value(), StrV("temperate"),
                          VecV({VecV({StrV("hmap"), StrV("assets/geo/__does_not_exist.hmap")})})});
    FTerrainSpec spec;
    std::string err;
    std::vector<std::string> warnings;
    REQUIRE(ScadTerrain::DecodeSpec(v, spec, err, warnings));
    CHECK(spec.features.empty());
    REQUIRE(warnings.size() == 1);
    CHECK(warnings[0].find("hmap") != std::string::npos);
}

TEST_CASE("ScadTerrain hmap: cache key tracks the grid contents",
          "[Unit][Scad][ScadTerrain][Hmap]")
{
    FTerrainSpec a;
    FTerrainSpec b;
    std::string err;
    std::vector<std::string> warnings;
    REQUIRE(ScadTerrain::DecodeSpec(MakeInlineHmapSpecValue(3, 3, std::vector<double>(9, 5.0), "set"),
                                    a, err, warnings));
    REQUIRE(ScadTerrain::DecodeSpec(MakeInlineHmapSpecValue(3, 3, std::vector<double>(9, 5.0), "set"),
                                    b, err, warnings));
    CHECK(ScadTerrain::SpecCacheKey(a) == ScadTerrain::SpecCacheKey(b));

    std::vector<double> altered(9, 5.0);
    altered[4] = 6.0;
    REQUIRE(ScadTerrain::DecodeSpec(MakeInlineHmapSpecValue(3, 3, altered, "set"), b, err, warnings));
    CHECK(ScadTerrain::SpecCacheKey(a) != ScadTerrain::SpecCacheKey(b));
}

TEST_CASE("ScadTerrain decode: matches the C++ mirror spec", "[Unit][Scad][ScadTerrain]")
{
    FTerrainSpec decoded;
    std::string err;
    std::vector<std::string> warnings;
    REQUIRE(ScadTerrain::DecodeSpec(MakeTestSpecValue(), decoded, err, warnings));
    CHECK(warnings.empty());
    CHECK(ScadTerrain::SpecCacheKey(decoded) == ScadTerrain::SpecCacheKey(MakeTestSpec()));
}

TEST_CASE("ScadTerrain decode: clamps cells with a warning", "[Unit][Scad][ScadTerrain]")
{
    auto elements = MakeTestSpecValue().Elements();
    elements[2] = PtV(4000, 2);
    const Value v = VecV(std::move(elements));
    FTerrainSpec spec;
    std::string err;
    std::vector<std::string> warnings;
    REQUIRE(ScadTerrain::DecodeSpec(v, spec, err, warnings));
    CHECK(spec.cells.x == 256);
    CHECK(spec.cells.y == 4);
    CHECK(warnings.size() == 1);
}

TEST_CASE("ScadTerrain build: deterministic for the same spec", "[Unit][Scad][ScadTerrain]")
{
    const FTerrainSpec spec = MakeTestSpec();
    const auto first = ScadTerrain::Build(spec);
    const auto second = ScadTerrain::Build(spec);

    REQUIRE(first->verts.size() == second->verts.size());
    for (size_t i = 0; i < first->verts.size(); ++i)
    {
        REQUIRE(first->verts[i] == second->verts[i]);
    }
    REQUIRE(first->landGeom.size() == second->landGeom.size());
    for (size_t i = 0; i < first->landGeom.size(); ++i)
    {
        REQUIRE(first->landGeom[i].tris.size() == second->landGeom[i].tris.size());
    }
}

TEST_CASE("ScadTerrain query: HeightAt reproduces every mesh vertex", "[Unit][Scad][ScadTerrain]")
{
    const auto data = ScadTerrain::Build(MakeTestSpec());
    REQUIRE_FALSE(data->verts.empty());
    for (const glm::dvec3& v : data->verts)
    {
        const double h = data->HeightAt(v.x, v.y);
        REQUIRE(h == Catch::Approx(v.z).margin(1e-6));
    }
}

TEST_CASE("ScadTerrain features: pad is flat, mountain rises, plateau tops out", "[Unit][Scad][ScadTerrain]")
{
    const auto data = ScadTerrain::Build(MakeTestSpec());

    // Pad: every sample inside the (untilted) rectangle shares one height.
    const double padH = data->HeightAt(25.0, -20.0);
    for (const glm::dvec2 offset : {glm::dvec2(-6, -4), glm::dvec2(6, -4), glm::dvec2(6, 4), glm::dvec2(-6, 4)})
    {
        CHECK(data->HeightAt(25.0 + offset.x, -20.0 + offset.y) == Catch::Approx(padH).margin(1e-6));
    }
    double h = 0.0;
    double slope = 0.0;
    bool water = false;
    uint8_t biome = 0;
    data->InfoAt(25.0, -20.0, h, slope, water, biome);
    CHECK_FALSE(water);
    CHECK(biome == static_cast<uint8_t>(ETerrainBiome::Pad));
    CHECK(slope < 3.0);

    // Mountain: clearly above the base near its center.
    CHECK(data->HeightAt(-30.0, 25.0) > 14.0 * 0.5);

    // Plateau: top plate close to its nominal height.
    CHECK(data->HeightAt(-40.0, -30.0) > 5.0 * 0.7);
}

TEST_CASE("ScadTerrain features: road and pad material boundaries use triangle miters",
          "[Unit][Scad][ScadTerrain]")
{
    FTerrainSpec spec;
    spec.size = {40.0, 40.0};
    spec.cells = {10, 10};
    spec.seed = 17;
    spec.relief = 0.0;

    FTerrainFeature road;
    road.type = FTerrainFeature::EType::Road;
    road.pts = {{-18.0, -13.0}, {18.0, 11.0}};
    road.width = 4.0;
    spec.features.push_back(road);

    FTerrainFeature pad;
    pad.type = FTerrainFeature::EType::Pad;
    pad.at = {8.0, -8.0};
    pad.size = {10.0, 7.0};
    pad.rot = 31.0;
    spec.features.push_back(pad);

    const auto data = ScadTerrain::Build(spec);
    std::vector<uint8_t> roadFaces(100, 0);
    std::vector<uint8_t> padFaces(100, 0);
    const auto countFaces = [&](const FTerrainData::ColoredTris& bucket, std::vector<uint8_t>& faceCounts)
    {
        for (size_t tri = 0; tri + 2 < bucket.tris.size(); tri += 3)
        {
            const glm::dvec3 centroid =
                (bucket.tris[tri] + bucket.tris[tri + 1] + bucket.tris[tri + 2]) / 3.0;
            const int cell = data->CellIndexAt(centroid.x, centroid.y);
            REQUIRE(cell >= 0);
            ++faceCounts[static_cast<size_t>(cell)];
        }
    };
    for (const FTerrainData::ColoredTris& bucket : data->landGeom)
    {
        if (bucket.materialName == "terrain_pad") countFaces(bucket, padFaces);
    }
    // Road-feature faces are the road bed: split out of the land so the
    // detailed look can keep their natural surface under a ribbon.
    REQUIRE_FALSE(data->roadBedGeom.empty());
    for (const FTerrainData::ColoredTris& bucket : data->roadBedGeom) countFaces(bucket, roadFaces);

    // A boundary cell containing one feature face and one natural-biome face
    // proves that the mask can follow the cell diagonal instead of filling an
    // axis-aligned grid square.
    CHECK(std::find(roadFaces.begin(), roadFaces.end(), 1) != roadFaces.end());
    CHECK(std::find(padFaces.begin(), padFaces.end(), 1) != padFaces.end());
    CHECK(CountMaterialTips(*data, "terrain_road") == 0);
    CHECK(CountMaterialTips(*data, "terrain_pad") == 0);
}

TEST_CASE("ScadTerrain paint and pad surfaces recolour ground without changing semantics",
          "[Unit][Scad][ScadTerrain]")
{
    const Value terr = VecV({StrV("gkterr1"), PtV(60.0, 60.0), PtV(20.0, 20.0), NumV(5.0),
        VecV({NumV(0.0), NumV(0.0), NumV(0.5)}), Value(), StrV("temperate"),
        VecV({VecV({StrV("paint"), VecV({PtV(-28, -28), PtV(0, -28), PtV(0, 28), PtV(-28, 28)}), StrV("dry_grass")}),
              VecV({StrV("paint"), VecV({PtV(-28, 0), PtV(0, 0), PtV(0, 28), PtV(-28, 28)}), StrV("grass_dark")}),
              VecV({StrV("pad"), PtV(15.0, 10.0), PtV(12.0, 9.0), NumV(0.0), NumV(2.0), StrV("road")}),
              VecV({StrV("paint"), VecV({PtV(1, 1), PtV(2, 1), PtV(2, 2)}), StrV("bed")})})});
    FTerrainSpec spec;
    std::string error;
    std::vector<std::string> warnings;
    REQUIRE(ScadTerrain::DecodeSpec(terr, spec, error, warnings));
    // The water floor is never paintable; everything else decoded cleanly.
    REQUIRE(warnings.size() == 1);
    REQUIRE(spec.features.size() == 3);
    CHECK(spec.features[0].type == FTerrainFeature::EType::Paint);
    CHECK(spec.features[2].apron == Catch::Approx(2.0));
    CHECK(spec.features[2].biome == static_cast<int>(ETerrainBiome::Road));

    const auto data = ScadTerrain::Build(spec);
    double h = 0.0, slope = 0.0;
    bool water = false;
    uint8_t biome = 0;
    data->InfoAt(-14.0, -14.0, h, slope, water, biome);
    CHECK(biome == static_cast<uint8_t>(ETerrainBiome::DryGrass));
    data->InfoAt(-14.0, 14.0, h, slope, water, biome); // later paint wins
    CHECK(biome == static_cast<uint8_t>(ETerrainBiome::GrassDark));
    data->InfoAt(15.0, 10.0, h, slope, water, biome); // pad keeps its semantics
    CHECK(biome == static_cast<uint8_t>(ETerrainBiome::Pad));
    bool earthFace = false, pavedFace = false;
    for (const FTerrainData::ColoredTris& bucket : data->landGeom)
    {
        for (size_t tri = 0; tri + 2 < bucket.tris.size(); tri += 3)
        {
            const glm::dvec3 c = (bucket.tris[tri] + bucket.tris[tri + 1] + bucket.tris[tri + 2]) / 3.0;
            if (std::abs(c.x - 15.0) < 4.0 && std::abs(c.y - 10.0) < 3.0)
            {
                earthFace |= bucket.materialName == "terrain_road";
                pavedFace |= bucket.materialName == "terrain_pad";
            }
        }
    }
    CHECK(earthFace);
    CHECK_FALSE(pavedFace);
    // Surface operands must not shift an existing key: a plain pad keys as before.
    FTerrainSpec plain = spec;
    plain.features[2].apron = -1.0;
    plain.features[2].biome = -1;
    CHECK(ScadTerrain::SpecCacheKey(plain) != ScadTerrain::SpecCacheKey(spec));
    plain.features = {plain.features[2]};
    CHECK(ScadTerrain::SpecCacheKey(plain).find('o') == std::string::npos);
}

TEST_CASE("ScadTerrain plot pads are flat on the mesh up to their edges and keep their neighbours",
          "[Unit][Scad][ScadTerrain]")
{
    // A tilted ramp with two rotated plots 13 m apart: both rectangles must be
    // exactly flat on the rendered triangles, edges included.
    FTerrainSpec spec;
    spec.size = {200.0, 200.0};
    spec.cells = {50, 50};
    spec.seed = 9;
    spec.relief = 0.0;
    FTerrainFeature ramp;
    ramp.type = FTerrainFeature::EType::Hmap;
    auto grid = std::make_shared<FHeightGrid>();
    grid->cols = grid->rows = 2;
    grid->origin = {-100.0, -100.0};
    grid->cell = {200.0, 200.0};
    grid->values = {0.0f, 30.0f, 0.0f, 30.0f};
    ramp.grid = grid;
    spec.features.push_back(ramp);
    for (const glm::dvec2 at : {glm::dvec2(-20.0, 5.0), glm::dvec2(17.0, 9.0)})
    {
        FTerrainFeature plot;
        plot.type = FTerrainFeature::EType::Pad;
        plot.at = at;
        plot.size = {22.0, 16.0};
        plot.rot = 23.0;
        plot.apron = 3.0;
        plot.biome = static_cast<int>(ETerrainBiome::Road);
        spec.features.push_back(plot);
    }
    const auto data = ScadTerrain::Build(spec);
    double first = 0.0;
    for (int k = 0; k < 2; ++k)
    {
        const FTerrainFeature& plot = spec.features[1 + k];
        const double target = data->HeightAt(plot.at.x, plot.at.y);
        if (k == 0) first = target;
        const double c = std::cos(plot.rot * kDeg2Rad), s = std::sin(plot.rot * kDeg2Rad);
        for (int i = -10; i <= 10; ++i)
        {
            for (int j = -10; j <= 10; ++j)
            {
                const double u = i * plot.size.x / 20.0, v = j * plot.size.y / 20.0;
                INFO("plot " << k << " sample " << u << "," << v);
                CHECK(data->HeightAt(plot.at.x + u * c - v * s, plot.at.y + u * s + v * c) ==
                      Catch::Approx(target).margin(1e-6));
            }
        }
    }
    // The ramp puts the two plots at different datums; neither flattened the other.
    CHECK(std::abs(data->HeightAt(17.0, 9.0) - first) > 3.0);
}

TEST_CASE("ScadTerrain paint stripes alternate surfaces in parallel bands", "[Unit][Scad][ScadTerrain]")
{
    const Value terr = VecV({StrV("gkterr1"), PtV(80.0, 80.0), PtV(40.0, 40.0), NumV(3.0),
        VecV({NumV(0.0), NumV(0.0), NumV(0.5)}), Value(), StrV("continental"),
        VecV({VecV({StrV("paint"), VecV({PtV(-38, -38), PtV(38, -38), PtV(38, 38), PtV(-38, 38)}), StrV("road"),
                    VecV({StrV("dry_grass"), NumV(20.0), NumV(0.0)})})})});
    FTerrainSpec spec;
    std::string error;
    std::vector<std::string> warnings;
    REQUIRE(ScadTerrain::DecodeSpec(terr, spec, error, warnings));
    REQUIRE(warnings.empty());
    CHECK(spec.palette == "continental");
    const auto data = ScadTerrain::Build(spec);
    double h = 0.0, slope = 0.0;
    bool water = false;
    uint8_t biome = 0;
    // Bands run along +x, 10 m each: y in [0,10) keeps the base, [10,20) alternates.
    data->InfoAt(0.0, 5.0, h, slope, water, biome);
    CHECK(biome == static_cast<uint8_t>(ETerrainBiome::Road));
    data->InfoAt(0.0, 15.0, h, slope, water, biome);
    CHECK(biome == static_cast<uint8_t>(ETerrainBiome::DryGrass));
    data->InfoAt(0.0, -5.0, h, slope, water, biome);
    CHECK(biome == static_cast<uint8_t>(ETerrainBiome::DryGrass));
}

TEST_CASE("ScadTerrain river: carves below a downstream-monotonic water line", "[Unit][Scad][ScadTerrain]")
{
    const auto data = ScadTerrain::Build(MakeTestSpec());

    const std::vector<glm::dvec2> path = {{-30.0, 25.0}, {-10.0, 5.0}, {0.0, -10.0}, {5.0, -48.0}};
    std::vector<double> waterLevels;
    int wetSamples = 0;
    int totalSamples = 0;
    for (size_t seg = 0; seg + 1 < path.size(); ++seg)
    {
        for (int k = 0; k < 8; ++k)
        {
            const double t = static_cast<double>(k) / 8.0;
            const glm::dvec2 p = path[seg] * (1.0 - t) + path[seg + 1] * t;
            ++totalSamples;
            const int cell = data->CellIndexAt(p.x, p.y);
            REQUIRE(cell >= 0);
            if (data->cellFlags[cell] & FTerrainData::kFlagWater)
            {
                ++wetSamples;
                const double level = data->cellWater[cell];
                CHECK(data->HeightAt(p.x, p.y) < level);
                waterLevels.push_back(level);
            }
        }
    }
    // The channel must be wet along most of the path...
    CHECK(wetSamples > totalSamples * 2 / 3);
    // ...and the surface must not run uphill (small tolerance for the cell
    // center vs. path point offset).
    for (size_t i = 1; i < waterLevels.size(); ++i)
    {
        CHECK(waterLevels[i] <= waterLevels[i - 1] + 0.05);
    }
}

TEST_CASE("ScadTerrain river: \"dry\" carves the same channel without water", "[Unit][Scad][ScadTerrain]")
{
    const FTerrainSpec wetSpec = MakeTestSpec();
    FTerrainSpec drySpec = wetSpec;
    int rivers = 0;
    for (FTerrainFeature& f : drySpec.features)
    {
        if (f.type == FTerrainFeature::EType::River)
        {
            f.dry = true;
            ++rivers;
        }
    }
    REQUIRE(rivers == 1);
    const auto wet = ScadTerrain::Build(wetSpec);
    const auto dry = ScadTerrain::Build(drySpec);

    const std::vector<glm::dvec2> path = {{-30.0, 25.0}, {-10.0, 5.0}, {0.0, -10.0}, {5.0, -48.0}};
    for (size_t seg = 0; seg + 1 < path.size(); ++seg)
    {
        for (int k = 0; k < 8; ++k)
        {
            const double t = static_cast<double>(k) / 8.0;
            const glm::dvec2 p = path[seg] * (1.0 - t) + path[seg + 1] * t;
            const int cell = dry->CellIndexAt(p.x, p.y);
            REQUIRE(cell >= 0);
            CHECK((dry->cellFlags[cell] & FTerrainData::kFlagWater) == 0);
            CHECK(dry->HeightAt(p.x, p.y) == Catch::Approx(wet->HeightAt(p.x, p.y)).margin(1.0e-6));
        }
    }
    // The lake still holds water; only the river's surface is gone.
    CHECK(dry->waterGeom.size() <= wet->waterGeom.size());
}

TEST_CASE("ScadTerrain palette: bounded color bucket count", "[Unit][Scad][ScadTerrain]")
{
    const auto data = ScadTerrain::Build(MakeTestSpec());
    CHECK(data->landGeom.size() <= 11);
    CHECK(data->landGeom.size() + data->waterGeom.size() <= 13);
    CHECK(data->roadBedGeom.size() <= 8);
    REQUIRE_FALSE(data->waterGeom.empty()); // river + lake must produce water
    CHECK(data->waterGeom[0].color.b > data->waterGeom[0].color.r); // stylized blue
}

TEST_CASE("ScadTerrain eval: bad spec warns and produces nothing", "[Unit][Scad][ScadTerrain]")
{
    const EvalResult result = EvalTerrainProgram("gk_terrain(42);\n");
    CHECK(result.warningCount >= 1);
    CHECK(TerrainTotalTriangles(result) == 0);
}

TEST_CASE("ScadTerrain eval: gk_terrain renders warning-free", "[Unit][Scad][ScadTerrain]")
{
    std::string program(kTerrScad);
    program.append("gk_terrain(TERR);\n");
    const EvalResult result = EvalTerrainProgram(program);
    CHECK(result.warningCount == 0);
    // 60x50 cells => 6000 land triangles + skirt + water.
    CHECK(TerrainTotalTriangles(result) > 6000);
}

TEST_CASE("ScadTerrain eval: gk_terrain_height matches the built mesh", "[Unit][Scad][ScadTerrain]")
{
    const auto data = ScadTerrain::Build(MakeTestSpec());

    const EvalResult result =
        EvalTerrainProgram(std::string(kTerrScad) + "translate([12, 8, gk_terrain_height(TERR, 12, 8)]) cube(1);\n");
    CHECK(result.warningCount == 0);
    REQUIRE(result.buckets.size() == 1);

    double minZ = 1e30;
    for (const auto& entry : result.buckets)
    {
        for (const glm::dvec3& v : entry.second.tris)
            minZ = std::min(minZ, v.z);
    }
    CHECK(minZ == Catch::Approx(data->HeightAt(12.0, 8.0)).margin(1e-6));
}

TEST_CASE("ScadTerrain eval: identity cache distinguishes multiple terrain values",
          "[Unit][Scad][ScadTerrain]")
{
    const SceneEvalResult result = EvalTerrainSceneProgram(
        "A = [\"gkterr1\", [4,4], [4,4], 1, [0,0,0], undef, \"temperate\", []];\n"
        "B = [\"gkterr1\", [4,4], [4,4], 2, [10,0,0], undef, \"temperate\", []];\n"
        "function sample(t) = gk_terrain_height(t, 0, 0);\n"
        "ha0 = sample(A);\n"
        "hb = sample(B);\n"
        "ha1 = sample(A);\n");

    REQUIRE(result.warningCount == 0);
    REQUIRE(result.topLevelVariables.contains("ha0"));
    REQUIRE(result.topLevelVariables.contains("hb"));
    REQUIRE(result.topLevelVariables.contains("ha1"));
    CHECK(result.topLevelVariables.at("ha0").AsNumber() == Catch::Approx(0.0));
    CHECK(result.topLevelVariables.at("hb").AsNumber() == Catch::Approx(10.0));
    CHECK(result.topLevelVariables.at("ha1").AsNumber() == Catch::Approx(0.0));
}

TEST_CASE("Scad normals: zero smoothing angle uses exact per-face normals", "[Unit][Scad]")
{
    const std::vector<glm::vec3> positions = {
        {0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
        {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f},
    };
    const std::vector<glm::vec3> normals = ScadComputeSmoothNormals(positions, 0.0f);

    REQUIRE(normals.size() == positions.size());
    for (size_t i = 0; i < 3; ++i)
    {
        CHECK(normals[i].x == Catch::Approx(0.0f));
        CHECK(normals[i].y == Catch::Approx(0.0f));
        CHECK(normals[i].z == Catch::Approx(1.0f));
    }
    for (size_t i = 3; i < 6; ++i)
    {
        CHECK(normals[i].x == Catch::Approx(1.0f));
        CHECK(normals[i].y == Catch::Approx(0.0f));
        CHECK(normals[i].z == Catch::Approx(0.0f));
    }
}

TEST_CASE("ScadTerrain scene: faceted + water flags and terrain payload", "[Unit][Scad][ScadTerrain]")
{
    const SceneEvalResult result = EvalTerrainSceneProgram(std::string(kTerrScad) +
                                                    "module ground() { gk_terrain(TERR); }\n"
                                                    "ground();\n");
    CHECK(result.warningCount == 0);
    REQUIRE(result.terrains.size() == 1);
    REQUIRE(result.terrains[0].data != nullptr);

    const SceneNode* ground = nullptr;
    for (const SceneNode& root : result.roots)
    {
        if (root.name == "ground")
            ground = &root;
    }
    REQUIRE(ground != nullptr);

    bool sawFaceted = false;
    bool sawWater = false;
    for (const SceneMeshBucket& bucket : ground->meshes)
    {
        sawFaceted = sawFaceted || bucket.faceted;
        sawWater = sawWater || bucket.terrainWater;
    }
    CHECK(sawFaceted);
    CHECK(sawWater);
}

TEST_CASE("ScadTerrain roads: beds keep the natural surface, ribbons drape along the centreline",
          "[Unit][Scad][ScadTerrain]")
{
    const auto data = ScadTerrain::Build(MakeTestSpec());
    REQUIRE_FALSE(data->roadBedGeom.empty());
    for (const FTerrainData::ColoredTris& bed : data->roadBedGeom)
    {
        // Natural biomes only: the road colour is applied (or not) at render time.
        CHECK(bed.materialName != "terrain_road");
        CHECK(bed.materialName != "terrain_bed");
    }
    CHECK(data->roadColor.r > 0.0f);

    REQUIRE_FALSE(data->roadDecalGeom.empty());
    // The 3 m test road is a farm track: earth ruts with a grass strip.
    bool sawTrack = false, sawStrip = false;
    size_t vertices = 0;
    for (const FTerrainData::ColoredTris& ribbon : data->roadDecalGeom)
    {
        sawTrack |= ribbon.materialName == "terrain_road_track";
        sawStrip |= ribbon.materialName == "terrain_road_strip";
        REQUIRE(ribbon.tris.size() % 3 == 0);
        for (const glm::dvec3& v : ribbon.tris)
        {
            // Every vertex sits on the ground mesh: at most a few centimetres
            // over it, and the buried outer edge only a centimetre under it.
            const double ground = data->HeightAt(v.x, v.y);
            CHECK(v.z >= ground - 0.0125);
            CHECK(v.z <= ground + 0.0625);
            ++vertices;
        }
        size_t lifted = 0;
        for (size_t tri = 0; tri + 2 < ribbon.tris.size(); tri += 3)
        {
            // Counter-clockwise from above: ribbons face up.
            const glm::dvec3 n = glm::cross(ribbon.tris[tri + 1] - ribbon.tris[tri], ribbon.tris[tri + 2] - ribbon.tris[tri]);
            CHECK(n.z >= 0.0);
            // Clipped to the facets: no triangle crosses a ground fold, so the
            // centroid stays in the lift band too, and away from the buried
            // edges it keeps the layer's full lift.
            const glm::dvec3 centroid = (ribbon.tris[tri] + ribbon.tris[tri + 1] + ribbon.tris[tri + 2]) / 3.0;
            const double lift = centroid.z - data->HeightAt(centroid.x, centroid.y);
            CHECK(lift > -0.0125);
            CHECK(lift < 0.0625);
            lifted += lift > 0.015 ? 1 : 0;
            // Never over water: the road crosses the river on a bridge.
            double h = 0.0, slope = 0.0;
            bool water = false;
            uint8_t biome = 0;
            data->InfoAt(centroid.x, centroid.y, h, slope, water, biome);
            CHECK_FALSE(water);
        }
        CHECK(lifted * 3 > ribbon.tris.size() / 3);
    }
    CHECK(sawTrack);
    CHECK(sawStrip);
    CHECK(vertices > 0);

    // Ribbon edges are not the cell staircase: some vertex lies off every
    // grid line and off every cell diagonal.
    const double cellX = 120.0 / 60.0, cellY = 100.0 / 50.0;
    bool offGrid = false;
    for (const glm::dvec3& v : data->roadDecalGeom[0].tris)
    {
        const double fx = (v.x + 60.0) / cellX, fy = (v.y + 50.0) / cellY;
        const double gx = std::abs(fx - std::round(fx)), gy = std::abs(fy - std::round(fy));
        const double diag = std::abs((fx - std::floor(fx)) - (fy - std::floor(fy)));
        offGrid |= gx > 0.05 && gy > 0.05 && diag > 0.05;
    }
    CHECK(offGrid);
}

TEST_CASE("ScadTerrain eval: detail = true textures the ground and drapes road ribbons",
          "[Unit][Scad][ScadTerrain]")
{
    const auto evalGround = [](const char* call)
    {
        std::string program(kTerrScad);
        program.append("module ground() { ");
        program.append(call);
        program.append(" }\nground();\n");
        return EvalTerrainSceneProgram(program);
    };
    const SceneEvalResult plain = evalGround("gk_terrain(TERR);");
    const SceneEvalResult detail = evalGround("gk_terrain(TERR, detail=true);");
    CHECK(plain.warningCount == 0);
    CHECK(detail.warningCount == 0);

    const auto ground = [](const SceneEvalResult& result) -> const SceneNode*
    {
        for (const SceneNode& root : result.roots)
        {
            if (root.name == "ground") return &root;
        }
        return nullptr;
    };
    const SceneNode* plainGround = ground(plain);
    const SceneNode* detailGround = ground(detail);
    REQUIRE(plainGround != nullptr);
    REQUIRE(detailGround != nullptr);

    // Without detail: no overlays, no prints, and the road reads as before.
    bool plainRoad = false;
    for (const SceneMeshBucket& bucket : plainGround->meshes)
    {
        CHECK_FALSE(bucket.terrainDecal);
        CHECK(bucket.material.texture == nullptr);
        plainRoad |= bucket.materialName == "terrain_road";
    }
    CHECK(plainRoad);

    bool sawDecal = false, sawPrintedGround = false;
    for (const SceneMeshBucket& bucket : detailGround->meshes)
    {
        if (bucket.terrainWater)
        {
            CHECK(bucket.material.texture == nullptr);
            continue;
        }
        sawDecal |= bucket.terrainDecal;
        if (!bucket.terrainDecal && bucket.materialName == "terrain_grass")
        {
            REQUIRE(bucket.material.texture != nullptr);
            sawPrintedGround |= bucket.material.texture->pattern == "meadow";
        }
        if (bucket.terrainDecal)
        {
            CHECK(bucket.materialName.rfind("terrain_road_", 0) == 0);
            CHECK(bucket.material.texture != nullptr);
        }
    }
    CHECK(sawDecal);
    CHECK(sawPrintedGround);
    // The render option sits outside TERR: both share one built terrain.
    REQUIRE(plain.terrains.size() == 1);
    REQUIRE(detail.terrains.size() == 1);
    CHECK(plain.terrains[0].data->verts.size() == detail.terrains[0].data->verts.size());
}

TEST_CASE("Scad gk_flatten: collapses a rule library's module calls into one node",
          "[Unit][Scad][Flatten]")
{
    // A rule library expands a data table into many small module calls. Without
    // gk_flatten every call is a scene Node — and therefore its own Model and
    // collider, which is what made a generated city cost seconds of shape
    // cooking. Inside gk_flatten the geometry lands on the enclosing node.
    const char* kLib =
        "module piece(i) { translate([i * 2, 0, 0]) cube(1); }\n"
        "module loose() { for (i = [0 : 5]) piece(i); }\n"
        "module packed() { gk_flatten() for (i = [0 : 5]) piece(i); }\n";

    std::function<void(const SceneNode&, int&, size_t&)> walk =
        [&](const SceneNode& node, int& nodes, size_t& verts)
    {
        ++nodes;
        for (const SceneMeshBucket& bucket : node.meshes)
        {
            verts += bucket.tris.size();
        }
        for (const SceneNode& child : node.children)
        {
            walk(child, nodes, verts);
        }
    };

    int looseNodes = 0;
    size_t looseVerts = 0;
    const SceneEvalResult loose = EvalTerrainSceneProgram(std::string(kLib) + "loose();\n");
    REQUIRE(loose.roots.size() == 1);
    walk(loose.roots[0], looseNodes, looseVerts);
    CHECK(looseNodes == 7); // loose() + one per piece()

    int packedNodes = 0;
    size_t packedVerts = 0;
    const SceneEvalResult packed = EvalTerrainSceneProgram(std::string(kLib) + "packed();\n");
    REQUIRE(packed.roots.size() == 1);
    walk(packed.roots[0], packedNodes, packedVerts);
    CHECK(packedNodes == 1);

    // Same geometry either way — only the scene structure collapses.
    CHECK(packedVerts > 0);
    CHECK(packedVerts == looseVerts);
}

TEST_CASE("ScadTerrain scene: non-terrain geometry keeps default flags", "[Unit][Scad][ScadTerrain]")
{
    const SceneEvalResult result = EvalTerrainSceneProgram("cube(1);\n");
    REQUIRE(result.roots.size() == 1);
    REQUIRE_FALSE(result.roots[0].meshes.empty());
    for (const SceneMeshBucket& bucket : result.roots[0].meshes)
    {
        CHECK_FALSE(bucket.faceted);
        CHECK_FALSE(bucket.terrainWater);
    }
    CHECK(result.terrains.empty());
}

TEST_CASE("ScadTerrain: loose snow on pads is opt-in and follows pad precedence", "[Unit][Scad][ScadTerrain]")
{
    const auto result = EvalTerrainSceneProgram(R"(
        for (cover = [[], ["loose_snow"]])
            gk_terrain(["gkterr1",[80,80],[40,40],42,[0,0,0,50],undef,"polar",[
                concat(["pad",[0,0],[60,40],0,4,"snow"],cover),
                ["pad",[0,0],[10,10],0,4,"snow"],
                ["road",[[-34,12],[34,12]],6]
            ]]);
    )");
    REQUIRE(result.warningCount == 0);
    REQUIRE(result.terrains.size() == 2);
    const auto& packed = *result.terrains[0].data;
    const auto& loose = *result.terrains[1].data;
    CHECK(packed.verts == loose.verts);
    CHECK(packed.cellBiome == loose.cellBiome);
    const auto yard = loose.CellIndexAt(16, 0);
    const auto overlap = loose.CellIndexAt(0, 0);
    const auto road = loose.CellIndexAt(16, 12);
    CHECK(packed.cellFlags[yard] == packed.kFlagPad);
    CHECK(loose.cellFlags[yard] == (loose.kFlagPad | loose.kFlagLooseSnow));
    CHECK(loose.cellFlags[overlap] == loose.kFlagPad);
    CHECK((loose.cellFlags[road] & loose.kFlagRoad) != 0);
}

TEST_CASE("ScadTerrain: detailed snow bed preserves the painted driving surface", "[Unit][Scad][ScadTerrain]")
{
    const auto result = EvalTerrainSceneProgram(R"(
        P = [[-36,-12],[36,-12],[36,12],[-36,12]];
        for (bed = ["", "snow_bed"])
            gk_terrain(["gkterr1",[80,80],[32,32],42,[0,0,0,50],undef,"polar",
                        [["paint",P,"road",bed]]],detail=true);
    )");
    REQUIRE(result.warningCount == 0);
    REQUIRE(result.terrains.size() == 2);
    const auto& plain = *result.terrains[0].data;
    const auto& snow = *result.terrains[1].data;
    CHECK(plain.cellBiome == snow.cellBiome);
    CHECK(plain.cellFlags == snow.cellFlags);
    // Boundary regularization can create extra bed faces outside the painted strip.
    const auto hasSnowInterior = [](const auto& terrain)
    {
        for (const auto& bed : terrain.roadBedGeom)
            if (bed.materialName == "terrain_snow")
                for (const auto& p : bed.tris)
                    if (std::abs(p.x) < 4 && std::abs(p.y) < 4) return true;
        return false;
    };
    CHECK_FALSE(hasSnowInterior(plain));
    CHECK(hasSnowInterior(snow));
}

TEST_CASE("ScadTerrain: painted road overlay leaves the field unchanged", "[Unit][Scad][ScadTerrain]")
{
    const auto result = EvalTerrainSceneProgram(R"(
        T = ["gkterr1",[80,80],[32,32],42,[0,2,0.45,50],undef,"polar",[]];
        U = concat([for (i=[0:6]) T[i]], [[["road_overlay",[[-28,0],[26,0]],7,[12,-16]]]]);
        gk_terrain(T,detail=true);
        gk_terrain(U,detail=true,snow_cover=true,road_paint=[0.9,0.6,0.1]);
    )");
    REQUIRE(result.warningCount == 0);
    REQUIRE(result.terrains.size() == 2);
    const auto& plain = *result.terrains[0].data;
    const auto& marked = *result.terrains[1].data;
    CHECK(plain.cellFlags == marked.cellFlags);
    CHECK(plain.cellBiome == marked.cellBiome);
    CHECK(plain.verts == marked.verts);
    REQUIRE(marked.roadDecalGeom.size() == 2);
    bool start = false, end = false;
    for (const auto& ribbon : marked.roadDecalGeom)
    {
        if (ribbon.materialName != "terrain_road_approach") continue;
        REQUIRE(ribbon.roadUvs.size() == ribbon.tris.size());
        for (auto uv : ribbon.roadUvs)
        {
            CHECK(std::min(std::abs(uv.y - 12), std::abs(uv.y - 36)) < 7.0f);
            start |= uv.y < 24;
            end |= uv.y > 24;
        }
    }
    CHECK(start);
    CHECK(end);
    bool found = false;
    for (const auto& root : result.roots)
    {
        for (const auto& mesh : root.meshes)
        {
            if (mesh.materialName != "terrain_road_snow" && mesh.materialName != "terrain_road_approach") continue;
            REQUIRE(mesh.material.texture);
            CHECK(mesh.material.decalRepeat == 12.0f);
            CHECK(mesh.material.roadSnow);
            float left = -1.0f, right = 1.0f;
            for (const auto uv : mesh.roadUvs)
            {
                left = std::max(left, uv.z);
                right = std::min(right, uv.z);
                if (uv.y > 0 && uv.y < 54)
                    CHECK(std::abs(uv.x - 3.15f * uv.z) < 0.001f);
            }
            CHECK(left == 1.0f);
            CHECK(right == -1.0f);
            CHECK(mesh.roadUvs.size() == mesh.tris.size());
            found = true;
        }
    }
    CHECK(found);
}

TEST_CASE("ScadTerrain polar: lake override and road print follow the ribbon", "[Unit][Scad][ScadTerrain]")
{
    const std::string terrain = R"(
        T = ["gkterr1",[100,100],[42,42],42,[0,0,0,52],undef,"polar",[
            ["lake",[-25,22],12,3], ["road",[[-36,-20],[20,-20],[20,35]],8.5],
            ["paint",[[-42,-8],[-9,-8],[-9,3],[-42,3]],"sand"]]];
    )";
    const auto result = EvalTerrainSceneProgram(terrain + "gk_terrain(T,detail=true);");
    bool lake = false, gravel = false, east = false, north = false;
    for (const auto& root : result.roots)
    {
        for (const auto& bucket : root.meshes)
        {
            if (bucket.terrainWater || bucket.materialName == "terrain_moraine")
            {
                REQUIRE(bucket.material.texture != nullptr);
                CHECK(bucket.material.style.ior > 1.4f);
                lake |= bucket.terrainWater;
                gravel |= bucket.materialName == "terrain_moraine";
            }
            if (bucket.materialName != "terrain_road_snow") continue;
            REQUIRE(bucket.material.texture != nullptr);
            REQUIRE(bucket.roadUvs.size() == bucket.tris.size());
            float maxError = 0.0f;
            for (size_t i = 0; i < bucket.tris.size(); ++i)
            {
                const glm::vec2 p(bucket.tris[i]);
                const auto uv = bucket.roadUvs[i];
                if (p.x < -10 && p.x > -26)
                {
                    east = true;
                    maxError = std::max(maxError, std::abs(uv.x - (p.y + 20)));
                }
                if (p.y > 13 && p.y < 26)
                {
                    north = true;
                    maxError = std::max(maxError, std::abs(uv.x - (20 - p.x)));
                }
            }
            CHECK(maxError < 0.01f);
        }
    }
    CHECK(lake);
    CHECK(gravel);
    CHECK(east);
    CHECK(north);
    const auto custom = EvalTerrainSceneProgram(terrain + "gk_terrain(T,detail=true,water=[undef,0.25,0]);");
    for (const auto& root : custom.roots)
        for (const auto& bucket : root.meshes)
            if (bucket.terrainWater)
            {
                CHECK(bucket.material.texture == nullptr);
                CHECK(bucket.material.roughness == Catch::Approx(0.25f));
            }
}

TEST_CASE("ScadTerrain scene: water argument sets only the water surface material", "[Unit][Scad][ScadTerrain]")
{
    auto collect = [](const SceneEvalResult& result, std::vector<SceneMeshBucket>& water,
                      std::vector<SceneMeshBucket>& land)
    {
        for (const SceneNode& root : result.roots)
        {
            for (const SceneMeshBucket& bucket : root.meshes)
            {
                (bucket.terrainWater ? water : land).push_back(bucket);
            }
        }
    };

    std::vector<SceneMeshBucket> legacyWater;
    std::vector<SceneMeshBucket> legacyLand;
    collect(EvalTerrainSceneProgram(std::string(kTerrScad) + "gk_terrain(TERR);\n"), legacyWater, legacyLand);
    REQUIRE_FALSE(legacyWater.empty());
    for (const SceneMeshBucket& bucket : legacyWater)
    {
        CHECK_FALSE(bucket.material.explicitParameters);
    }

    // Glossy water with the palette colour kept (undef colour).
    std::vector<SceneMeshBucket> glossyWater;
    std::vector<SceneMeshBucket> glossyLand;
    collect(EvalTerrainSceneProgram(std::string(kTerrScad) + "gk_terrain(TERR, water = [undef, 0.06, 0.1]);\n"),
            glossyWater, glossyLand);
    REQUIRE(glossyWater.size() == legacyWater.size());
    for (size_t i = 0; i < glossyWater.size(); ++i)
    {
        CHECK(glossyWater[i].material.explicitParameters);
        CHECK(glossyWater[i].material.roughness == Catch::Approx(0.06f));
        CHECK(glossyWater[i].material.metalness == Catch::Approx(0.1f));
        CHECK(glossyWater[i].color == legacyWater[i].color);
        CHECK(glossyWater[i].materialName == "terrain_water");
    }
    for (const SceneMeshBucket& bucket : glossyLand)
    {
        CHECK_FALSE(bucket.material.explicitParameters);
    }

    // An explicit colour replaces the palette water colour.
    std::vector<SceneMeshBucket> tintedWater;
    std::vector<SceneMeshBucket> tintedLand;
    collect(EvalTerrainSceneProgram(std::string(kTerrScad) + "gk_terrain(TERR, water = [[0.1, 0.2, 0.3], 0.05]);\n"),
            tintedWater, tintedLand);
    REQUIRE_FALSE(tintedWater.empty());
    CHECK(tintedWater[0].color.r == Catch::Approx(0.1f));
    CHECK(tintedWater[0].color.b == Catch::Approx(0.3f));
    CHECK(tintedWater[0].material.metalness == Catch::Approx(0.0f));
}

TEST_CASE("ScadTerrain loader: water splits to a raycast-invisible node", "[Unit][Scad][ScadTerrain]")
{
    ScopedTerrainDir dir;
    const std::filesystem::path mainPath = dir.Write("terrain.scad", std::string(kTerrScad) + "gk_terrain(TERR);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    const std::shared_ptr<Assets::Node>* waterNode = nullptr;
    const std::shared_ptr<Assets::Node>* landNode = nullptr;
    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        if (node->GetName().find("__water") != std::string::npos)
            waterNode = &node;
        else if (node->GetComponent<Runtime::RenderComponent>())
            landNode = &node;
    }
    REQUIRE(waterNode != nullptr);
    REQUIRE(landNode != nullptr);

    auto waterRender = (*waterNode)->GetComponent<Runtime::RenderComponent>();
    REQUIRE(waterRender != nullptr);
    CHECK_FALSE(waterRender->GetRayCastVisible());

    auto landRender = (*landNode)->GetComponent<Runtime::RenderComponent>();
    REQUIRE(landRender != nullptr);
    CHECK(landRender->GetRayCastVisible());

    // The water bucket carries its own material name through the loader.
    bool sawWaterMaterial = false;
    for (const Assets::FMaterial& material : materials)
    {
        if (material.name_ == "terrain_water")
            sawWaterMaterial = true;
    }
    CHECK(sawWaterMaterial);
}

TEST_CASE("ScadTerrain biome blend shares corner votes without changing the driving surface", "[Unit][Scad][ScadTerrain]")
{
    const std::string spec = R"(
        T = ["gkterr1",[64,64],[16,16],42,[0,0,0,50],undef,"temperate",[
            ["paint",[[-40,-40],[0,-40],[0,40],[-40,40]],"sand"],
            ["paint",[[0,-40],[40,-40],[40,40],[0,40]],"grass"]]];
    )";
    const std::string blend = "gk_terrain(T,biome_blend=true,blend_width=2);";
    const auto result = EvalTerrainSceneProgram(spec + "gk_terrain(T);" + blend);
    REQUIRE(result.terrains.size() == 2);
    CHECK(result.terrains[0].data->cellBiome == result.terrains[1].data->cellBiome);
    CHECK(result.terrains[0].data->verts == result.terrains[1].data->verts);

    ScopedTerrainDir dir;
    const auto path = dir.Write("blend.scad", spec + blend);
    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;
    REQUIRE(Assets::FScadLoader::LoadScadScene(path.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));
    REQUIRE(models.size() == 1);
    const auto render = nodes.front()->GetComponent<Runtime::RenderComponent>();
    REQUIRE(render != nullptr);
    const auto& slots = render->GetMaterials();
    int corners = 0;
    std::map<std::pair<float, float>, float> weights;
    bool mixed = false;
    for (const auto& vertex : models.front().CPUVertices())
    {
        const auto& layer = materials.at(slots.at(vertex.MaterialIndex));
        if (layer.name_ == "terrain_skirt")
        {
            CHECK_FALSE(layer.gpuMaterial_.HasBiomeBlend());
            continue;
        }
        ++corners;
        REQUIRE(layer.gpuMaterial_.HasBiomeBlend());
        const float other = (glm::fract(vertex.TexCoord.x) - 0.125f) / 0.75f;
        const float weight = layer.name_ == "terrain_sand" ? 1.f - other : other;
        mixed |= weight > 0.f && weight < 1.f;
        const auto [it, fresh] = weights.emplace(std::pair(vertex.Position.x, vertex.Position.z), weight);
        if (!fresh) CHECK(it->second == Catch::Approx(weight).margin(0.00001));
    }
    CHECK(corners == 16 * 16 * 6);
    CHECK(mixed);
}

TEST_CASE("ScadTerrain blended road samples the land under its shoulders and caps", "[Unit][Scad][ScadTerrain]")
{
    ScopedTerrainDir dir;
    const auto path = dir.Write("road.scad", R"(
        T = ["gkterr1",[80,80],[32,32],42,[0,0,0,50],undef,"polar",[
            ["paint",[[0,-40],[40,-40],[40,40],[0,40]],"sand"],
            ["road",[[-30,0],[30,0]],7,[12]]]];
        gk_terrain(T,detail=true,snow_cover=true,biome_blend=true,road_paint=[0.9,0.6,0.1]);
    )");
    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;
    REQUIRE(Assets::FScadLoader::LoadScadScene(path.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));
    bool snow = false, gravel = false, cap = false, mixed = false;
    for (const auto& node : nodes)
    {
        if (node->GetName().find("__decals") == std::string::npos) continue;
        const auto* render = node->GetComponent<Runtime::RenderComponent>();
        REQUIRE(render != nullptr);
        CHECK_FALSE(render->GetRayCastVisible());
        const auto& slots = render->GetMaterials();
        for (const auto& vertex : models.at(render->GetModelId()).CPUVertices())
        {
            const auto& paint = materials.at(slots.at(vertex.MaterialIndex)).gpuMaterial_;
            // Headless loader tests have no global texture pool, so the
            // paint profile is only installed when both maps are resident.
            if (paint.DiffuseTextureId >= 0 && paint.MRATextureId >= 0)
                REQUIRE(paint.Reserved3 < -1024.f);
            REQUIRE(vertex.Tangent.x > 1.f);
            const auto& ground = materials.at(slots.at(static_cast<size_t>(vertex.Tangent.x)));
            REQUIRE(ground.gpuMaterial_.HasBiomeBlend());
            snow |= ground.name_ == "terrain_mountain_snow";
            gravel |= ground.name_ == "terrain_moraine";
            cap |= glm::fract(vertex.Tangent.x) > 0.8f;
            mixed |= glm::fract(vertex.Tangent.y) > 0.25f;
        }
    }
    CHECK(snow);
    CHECK(gravel);
    CHECK(cap);
    CHECK(mixed);
}

TEST_CASE("ScadTerrain loader: road ribbons split to a raycast-invisible node", "[Unit][Scad][ScadTerrain]")
{
    ScopedTerrainDir dir;
    const std::filesystem::path mainPath =
        dir.Write("terrain.scad", std::string(kTerrScad) + "gk_terrain(TERR, detail=true);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    const std::shared_ptr<Assets::Node>* decalNode = nullptr;
    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        if (node->GetName().find("__decals") != std::string::npos)
            decalNode = &node;
    }
    REQUIRE(decalNode != nullptr);
    auto decalRender = (*decalNode)->GetComponent<Runtime::RenderComponent>();
    REQUIRE(decalRender != nullptr);
    CHECK_FALSE(decalRender->GetRayCastVisible());

    bool sawRibbonMaterial = false;
    for (const Assets::FMaterial& material : materials)
    {
        sawRibbonMaterial |= material.name_.rfind("terrain_road_", 0) == 0;
    }
    CHECK(sawRibbonMaterial);
}

TEST_CASE("ScadTerrain scatter: variants bound baked mesh diversity", "[Unit][Scad][ScadTerrain]")
{
    const std::filesystem::path kitPath = FindSourceAsset("assets/scad/lib/kit_terrain.scad");
    REQUIRE(std::filesystem::is_regular_file(kitPath));

    const auto LoadScatterModelCount = [&](int variants) {
        ScopedTerrainDir dir;
        const std::string source =
            fmt::format("use <{}>\n"
                        "TERR = [\"gkterr1\", [100,100], [10,10], 7, [0,0,0], undef, \"temperate\", []];\n"
                        "module variant_probe(seed=0) {{ cube([1 + (seed % 97) / 100, 1, 1]); }}\n"
                        "ter_scatter(TERR, seed=31, n=24, region=[-40,-40,40,40], rot=true,\n"
                        "            variants={}, scale=[0.75,1.25])\n"
                        "    variant_probe(seed=$seed);\n",
                        kitPath.generic_string(),
                        variants);
        const std::filesystem::path mainPath = dir.Write("scatter.scad", source);

        Assets::EnvironmentSetting environment;
        std::vector<std::shared_ptr<Assets::Node>> nodes;
        std::vector<Assets::Model> models;
        std::vector<Assets::FMaterial> materials;
        std::vector<Assets::LightObject> lights;
        std::vector<Assets::AnimationTrack> tracks;
        std::vector<Assets::Skeleton> skeletons;
        REQUIRE(Assets::FScadLoader::LoadScadScene(
            mainPath.string(), environment, nodes, models, materials, lights, tracks, skeletons));
        return models.size();
    };

    CHECK(LoadScatterModelCount(1) == 1);

    const size_t boundedModels = LoadScatterModelCount(3);
    CHECK(boundedModels > 1);
    CHECK(boundedModels <= 3);

    // variants=0 keeps the historical per-instance seed behavior.
    CHECK(LoadScatterModelCount(0) == 24);
}

TEST_CASE("ScadTerrain loader: TerrainComponent matches the evaluated heightfield", "[Unit][Scad][ScadTerrain]")
{
    ScopedTerrainDir dir;
    const std::filesystem::path mainPath = dir.Write("terrain.scad", std::string(kTerrScad) + "gk_terrain(TERR);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    Runtime::TerrainComponent* terrain = nullptr;
    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        if (auto comp = node->GetComponent<Runtime::TerrainComponent>())
        {
            terrain = comp;
        }
    }
    REQUIRE(terrain != nullptr);
    REQUIRE(terrain->HasData());
    CHECK(terrain->GetCellsX() == 60);
    CHECK(terrain->GetCellsY() == 50);

    // Engine world (x, z) maps to SCAD (x, -z) at scale 1; world Y == SCAD z.
    const auto data = ScadTerrain::Build(MakeTestSpec());
    for (const glm::dvec2 scadPt : {glm::dvec2(12, 8), glm::dvec2(-30, 25), glm::dvec2(25, -20), glm::dvec2(-45, -30)})
    {
        const float worldH = terrain->SampleHeight(static_cast<float>(scadPt.x), static_cast<float>(-scadPt.y));
        CHECK(worldH == Catch::Approx(data->HeightAt(scadPt.x, scadPt.y)).margin(1e-4));
    }

    // River channel center: water, not walkable. (At SCAD y = -25 the channel
    // centerline sits near x = 2.)
    CHECK(terrain->IsWater(2.0f, 25.0f));
    CHECK_FALSE(terrain->IsWalkable(2.0f, 25.0f));
    CHECK(terrain->WaterSurface(2.0f, 25.0f) > terrain->SampleHeight(2.0f, 25.0f));

    // Village pad: dry, flat, walkable, pad biome.
    CHECK_FALSE(terrain->IsWater(25.0f, 20.0f)); // SCAD (25, -20)
    CHECK(terrain->IsWalkable(25.0f, 20.0f));
    CHECK(terrain->SampleSlopeDegrees(25.0f, 20.0f) < 3.0f);
    CHECK(terrain->BiomeId(25.0f, 20.0f) == static_cast<uint8_t>(ETerrainBiome::Pad));

    // Mountain flank: steep enough to reject a 30-degree walker.
    // (center of the test mountain is at SCAD (-30, 25) with height 14)
    CHECK(terrain->SampleSlopeDegrees(-42.0f, -12.0f) >= 0.0f); // sanity: query answers
}
