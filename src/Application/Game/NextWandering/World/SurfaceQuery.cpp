#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include "Engine/Runtime/Components/TerrainComponent.hpp"


namespace NextWandering
{
    namespace
    {
        // Mirrors Runtime::ETerrainBiome. The N-017 map uses the "polar" terrain palette, which keeps the
        // biome ids and changes what they look like: GrassDark is wind-packed deep powder (the snow-filled
        // gullies, river terraces and drift fields painted by tools/nextwandering/n017_map.py), DryGrass is
        // bare wind-polished ice (the lake, the glacier tongue).
        constexpr uint8_t kBiomeGrassDark = 1;
        constexpr uint8_t kBiomeDryGrass = 2;
        constexpr uint8_t kBiomeRock = 4;
        constexpr uint8_t kBiomeBed = 7;
        // Painted road / pad biome without a road feature: the antarctic take paints its haul roads and
        // work pads instead of cutting road decals (tools/nextwandering/antarctic_map.py).
        constexpr uint8_t kBiomeRoad = 8;
        constexpr uint8_t kBiomePad = 9;
    }

    ESurfaceType FSurfaceQuery::ClassifyTerrain(uint8_t surfaceFlags, uint8_t biomeId, bool onIceBridgeBody)
    {
        if (onIceBridgeBody)
        {
            return ESurfaceType::BlackIce;
        }
        // Frozen channels remain snow. Mud forms only on the loose banks.
        if ((surfaceFlags & Runtime::TerrainComponent::kFlagWater) != 0 || biomeId == kBiomeBed)
        {
            return ESurfaceType::DeepSnow;
        }
        if ((surfaceFlags & (Runtime::TerrainComponent::kFlagRoad | Runtime::TerrainComponent::kFlagPad)) != 0 ||
            biomeId == kBiomeRoad || biomeId == kBiomePad)
        {
            return ESurfaceType::PackedRoad;
        }
        if (biomeId == kBiomeGrassDark)
        {
            return ESurfaceType::DeepSnow;
        }
        if (biomeId == kBiomeDryGrass) return ESurfaceType::BareIce;
        if (biomeId == 3) return ESurfaceType::Gravel; // polar sand: moraine
        if (biomeId == kBiomeRock)
        {
            return ESurfaceType::BlackIce;
        }
        return ESurfaceType::ShallowSnow;
    }

    FArcticSurfaceSpec FSurfaceQuery::ParamsFor(ESurfaceType surface)
    {
        switch (surface)
        {
        case ESurfaceType::PackedRoad:
            return {ESurfaceType::PackedRoad, "packed_road", "压实冻土路", 1.20f, 1.25f, 35.0f, 0.0f, 1.0f};
        case ESurfaceType::BlackIce:
            return {ESurfaceType::BlackIce, "black_ice", "冻结黑冰", 0.30f, 0.22f, 30.0f, 0.0f, 1.25f};
        case ESurfaceType::Mud:
            return {surface, "mud", "融水泥滩", 0.40f, 0.48f, 3550.f, 0.24f, 1.68f};
        case ESurfaceType::Gravel:
            return {surface, "gravel", "冰碛砾石", 0.92f, 0.81f, 345.f, 0.022f, 1.14f};
        case ESurfaceType::BareIce:
            return {surface, "bare_ice", "风蚀裸冰", 0.44f, 0.35f, 44.f, 0.f, 1.20f};
        case ESurfaceType::DeepSnow:
            return {ESurfaceType::DeepSnow, "deep_snow", "厚积深雪", 0.46f, 0.54f, 2800.0f, 0.22f, 1.55f};
        case ESurfaceType::ShallowSnow:
        default:
            return {ESurfaceType::ShallowSnow, "shallow_snow", "浅雪硬壳", 0.95f, 0.94f, 260.0f, 0.05f, 1.10f};
        }
    }

    const char* FSurfaceQuery::SurfaceCode(ESurfaceType surface)
    {
        return ParamsFor(surface).Code;
    }

    ESurfaceType FSurfaceQuery::SampleTerrain(const Runtime::TerrainComponent& terrain, float worldX, float worldZ)
    {
        const auto surface = ClassifyTerrain(terrain.SurfaceFlags(worldX, worldZ), terrain.BiomeId(worldX, worldZ), false);
        if (surface != ESurfaceType::Gravel) return surface;
        // The thaw band is the strip of loose moraine bordering snow-filled meltwater channels.
        for (const auto delta : {glm::vec2(12,0), glm::vec2(-12,0), glm::vec2(0,12), glm::vec2(0,-12)})
        {
            const float x = worldX + delta.x, z = worldZ + delta.y;
            if (terrain.ContainsWorld(x, z) && ClassifyTerrain(terrain.SurfaceFlags(x,z), terrain.BiomeId(x,z), false) == ESurfaceType::DeepSnow)
                return ESurfaceType::Mud;
        }
        return surface;
    }

    ESurfaceType FSurfaceQuery::SampleWheel(const std::vector<Runtime::TerrainComponent*>& terrains,
                                            NextBodyID contactBody,
                                            const glm::vec3& wheelWorldPos,
                                            const std::unordered_set<uint32_t>& iceBridgeBodies,
                                            const std::unordered_set<uint32_t>* deckBodies)
    {
        const bool onIceBridge = !contactBody.IsInvalid() && iceBridgeBodies.count(contactBody.Value()) != 0;
        if (onIceBridge)
        {
            return ESurfaceType::BlackIce;
        }
        if (deckBodies && !contactBody.IsInvalid() && deckBodies->count(contactBody.Value()) != 0)
        {
            return ESurfaceType::PackedRoad;
        }

        for (const Runtime::TerrainComponent* terrain : terrains)
        {
            if (terrain && terrain->HasData() && terrain->ContainsWorld(wheelWorldPos.x, wheelWorldPos.z))
            {
                return SampleTerrain(*terrain, wheelWorldPos.x, wheelWorldPos.z);
            }
        }
        return ESurfaceType::ShallowSnow;
    }
}
