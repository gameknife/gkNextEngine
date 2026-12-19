#include <catch2/catch_all.hpp>

#include "Engine/Assets/Core/Model.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Data/Material.hpp"
#include "Engine/Assets/Data/RigAsset.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Scene/SceneBuilder.hpp"
#include "Engine/Utilities/FileHelper.hpp"
#include "Modules/ScadLoader/FScadCsg.h"
#include "Modules/ScadLoader/FScadEvaluator.h"
#include "Modules/ScadLoader/FScadGeometry.h"
#include "Modules/ScadLoader/FScadLexer.h"
#include "Modules/ScadLoader/FScadLoader.h"
#include "Modules/ScadLoader/FScadParser.h"
#include "Modules/ScadLoader/FScadRig.h"
#include "Modules/ScadLoader/FScadShared.h"
#include "Modules/ScadLoader/FScadText.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <string>
#include <tuple>
#include <unordered_map>

using namespace Assets::Scad;

namespace
{
    // Drives lex -> parse -> split defs -> evaluate, like the loader does.
    EvalResult EvalProgram(const std::string& src)
    {
        std::vector<Token> tokens;
        std::string err;
        REQUIRE(ScadLexer::Tokenize(src, tokens, err));

        Scope scope;
        REQUIRE(ScadParser::Parse(tokens, scope, err));

        std::unordered_map<std::string, StmtPtr> modules;
        std::unordered_map<std::string, StmtPtr> functions;
        Scope top;
        for (const StmtPtr& s : scope)
        {
            if (s->kind == StmtKind::ModuleDef)
                modules[s->name] = s;
            else if (s->kind == StmtKind::FunctionDef)
                functions[s->name] = s;
            else
                top.push_back(s);
        }

        Assets::ScadLoadOptions options;
        EvalResult result;
        std::string evalErr;
        ScadEvaluator::Evaluate(top, modules, functions, options, result, evalErr);
        return result;
    }

    size_t TotalTriangles(const EvalResult& result)
    {
        size_t tris = 0;
        for (const auto& entry : result.buckets)
            tris += entry.second.tris.size() / 3;
        return tris;
    }

