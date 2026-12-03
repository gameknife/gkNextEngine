#include "Engine/Common/CoreMinimal.hpp"
#include "BakeGlb.hpp"

#include "Application/Game/NextDayz/Data/ItemDefs.hpp"
#include "Application/Game/NextDayz/Net/ProtocolVersion.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Loaders/LoaderRegistry.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Modules/ScadLoader/FScadLoader.h"
#include "Modules/ScadLoader/FScadShared.h"

#include <glm/gtc/packing.hpp>
#include <meshoptimizer.h>

namespace NextDayzBake
{
    namespace
    {
        void ExportIcon(const fs::path& source, const fs::path& destination)
        {
            const auto bytes = ReadBytes(source);
            constexpr std::string_view magic = "NDZICON1";
            constexpr size_t header = 32;
            if (bytes.size() < header || std::memcmp(bytes.data(), magic.data(), magic.size()) != 0)
            {
                throw std::runtime_error("Invalid icon header: " + source.string());
            }
            uint32_t width, height;
            uint64_t expected;
            std::memcpy(&width, bytes.data() + 16, sizeof(width));
            std::memcpy(&height, bytes.data() + 20, sizeof(height));
            std::memcpy(&expected, bytes.data() + 24, sizeof(expected));
            const auto pixels = std::span<const uint8_t>(bytes).subspan(header);
            if (!width || !height || width > 1024 || height > 1024 || pixels.size() != size_t{width} * height * 8)
            {
                throw std::runtime_error("Invalid icon size: " + source.string());
            }
            uint64_t hash = 14695981039346656037ull;
            for (const uint8_t byte : pixels) hash = (hash ^ byte) * 1099511628211ull;
            if (hash != expected) throw std::runtime_error("Invalid icon pixels: " + source.string());

            std::vector<uint8_t> rgba(pixels.size() / 2);
            for (size_t i = 0; i < rgba.size(); ++i)
            {
                uint16_t half;
                std::memcpy(&half, pixels.data() + i * 2, 2);
                float value = glm::unpackHalf1x16(half);
                if (!std::isfinite(value)) value = 0.f;
                value = std::clamp(value, 0.f, 1.f);
                if (i % 4 != 3)
                {
                    value = value <= 0.0031308f ? 12.92f * value : 1.055f * std::pow(value, 1.f / 2.4f) - 0.055f;
                }
                rgba[i] = static_cast<uint8_t>(std::lround(value * 255.f));
            }
            SaveWebp(destination, rgba.data(), width, height);
        }

