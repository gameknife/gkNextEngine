#include "Engine/Runtime/Scene/SceneBuilder.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Assets/Data/Material.hpp"
#include "Engine/Assets/Data/RigAsset.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"

namespace
{
    Assets::FMaterial CreateLambertianMaterial(const glm::vec3& color)
    {
        return {Assets::Material::Lambertian(glm::clamp(color, glm::vec3(0.0f), glm::vec3(1.0f)))};
    }

    Assets::FMaterial CreateDiffuseLightMaterial(const glm::vec3& color, float intensity)
    {
        const glm::vec3 clampedColor = glm::clamp(color, glm::vec3(0.0f), glm::vec3(1.0f));
        return {Assets::Material::DiffuseLight(clampedColor * std::max(0.0f, intensity))};
    }
}

namespace Assets::SceneBuilder
{
    uint32_t AddLambertianMaterial(std::vector<Assets::FMaterial>& materials, const glm::vec3& color)
    {
        materials.push_back(CreateLambertianMaterial(color));
        return static_cast<uint32_t>(materials.size() - 1);
    }

    uint32_t AddSurfaceMaterial(std::vector<Assets::FMaterial>& materials, const glm::vec3& color, float roughness,
                                float metalness, int32_t diffuseTextureId, const Assets::FSurfaceStyle& style)
    {
        const glm::vec3 rgb = glm::clamp(color, glm::vec3(0.0f), glm::vec3(1.0f));
        materials.push_back({Assets::Material::Surface(rgb, roughness, metalness, style, diffuseTextureId)});
        return static_cast<uint32_t>(materials.size() - 1);
    }

    uint32_t AddRigSectionMaterial(std::vector<Assets::FMaterial>& materials, const Assets::FRigPart& part,
                                   size_t section)
    {
        const glm::vec4 rgba = section < part.sectionColors.size() ? part.sectionColors[section] : glm::vec4(0.78f);
        const glm::vec3 color(rgba);
        const glm::vec2 surface = part.SectionSurface(section);
        // Translucent color() = glass, the same rule the SCAD scene loader applies to scene nodes (a visor, a
        // bubble helmet). An untouched surface is (1, 0); like an unparameterised scene color it means clear glass.
        if (rgba.a < 0.99f && part.SectionStyle(section).emission <= 0.0f)
        {
            Assets::Material glass = Assets::Material::Dielectric(1.45f, surface.x >= 0.99f ? 0.0f : surface.x);
            glass.Diffuse = glm::vec4(color, rgba.a);
            materials.push_back({glass});
            return static_cast<uint32_t>(materials.size() - 1);
        }
        Assets::FProceduralTextureIds maps;
        if (section < part.sectionTextures.size() && part.sectionTextures[section])
        {
            maps = Assets::ProceduralTexture::AcquireMaps(*part.sectionTextures[section]);
        }
        const uint32_t index =
            AddSurfaceMaterial(materials, color, surface.x, surface.y, maps.albedo, part.SectionStyle(section));
        // The print's relief lights every surface; its roughness/metalness
        // factors only mean something to a specular (non-Lambertian) one.
        Assets::Material& material = materials[index].gpuMaterial_;
        if (material.MaterialModel != Assets::Material::Enum::DiffuseLight)
        {
            material.NormalTextureId = maps.normal;
            if (material.MaterialModel != Assets::Material::Enum::Lambertian)
            {
                material.MRATextureId = maps.mra;
            }
        }
        return index;
    }

    uint32_t AddDiffuseLightMaterial(std::vector<Assets::FMaterial>& materials, const glm::vec3& color, float intensity)
    {
        materials.push_back(CreateDiffuseLightMaterial(color, intensity));
        return static_cast<uint32_t>(materials.size() - 1);
    }

    uint32_t AddLambertianMaterialToScene(Assets::Scene& scene, const glm::vec3& color)
    {
        return scene.AddMaterial(CreateLambertianMaterial(color));
    }

    uint32_t AddDiffuseLightMaterialToScene(Assets::Scene& scene, const glm::vec3& color, float intensity)
    {
        return scene.AddMaterial(CreateDiffuseLightMaterial(color, intensity));
    }

    std::shared_ptr<Assets::Node> CreateRenderNode(
        std::string_view name,
        const glm::vec3& translation,
        const glm::vec3& scale,
        uint32_t instanceId,
        uint32_t modelId,
        uint32_t materialId,
        bool visible,
        const glm::quat& rotation,
        bool rayCastVisible)
    {
        std::array<uint32_t, 16> materialIds{};
        materialIds[0] = materialId;
        return CreateRenderNode(name, translation, scale, instanceId, modelId, materialIds, visible, rotation, rayCastVisible);
    }

    std::shared_ptr<Assets::Node> CreateRenderNode(
        std::string_view name,
        const glm::vec3& translation,
        const glm::vec3& scale,
        uint32_t instanceId,
        uint32_t modelId,
        const std::array<uint32_t, 16>& materialIds,
        bool visible,
        const glm::quat& rotation,
        bool rayCastVisible)
    {
        auto node = Assets::Node::CreateNode(std::string(name), translation, rotation, scale, instanceId);
        auto renderComponent = std::make_shared<Runtime::RenderComponent>();
        renderComponent->SetModelId(modelId);
        renderComponent->SetMaterials(materialIds);
        renderComponent->SetVisible(visible);
        renderComponent->SetRayCastVisible(rayCastVisible);
        node->AddComponent(renderComponent);
        return node;
    }
}