    class ScopedDir
    {
    public:
        ScopedDir()
        {
            const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
            dir_ = std::filesystem::temp_directory_path() / ("scad_test_" + suffix);
            std::filesystem::create_directories(dir_);
        }
        ~ScopedDir()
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
} // namespace

TEST_CASE("Scad lexer tokenizes primitives and keyword arguments", "[Unit][Scad]")
{
    std::vector<Token> tokens;
    std::string err;
    REQUIRE(ScadLexer::Tokenize("cube([1, 2.5, 3], center=true); // comment\n", tokens, err));

    REQUIRE(tokens.size() >= 12);
    CHECK(tokens[0].kind == Tok::Ident);
    CHECK(tokens[0].text == "cube");
    CHECK(tokens[1].kind == Tok::LParen);
    CHECK(tokens[2].kind == Tok::LBracket);
    CHECK(tokens[3].kind == Tok::Number);
    CHECK(tokens[3].number == Catch::Approx(1.0));
    CHECK(tokens.back().kind == Tok::Eof);
}

TEST_CASE("Scad lexer reads special variables", "[Unit][Scad]")
{
    std::vector<Token> tokens;
    std::string err;
    REQUIRE(ScadLexer::Tokenize("$fn = 32;", tokens, err));
    CHECK(tokens[0].kind == Tok::Special);
    CHECK(tokens[0].text == "$fn");
}

TEST_CASE("Scad parser builds module, function and for AST", "[Unit][Scad]")
{
    std::vector<Token> tokens;
    std::string err;
    REQUIRE(ScadLexer::Tokenize("function f(x) = x * 2;\n"
                                "module m(n=3) { for (i = [0:n-1]) cube(1); }\n"
                                "m();\n",
                                tokens, err));

    Scope scope;
    REQUIRE(ScadParser::Parse(tokens, scope, err));
    REQUIRE(scope.size() == 3);
    CHECK(scope[0]->kind == StmtKind::FunctionDef);
    CHECK(scope[0]->name == "f");
    CHECK(scope[1]->kind == StmtKind::ModuleDef);
    CHECK(scope[1]->name == "m");
    REQUIRE(scope[1]->params.size() == 1);
    CHECK(scope[1]->params[0].name == "n");
    CHECK(scope[2]->kind == StmtKind::Instance);
    CHECK(scope[2]->name == "m");
}

TEST_CASE("Scad evaluator emits a centered cube", "[Unit][Scad]")
{
    const EvalResult result = EvalProgram("cube([2,2,2], center=true);");
    CHECK(TotalTriangles(result) == 12); // 6 quads * 2
    CHECK(result.buckets.size() == 1);
}

TEST_CASE("Scad box batch matches individual transformed cubes", "[Unit][Scad]")
{
    const std::string setup =
        "BOXES = [[[3, 4, 5], [13, 25, 31], [1.5, 0.7, 0.3]], [[0, -2, 1], [0, 0, 50], [0.5, -2, 1]]];\n"
        "function index(v) = let (v = [1, 0]) v[1];\n"
        "function slice(v) = [for (i = [index(v) : 1]) v[i]];\n"
        "color([0.2, 0.3, 0.4]) scale([-1, 2, 1]) ";
    const EvalResult batch = EvalProgram(setup + "gk_box_batch(slice(BOXES));");
    const EvalResult individual = EvalProgram(setup +
        "for (box = BOXES) translate(box[0]) rotate(box[1]) scale(box[2]) cube(center = true);");

    REQUIRE(batch.warningCount == 0);
    REQUIRE(batch.buckets.size() == 1);
    REQUIRE(individual.buckets.size() == 1);
    CHECK(TotalTriangles(batch) == 24);
    CHECK(batch.buckets.begin()->second.tris == individual.buckets.begin()->second.tris);
    CHECK(batch.buckets.begin()->second.color == individual.buckets.begin()->second.color);
}

TEST_CASE("Scad evaluator resolves user modules, functions and for-loops", "[Unit][Scad]")
{
    const EvalResult result = EvalProgram("function side() = 1;\n"
                                          "module unit() { cube(side()); }\n"
                                          "for (i = [0:3]) translate([i*2, 0, 0]) unit();\n");
    // 4 iterations * one cube each = 48 triangles.
    CHECK(TotalTriangles(result) == 48);
}

TEST_CASE("Scad evaluator resolves dependent for bindings", "[Unit][Scad]")
{
    const EvalResult result = EvalProgram("for (i = [0:1], j = [0:i]) translate([i, j, 0]) cube([1,1,1]);\n");

    CHECK(result.warningCount == 0);
    CHECK(TotalTriangles(result) == 36); // (i=0,j=0) + (i=1,j=0..1)
}

TEST_CASE("Scad evaluator resolves local module and function definitions", "[Unit][Scad]")
{
    const EvalResult result = EvalProgram("module outer() {\n"
                                          "  marker(3);\n"
                                          "  function y(x) = x + 2;\n"
                                          "  module marker(x) { translate([0, y(x), 0]) cube([1,1,1]); }\n"
                                          "}\n"
                                          "outer();\n");

    CHECK(result.warningCount == 0);
    CHECK(TotalTriangles(result) == 12);

    double minY = std::numeric_limits<double>::max();
    double maxY = std::numeric_limits<double>::lowest();
    for (const auto& entry : result.buckets)
    {
        for (const glm::dvec3& p : entry.second.tris)
        {
            minY = std::min(minY, p.y);
            maxY = std::max(maxY, p.y);
        }
    }
    CHECK(minY == Catch::Approx(5.0).margin(1e-6));
    CHECK(maxY == Catch::Approx(6.0).margin(1e-6));
}

TEST_CASE("Scad evaluator handles generated city helpers nested inside a module", "[Unit][Scad]")
{
    const EvalResult result =
        EvalProgram("$fn = 16;\n"
                    "module city() {\n"
                    "  function wave_y(x) = -14 + 5 * sin((x + 50) * 3.2);\n"
                    "  module _tree(x, y, s=1) {\n"
                    "    color([0.42,0.22,0.08]) translate([x, y, 0.9*s]) cylinder(r=0.16*s, h=1.8*s, center=true);\n"
                    "    color([0.05,0.45,0.16]) translate([x, y, 2.0*s]) sphere(r=0.72*s);\n"
                    "  }\n"
                    "  color([0.72,0.74,0.69]) translate([0, 0, -0.08]) cube([100, 80, 0.16], center=true);\n"
                    "  color([0.08,0.38,0.78,0.68]) translate([0,0,0.18]) linear_extrude(height=0.12)\n"
                    "    polygon(points = concat(\n"
                    "      [for (x = [-50:10:50]) [x, wave_y(x)+3.2]],\n"
                    "      [for (x = [50:-10:-50]) [x, wave_y(x)-3.2]]\n"
                    "    ));\n"
                    "  for (x = [-48:8:48]) {\n"
                    "    _tree(x, wave_y(x)+5.2, 0.55);\n"
                    "    _tree(x+3, wave_y(x)-5.0, 0.5);\n"
                    "  }\n"
                    "}\n"
                    "city();\n");

    CHECK(result.warningCount == 0);
    CHECK(TotalTriangles(result) > 12);

    const ColorBucket* river = nullptr;
    for (const auto& entry : result.buckets)
    {
        const glm::vec4& c = entry.second.color;
        if (c.r == Catch::Approx(0.08f).margin(1e-3f) && c.b == Catch::Approx(0.78f).margin(1e-3f) &&
            c.a == Catch::Approx(0.68f).margin(1e-3f))
        {
            river = &entry.second;
            break;
        }
    }
    REQUIRE(river != nullptr);

    double minY = std::numeric_limits<double>::max();
    double maxY = std::numeric_limits<double>::lowest();
    for (const glm::dvec3& p : river->tris)
    {
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }
    CHECK((maxY - minY) > 8.0);
}

TEST_CASE("Scad difference subtracts when a CSG backend is present", "[Unit][Scad]")
{
    // Inner cube fully contained -> hollow shell when the boolean backend runs;
    // first-child approximation (no backend) leaves just the outer cube.
    const EvalResult result = EvalProgram("difference() {\n"
                                          "  cube([4,4,4], center=true);\n"
                                          "  cube([2,2,2], center=true);\n"
                                          "}\n");
    CHECK(result.buckets.size() == 1);
    if (ScadCsg::BackendAvailable())
    {
        CHECK(TotalTriangles(result) > 12); // a real cavity adds geometry
    }
    else
    {
        CHECK(TotalTriangles(result) == 12); // degraded: outer cube only
    }
}

TEST_CASE("Scad difference cuts a through-hole with the Manifold backend", "[Unit][Scad]")
{
    if (!ScadCsg::BackendAvailable())
    {
        return;
    }
    // A box with a slab punched all the way through must stay non-empty and
    // gain geometry relative to the solid box (12 tris).
    const EvalResult result = EvalProgram("difference() {\n"
                                          "  cube([4,4,4], center=true);\n"
                                          "  cube([10,2,2], center=true);\n"
                                          "}\n");
    CHECK(result.buckets.size() == 1);
    CHECK(TotalTriangles(result) > 12);
}

TEST_CASE("Scad difference hollows a unioned tapered cup shell", "[Unit][Scad]")
{
    if (!ScadCsg::BackendAvailable())
    {
        return;
    }

    const EvalResult result = EvalProgram("$fn = 96;\n"
                                          "difference() {\n"
                                          "  union() {\n"
                                          "    cylinder(h = 90, r1 = 28, r2 = 28 * 0.95);\n"
                                          "    cylinder(h = 8, r = 28 * 1.02);\n"
                                          "  }\n"
                                          "  translate([0, 0, 8]) cylinder(h = 91, r1 = 24, r2 = 24 * 0.95);\n"
                                          "}\n");

    REQUIRE(result.buckets.size() == 1);
    const auto& tris = result.buckets.begin()->second.tris;
    bool hasTopCenterCapVertex = false;
    bool hasTopInnerRimVertex = false;
    bool hasBottomInnerRimVertex = false;
    for (const glm::dvec3& p : tris)
    {
        const double r = std::sqrt(p.x * p.x + p.y * p.y);
        if (std::abs(p.z - 90.0) < 1e-5 && r < 1.0)
        {
            hasTopCenterCapVertex = true;
        }
        if (std::abs(p.z - 90.0) < 1e-5 && r > 22.0 && r < 24.5)
        {
            hasTopInnerRimVertex = true;
        }
        if (std::abs(p.z - 8.0) < 1e-5 && r > 23.5 && r < 24.5)
        {
            hasBottomInnerRimVertex = true;
        }
    }
    CHECK_FALSE(hasTopCenterCapVertex);
    CHECK(hasTopInnerRimVertex);
    CHECK(hasBottomInnerRimVertex);
}

TEST_CASE("Scad color groups split geometry into buckets", "[Unit][Scad]")
{
    const EvalResult result = EvalProgram("color([1,0,0]) cube(1);\n"
                                          "color([0,1,0]) translate([2,0,0]) cube(1);\n");
    CHECK(result.buckets.size() == 2);
    CHECK(TotalTriangles(result) == 24);
}

TEST_CASE("Scad linear_extrude of a triangle polygon builds a prism", "[Unit][Scad]")
{
    const EvalResult result = EvalProgram("linear_extrude(1) polygon(points=[[0,0],[2,0],[0,2]]);\n");
    // triangle: top + bottom caps (1 each) + 3 side walls (2 each) = 8 triangles.
    CHECK(TotalTriangles(result) == 8);
}

TEST_CASE("Scad linear_extrude of text builds glyph geometry when FreeType is present", "[Unit][Scad]")
{
    if (!ScadText::Available())
    {
        WARN("FreeType backend unavailable; skipping text() geometry test");
        return;
    }
    // ASCII keeps the test font-independent; CJK works too via DroidSansFallback.
    const EvalResult ascii = EvalProgram("linear_extrude(1) text(\"AB\", size=10);\n");
    CHECK(ascii.buckets.size() == 1);
    CHECK(TotalTriangles(ascii) > 0);

    const EvalResult cjk = EvalProgram(
        "linear_extrude(0.1) text(\"\xE9\x85\x92\xE6\xA5\xBC\", size=2.2, halign=\"center\", valign=\"center\");\n");
    CHECK(TotalTriangles(cjk) > 0); // 酒楼
}

TEST_CASE("Scad rotate_extrude revolves a 2D profile into a solid", "[Unit][Scad]")
{
    const EvalResult result = EvalProgram("rotate_extrude(angle=360) translate([10,0,0]) circle(r=2);\n");
    CHECK(result.buckets.size() == 1);
    CHECK(TotalTriangles(result) > 0); // a torus surface
}

TEST_CASE("Scad translucent color() becomes a dielectric material", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write("glass.scad", "color([0.8,0.9,1.0,0.3]) cube([2,2,2]);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    REQUIRE(materials.size() == 1);
    CHECK(materials[0].gpuMaterial_.MaterialModel == Assets::Material::Enum::Dielectric);
    CHECK(materials[0].gpuMaterial_.Fuzziness == Catch::Approx(0.0f).margin(1e-3f));
    CHECK(materials[0].gpuMaterial_.Diffuse.a == Catch::Approx(0.3f).margin(1e-3f));
}

TEST_CASE("Scad gk_material carries roughness and metalness", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write(
        "material.scad",
        "gk_material([0.18,0.22,0.28], roughness=0.06, metalness=0.85) cube([2,2,2]);\n"
        "color([0.18,0.22,0.28]) translate([3,0,0]) cube([2,2,2]);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    REQUIRE(materials.size() == 2);
    const Assets::Material* reflective = nullptr;
    const Assets::Material* legacy = nullptr;
    for (const Assets::FMaterial& material : materials)
    {
        if (material.gpuMaterial_.MaterialModel == Assets::Material::Enum::Mixture)
            reflective = &material.gpuMaterial_;
        if (material.gpuMaterial_.MaterialModel == Assets::Material::Enum::Lambertian)
            legacy = &material.gpuMaterial_;
    }

    REQUIRE(reflective);
    REQUIRE(legacy);
    CHECK(reflective->Fuzziness == Catch::Approx(0.06f).margin(1e-3f));
    CHECK(reflective->Metalness == Catch::Approx(0.85f).margin(1e-3f));
    CHECK(legacy->Fuzziness == Catch::Approx(1.0f).margin(1e-3f));
    CHECK(legacy->Metalness == Catch::Approx(0.0f).margin(1e-3f));
}

TEST_CASE("Scad loader: recreates module hierarchy with module names", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write("main.scad",
                                                     "module helper() { cube([1,1,1]); }\n"
                                                     "module house() { helper(); }\n"
                                                     "module roof() { translate([3,0,0]) cube([1,1,1]); }\n"
                                                     "color([1,0,0]) house();\n"
                                                     "color([1,0,0]) roof();\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    REQUIRE(nodes.size() == 3);
    Assets::Node* house = nullptr;
    Assets::Node* helper = nullptr;
    Assets::Node* roof = nullptr;
    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        if (node->GetName() == "house")
        {
            house = node.get();
        }
        else if (node->GetName() == "helper")
        {
            helper = node.get();
        }
        else if (node->GetName() == "roof")
        {
            roof = node.get();
        }
    }
    REQUIRE(house);
    REQUIRE(helper);
    REQUIRE(roof);
    CHECK(house->GetParent() == nullptr);
    CHECK(helper->GetParent() == house);
    CHECK(roof->GetParent() == nullptr);
}

TEST_CASE("Scad loader: keeps repeated leaf-module instances as separate nodes", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write("main.scad",
                                                     "module panel() { cube([1,1,1]); }\n"
                                                     "for (x = [0, 2]) translate([x,0,0]) panel();\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    REQUIRE(nodes.size() == 2);
    CHECK(nodes[0]->GetName() == "panel");
    CHECK(nodes[1]->GetName() == "panel");
    CHECK(nodes[0]->GetParent() == nullptr);
    CHECK(nodes[1]->GetParent() == nullptr);
}

TEST_CASE("Scad loader: reuses identical module meshes and materials", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write("main.scad",
                                                     "PANEL_BLUE = [0.2,0.4,0.8];\n"
                                                     "module panel() { color(PANEL_BLUE) cube([1,1,1]); }\n"
                                                     "translate([0,0,0]) panel();\n"
                                                     "translate([2,0,0]) panel();\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    REQUIRE(nodes.size() == 2);
    REQUIRE(models.size() == 1);
    REQUIRE(materials.size() == 1);

    auto firstRender = nodes[0]->GetComponent<Runtime::RenderComponent>();
    auto secondRender = nodes[1]->GetComponent<Runtime::RenderComponent>();
    REQUIRE(firstRender);
    REQUIRE(secondRender);
    CHECK(firstRender->GetModelId() == secondRender->GetModelId());
    CHECK(firstRender->GetMaterials()[0] == secondRender->GetMaterials()[0]);
    CHECK(materials[0].name_ == "PANEL_BLUE");
}

TEST_CASE("Scad loader: merges direct mesh buckets under one module node", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write("main.scad",
                                                     "module facade() {\n"
                                                     "  color([1,0,0]) cube([1,1,1]);\n"
                                                     "  color([0,1,0]) translate([2,0,0]) cube([1,1,1]);\n"
                                                     "}\n"
                                                     "facade();\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    REQUIRE(nodes.size() == 1);
    CHECK(nodes[0]->GetName() == "facade");

    auto render = nodes[0]->GetComponent<Runtime::RenderComponent>();
    REQUIRE(render);
    REQUIRE(models.size() == 1);
    REQUIRE(materials.size() == 2);
    CHECK(render->GetModelId() == 0);
    CHECK(models[0].SectionCount() == 2);
}

TEST_CASE("Scad loader: nested module calls keep translated child transforms", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write("main.scad",
                                                     "module leaf() { cube([1,1,1], center=true); }\n"
                                                     "module parent() { translate([0,-10,0]) leaf(); }\n"
                                                     "parent();\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    Assets::Node* leaf = nullptr;
    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        if (node->GetName() == "leaf")
        {
            leaf = node.get();
            break;
        }
    }

    REQUIRE(leaf);
    CHECK(leaf->WorldTranslation().z == Catch::Approx(10.0f).margin(1e-4f));
}

TEST_CASE("Scad loader: loads the bundled beer_cup sample when present", "[Unit][Scad]")
{
    const std::filesystem::path samplePath =
        std::filesystem::path(Utilities::FileHelper::GetPlatformFilePath("assets/scad/source/beer_cup.scad"));
    if (!std::filesystem::exists(samplePath))
    {
        WARN("assets/scad/source/beer_cup.scad not present; skipping sample load");
        return;
    }

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene("assets/scad/source/beer_cup.scad", environment, nodes, models, materials,
                                               lights, tracks, skeletons));

    CHECK(nodes.size() > 1); // glass, beer, foam, bubbles, handle ...
    CHECK(models.size() > 1);
    // At least one translucent (dielectric) material for the glass/liquid.
    bool anyDielectric = false;
    for (const auto& m : materials)
    {
        if (m.gpuMaterial_.MaterialModel == Assets::Material::Enum::Dielectric)
            anyDielectric = true;
    }
    CHECK(anyDielectric);

    glm::vec3 sceneMin(std::numeric_limits<float>::max());
    glm::vec3 sceneMax(std::numeric_limits<float>::lowest());
    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        auto render = node->GetComponent<Runtime::RenderComponent>();
        if (!render)
        {
            continue;
        }

        const Assets::Model& model = models[render->GetModelId()];
        const glm::mat4 world = node->WorldTransform();
        for (const Assets::Vertex& vertex : model.CPUVertices())
        {
            const glm::vec3 p = world * glm::vec4(vertex.Position, 1.0f);
            sceneMin = glm::min(sceneMin, p);
            sceneMax = glm::max(sceneMax, p);
        }
    }
    CHECK((sceneMax.y - sceneMin.y) < 0.12f);
    CHECK((sceneMax.x - sceneMin.x) < 0.12f);
    CHECK((sceneMax.z - sceneMin.z) < 0.12f);
}

TEST_CASE("Scad loader: bundled beer_cup glass body is hollow", "[Unit][Scad]")
{
    if (!ScadCsg::BackendAvailable())
    {
        return;
    }

    const std::filesystem::path samplePath =
        std::filesystem::path(Utilities::FileHelper::GetPlatformFilePath("assets/scad/source/beer_cup.scad"));
    if (!std::filesystem::exists(samplePath))
    {
        WARN("assets/scad/source/beer_cup.scad not present; skipping sample load");
        return;
    }

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene("assets/scad/source/beer_cup.scad", environment, nodes, models, materials,
                                               lights, tracks, skeletons));

    int glassBodyIndex = -1;
    for (size_t i = 0; i < materials.size(); ++i)
    {
        const glm::vec4 diffuse = materials[i].gpuMaterial_.Diffuse;
        if (diffuse.a == Catch::Approx(0.28f).margin(1e-3f))
        {
            glassBodyIndex = static_cast<int>(i);
            break;
        }
    }
    REQUIRE(glassBodyIndex >= 0);
    REQUIRE(static_cast<size_t>(glassBodyIndex) < models.size());

    const Assets::Model& glassBody = models[static_cast<size_t>(glassBodyIndex)];
    bool hasTopCenterCapVertex = false;
    bool hasTopInnerRimVertex = false;
    for (const Assets::Vertex& v : glassBody.CPUVertices())
    {
        const glm::vec3 p = v.Position;
        // Loader converts SCAD (x,y,z) to engine (x,z,-y), so cup top z=0.09m is y=0.09m.
        const float radial = std::sqrt(p.x * p.x + p.z * p.z);
        if (std::abs(p.y - 0.09f) < 1e-6f && radial < 0.001f)
        {
            hasTopCenterCapVertex = true;
        }
        if (std::abs(p.y - 0.09f) < 1e-6f && radial > 0.022f && radial < 0.0245f)
        {
            hasTopInnerRimVertex = true;
        }
    }
    CHECK_FALSE(hasTopCenterCapVertex);
    CHECK(hasTopInnerRimVertex);
}

TEST_CASE("Scad user module children() forwards child geometry", "[Unit][Scad]")
{
    const EvalResult all = EvalProgram("module wrap() { translate([0,0,1]) children(); }\n"
                                       "wrap() cube([2,2,2]);\n");
    CHECK(all.buckets.size() == 1);
    CHECK(TotalTriangles(all) == 12); // the single cube, forwarded

    const EvalResult pick = EvalProgram("module pick() { children(0); }\n"
                                        "pick() { cube([1,1,1]); cube([2,2,2]); }\n");
    CHECK(TotalTriangles(pick) == 12); // only child 0
}

TEST_CASE("Scad list comprehension drives a for-loop", "[Unit][Scad]")
{
    const EvalResult gen = EvalProgram("for (x = [for (i = [1:3]) i * 2]) translate([x,0,0]) cube([1,1,1]);\n");
    CHECK(TotalTriangles(gen) == 36); // 3 cubes

    const EvalResult filtered =
        EvalProgram("for (x = [for (i = [0:5]) if (i % 2 == 0) i]) translate([x,0,0]) cube([1,1,1]);\n");
    CHECK(TotalTriangles(filtered) == 36); // i = 0,2,4 -> 3 cubes

    const EvalResult eached =
        EvalProgram("for (x = [each [0, 5], for (i = [1:2]) i]) translate([x,0,0]) cube([1,1,1]);\n");
    CHECK(TotalTriangles(eached) == 48); // 0,5,1,2 -> 4 cubes

    const EvalResult dependent =
        EvalProgram("for (x = [for (i = [1:2], j = [0:i]) i + j]) translate([x,0,0]) cube([1,1,1]);\n");
    CHECK(dependent.warningCount == 0);
    CHECK(TotalTriangles(dependent) == 60); // i=1 has 2 j values, i=2 has 3
}

TEST_CASE("Scad let() binds inside a function body", "[Unit][Scad]")
{
    // The rule libraries (kit_geo_city, kit_road) name shared subexpressions in
    // function bodies. Without expression-level let, a footprint offset has to
    // recompute every normal three times and reads as one unbroken line.
    const EvalResult single =
        EvalProgram("function f(v) = let (l = v * 2) l + l;\n"
                    "for (i = [0 : f(1) - 1]) translate([i,0,0]) cube([1,1,1]);\n");
    CHECK(single.warningCount == 0);
    CHECK(TotalTriangles(single) == 48); // f(1) = 4 -> i = 0..3

    // The body is the whole expression, not just the first term, and later
    // bindings see earlier ones.
    const EvalResult chained =
        EvalProgram("function g(a) = let (b = a + 1, c = b * 2) c + b;\n"
                    "for (i = [1 : g(1)]) translate([i,0,0]) cube([1,1,1]);\n");
    CHECK(TotalTriangles(chained) == 72); // g(1): b=2, c=4 -> 6 cubes

    // The binding must not leak out of the let.
    const EvalResult scoped =
        EvalProgram("q = 3;\n"
                    "function h() = let (q = 99) 1;\n"
                    "for (i = [1 : h() + q]) translate([i,0,0]) cube([1,1,1]);\n");
    CHECK(TotalTriangles(scoped) == 48); // 1 + 3 = 4 cubes, not 100

    // The comprehension form still splices rather than yielding one value.
    const EvalResult comprehension =
        EvalProgram("for (x = [for (i = [1:3]) let (d = i * 2) d]) translate([x,0,0]) cube([1,1,1]);\n");
    CHECK(TotalTriangles(comprehension) == 36);
}

TEST_CASE("Scad echo / assert / str are accepted", "[Unit][Scad]")
{
    const EvalResult result = EvalProgram("echo(str(\"size=\", 5));\n"
                                          "assert(1 == 1);\n"
                                          "cube([1,1,1]);\n");
    CHECK(TotalTriangles(result) == 12);
}

TEST_CASE("Scad negative-determinant transforms keep outward winding", "[Unit][Scad]")
{
    const EvalResult result = EvalProgram("mirror([1,0,0]) cube([1,1,1]);\n");
    REQUIRE(result.buckets.size() == 1);

    const auto& tris = result.buckets.begin()->second.tris;
    REQUIRE(tris.size() == 36);
    const glm::dvec3 center(-0.5, 0.5, 0.5);
    for (size_t i = 0; i + 2 < tris.size(); i += 3)
    {
        const glm::dvec3 normal = glm::cross(tris[i + 1] - tris[i + 0], tris[i + 2] - tris[i + 0]);
        const glm::dvec3 centroid = (tris[i + 0] + tris[i + 1] + tris[i + 2]) / 3.0;
        CHECK(glm::dot(normal, centroid - center) > 0.0);
    }
}

TEST_CASE("Scad loader tags same-named roots by exact call-site placement", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::string source =
        "module chair() { cube([1,1,1]); }\n"
        "translate([0,0,0]) chair(); translate([2,0,0]) chair();\n";
    const std::filesystem::path mainPath = dir.Write("same_named.scad", source);

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));
    REQUIRE(nodes.size() == 2);

    const size_t firstCall = source.find("chair();", source.find('\n') + 1);
    const size_t secondCall = source.find("chair();", firstCall + 1);
    REQUIRE(firstCall != std::string::npos);
    REQUIRE(secondCall != std::string::npos);
    CHECK(nodes[0]->GetTag() == Assets::Scad::ScadPlacementTag(firstCall));
    CHECK(nodes[1]->GetTag() == Assets::Scad::ScadPlacementTag(secondCall));
    CHECK(nodes[0]->GetTag() != nodes[1]->GetTag());
}

TEST_CASE("Scad loader: use imports definitions without executing previews", "[Unit][Scad]")
{
    ScopedDir dir;
    dir.Write("lib.scad",
              "module box1() { cube([1,1,1]); }\n"
              "box1(); // standalone preview, must be ignored when use'd\n");
    const std::filesystem::path mainPath = dir.Write("main.scad",
                                                     "use <lib.scad>\n"
                                                     "box1();\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    REQUIRE(nodes.size() == 1);
    REQUIRE(models.size() == 1);
    REQUIRE(materials.size() == 1);
    // A single cube = 12 triangles = 36 vertices; preview was not executed.
    CHECK(models[0].NumberOfVertices() == 36);

    auto render = nodes[0]->GetComponent<Runtime::RenderComponent>();
    REQUIRE(render);
    CHECK(render->GetModelId() == 0);
}

TEST_CASE("Scad loader: comments and strings do not create use/include directives", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write("main.scad",
                                                     "echo(\"use <missing_from_string.scad>\");\n"
                                                     "// include <missing_from_comment.scad>\n"
                                                     "/* use <missing_from_block_comment.scad> */\n"
                                                     "cube([1,1,1]);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));
    REQUIRE(models.size() == 1);
    CHECK(models[0].NumberOfVertices() == 36);
}

TEST_CASE("Scad loader: include executes a file even if use imported it first", "[Unit][Scad]")
{
    ScopedDir dir;
    dir.Write("lib.scad",
              "module box1() { cube([1,1,1]); }\n"
              "box1();\n");
    const std::filesystem::path mainPath = dir.Write("main.scad",
                                                     "use <lib.scad>\n"
                                                     "include <lib.scad>\n"
                                                     "box1();\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));
    REQUIRE(nodes.size() == 2);
    REQUIRE(models.size() == 1);
    CHECK(nodes[0]->GetName() == "box1");
    CHECK(nodes[1]->GetName() == "box1");
    const auto firstRender = nodes[0]->GetComponent<Runtime::RenderComponent>();
    const auto secondRender = nodes[1]->GetComponent<Runtime::RenderComponent>();
    REQUIRE(firstRender);
    REQUIRE(secondRender);
    CHECK(firstRender->GetModelId() == secondRender->GetModelId());
    CHECK(models[0].NumberOfVertices() == 36);
}

TEST_CASE("Scad loader: include pastes the file's top level at the directive", "[Unit][Scad]")
{
    // A data file included at the top defines variables the includer's own assignments read.
    ScopedDir dir;
    dir.Write("data.scad", "SIDE = 2;\n");
    const std::filesystem::path mainPath = dir.Write("main.scad",
                                                     "include <data.scad>\n"
                                                     "W = SIDE * 3;\n"
                                                     "cube([W, 1, 1]);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));
    REQUIRE(models.size() == 1);
    CHECK(models[0].GetLocalAABBMax().x - models[0].GetLocalAABBMin().x == Catch::Approx(6.0f));
}

TEST_CASE("Scad loader: parse errors fail the load", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write("bad.scad", "cube([1, 2,\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    CHECK_FALSE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights,
                                                   tracks, skeletons));
}

TEST_CASE("Scad loader: gk_camera markers become fixed and path cameras", "[Unit][Scad]")
{
    ScopedDir dir;
    // Marker modules are zero-geometry virtual points (assets/scad/lib/gk_camera.scad);
    // inline copies keep the test independent of the asset tree.
    const std::filesystem::path mainPath = dir.Write("cams.scad",
                                                     "module gk_camera(name=\"cam\", fov=55, aperture=0, focal=0) {}\n"
                                                     "module gk_camera_key(path=\"fly\", t=0, fov=55, aperture=0, focal=0) {}\n"
                                                     "cube([10,10,1], center=true);\n"
                                                     "translate([0,-10,2]) gk_camera(name=\"entry\", fov=40);\n"
                                                     "translate([0,0,2]) gk_camera_key(path=\"fly\", t=0, fov=50);\n"
                                                     "translate([10,0,2]) gk_camera_key(path=\"fly\", t=4);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    // One fixed + one path camera; the auto-focus fallback must not be appended.
    REQUIRE(environment.cameras.size() == 2);

    // Fixed camera: SCAD (0,-10,2) -> engine (x, z, -y) = (0, 2, 10).
    const Assets::Camera& fixed = environment.cameras[0];
    CHECK(fixed.name == "entry");
    CHECK(fixed.FieldOfView == Catch::Approx(40.0f));
    CHECK(fixed.NodeName_ == "cam_entry");
    const glm::vec3 fixedEye = glm::vec3(glm::inverse(fixed.ModelView)[3]);
    CHECK(fixedEye.x == Catch::Approx(0.0f).margin(1e-4f));
    CHECK(fixedEye.y == Catch::Approx(2.0f).margin(1e-4f));
    CHECK(fixedEye.z == Catch::Approx(10.0f).margin(1e-4f));
    // Identity marker rotation: front = SCAD +Y -> engine -Z.
    const glm::vec3 fixedFwd = -glm::normalize(glm::vec3(fixed.ModelView[2]));
    CHECK(fixedFwd.z == Catch::Approx(-1.0f).margin(1e-4f));

    // Path camera: one NodeTransform track with world-baked keys.
    const Assets::Camera& path = environment.cameras[1];
    CHECK(path.name == "fly");
    CHECK(path.NodeName_ == "campath_fly");
    REQUIRE(tracks.size() == 1);
    const Assets::AnimationTrack& track = tracks[0];
    CHECK(track.Target_ == Assets::AnimationTrack::Target::NodeTransform);
    CHECK(track.AnimationName == "fly");
    CHECK(track.NodeName_ == "campath_fly");
    CHECK(track.Duration_ == Catch::Approx(4.0f));
    REQUIRE(track.TranslationChannel.Keys.size() == 2);
    REQUIRE(track.RotationChannel.Keys.size() == 2);
    CHECK(track.TranslationChannel.Keys[0].Time == Catch::Approx(0.0f));
    CHECK(track.TranslationChannel.Keys[1].Time == Catch::Approx(4.0f));
    // Keys are baked to engine world space: scad (10,0,2) -> engine (10, 2, 0).
    CHECK(track.TranslationChannel.Keys[1].Value.x == Catch::Approx(10.0f).margin(1e-4f));
    CHECK(track.TranslationChannel.Keys[1].Value.y == Catch::Approx(2.0f).margin(1e-4f));
    CHECK(track.TranslationChannel.Keys[1].Value.z == Catch::Approx(0.0f).margin(1e-4f));

    // The animated path node exists so Scene::EvaluateTracks can resolve it.
    const auto pathNode = std::ranges::find_if(nodes, [](const std::shared_ptr<Assets::Node>& node)
    { return node->GetName() == "campath_fly"; });
    REQUIRE(pathNode != nodes.end());
    CHECK((*pathNode)->Translation().x == Catch::Approx(0.0f).margin(1e-4f));
    CHECK((*pathNode)->Translation().y == Catch::Approx(2.0f).margin(1e-4f));
}

TEST_CASE("Scad loader: Z-up converts to engine Y-up", "[Unit][Scad]")
{
    ScopedDir dir;
    // A unit cube spanning z in [0,1] should occupy y in [0,1] after conversion.
    const std::filesystem::path mainPath = dir.Write("h.scad", "cube([1,1,1]);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    REQUIRE(models.size() == 1);
    CHECK(models[0].GetLocalAABBMin().y == Catch::Approx(0.0f).margin(1e-5f));
    CHECK(models[0].GetLocalAABBMax().y == Catch::Approx(1.0f).margin(1e-5f));
}

TEST_CASE("Scad loader: loads the bundled old_city sample when present", "[Unit][Scad]")
{
    const std::filesystem::path samplePath =
        std::filesystem::path(Utilities::FileHelper::GetPlatformFilePath("assets/scad/source/oldcity/old_city.scad"));
    if (!std::filesystem::exists(samplePath))
    {
    WARN("assets/scad/source/oldcity/old_city.scad not present in runtime root; skipping sample load");
        return;
    }

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene("assets/scad/source/oldcity/old_city.scad", environment, nodes, models, materials,
                                               lights, tracks, skeletons));

    CHECK(nodes.size() > 1);
    CHECK(models.size() > 1);
    CHECK(materials.size() > 1);

    glm::vec3 sceneMin(std::numeric_limits<float>::max());
    glm::vec3 sceneMax(std::numeric_limits<float>::lowest());
    for (const Assets::Model& model : models)
    {
        sceneMin = glm::min(sceneMin, model.GetLocalAABBMin());
        sceneMax = glm::max(sceneMax, model.GetLocalAABBMax());
    }

    // old_city.scad: terrain footprint 340 x 340 plus the official roads that
    // run past the terrain edge to the map border (see the scene header comment).
    const glm::vec3 extent = sceneMax - sceneMin;
    CHECK(extent.x == Catch::Approx(352.0f).margin(2.0f));
    CHECK(extent.z == Catch::Approx(352.0f).margin(2.0f));
    CHECK(extent.y > 10.0f);

    REQUIRE_FALSE(environment.cameras.empty());
    const Assets::Camera& camera = environment.cameras[0];
    const glm::vec3 center = (sceneMin + sceneMax) * 0.5f;
    const float radius = glm::length(extent) * 0.5f;
    const glm::vec3 eye = glm::vec3(glm::inverse(camera.ModelView)[3]);
    const float cameraDistance = glm::distance(eye, center);
    CHECK(camera.FarPlane > cameraDistance + radius);
    CHECK(camera.NearPlane < cameraDistance - radius);
}

namespace
{
    SceneEvalResult EvalSceneProgram(const std::string& src)
    {
        std::vector<Token> tokens;
        std::string err;
        REQUIRE(ScadLexer::Tokenize(src, tokens, err));

        Scope scope;
        REQUIRE(ScadParser::Parse(tokens, scope, err));

        std::unordered_map<std::string, StmtPtr> modules;
        std::unordered_map<std::string, StmtPtr> functions;
        Scope top;
        for (const StmtPtr& s : scope)
        {
            if (s->kind == StmtKind::ModuleDef)
                modules[s->name] = s;
            else if (s->kind == StmtKind::FunctionDef)
                functions[s->name] = s;
            else
                top.push_back(s);
        }

        Assets::ScadLoadOptions options;
        SceneEvalResult result;
        std::string evalErr;
        ScadEvaluator::EvaluateScene(top, modules, functions, options, result, evalErr);
        return result;
    }
} // namespace

TEST_CASE("Scad scene eval exports top-level variables", "[Unit][Scad]")
{
    const SceneEvalResult result = EvalSceneProgram("answer = 42;\n"
                                                    "name = \"agent\";\n"
                                                    "rolecolor = [1, 0, 1];\n"
                                                    "cube(1);\n");

    REQUIRE(result.topLevelVariables.count("answer") == 1);
    const Value& answer = result.topLevelVariables.at("answer");
    CHECK(answer.IsNumber());
    CHECK(answer.num == Catch::Approx(42.0));

    REQUIRE(result.topLevelVariables.count("name") == 1);
    CHECK(result.topLevelVariables.at("name").str == "agent");

    REQUIRE(result.topLevelVariables.count("rolecolor") == 1);
    glm::dvec3 color(0.0);
    REQUIRE(result.topLevelVariables.at("rolecolor").AsVec3(color));
    CHECK(color.x == Catch::Approx(1.0));
    CHECK(color.y == Catch::Approx(0.0));
    CHECK(color.z == Catch::Approx(1.0));
}

TEST_CASE("Scad scene eval retains module call metadata for authoring", "[Unit][Scad]")
{
    const SceneEvalResult result =
        EvalSceneProgram("module prop(seed = 1, dims = [2, 3, 4]) cube(dims);\n"
                         "color([0.2, 0.4, 0.6, 0.8]) translate([5, 6, 7]) prop(seed = 9);\n");

    REQUIRE(result.roots.size() == 1);
    const SceneNode& node = result.roots[0];
    CHECK(node.name == "prop");
    CHECK(node.sourceLine == 2);
    REQUIRE(node.parameters.size() == 2);
    CHECK(node.parameters[0].first == "seed");
    CHECK(node.parameters[0].second.AsNumber() == Catch::Approx(9.0));
    CHECK(node.parameters[1].first == "dims");
    glm::dvec3 dims(0.0);
    REQUIRE(node.parameters[1].second.AsVec3(dims));
    CHECK(dims.x == Catch::Approx(2.0));
    CHECK(dims.y == Catch::Approx(3.0));
    CHECK(dims.z == Catch::Approx(4.0));
    CHECK(node.hasCallColor);
    CHECK(node.callColor.r == Catch::Approx(0.2));
    CHECK(node.callColor.a == Catch::Approx(0.8));
    CHECK(node.localTransform[3].x == Catch::Approx(5.0));
    CHECK(node.localTransform[3].y == Catch::Approx(6.0));
    CHECK(node.localTransform[3].z == Catch::Approx(7.0));
}

TEST_CASE("Scad vector arithmetic and equality follow OpenSCAD for nested vectors and undef", "[Unit][Scad]")
{
    // [pos, euler] frames and matrices: + - * / and unary minus act per element.
    const SceneEvalResult result =
        EvalSceneProgram("a = [[1, 2, 3], [10, 20, 30]];\n"
                         "b = [[3, 4, 5], [30, 40, 50]];\n"
                         "mixed = a + (b - a) * 0.5;\n"
                         "neg = -a;\n"
                         "half = b / 2;\n"
                         "undefEqual = undef == undef;\n"
                         "missing = undef != undef;\n"
                         "vecEqual = [1, [2, 3]] == [1, [2, 3]];\n"
                         "vecDiffer = [1, 2] == [1, 3];\n"
                         "cube(1);\n");
    const auto row = [&](const char* name, size_t index)
    {
        glm::dvec3 v(0.0);
        REQUIRE(result.topLevelVariables.count(name) == 1);
        REQUIRE(result.topLevelVariables.at(name).Elements().size() == 2);
        REQUIRE(result.topLevelVariables.at(name).Elements()[index].AsVec3(v));
        return v;
    };
    CHECK(row("mixed", 0) == glm::dvec3(2.0, 3.0, 4.0));
    CHECK(row("mixed", 1) == glm::dvec3(20.0, 30.0, 40.0));
    CHECK(row("neg", 1) == glm::dvec3(-10.0, -20.0, -30.0));
    CHECK(row("half", 1) == glm::dvec3(15.0, 20.0, 25.0));
    // ... and equality: undef equals undef, vectors compare element-wise.
    const auto truth = [&](const char* name)
    {
        REQUIRE(result.topLevelVariables.count(name) == 1);
        return result.topLevelVariables.at(name).IsTruthy();
    };
    CHECK(truth("undefEqual"));
    CHECK_FALSE(truth("missing"));
    CHECK(truth("vecEqual"));
    CHECK_FALSE(truth("vecDiffer"));
}

TEST_CASE("Scad scene eval exports nested lists and generated keys", "[Unit][Scad]")
{
    const SceneEvalResult result =
        EvalSceneProgram("anim_walk = [\n"
                         "    [\"bone_leg_l\", \"rot\", [[0, [35, 0, 0]], [0.4, [-35, 0, 0]]]],\n"
                         "    [\"loop\", false],\n"
                         "];\n"
                         "anim_idle = [\n"
                         "    [\"bone_torso\", \"rot\", [for (t = [0 : 0.5 : 1]) [t, [2 * sin(180 * t), 0, 0]]]],\n"
                         "];\n"
                         "cube(1);\n");

    REQUIRE(result.topLevelVariables.count("anim_walk") == 1);
    const Value& walk = result.topLevelVariables.at("anim_walk");
    REQUIRE(walk.IsVec());
    REQUIRE(walk.Elements().size() == 2);

    const Value& channelRow = walk.Elements()[0];
    REQUIRE(channelRow.IsVec());
    REQUIRE(channelRow.Elements().size() == 3);
    CHECK(channelRow.Elements()[0].str == "bone_leg_l");
    CHECK(channelRow.Elements()[1].str == "rot");
    const Value& keys = channelRow.Elements()[2];
    REQUIRE(keys.IsVec());
    REQUIRE(keys.Elements().size() == 2);
    CHECK(keys.Elements()[1].Elements()[0].num == Catch::Approx(0.4));
    glm::dvec3 rot(0.0);
    REQUIRE(keys.Elements()[1].Elements()[1].AsVec3(rot));
    CHECK(rot.x == Catch::Approx(-35.0));

    const Value& loopRow = walk.Elements()[1];
    REQUIRE(loopRow.IsVec());
    CHECK(loopRow.Elements()[0].str == "loop");
    CHECK(loopRow.Elements()[1].type == Value::Type::Bool);
    CHECK_FALSE(loopRow.Elements()[1].boolean);

    // List-comprehension generated keys: t = 0, 0.5, 1.0
    REQUIRE(result.topLevelVariables.count("anim_idle") == 1);
    const Value& idleKeys = result.topLevelVariables.at("anim_idle").Elements()[0].Elements()[2];
    REQUIRE(idleKeys.IsVec());
    REQUIRE(idleKeys.Elements().size() == 3);
    CHECK(idleKeys.Elements()[1].Elements()[0].num == Catch::Approx(0.5));
    glm::dvec3 idleRot(0.0);
    REQUIRE(idleKeys.Elements()[1].Elements()[1].AsVec3(idleRot));
    CHECK(idleRot.x == Catch::Approx(2.0 * std::sin(0.5 * kPi)).margin(1e-6));
}

TEST_CASE("Scad scene eval top-level snapshot ignores module-local bindings", "[Unit][Scad]")
{
    const SceneEvalResult result = EvalSceneProgram("anim_walk = 1;\n"
                                                    "module body() { anim_walk = 99; local_only = 5; cube(1); }\n"
                                                    "body();\n");

    REQUIRE(result.topLevelVariables.count("anim_walk") == 1);
    CHECK(result.topLevelVariables.at("anim_walk").num == Catch::Approx(1.0));
    CHECK(result.topLevelVariables.count("local_only") == 0);
}

TEST_CASE("Scad user-module named parameters land in Node metadata", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write(
        "meta.scad",
        "module m(a = 1, b = true, c = \"x\", v = [1, 2]) { cube([1, 1, 1]); }\n"
        "m();\n"
        "m(a = 2.5, b = false);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights, tracks,
                                               skeletons));

    std::vector<std::string> metadata;
    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        if (node->GetName() == "m")
        {
            metadata.push_back(node->GetMetadata());
        }
    }
    REQUIRE(metadata.size() == 2);
    // A flat vector is spelled as its elements joined with ','.
    CHECK(metadata[0] == "a=1;b=true;c=x;v=1,2");
    CHECK(metadata[1] == "a=2.5;b=false;c=x;v=1,2");

    const FMetadata parsed = ParseScadMetadata(metadata[1]);
    CHECK(MetadataNumber(parsed, "a", 0.0) == Catch::Approx(2.5));
    CHECK(MetadataNumber(parsed, "missing", 7.0) == Catch::Approx(7.0));
    CHECK(MetadataBool(parsed, "b", true) == false);
    CHECK(MetadataBool(parsed, "missing", true) == true);
    CHECK(MetadataString(parsed, "c", "") == "x");
}

TEST_CASE("Scad metadata parser tolerates malformed records", "[Unit][Scad]")
{
    const FMetadata parsed = ParseScadMetadata("a=1;;=novalue;b=;c=3");
    CHECK(MetadataNumber(parsed, "a", 0.0) == Catch::Approx(1.0));
    CHECK(MetadataNumber(parsed, "b", 9.0) == Catch::Approx(9.0)); // empty value falls back
    CHECK(MetadataNumber(parsed, "c", 0.0) == Catch::Approx(3.0));
    CHECK(ParseScadMetadata("").empty());
}

// ---------------------------------------------------------------------------
// NextAstrobot mechanism contract (docs/projects/nextastrobot/): every movable
// mechanism piece is its own ab_part_* node hanging off the mechanism node,
// whose static shell is folded into a single gk_flatten'd model. Loading the
// real level guards both the kit split and the level's gameplay parameters.
// ---------------------------------------------------------------------------
TEST_CASE("Astro mechanisms expose movable ab_part_ nodes", "[Unit][Scad][Astro]")
{
    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;

    REQUIRE(Assets::FScadLoader::LoadScadScene("assets/scad/source/astro/sky_garden.scad", environment, nodes, models,
                                               materials, lights, tracks, skeletons));

    const auto findFirst = [&](std::string_view name) -> Assets::Node* {
        for (const std::shared_ptr<Assets::Node>& node : nodes)
        {
            if (node->GetName() == name)
            {
                return node.get();
            }
        }
        return nullptr;
    };
    const auto childNamed = [](Assets::Node& parent, std::string_view name) -> Assets::Node* {
        Assets::Node* found = nullptr;
        for (const std::shared_ptr<Assets::Node>& child : parent.Children())
        {
            if (child->GetName() == name)
            {
                CHECK(found == nullptr); // exactly one movable piece per mechanism here
                found = child.get();
            }
        }
        return found;
    };

    Assets::Node* pendulum = findFirst("ab_plat_pendulum");
    REQUIRE(pendulum != nullptr);
    // The shell is gk_flatten'd, so the mechanism node itself carries the render data.
    CHECK(pendulum->GetComponent<Runtime::RenderComponent>() != nullptr);
    Assets::Node* arm = childNamed(*pendulum, "ab_part_pendulum_arm");
    REQUIRE(arm != nullptr);
    CHECK(arm->GetComponent<Runtime::RenderComponent>() != nullptr);
    CHECK(MetadataNumber(ParseScadMetadata(pendulum->GetMetadata()), "period", 0.0) == Catch::Approx(3.2));
    CHECK(MetadataNumber(ParseScadMetadata(arm->GetMetadata()), "arm", 0.0) == Catch::Approx(4.5));

    Assets::Node* moving = findFirst("ab_plat_moving");
    REQUIRE(moving != nullptr);
    REQUIRE(childNamed(*moving, "ab_part_moving_car") != nullptr);
    const FMetadata movingMeta = ParseScadMetadata(moving->GetMetadata());
    CHECK(MetadataNumber(movingMeta, "rail", 0.0) == Catch::Approx(16.0));
    CHECK(MetadataNumber(movingMeta, "speed", 0.0) == Catch::Approx(2.5));

    Assets::Node* seesaw = findFirst("ab_plat_seesaw");
    REQUIRE(seesaw != nullptr);
    REQUIRE(childNamed(*seesaw, "ab_part_seesaw_plank") != nullptr);
    CHECK(MetadataNumber(ParseScadMetadata(seesaw->GetMetadata()), "amp", 0.0) == Catch::Approx(12.0));

    Assets::Node* gate = findFirst("ab_prop_gate_bars");
    REQUIRE(gate != nullptr);
    REQUIRE(childNamed(*gate, "ab_part_gate_grid") != nullptr);
    CHECK(MetadataNumber(ParseScadMetadata(gate->GetMetadata()), "idx", -1.0) == Catch::Approx(1.0));
    CHECK(MetadataBool(ParseScadMetadata(gate->GetMetadata()), "locked", true) == false);

    Assets::Node* button = findFirst("ab_prop_button");
    REQUIRE(button != nullptr);
    REQUIRE(childNamed(*button, "ab_part_button_cap") != nullptr);
    CHECK(MetadataNumber(ParseScadMetadata(button->GetMetadata()), "idx", -1.0) == Catch::Approx(1.0));

    Assets::Node* cage = findFirst("ab_prop_cage");
    REQUIRE(cage != nullptr);
    REQUIRE(childNamed(*cage, "ab_part_cage_dome") != nullptr);
    // The trapped robot stays outside the flattened shell so gameplay can re-pose it.
    REQUIRE(childNamed(*cage, "ab_char_bot") != nullptr);

    for (const char* mechanism : {"ab_plat_crumble", "ab_plat_spring", "ab_plat_roller", "ab_plat_zipline"})
    {
        Assets::Node* node = findFirst(mechanism);
        INFO(mechanism);
        REQUIRE(node != nullptr);
    }
    REQUIRE(childNamed(*findFirst("ab_plat_spring"), "ab_part_spring_cap") != nullptr);
    REQUIRE(childNamed(*findFirst("ab_plat_roller"), "ab_part_roller_drum") != nullptr);
    REQUIRE(childNamed(*findFirst("ab_plat_zipline"), "ab_part_zipline_car") != nullptr);
    // The crumbling slab is entirely movable, so the mechanism node is the part itself.
    REQUIRE(childNamed(*findFirst("ab_plat_crumble"), "ab_part_crumble_slab") != nullptr);

    // Two checkpoints, numbered along the route; the static hero placeholder is gone.
    int checkpoints = 0;
    for (const std::shared_ptr<Assets::Node>& node : nodes)
    {
        if (node->GetName() == "ab_prop_checkpoint")
        {
            ++checkpoints;
            const double idx = MetadataNumber(ParseScadMetadata(node->GetMetadata()), "idx", 0.0);
            CHECK(idx >= 1.0);
        }
    }
    CHECK(checkpoints == 2);
}

// ---------------------------------------------------------------------------
// Sculpt primitives and normal shaping (NextDayz visual upgrade V1-1):
// gk_round_box, gk_sweep, gk_crease, gk_puff_normals, $gk_detail.
// ---------------------------------------------------------------------------

namespace ScadSculptTest
{
    SceneEvalResult EvalScene(const std::string& src)
    {
        std::vector<Token> tokens;
        std::string err;
        REQUIRE(ScadLexer::Tokenize(src, tokens, err));
        Scope scope;
        REQUIRE(ScadParser::Parse(tokens, scope, err));

        std::unordered_map<std::string, StmtPtr> modules;
        std::unordered_map<std::string, StmtPtr> functions;
        Scope top;
        for (const StmtPtr& s : scope)
        {
            if (s->kind == StmtKind::ModuleDef)
                modules[s->name] = s;
            else if (s->kind == StmtKind::FunctionDef)
                functions[s->name] = s;
            else
                top.push_back(s);
        }
        Assets::ScadLoadOptions options;
        options.parallelTopLevel = false;
        SceneEvalResult result;
        std::string evalErr;
        REQUIRE(ScadEvaluator::EvaluateScene(top, modules, functions, options, result, evalErr));
        return result;
    }

    // Every mesh bucket in the scene, depth first.
    void CollectBuckets(const SceneNode& node, std::vector<const SceneMeshBucket*>& out)
    {
        for (const SceneMeshBucket& mesh : node.meshes)
            out.push_back(&mesh);
        for (const SceneNode& child : node.children)
            CollectBuckets(child, out);
    }

    std::vector<const SceneMeshBucket*> Buckets(const SceneEvalResult& result)
    {
        std::vector<const SceneMeshBucket*> out;
        for (const SceneNode& root : result.roots)
            CollectBuckets(root, out);
        return out;
    }

    size_t CountNodes(const SceneNode& node)
    {
        size_t count = 1;
        for (const SceneNode& child : node.children)
            count += CountNodes(child);
        return count;
    }

    using Key = std::tuple<double, double, double>;
    Key KeyOf(const glm::dvec3& p) { return {p.x, p.y, p.z}; }

    // Directed-edge census of a triangle soup with exact (bitwise) vertex
    // identity: a closed, consistently wound surface has every directed edge
    // exactly once and its reverse exactly once.
    struct EdgeCensus
    {
        size_t unmatched = 0; // edges whose reverse is missing (holes)
        size_t repeated = 0;  // directed edges used twice (bad winding / non-manifold)
        size_t degenerate = 0;
    };

    EdgeCensus CensusOf(const TriSoup& soup)
    {
        std::map<std::pair<Key, Key>, int> edges;
        EdgeCensus census;
        for (size_t t = 0; t + 2 < soup.size(); t += 3)
        {
            const glm::dvec3 cross = glm::cross(soup[t + 1] - soup[t], soup[t + 2] - soup[t]);
            if (glm::length(cross) < 1e-14)
                ++census.degenerate;
            for (int e = 0; e < 3; ++e)
                ++edges[{KeyOf(soup[t + e]), KeyOf(soup[t + (e + 1) % 3])}];
        }
        for (const auto& [edge, count] : edges)
        {
            if (count > 1)
                ++census.repeated;
            if (edges.find({edge.second, edge.first}) == edges.end())
                ++census.unmatched;
        }
        return census;
    }

    // Signed volume (divergence theorem): positive for outward winding.
    double SignedVolume(const TriSoup& soup)
    {
        double volume = 0.0;
        for (size_t t = 0; t + 2 < soup.size(); t += 3)
            volume += glm::dot(soup[t], glm::cross(soup[t + 1], soup[t + 2])) / 6.0;
        return volume;
    }

    std::vector<glm::vec3> ToEngine(const TriSoup& soup)
    {
        std::vector<glm::vec3> out;
        out.reserve(soup.size());
        for (const glm::dvec3& p : soup)
            out.push_back(ScadToWorldPos(p, 1.0));
        return out;
    }

    // Largest angle (degrees) between normals that share a position: 0 means
    // the surface shades smooth everywhere, no hard edge.
    float MaxNormalSplit(const std::vector<glm::vec3>& pos, const std::vector<glm::vec3>& normals)
    {
        std::map<std::tuple<float, float, float>, std::vector<glm::vec3>> byPosition;
        for (size_t i = 0; i < pos.size(); ++i)
            byPosition[{pos[i].x, pos[i].y, pos[i].z}].push_back(normals[i]);
        float worst = 0.0f;
        for (const auto& [position, list] : byPosition)
            for (const glm::vec3& n : list)
                worst = std::max(worst, glm::degrees(std::acos(std::clamp(glm::dot(n, list.front()), -1.0f, 1.0f))));
        return worst;
    }

TEST_CASE("gk_round_box is a closed, outward-wound box with exact seams", "[Unit][Scad]")
{
    for (int segs : {1, 2, 3, 5})
    {
        INFO("segs " << segs);
        TriSoup soup;
        ScadGeometry::BuildRoundBox(glm::dvec3(2.0, 1.0, 0.6), 0.1, segs, 2.0, true, soup);
        const EdgeCensus census = CensusOf(soup);
        CHECK(census.unmatched == 0);
        CHECK(census.repeated == 0);
        CHECK(census.degenerate == 0);

        glm::dvec3 lo(1e9), hi(-1e9);
        for (const glm::dvec3& p : soup)
        {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        CHECK(lo.x == Catch::Approx(-1.0));
        CHECK(hi.z == Catch::Approx(0.3));
        // Box volume minus what the rounding shaves off, never more than the box.
        const double volume = SignedVolume(soup);
        CHECK(volume > 0.0);
        CHECK(volume < 2.0 * 1.0 * 0.6);
        CHECK(volume > 2.0 * 1.0 * 0.6 * 0.95);
    }
}

TEST_CASE("gk_round_box with three arc segments shades smooth at the default threshold", "[Unit][Scad]")
{
    TriSoup soup;
    ScadGeometry::BuildRoundBox(glm::dvec3(1.0), 0.2, 3, 2.0, true, soup);
    const std::vector<glm::vec3> pos = ToEngine(soup);
    // 30 deg steps stay under the 35 deg default: no hard edge anywhere,
    // including the 45 deg seams where two faces meet (float noise only).
    CHECK(MaxNormalSplit(pos, ScadComputeSmoothNormals(pos, 35.0f)) < 0.1f);
    // A single segment is a chamfer: it keeps creases.
    TriSoup chamfer;
    ScadGeometry::BuildRoundBox(glm::dvec3(1.0), 0.2, 1, 2.0, true, chamfer);
    const std::vector<glm::vec3> chamferPos = ToEngine(chamfer);
    CHECK(MaxNormalSplit(chamferPos, ScadComputeSmoothNormals(chamferPos, 35.0f)) > 20.0f);
}

TEST_CASE("gk_round_box clamps its radius and degrades to a cube", "[Unit][Scad]")
{
    TriSoup cube;
    ScadGeometry::BuildRoundBox(glm::dvec3(1.0, 2.0, 3.0), 0.0, 3, 2.0, false, cube);
    CHECK(cube.size() == 36);

    TriSoup clamped;
    ScadGeometry::BuildRoundBox(glm::dvec3(1.0, 2.0, 3.0), 5.0, 3, 2.0, false, clamped);
    CHECK(CensusOf(clamped).unmatched == 0);
    CHECK(CensusOf(clamped).degenerate == 0);
    for (const glm::dvec3& p : clamped)
    {
        CHECK(p.x >= -1e-9);
        CHECK(p.x <= 1.0 + 1e-9);
    }

    // Non-positive size is an authoring error: warned and skipped.
    const SceneEvalResult result = EvalScene("gk_round_box([1, 0, 1]);\n");
    CHECK(result.warningCount == 1);
    CHECK(result.triangleCount == 0);
}

TEST_CASE("$gk_detail scales the sculpt primitives", "[Unit][Scad]")
{
    const SceneEvalResult full = EvalScene("gk_round_box([1, 1, 1], r = 0.2, segs = 4);\n");
    const SceneEvalResult half = EvalScene("$gk_detail = 0.5;\ngk_round_box([1, 1, 1], r = 0.2, segs = 4);\n");
    CHECK(full.warningCount == 0);
    CHECK(half.triangleCount > 0);
    CHECK(half.triangleCount < full.triangleCount);

    const SceneEvalResult tube = EvalScene("gk_sweep([[0,0,0],[0,0,1]], 0.1, fn = 16);\n");
    const SceneEvalResult thin = EvalScene("$gk_detail = 0.5;\ngk_sweep([[0,0,0],[0,0,1]], 0.1, fn = 16);\n");
    CHECK(thin.triangleCount < tube.triangleCount);
}

TEST_CASE("gk_sweep builds closed tubes with flat and round caps", "[Unit][Scad]")
{
    const std::vector<glm::dvec3> points = {{0, 0, 0}, {0.2, 0, 1}, {0.6, 0.3, 1.8}, {1.4, 0.3, 2.2}};
    const std::vector<double> radii = {0.25, 0.18, 0.12, 0.05};
    for (ScadGeometry::SweepCap cap : {ScadGeometry::SweepCap::Flat, ScadGeometry::SweepCap::Round})
    {
        TriSoup soup;
        ScadGeometry::BuildSweep(points, radii, 12, cap, 0.0, 1.0, soup);
        REQUIRE_FALSE(soup.empty());
        const EdgeCensus census = CensusOf(soup);
        CHECK(census.unmatched == 0);
        CHECK(census.repeated == 0);
        CHECK(census.degenerate == 0);
        CHECK(SignedVolume(soup) > 0.0);
    }

    TriSoup open;
    ScadGeometry::BuildSweep(points, radii, 12, ScadGeometry::SweepCap::None, 0.0, 1.0, open);
    CHECK(CensusOf(open).unmatched == 24); // the two end rings are open
}

TEST_CASE("gk_sweep frames do not flip through an inflection", "[Unit][Scad]")
{
    // A planar S-curve: a Frenet frame turns 180 deg at the inflection and
    // twists the tube through itself. With a parallel-transport frame every
    // side face points away from the centreline.
    std::vector<glm::dvec3> points;
    for (int i = 0; i <= 12; ++i)
        points.emplace_back(i * 0.5, std::sin(i * 0.5), 0.0);
    const double radius = 0.12;
    TriSoup soup;
    ScadGeometry::BuildSweep(points, std::vector<double>(points.size(), radius), 12, ScadGeometry::SweepCap::None, 0.0,
                             1.0, soup);
    REQUIRE_FALSE(soup.empty());

    std::vector<glm::dvec3> curve;
    for (int i = 0; i <= 6000; ++i)
    {
        const double x = i * 0.001;
        curve.emplace_back(x, std::sin(x), 0.0);
    }
    size_t inward = 0;
    for (size_t t = 0; t + 2 < soup.size(); t += 3)
    {
        const glm::dvec3 centroid = (soup[t] + soup[t + 1] + soup[t + 2]) / 3.0;
        const glm::dvec3 normal = glm::cross(soup[t + 1] - soup[t], soup[t + 2] - soup[t]);
        glm::dvec3 nearest = curve.front();
        for (const glm::dvec3& c : curve)
            if (glm::length(c - centroid) < glm::length(nearest - centroid))
                nearest = c;
        if (glm::dot(normal, centroid - nearest) <= 0.0)
            ++inward;
    }
    CHECK(inward == 0);
    for (const glm::dvec3& p : soup)
        CHECK(std::abs(p.z) <= radius + 1e-9);
}

TEST_CASE("gk_sweep warns on bad input", "[Unit][Scad]")
{
    CHECK(EvalScene("gk_sweep([[0,0,0]], 0.1);\n").warningCount == 1);
    CHECK(EvalScene("gk_sweep([[0,0,0],[0,0,1]], [0.1, 0.2, 0.3]);\n").warningCount == 1);
    CHECK(EvalScene("gk_sweep([[0,0,0],[0,0,1]], 0.1, cap = \"square\");\n").warningCount == 1);
}

TEST_CASE("gk_crease reaches geometry in nested module nodes", "[Unit][Scad]")
{
    // $fn by assignment: the evaluator does not read special variables passed
    // as call arguments (cylinder(..., $fn = 8)).
    const SceneEvalResult result = EvalScene("$fn = 8;\n"
                                             "module limb() cylinder(r = 0.1, h = 0.4);\n"
                                             "gk_crease(60) limb();\n"
                                             "translate([1, 0, 0]) limb();\n");
    CHECK(result.warningCount == 0);
    const auto buckets = Buckets(result);
    REQUIRE(buckets.size() == 2);

    size_t creased = 0;
    for (const SceneMeshBucket* bucket : buckets)
    {
        const std::vector<glm::vec3> pos = ToEngine(bucket->tris);
        const std::vector<glm::vec3> normals = ScadComputeShadedNormals(pos, 35.0f, bucket->normalSpans, bucket->normals, 1.0);
        if (bucket->normalSpans.empty())
        {
            // 45 deg between the sides of an octagon: hard at the default 35.
            CHECK(MaxNormalSplit(pos, normals) > 40.0f);
            continue;
        }
        ++creased;
        REQUIRE(bucket->normalSpans.size() == 1);
        CHECK(bucket->normalSpans[0].shading.smoothAngleDegrees == Catch::Approx(60.0f));
        CHECK(bucket->normalSpans[0].triCount == bucket->tris.size() / 3);
        // At 60 the sides blend; only the 90 deg cap rims stay hard.
        size_t sideSplits = 0;
        for (size_t i = 0; i < pos.size(); ++i)
        {
            const glm::vec3 face = glm::normalize(
                glm::cross(pos[i / 3 * 3 + 1] - pos[i / 3 * 3], pos[i / 3 * 3 + 2] - pos[i / 3 * 3]));
            if (std::abs(face.y) < 0.5f && glm::dot(face, normals[i]) > 0.9999f)
                ++sideSplits;
        }
        CHECK(sideSplits == 0);
    }
    CHECK(creased == 1);
}

TEST_CASE("gk_crease survives CSG and zero means hard facets", "[Unit][Scad]")
{
    const SceneEvalResult result =
        EvalScene("gk_crease(0) hull() { sphere(r = 0.5, $fn = 16); translate([1, 0, 0]) sphere(r = 0.5, $fn = 16); }\n");
    const auto buckets = Buckets(result);
    REQUIRE(buckets.size() == 1);
    REQUIRE(buckets[0]->normalSpans.size() == 1);
    CHECK(buckets[0]->normalSpans[0].shading.smoothAngleDegrees == 0.0f);
}

TEST_CASE("gk_puff_normals bends a blob's normals toward its centre", "[Unit][Scad]")
{
    const SceneEvalResult result = EvalScene("module lobe() sphere(r = 1, $fn = 12);\n"
                                             "gk_puff_normals(strength = 1, upBias = 0) {\n"
                                             "    color([0.2, 0.4, 0.1]) lobe();\n"
                                             "    color([0.3, 0.5, 0.1]) translate([1.2, 0, 0]) lobe();\n"
                                             "}\n");
    CHECK(result.warningCount == 0);
    // The blob is one piece: no nested node per lobe.
    size_t nodes = 0;
    for (const SceneNode& root : result.roots)
        nodes += CountNodes(root);
    CHECK(nodes == 1);

    const auto buckets = Buckets(result);
    REQUIRE(buckets.size() == 2);
    // The centre is the middle of both lobes' bounding box.
    glm::dvec3 lo(1e9), hi(-1e9);
    for (const SceneMeshBucket* bucket : buckets)
        for (const glm::dvec3& p : bucket->tris)
        {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    const glm::vec3 centre = ScadToWorldPos(0.5 * (lo + hi), 1.0);
    for (const SceneMeshBucket* bucket : buckets)
    {
        REQUIRE(bucket->normalSpans.size() == 1);
        const ScadShading& shading = bucket->normalSpans[0].shading;
        CHECK(shading.puff);
        CHECK(shading.puffCenter.x == Catch::Approx(0.5 * (lo.x + hi.x)));
        CHECK(shading.puffCenter.z == Catch::Approx(0.5 * (lo.z + hi.z)));
        // Half the longest bounding-box side: (1.2 + 2 * ~0.97) / 2.
        CHECK(shading.puffRadius > 1.4);
        CHECK(shading.puffRadius < 1.7);

        const std::vector<glm::vec3> pos = ToEngine(bucket->tris);
        const std::vector<glm::vec3> normals = ScadComputeShadedNormals(pos, 35.0f, bucket->normalSpans, bucket->normals, 1.0);
        size_t radialCorners = 0;
        size_t clampedCorners = 0;
        for (size_t i = 0; i < pos.size(); ++i)
        {
            const size_t t = i / 3 * 3;
            const glm::vec3 face = glm::normalize(glm::cross(pos[t + 1] - pos[t], pos[t + 2] - pos[t]));
            const glm::vec3 radial = glm::normalize(pos[i] - centre);
            if (glm::dot(radial, face) >= 0.26f)
            {
                // Strength 1: the normal is the direction from the blob centre.
                CHECK(glm::dot(normals[i], radial) == Catch::Approx(1.0f).margin(1e-4f));
                ++radialCorners;
            }
            else
            {
                // Faces turned toward the centre (where the lobes overlap) keep
                // their normal on their own side instead of shading black.
                CHECK(glm::dot(normals[i], face) >= 0.25f - 1e-4f);
                ++clampedCorners;
            }
        }
        CHECK(radialCorners > clampedCorners);
    }
}

TEST_CASE("ScadRig keeps gk_crease and gk_puff_normals in bone parts", "[Unit][ScadRig]")
{
    const SceneEvalResult result =
        EvalScene("$fn = 8;\n"
                  "module bone_root() { translate([0, 0, 1]) bone_arm(); }\n"
                  "module bone_arm() {\n"
                  "    gk_crease(60) cylinder(r = 0.05, h = 0.3);\n"
                  "    translate([0.5, 0, 0]) gk_puff_normals(strength = 1, upBias = 0) sphere(r = 0.1);\n"
                  "}\n"
                  "bone_root();\n");
    Assets::FRigAsset asset;
    std::string err;
    REQUIRE(Assets::FScadRigLoader::BuildRig(result, Assets::ScadRigLoadOptions{}, asset, err));

    const Assets::FRigPart* arm = nullptr;
    for (const Assets::FRigPart& part : asset.parts)
        if (part.bone >= 0 && asset.bones[static_cast<size_t>(part.bone)].name == "bone_arm")
            arm = &part;
    REQUIRE(arm != nullptr);
    const std::vector<Assets::Vertex>& vertices = asset.partModels[static_cast<size_t>(arm->modelIndex)].CPUVertices();
    REQUIRE_FALSE(vertices.empty());

    // The puff centre is the sphere's bounding-box centre, in bone space.
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const Assets::Vertex& v : vertices)
        if (v.Position.x > 0.3f)
        {
            lo = glm::min(lo, v.Position);
            hi = glm::max(hi, v.Position);
        }
    const glm::vec3 centre = 0.5f * (lo + hi);
    CHECK(centre.x == Catch::Approx(0.5f).margin(1e-3f));
    size_t puffed = 0;
    size_t smoothSides = 0;
    for (const Assets::Vertex& v : vertices)
    {
        if (v.Position.x > 0.3f)
        {
            const glm::vec3 radial = glm::normalize(v.Position - centre);
            CHECK(glm::dot(v.Normal, radial) == Catch::Approx(1.0f).margin(1e-4f));
            ++puffed;
        }
        else if (std::abs(v.Normal.y) < 0.5f)
        {
            // Octagon sides at 60: corners blend the two faces they join, so a
            // normal never lines up with one of the eight face directions.
            const float angle = glm::degrees(std::atan2(v.Normal.z, v.Normal.x));
            const float offFace = std::abs(std::remainder(angle - 22.5f, 45.0f));
            CHECK(offFace > 5.0f);
            ++smoothSides;
        }
    }
    CHECK(puffed > 0);
    CHECK(smoothSides > 0);
}

TEST_CASE("gk_round_box authors its exact surface normals", "[Unit][Scad]")
{
    const glm::dvec3 size(1.2, 0.8, 0.6);
    const double r = 0.15;
    TriSoup soup;
    TriSoup normals;
    ScadGeometry::BuildRoundBox(size, r, 3, 2.0, true, soup, &normals);
    REQUIRE(normals.size() == soup.size());
    // On a rounded box the normal at a point is the direction from the nearest
    // point of the inner (shrunk) box.
    const glm::dvec3 inner = size * 0.5 - glm::dvec3(r);
    for (size_t i = 0; i < soup.size(); ++i)
    {
        const glm::dvec3 expected = glm::normalize(soup[i] - glm::clamp(soup[i], -inner, inner));
        CHECK(glm::dot(normals[i], expected) == Catch::Approx(1.0).margin(1e-9));
    }

    // Superellipsoid corners still point outward.
    TriSoup squarish;
    TriSoup squarishNormals;
    ScadGeometry::BuildRoundBox(size, r, 4, 4.0, true, squarish, &squarishNormals);
    REQUIRE(squarishNormals.size() == squarish.size());
    for (size_t i = 0; i < squarish.size(); ++i)
    {
        CHECK(glm::dot(squarishNormals[i], squarish[i] - glm::clamp(squarish[i], -inner, inner)) > 0.0);
    }
}

TEST_CASE("Authored normals survive transforms and mixed buckets", "[Unit][Scad]")
{
    const SceneEvalResult result =
        EvalScene("color([0.5, 0.4, 0.3]) {\n"
                  "    cube(0.5);\n"
                  "    translate([2, 0, 0]) mirror([1, 0, 0]) scale([2, 1, 0.5]) gk_round_box([1, 1, 1], r = 0.2);\n"
                  "}\n");
    const auto buckets = Buckets(result);
    REQUIRE(buckets.size() == 1);
    const SceneMeshBucket& bucket = *buckets[0];
    REQUIRE(bucket.normals.size() == bucket.tris.size());
    // The cube came first and authored nothing: its corners are "compute".
    for (size_t i = 0; i < 36; ++i)
        CHECK(glm::length(bucket.normals[i]) == 0.0);
    // The mirrored, squashed box: unit normals, outward from its centre (2, 0, 0).
    for (size_t i = 36; i < bucket.tris.size(); ++i)
    {
        CHECK(glm::length(bucket.normals[i]) == Catch::Approx(1.0));
        CHECK(glm::dot(bucket.normals[i], bucket.tris[i] - glm::dvec3(2.0, 0.0, 0.0)) > 0.0);
    }

    // The loader uses them as they are (SCAD -> engine axes) and computes the rest.
    const std::vector<glm::vec3> pos = ToEngine(bucket.tris);
    const std::vector<glm::vec3> shaded = ScadComputeShadedNormals(pos, 35.0f, bucket.normalSpans, bucket.normals, 1.0);
    for (size_t i = 36; i < pos.size(); ++i)
    {
        const glm::dvec3& n = bucket.normals[i];
        CHECK(glm::dot(shaded[i], glm::vec3(float(n.x), float(n.z), float(-n.y))) == Catch::Approx(1.0f).margin(1e-5f));
    }
    const std::vector<glm::vec3> cubeOnly(pos.begin(), pos.begin() + 36);
    const std::vector<glm::vec3> cubeNormals = ScadComputeSmoothNormals(cubeOnly, 35.0f);
    for (size_t i = 0; i < 36; ++i)
        CHECK(shaded[i] == cubeNormals[i]);
}

TEST_CASE("gk_sweep authors tube, taper and cap normals", "[Unit][Scad]")
{
    TriSoup soup;
    TriSoup normals;
    ScadGeometry::BuildSweep({{0, 0, 0}, {0, 0, 2}}, {0.2, 0.2}, 12, ScadGeometry::SweepCap::Flat, 0.0, 1.0, soup,
                             &normals);
    REQUIRE(normals.size() == soup.size());
    size_t side = 0;
    size_t caps = 0;
    for (size_t t = 0; t + 2 < soup.size(); t += 3)
    {
        const bool cap = soup[t].z == soup[t + 1].z && soup[t].z == soup[t + 2].z;
        for (size_t c = 0; c < 3; ++c)
        {
            const glm::dvec3& n = normals[t + c];
            if (cap)
            {
                CHECK(std::abs(n.z) == Catch::Approx(1.0));
                ++caps;
            }
            else
            {
                // A straight cylinder: radial, horizontal normals.
                CHECK(n.z == Catch::Approx(0.0).margin(1e-12));
                const glm::dvec3 radial = glm::normalize(glm::dvec3(soup[t + c].x, soup[t + c].y, 0.0));
                CHECK(glm::dot(n, radial) == Catch::Approx(1.0));
                ++side;
            }
        }
    }
    CHECK(side > 0);
    CHECK(caps > 0);

    // A cone-like taper leans the side normals toward the thin end (+z here).
    TriSoup cone;
    TriSoup coneNormals;
    ScadGeometry::BuildSweep({{0, 0, 0}, {0, 0, 1}}, {0.4, 0.1}, 12, ScadGeometry::SweepCap::None, 0.0, 1.0, cone,
                             &coneNormals);
    const double lean = std::atan(0.3); // dr/ds = -0.3
    for (const glm::dvec3& n : coneNormals)
        CHECK(n.z == Catch::Approx(std::sin(lean)).margin(1e-9));
}

// ---------------------------------------------------------------------------
// Tactile materials (V1-2): gk_material ior / subsurface / sheen, gk_foliage.
// ---------------------------------------------------------------------------

TEST_CASE("Material::Surface keeps the historical mapping without a style", "[Unit][Scad]")
{
    using Assets::Material;
    const Material matte = Material::Surface(glm::vec3(0.5f), 1.0f, 0.0f);
    CHECK(matte.MaterialModel == Material::Enum::Lambertian);
    CHECK_FALSE(matte.IsFoliage());
    const Material glossy = Material::Surface(glm::vec3(0.5f), 0.4f, 0.2f);
    CHECK(glossy.MaterialModel == Material::Enum::Mixture);
    CHECK(glossy.RefractionIndex == Catch::Approx(1.45f));
    CHECK(glossy.Reserved2 == 0.0f);
    CHECK(glossy.Reserved3 == 0.0f);
    static_assert(sizeof(Material) == 64, "GPU material layout must not grow");
}

TEST_CASE("gk_material subsurface, sheen and ior become Mixture parameters", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write(
        "tactile.scad",
        "gk_material([0.8, 0.6, 0.5], roughness = 0.78, ior = 1.26, subsurface = 0.55) cube(1);\n"
        "translate([2, 0, 0]) gk_material([0.3, 0.3, 0.5], sheen = 0.45) cube(1);\n"
        "translate([4, 0, 0]) gk_material([0.3, 0.3, 0.5]) cube(1);\n"
        "translate([6, 0, 0]) gk_material([0.6, 0.5, 0.4], ior = 1.2) cube(1);\n");

    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;
    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights,
                                               tracks, skeletons));
    // Same colour, different style: the fabric and the plain cube never share a slot.
    REQUIRE(materials.size() == 4);

    const auto find = [&](float r) -> const Assets::Material*
    {
        for (const Assets::FMaterial& m : materials)
            if (std::abs(m.gpuMaterial_.Diffuse.r - r) < 1e-3f)
                return &m.gpuMaterial_;
        return nullptr;
    };
    const Assets::Material* skin = find(0.8f);
    REQUIRE(skin);
    CHECK(skin->MaterialModel == Assets::Material::Enum::Mixture);
    CHECK(skin->RefractionIndex == Catch::Approx(1.26f));
    CHECK(skin->Reserved2 == Catch::Approx(0.55f));
    CHECK(skin->Reserved3 == 0.0f);

    int fabric = 0;
    int plain = 0;
    for (const Assets::FMaterial& m : materials)
    {
        const Assets::Material& g = m.gpuMaterial_;
        if (std::abs(g.Diffuse.r - 0.3f) > 1e-3f)
            continue;
        if (g.Reserved3 > 0.0f)
        {
            // Roughness 1 with a style: a Mixture whose IOR 1.0 leaves no specular film.
            ++fabric;
            CHECK(g.MaterialModel == Assets::Material::Enum::Mixture);
            CHECK(g.Reserved3 == Catch::Approx(0.45f));
            CHECK(g.RefractionIndex == Catch::Approx(1.0f));
        }
        else
        {
            ++plain;
            CHECK(g.MaterialModel == Assets::Material::Enum::Lambertian);
        }
    }
    CHECK(fabric == 1);
    CHECK(plain == 1);

    const Assets::Material* clay = find(0.6f);
    REQUIRE(clay);
    CHECK(clay->MaterialModel == Assets::Material::Enum::Mixture);
    CHECK(clay->RefractionIndex == Catch::Approx(1.2f));
    CHECK(clay->Reserved2 == 0.0f);
}

TEST_CASE("gk_foliage makes a transmissive Lambertian leaf", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath =
        dir.Write("leaf.scad", "gk_foliage([0.2, 0.35, 0.12], transmission = 0.7, thickness = 0.05) sphere(1);\n"
                               "translate([3, 0, 0]) color([0.2, 0.35, 0.12]) sphere(1);\n");
    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;
    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights,
                                               tracks, skeletons));
    REQUIRE(materials.size() == 2);
    int leaves = 0;
    for (const Assets::FMaterial& m : materials)
    {
        CHECK(m.gpuMaterial_.MaterialModel == Assets::Material::Enum::Lambertian);
        if (m.gpuMaterial_.IsFoliage())
        {
            ++leaves;
            CHECK(m.gpuMaterial_.Reserved2 == Catch::Approx(0.7f));
            CHECK(m.gpuMaterial_.Reserved3 == Catch::Approx(0.05f));
        }
    }
    CHECK(leaves == 1);
}

TEST_CASE("ScadRig sections carry the surface style into their materials", "[Unit][ScadRig]")
{
    const SceneEvalResult result =
        EvalScene("module bone_root() {\n"
                  "    gk_material([0.8, 0.6, 0.5], roughness = 0.78, subsurface = 0.55) cube(0.1);\n"
                  "    gk_material([0.8, 0.6, 0.5], roughness = 0.78) translate([0, 0, 0.3]) cube(0.1);\n"
                  "    gk_foliage([0.2, 0.4, 0.1]) translate([0, 0, 0.6]) cube(0.1);\n"
                  "}\n"
                  "bone_root();\n");
    Assets::FRigAsset asset;
    std::string err;
    REQUIRE(Assets::FScadRigLoader::BuildRig(result, Assets::ScadRigLoadOptions{}, asset, err));
    REQUIRE(asset.parts.size() == 1);
    const Assets::FRigPart& part = asset.parts[0];
    REQUIRE(part.sectionStyles.size() == 3);

    std::vector<Assets::FMaterial> materials;
    int skin = 0;
    int plain = 0;
    int leaf = 0;
    for (size_t section = 0; section < part.sectionStyles.size(); ++section)
    {
        const Assets::Material& m =
            materials[Assets::SceneBuilder::AddRigSectionMaterial(materials, part, section)].gpuMaterial_;
        if (m.IsFoliage())
            ++leaf;
        else if (m.Reserved2 > 0.0f)
        {
            ++skin;
            CHECK(m.MaterialModel == Assets::Material::Enum::Mixture);
            CHECK(m.Reserved2 == Catch::Approx(0.55f));
        }
        else
        {
            ++plain;
            CHECK(m.RefractionIndex == Catch::Approx(1.45f));
        }
    }
    CHECK(skin == 1);
    CHECK(plain == 1);
    CHECK(leaf == 1);
}

TEST_CASE("gk_material shadow = false splits window glass into a light-passing node", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath = dir.Write(
        "window.scad", "module window() {\n"
                       "    color([0.5, 0.4, 0.3]) cube([1, 0.2, 1]);\n"
                       "    gk_material([0.06, 0.075, 0.075], roughness = 0.04, shadow = false)\n"
                       "        translate([0.1, 0.05, 0.1]) cube([0.8, 0.02, 0.8]);\n"
                       "}\n"
                       "window();\n");
    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;
    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights,
                                               tracks, skeletons));

    std::shared_ptr<Assets::Node> frame;
    std::shared_ptr<Assets::Node> glass;
    for (const auto& node : nodes)
    {
        if (node->GetName() == "window")
            frame = node;
        if (node->GetName() == "window__glass")
            glass = node;
    }
    REQUIRE(frame);
    REQUIRE(glass);
    CHECK(glass->GetParent() == frame.get());

    const auto frameRender = frame->GetComponent<Runtime::RenderComponent>();
    const auto glassRender = glass->GetComponent<Runtime::RenderComponent>();
    REQUIRE(frameRender);
    REQUIRE(glassRender);
    CHECK(frameRender->GetCastShadows());
    CHECK(frameRender->GetRayTraceVisible());
    // Drawn and collided with, but sun, sky and GI pass through it.
    CHECK(glassRender->GetVisible());
    CHECK(glassRender->GetRayCastVisible());
    CHECK_FALSE(glassRender->GetCastShadows());
    CHECK_FALSE(glassRender->GetRayTraceVisible());
    CHECK_FALSE(glassRender->GetReceiveGI());
}