        size_t BakeCabin(const fs::path& destination, std::vector<std::string>& dependencies)
        {
            const std::string source = "assets/scad/scenes/nextdayz_helicopter_lobby.scad";
            Assets::EnvironmentSetting environment;
            std::vector<std::shared_ptr<Assets::Node>> nodes;
            std::vector<Assets::Model> models;
            std::vector<Assets::FMaterial> materials;
            std::vector<Assets::FProceduralTextureRef> prints;
            std::vector<Assets::LightObject> lights;
            std::vector<Assets::AnimationTrack> tracks;
            std::vector<Assets::Skeleton> skeletons;
            if (!Assets::FScadLoader::LoadScadScene(source, environment, nodes, models, materials, lights, tracks, skeletons, {}, &prints))
            {
                throw std::runtime_error("Failed to load helicopter cabin SCAD: " + source);
            }
            Assets::FSceneSourceReport report;
            if (Assets::FLoaderRegistry::Get().FindLoadReport(source, report))
            {
                dependencies.insert(dependencies.end(), report.dependencies.begin(), report.dependencies.end());
            }
            dependencies.push_back(source);
            const auto sidecars = Assets::Scad::LooseSourceSidecars();
            dependencies.insert(dependencies.end(), sidecars.begin(), sidecars.end());

            for (const auto& node : nodes) node->RecalcTransform(true);

            Glb glb;
            PrintCache printCache(destination);
            std::map<uint32_t, Primitive> primitives;
            size_t triangles = 0;
            for (const auto& node : nodes)
            {
                const auto* render = node->GetComponent<Runtime::RenderComponent>();
                if (!render || !render->IsDrawable() || !render->GetVisible() || !render->GetMainVisible()) continue;
                const auto& model = models.at(render->GetModelId());
                const auto& vertices = model.CPUVertices();
                const auto& indices = model.CPUIndices();
                if (indices.empty()) continue;
                const auto& sections = render->GetMaterials();
                const glm::mat4 transform = node->WorldTransform();
                const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(transform)));
                const bool mirrored = glm::determinant(glm::mat3(transform)) < 0.f;
                std::vector<uint32_t> remap(vertices.size(), UINT32_MAX);
                for (size_t offset = 0; offset < indices.size(); offset += 3)
                {
                    const uint32_t material = sections.at(vertices[indices[offset]].MaterialIndex);
                    auto& batch = primitives[material];
                    const bool textured = material < prints.size() && !!prints[material];
                    const std::array corners{indices[offset], indices[offset + (mirrored ? 2 : 1)],
                                             indices[offset + (mirrored ? 1 : 2)]};
                    for (const auto idx : corners)
                    {
                        if (remap[idx] == UINT32_MAX)
                        {
                            remap[idx] = batch.Vertex(vertices[idx], transform, normalMatrix, textured, mirrored);
                        }
                        batch.indices.push_back(remap[idx]);
                    }
                    ++triangles;
                }
            }
            Json group = Json::array();
            for (const auto& [materialId, primitive] : primitives)
            {
                const auto print = materialId < prints.size() ? printCache.Bake(prints[materialId]) : PrintFiles{};
                const size_t glbMat = glb.Material(materials.at(materialId), print, false, false);
                group.push_back(glb.WritePrimitive(primitive, glbMat));
            }
            if (group.empty()) throw std::runtime_error("Helicopter cabin SCAD produced no geometry");
            glb.Mesh("cabin", std::move(group));
            glb.Save(destination / "cabin.glb");
            return triangles;
        }
    }

    void BakeShared(const fs::path& destination)
    {
        const fs::path translations = "src/Application/Game/NextDayz/UI/Translations.inl";
        std::vector<std::string> dependencies{
            translations.generic_string(), "tools/audio/nextdayz_sfx.py",
            "src/Application/Game/NextDayz/Data/ItemDefs.cpp",
            "src/Application/Game/NextDayz/UI/ItemIconCache.cpp",
            "assets/shaders/NextDayz.InventoryPreview.comp.slang",
        };
        fs::create_directories(destination / "i18n");
        Json english = Json::object(), chinese = Json::object();
#define ND_TEXT(en, zh) english.emplace(en, en); chinese.emplace(en, zh);
#include "Application/Game/NextDayz/UI/Translations.inl"
#undef ND_TEXT
        WriteJson(destination / "i18n/en.json", english);
        WriteJson(destination / "i18n/zh-CN.json", chinese);

        const size_t cabinTriangles = BakeCabin(destination, dependencies);

        const fs::path audio = "assets/sounds/nextdayz";
        if (!fs::is_directory(audio))
        {
            throw std::runtime_error("Generate audio with tools/audio/nextdayz_sfx.py before baking shared assets");
        }
        fs::create_directories(destination / "audio");
        size_t audioCount = 0;
        for (const auto& entry : fs::directory_iterator(audio))
        {
            if (!entry.is_regular_file() || entry.path().extension() != ".wav") continue;
            fs::copy_file(entry.path(), destination / "audio" / entry.path().filename());
            dependencies.push_back(entry.path().generic_string());
            ++audioCount;
        }
        if (!audioCount) throw std::runtime_error("No NextDayz WAV files to bake");

        fs::create_directories(destination / "icons");
        const fs::path icons = "out/web/nextdayz/icons-desktop";
        const auto items = NextDayz::AllItemDefs();
        for (const auto& item : items)
        {
            const auto source = icons / (std::string(item.id) + ".thumb");
            if (!fs::is_regular_file(source))
            {
                throw std::runtime_error("Missing desktop icon " + source.string() + "; export the NextDayz item icon cache first");
            }
            ExportIcon(source, destination / "icons" / (std::string(item.id) + ".webp"));
            dependencies.push_back(source.generic_string());
        }
        WriteJson(destination / "bake.json", {{"protocol", NextDayz::Net::kProtocolVersion},
            {"dependencies", dependencies}, {"audio", audioCount}, {"icons", items.size()},
            {"translations", chinese.size()}, {"cabinTriangles", cabinTriangles}});
    }
}
