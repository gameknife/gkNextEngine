#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include "Engine/Runtime/Components/TerrainComponent.hpp"

namespace NextWandering
{
    namespace
    {
        // Mirrors Assets::Scad::ETerrainBiome in FScadTerrain.h
        constexpr uint8_t kBiomeRock = 4;
        constexpr uint8_t kBiomeSnow = 6;
        constexpr uint8_t kBiomeBed = 7;
    }

    ESurfaceType FSurfaceQuery::ClassifyTerrain(uint8_t surfaceFlags, uint8_t biomeId, bool onIceBridgeBody)
    {
        if (onIceBridgeBody)
        {
            return ESurfaceType::BlackIce;
        }
        if ((surfaceFlags & (Runtime::TerrainComponent::kFlagRoad | Runtime::TerrainComponent::kFlagPad)) != 0)
        {
            return ESurfaceType::PackedRoad;
        }
        if (biomeId == kBiomeRock)
        {
            return ESurfaceType::BlackIce;
        }
        if (biomeId == kBiomeSnow || biomeId == kBiomeBed)
        {
            return ESurfaceType::DeepSnow;
        }
        return ESurfaceType::ShallowSnow;
    }

    FArcticSurfaceSpec FSurfaceQuery::ParamsFor(ESurfaceType surface)
    {
        switch (surface)
        {
        case ESurfaceType::PackedRoad:
            return {ESurfaceType::PackedRoad, "packed_road", "压实冻土路", 1.12f, 1.10f, 120.0f, 0.0f, 1.0f};
        case ESurfaceType::BlackIce:
            return {ESurfaceType::BlackIce, "black_ice", "冻结黑冰", 0.36f, 0.22f, 60.0f, 0.0f, 1.25f};
        case ESurfaceType::DeepSnow:
            return {ESurfaceType::DeepSnow, "deep_snow", "厚积深雪", 0.52f, 0.56f, 3600.0f, 0.22f, 1.55f};
        case ESurfaceType::ShallowSnow:
        default:
            return {ESurfaceType::ShallowSnow, "shallow_snow", "浅雪硬壳", 0.78f, 0.76f, 880.0f, 0.07f, 1.15f};
        }
    }

    const char* FSurfaceQuery::SurfaceCode(ESurfaceType surface)
    {
        return ParamsFor(surface).Code;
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
                const uint8_t flags = terrain->SurfaceFlags(wheelWorldPos.x, wheelWorldPos.z);
                const uint8_t biome = terrain->BiomeId(wheelWorldPos.x, wheelWorldPos.z);
                return ClassifyTerrain(flags, biome, false);
            }
        }
        return ESurfaceType::ShallowSnow;
    }
}