// ---------------------------------------------------------------------------
// Baked vertex occlusion and macro variation (V1-3).
// ---------------------------------------------------------------------------

TEST_CASE("Vertex shading payload round-trips through Tangent.w and GPUVertex", "[Unit][Scad]")
{
    for (float handedness : {1.0f, -1.0f})
    {
        for (float ao : {1.0f, 0.8f, 0.55f})
        {
            for (bool macro : {false, true})
            {
                const float w = Assets::EncodeTangentW(handedness, ao, macro);
                CHECK((w < 0.0f) == (handedness < 0.0f));
                CHECK(Assets::TangentWOcclusion(w) == Catch::Approx(ao).margin(0.01f));
                CHECK(((Assets::TangentWPayload(w) & 1u) != 0u) == macro);

                Assets::Vertex vertex{};
                vertex.Tangent = glm::vec4(1, 0, 0, w);
                vertex.MaterialIndex = 7;
                const Assets::GPUVertex packed = Assets::MakeVertex(vertex);
                const uint32_t high = packed.tangentw >> 8u;
                CHECK((packed.tangentw & 0xFFu) == 7u);
                CHECK((high & 0x3u) == (handedness > 0.0f ? 2u : 0u));
                CHECK((high >> 2u) == Assets::TangentWPayload(w));
            }
        }
    }
    // Loaders that write plain +-1 carry no payload.
    CHECK(Assets::TangentWPayload(1.0f) == 0u);
    CHECK(Assets::TangentWPayload(-1.0f) == 0u);
    CHECK(Assets::TangentWPayload(0.0f) == 0u);
}

TEST_CASE("Vertex occlusion darkens inside corners and wall feet only", "[Unit][Scad]")
{
    // An L of a 1 m floor and a 1 m wall sharing an edge (engine space, +Y up).
    const std::vector<glm::vec3> pos = {
        // floor, normal +Y
        {0, 0, 0}, {1, 0, 1}, {1, 0, 0},
        {0, 0, 0}, {0, 0, 1}, {1, 0, 1},
        // wall at x = 0, normal +X
        {0, 0, 0}, {0, 1, 0}, {0, 1, 1},
        {0, 0, 0}, {0, 1, 1}, {0, 0, 1},
    };
    std::vector<glm::vec3> normals(pos.size());
    for (size_t i = 0; i < 6; ++i)
        normals[i] = glm::vec3(0, 1, 0);
    for (size_t i = 6; i < 12; ++i)
        normals[i] = glm::vec3(1, 0, 0);

    const std::vector<float> cavityOnly = ScadComputeVertexOcclusion(pos, normals, {}, 1.0f, 0.0f, 1.0);
    // The shared edge (x = 0, y = 0) is an inside corner: both faces darken there.
    CHECK(cavityOnly[0] < 0.9f);
    CHECK(cavityOnly[6] < 0.9f);
    // The open far edge of the floor and the wall top stay open.
    CHECK(cavityOnly[2] == Catch::Approx(1.0f));
    CHECK(cavityOnly[7] == Catch::Approx(1.0f));
    for (float ao : cavityOnly)
        CHECK(ao >= 0.55f - 1e-6f);

    const std::vector<float> groundOnly = ScadComputeVertexOcclusion(pos, normals, {}, 0.0f, 0.35f, 1.0);
    // Wall foot darkens, wall top does not; the floor (horizontal) never does.
    CHECK(groundOnly[6] == Catch::Approx(0.65f));
    CHECK(groundOnly[7] == Catch::Approx(1.0f));
    for (size_t i = 0; i < 6; ++i)
        CHECK(groundOnly[i] == Catch::Approx(1.0f));

    // A closed box has only outside corners.
    TriSoup box;
    ScadGeometry::BuildCube(glm::dvec3(1.0), false, box);
    const std::vector<glm::vec3> boxPos = ToEngine(box);
    const std::vector<float> boxAo =
        ScadComputeVertexOcclusion(boxPos, ScadComputeSmoothNormals(boxPos, 35.0f), {}, 1.0f, 0.0f, 1.0);
    for (float ao : boxAo)
        CHECK(ao == Catch::Approx(1.0f));

    // gk_ao(0, 0) turns both terms off for its subtree.
    ScadNormalSpan off;
    off.firstTri = 0;
    off.triCount = 4;
    off.shading.aoStrength = 0.0f;
    off.shading.aoGround = 0.0f;
    for (float ao : ScadComputeVertexOcclusion(pos, normals, {off}, 1.0f, 0.35f, 1.0))
        CHECK(ao == Catch::Approx(1.0f));
}

TEST_CASE("Scene and rig meshes carry baked occlusion and macro variation", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path mainPath =
        dir.Write("ao.scad", "module crate() cube([1, 1, 1]);\n"
                             "module printed() gk_texture(\"plaster\") cube([1, 1, 1]);\n"
                             "module quiet() gk_ao(0, 0) cube([1, 1, 1]);\n"
                             "crate();\n"
                             "translate([3, 0, 0]) printed();\n"
                             "translate([6, 0, 0]) quiet();\n");
    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;
    REQUIRE(Assets::FScadLoader::LoadScadScene(mainPath.string(), environment, nodes, models, materials, lights,
                                               tracks, skeletons));

    const auto modelOf = [&](const std::string& name) -> const Assets::Model*
    {
        for (const auto& node : nodes)
            if (node->GetName() == name)
                if (auto render = node->GetComponent<Runtime::RenderComponent>())
                    return &models[render->GetModelId()];
        return nullptr;
    };
    const Assets::Model* crate = modelOf("crate");
    const Assets::Model* printed = modelOf("printed");
    const Assets::Model* quiet = modelOf("quiet");
    REQUIRE(crate);
    REQUIRE(printed);
    REQUIRE(quiet);

    // Wall feet of the plain crate darken, its top does not; no macro variation without a print.
    bool footDarkened = false;
    for (const Assets::Vertex& v : crate->CPUVertices())
    {
        const float ao = Assets::TangentWOcclusion(v.Tangent.w);
        if (v.Position.y < 0.01f && std::abs(v.Normal.y) < 0.1f)
            footDarkened = footDarkened || ao < 0.8f;
        if (v.Position.y > 0.99f)
            CHECK(ao == Catch::Approx(1.0f));
        CHECK((Assets::TangentWPayload(v.Tangent.w) & 1u) == 0u);
    }
    CHECK(footDarkened);
    for (const Assets::Vertex& v : printed->CPUVertices())
        CHECK((Assets::TangentWPayload(v.Tangent.w) & 1u) == 1u);
    for (const Assets::Vertex& v : quiet->CPUVertices())
        CHECK(Assets::TangentWPayload(v.Tangent.w) == 0u);

    // Rig parts: a bone frame's z = 0 is not the ground.
    const SceneEvalResult rig = EvalScene("module bone_root() cube([0.2, 0.2, 0.2]);\nbone_root();\n");
    Assets::FRigAsset asset;
    std::string err;
    REQUIRE(Assets::FScadRigLoader::BuildRig(rig, Assets::ScadRigLoadOptions{}, asset, err));
    REQUIRE(asset.parts.size() == 1);
    for (const Assets::Vertex& v : asset.partModels[static_cast<size_t>(asset.parts[0].modelIndex)].CPUVertices())
        CHECK(Assets::TangentWPayload(v.Tangent.w) == 0u);
}
} // namespace ScadSculptTest

TEST_CASE("SCAD decal detail scales keep distinct material buckets", "[Unit][Scad][ProceduralTexture]")
{
    const auto scene = ScadSculptTest::EvalScene(R"(
module apron() {
    for (n=[0,8,16])
        gk_texture("tiles", scale=16, decal_repeat=n)
            gk_material([1,0.6,0.1]) translate([n,0,0]) cube([1,1,1]);
}
apron();
)");
    REQUIRE(scene.warningCount == 0);
    REQUIRE(scene.roots.size() == 1);
    std::vector<float> repeats;
    for (const auto& mesh : scene.roots.front().meshes)
    {
        repeats.push_back(mesh.material.decalRepeat);
    }
    std::sort(repeats.begin(), repeats.end());
    CHECK(repeats == std::vector<float>{0, 8, 16});
}

TEST_CASE("Cylindrical prints wrap seamlessly in their SCAD projection frame", "[Unit][Scad][ProceduralTexture]")
{
    const auto scene = ScadSculptTest::EvalScene(R"(
module segment() rotate_extrude($fn = 7) translate([1.5, 0]) square([1, 3]);
module bone_root() {
    translate([7, 3, 0]) rotate([0, 90, 0])
        gk_texture("tiles", scale = 1.4, cylinder_radius = 2, polar_caps = true)
            gk_material([1, 1, 1]) translate([0, 0, 2]) rotate([0, 0, 15]) segment();
}
bone_root();
)");
    Assets::FRigAsset asset;
    std::string error;
    REQUIRE(Assets::FScadRigLoader::BuildRig(scene, Assets::ScadRigLoadOptions{}, asset, error));
    REQUIRE(asset.partModels.size() == 1);
    const auto& vertices = asset.partModels.front().CPUVertices();
    const auto& indices = asset.partModels.front().CPUIndices();
    bool sawCap = false;
    bool crossedSeam = false;
    constexpr float repeats = 9.0f;
    constexpr float tau = static_cast<float>(2.0 * kPi);
    for (size_t i = 0; i + 2 < indices.size(); i += 3)
    {
        const auto& first = vertices[indices[i]];
        const bool cap = std::abs(first.Normal.x) > 0.99f;
        sawCap = sawCap || cap;
        const float firstTurn = std::atan2(-first.Position.z - 3.0f, -first.Position.y) / tau;
        for (size_t k = 0; k < 3; ++k)
        {
            const auto& v = vertices[indices[i + k]];
            const glm::vec2 radial(-v.Position.y, -v.Position.z - 3.0f);
            const float turn = std::atan2(radial.y, radial.x) / tau;
            const float deltaU = v.TexCoord.x - first.TexCoord.x;
            CHECK(deltaU == Catch::Approx(std::remainder(turn - firstTurn, 1.0f) * repeats).margin(1e-4f));
            CHECK(std::remainder(v.TexCoord.x - turn * repeats, 1.0f) == Catch::Approx(0.0f).margin(1e-4f));
            const float expectedV = (cap ? glm::length(radial) : v.Position.x - 7.0f) / 1.4f;
            CHECK(std::remainder(v.TexCoord.y - expectedV, 1.0f) == Catch::Approx(0.0f).margin(1e-4f));
            const glm::vec3 tangent(v.Tangent);
            CHECK(glm::length(tangent) == Catch::Approx(1.0f));
            CHECK(glm::dot(tangent, v.Normal) == Catch::Approx(0.0f).margin(1e-5f));
            if (!cap)
            {
                const glm::vec3 bitangent = glm::cross(v.Normal, tangent) * std::copysign(1.0f, v.Tangent.w);
                CHECK(bitangent.x > 0.99f);
                crossedSeam = crossedSeam || std::abs(turn - firstTurn) > 0.5f;
            }
        }
    }
    CHECK(sawCap);
    CHECK(crossedSeam);
}

TEST_CASE("Special variables passed as call arguments reach builtin primitives", "[Unit][Scad]")
{
    // Per-call `$fn` must tessellate exactly like the same value set in scope.
    auto same = [](const std::string& perCall, const std::string& scoped)
    {
        const size_t a = TotalTriangles(EvalProgram(perCall));
        const size_t b = TotalTriangles(EvalProgram(scoped));
        CHECK(a > 0);
        CHECK(a == b);
        return a;
    };
    const size_t cyl8 = same("cylinder(r = 1, h = 1, $fn = 8);\n", "$fn = 8;\ncylinder(r = 1, h = 1);\n");
    CHECK(cyl8 == 8 * 2 + 8 * 2); // 8 side quads + two fan-triangulated octagon caps
    CHECK(cyl8 != TotalTriangles(EvalProgram("cylinder(r = 1, h = 1);\n")));

    same("sphere(r = 1, $fn = 6);\n", "$fn = 6;\nsphere(r = 1);\n");
    same("linear_extrude(height = 1) circle(r = 1, $fn = 7);\n", "$fn = 7;\nlinear_extrude(height = 1) circle(r = 1);\n");
    same("rotate_extrude($fn = 9) translate([2, 0]) square([1, 1]);\n",
         "$fn = 9;\nrotate_extrude() translate([2, 0]) square([1, 1]);\n");
    same("cylinder(r = 1, h = 1, $fa = 30, $fs = 0.01);\n", "$fa = 30;\n$fs = 0.01;\ncylinder(r = 1, h = 1);\n");

    // A transform's special variables apply to its whole subtree.
    same("translate([1, 0, 0], $fn = 5) { cylinder(r = 1, h = 1); sphere(r = 1); }\n",
         "$fn = 5;\ntranslate([1, 0, 0]) { cylinder(r = 1, h = 1); sphere(r = 1); }\n");

    // The value is the call's own: it does not leak to the next statement.
    same("cylinder(r = 1, h = 1, $fn = 8);\ncylinder(r = 1, h = 1);\n",
         "cylinder(r = 1, h = 1, $fn = 8);\n$fn = 0;\ncylinder(r = 1, h = 1);\n");
    const size_t defaultCyl = TotalTriangles(EvalProgram("cylinder(r = 1, h = 1);\n"));
    CHECK(TotalTriangles(EvalProgram("cylinder(r = 1, h = 1, $fn = 8);\ncylinder(r = 1, h = 1);\n")) ==
          cyl8 + defaultCyl);

    // It is evaluated in the caller's scope.
    same("n = 4;\ncylinder(r = 1, h = 1, $fn = n * 2);\n", "$fn = 8;\ncylinder(r = 1, h = 1);\n");
}

TEST_CASE("Special variables passed to user modules use dynamic scope", "[Unit][Scad]")
{
    const size_t cyl8 = TotalTriangles(EvalProgram("cylinder(r = 1, h = 1, $fn = 8);\n"));
    const size_t cyl5 = TotalTriangles(EvalProgram("cylinder(r = 1, h = 1, $fn = 5);\n"));
    REQUIRE(cyl8 != cyl5);

    // Visible to the module body, through nested modules.
    CHECK(TotalTriangles(EvalProgram("module part() cylinder(r = 1, h = 1);\n"
                                     "module kit() part();\n"
                                     "kit($fn = 8);\n")) == cyl8);

    // Visible to the caller's children evaluated through children().
    CHECK(TotalTriangles(EvalProgram("module wrap() translate([1, 0, 0]) children();\n"
                                     "wrap($fn = 8) cylinder(r = 1, h = 1);\n")) == cyl8);

    // An assignment in the body, or a value passed further down, wins.
    CHECK(TotalTriangles(EvalProgram("module part() { $fn = 5; cylinder(r = 1, h = 1); }\n"
                                     "part($fn = 8);\n")) == cyl5);
    CHECK(TotalTriangles(EvalProgram("module part() cylinder(r = 1, h = 1, $fn = 5);\n"
                                     "part($fn = 8);\n")) == cyl5);

    // Parameter defaults see the call's special variables; ordinary params still bind.
    CHECK(TotalTriangles(EvalProgram("module part(n = $fn) cylinder(r = 1, h = 1, $fn = n);\n"
                                     "part($fn = 8);\n")) == cyl8);
    CHECK(TotalTriangles(EvalProgram("module part(r = 1) cylinder(r = r, h = 1);\n"
                                     "part(r = 1, $fn = 8);\n")) == cyl8);

    // Does not leak past the call.
    const size_t defaultCyl = TotalTriangles(EvalProgram("cylinder(r = 1, h = 1);\n"));
    CHECK(TotalTriangles(EvalProgram("module part() cylinder(r = 1, h = 1);\n"
                                     "part($fn = 8);\npart();\n")) == cyl8 + defaultCyl);

    // 2D modules under an extrusion.
    CHECK(TotalTriangles(EvalProgram("module disc() circle(r = 1);\n"
                                     "linear_extrude(height = 1) disc($fn = 8);\n")) ==
          TotalTriangles(EvalProgram("$fn = 8;\nlinear_extrude(height = 1) circle(r = 1);\n")));
    CHECK(TotalTriangles(EvalProgram("module disc() circle(r = 1);\n"
                                     "linear_extrude(height = 1) disc($fn = 8);\n")) !=
          TotalTriangles(EvalProgram("module disc() circle(r = 1);\n"
                                     "linear_extrude(height = 1) disc();\n")));

    // Functions see them too.
    CHECK(TotalTriangles(EvalProgram("function segs() = $fn;\n"
                                     "n = segs($fn = 8);\n"
                                     "cylinder(r = 1, h = 1, $fn = n);\n")) == cyl8);
}

TEST_CASE("gk_material emission creates DiffuseLight materials for scene and ScadRig", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path scenePath = dir.Write(
        "emit.scad", "module test_emit() {\n"
                     "    gk_material([0.4, 0.7, 1.0], emission = 10.0) cube(1);\n"
                     "    gk_material([0.4, 0.7, 1.0], emission = 25.0) translate([2, 0, 0]) cube(1);\n"
                     "    gk_material([0.4, 0.7, 1.0], roughness = 1.0) translate([4, 0, 0]) cube(1);\n"
                     "}\n"
                     "test_emit();\n");
    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;
    REQUIRE(Assets::FScadLoader::LoadScadScene(scenePath.string(), environment, nodes, models, materials, lights,
                                               tracks, skeletons));

    int emit10 = 0;
    int emit25 = 0;
    int matte = 0;
    for (const Assets::FMaterial& m : materials)
    {
        if (m.gpuMaterial_.MaterialModel == Assets::Material::Enum::DiffuseLight)
        {
            // gk_material emission scales by 50 (matching glTF KHR_materials_emissive_strength).
            if (m.gpuMaterial_.Diffuse.b == Catch::Approx(500.0f).margin(0.5f))
            {
                ++emit10;
                CHECK(m.gpuMaterial_.Diffuse.r == Catch::Approx(200.0f).margin(0.5f));
                CHECK(m.gpuMaterial_.Diffuse.g == Catch::Approx(350.0f).margin(0.5f));
                CHECK(m.gpuMaterial_.NormalTextureId == -1);
                CHECK(m.gpuMaterial_.MRATextureId == -1);
            }
            else if (m.gpuMaterial_.Diffuse.b == Catch::Approx(1250.0f).margin(0.5f))
            {
                ++emit25;
                CHECK(m.gpuMaterial_.Diffuse.r == Catch::Approx(500.0f).margin(0.5f));
                CHECK(m.gpuMaterial_.Diffuse.g == Catch::Approx(875.0f).margin(0.5f));
            }
        }
        else if (m.gpuMaterial_.MaterialModel == Assets::Material::Enum::Lambertian)
        {
            ++matte;
        }
    }
    CHECK(emit10 == 1);
    CHECK(emit25 == 1);
    CHECK(matte == 1);

    // ScadRig parts also carry emission through AddRigSectionMaterial.
    const SceneEvalResult rigEval =
        EvalSceneProgram("module bone_head() {\n"
                         "    gk_material([0.9, 0.9, 0.9], roughness = 0.5) cube(0.2);\n"
                         "    gk_material([0.3, 0.8, 1.0], emission = 8.0) translate([0, -0.11, 0]) cube([0.12, 0.02, 0.05]);\n"
                         "}\n"
                         "bone_head();\n");
    Assets::FRigAsset rigAsset;
    std::string rigErr;
    REQUIRE(Assets::FScadRigLoader::BuildRig(rigEval, Assets::ScadRigLoadOptions{}, rigAsset, rigErr));
    REQUIRE(rigAsset.parts.size() == 1);
    const Assets::FRigPart& part = rigAsset.parts[0];
    REQUIRE(part.sectionStyles.size() == 2);

    std::vector<Assets::FMaterial> rigMaterials;
    int rigLights = 0;
    for (size_t section = 0; section < part.sectionStyles.size(); ++section)
    {
        const Assets::Material& m =
            rigMaterials[Assets::SceneBuilder::AddRigSectionMaterial(rigMaterials, part, section)].gpuMaterial_;
        if (m.MaterialModel == Assets::Material::Enum::DiffuseLight)
        {
            ++rigLights;
            CHECK(m.Diffuse.r == Catch::Approx(120.0f).margin(0.5f));
            CHECK(m.Diffuse.g == Catch::Approx(320.0f).margin(0.5f));
            CHECK(m.Diffuse.b == Catch::Approx(400.0f).margin(0.5f));
        }
    }
    CHECK(rigLights == 1);
}

TEST_CASE("gk_camera_key writes timing, fov, focal, aperture and ease into camkey metadata", "[Unit][Scad]")
{
    ScopedDir dir;
    const std::filesystem::path scenePath = dir.Write(
        "camkeys.scad",
        "module gk_camera_key(path = \"fly\", t = 0, fov = 55, aperture = 0, focal = 0, ease = \"linear\") {}\n"
        "translate([0, -10, 2]) gk_camera_key(path = \"longtake\", t = 0, fov = 38, aperture = 0.02, focal = 120, ease = \"in\");\n"
        "translate([0, 20, 12]) gk_camera_key(path = \"longtake\", t = 6.5, fov = 46, focal = 300, ease = \"inout\");\n"
        "cube(1);\n");
    Assets::EnvironmentSetting environment;
    std::vector<std::shared_ptr<Assets::Node>> nodes;
    std::vector<Assets::Model> models;
    std::vector<Assets::FMaterial> materials;
    std::vector<Assets::LightObject> lights;
    std::vector<Assets::AnimationTrack> tracks;
    std::vector<Assets::Skeleton> skeletons;
    REQUIRE(Assets::FScadLoader::LoadScadScene(scenePath.string(), environment, nodes, models, materials, lights,
                                               tracks, skeletons));
    REQUIRE(tracks.size() == 1);
    CHECK(tracks[0].Duration_ == Catch::Approx(6.5f));

    std::shared_ptr<Assets::Node> key0;
    std::shared_ptr<Assets::Node> key1;
    for (const auto& node : nodes)
    {
        if (node->GetName() == "camkey_longtake_0")
        {
            key0 = node;
        }
        else if (node->GetName() == "camkey_longtake_1")
        {
            key1 = node;
        }
    }
    REQUIRE(key0 != nullptr);
    REQUIRE(key1 != nullptr);

    const FMetadata m0 = ParseScadMetadata(key0->GetMetadata());
    CHECK(MetadataString(m0, "path", "") == "longtake");
    CHECK(MetadataNumber(m0, "t", -1.0) == Catch::Approx(0.0));
    CHECK(MetadataNumber(m0, "fov", -1.0) == Catch::Approx(38.0));
    CHECK(MetadataNumber(m0, "aperture", -1.0) == Catch::Approx(0.02));
    CHECK(MetadataNumber(m0, "focal", -1.0) == Catch::Approx(120.0));
    CHECK(MetadataString(m0, "ease", "") == "in");

    const FMetadata m1 = ParseScadMetadata(key1->GetMetadata());
    CHECK(MetadataString(m1, "path", "") == "longtake");
    CHECK(MetadataNumber(m1, "t", -1.0) == Catch::Approx(6.5));
    CHECK(MetadataNumber(m1, "fov", -1.0) == Catch::Approx(46.0));
    CHECK(MetadataNumber(m1, "aperture", -1.0) == Catch::Approx(0.0));
    CHECK(MetadataNumber(m1, "focal", -1.0) == Catch::Approx(300.0));
    CHECK(MetadataString(m1, "ease", "") == "inout");
}
