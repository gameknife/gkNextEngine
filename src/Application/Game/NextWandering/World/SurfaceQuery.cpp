#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include "Engine/Runtime/Components/TerrainComponent.hpp"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace NextWandering
{
    namespace
    {
        // Mirrors Assets::Scad::ETerrainBiome in FScadTerrain.h
        constexpr uint8_t kBiomeRock = 4;
        constexpr uint8_t kBiomeSnow = 6;
        constexpr uint8_t kBiomeBed = 7;

        // Detects localized snowdrift pockets, dips, and gully floors where deep snow accumulates
        // (SnowRunner style: open terrain stays driveable; only hollows, troughs, and marked drifts bog down).
        bool IsLocalSnowHollow(const Runtime::TerrainComponent& terrain, float worldX, float worldZ)
        {
            const float h = terrain.SampleHeight(worldX, worldZ);
            // Deep gullies and carved ravine floors (e.g. west ice ravine floor).
            if (h < -1.8f)
            {
                return true;
            }

            // Natural terrain depressions / dips where blown snow pools.
            constexpr float kProbeMeters = 10.0f;
            const float avgNeighborH = 0.25f * (
                terrain.SampleHeight(worldX + kProbeMeters, worldZ) +
                terrain.SampleHeight(worldX - kProbeMeters, worldZ) +
                terrain.SampleHeight(worldX, worldZ + kProbeMeters) +
                terrain.SampleHeight(worldX, worldZ - kProbeMeters));
            const float depression = avgNeighborH - h;
            const float slopeDeg = terrain.SampleSlopeDegrees(worldX, worldZ);
            if (depression > 0.45f && slopeDeg < 28.0f)
            {
                return true;
            }

            // Marked off-road deep-snow crossing from the west road to the west ridge trailhead
            // (SCAD (-262, 186) -> (-342, 150) maps to engine (-262, -186) -> (-342, -150)).
            {
                const glm::vec2 p(worldX, worldZ);
                const glm::vec2 a(-262.0f, -186.0f);
                const glm::vec2 b(-342.0f, -150.0f);
                const glm::vec2 ab = b - a;
                const float t = std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
                if (glm::length(p - (a + ab * t)) <= 16.0f)
                {
                    return true;
                }
            }

            // Sparse localized low-lying snowdrift patches across the basin floor (~10-15% area).
            if (h < 1.0f && slopeDeg < 14.0f)
            {
                const float field =
                    0.55f * std::sin(worldX * 0.031f + worldZ * 0.019f + 0.7f) +
                    0.45f * std::cos(worldX * 0.023f - worldZ * 0.037f - 1.1f);
                if (field > 0.72f)
                {
                    return true;
                }
            }
            return false;
        }
    }

    ESurfaceType FSurfaceQuery::ClassifyTerrain(uint8_t surfaceFlags, uint8_t biomeId, bool onIceBridgeBody,
                                                bool inSnowHollow)
    {
        if (onIceBridgeBody)
        {
            return ESurfaceType::BlackIce;
        }
        // Wet / flooded troughs (e.g. the east-route snow trough) stay DeepSnow even where a road crosses.
        if ((surfaceFlags & Runtime::TerrainComponent::kFlagWater) != 0 || biomeId == kBiomeBed)
        {
            return ESurfaceType::DeepSnow;
        }
        if ((surfaceFlags & (Runtime::TerrainComponent::kFlagRoad | Runtime::TerrainComponent::kFlagPad)) != 0)
        {
            return ESurfaceType::PackedRoad;
        }
        if (biomeId == kBiomeRock)
        {
            return ESurfaceType::BlackIce;
        }
        if (biomeId == kBiomeSnow)
        {
            return inSnowHollow ? ESurfaceType::DeepSnow : ESurfaceType::ShallowSnow;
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
        const uint8_t flags = terrain.SurfaceFlags(worldX, worldZ);
        const uint8_t biome = terrain.BiomeId(worldX, worldZ);
        const bool checkHollow =
            biome == kBiomeSnow &&
            (flags & (Runtime::TerrainComponent::kFlagWater | Runtime::TerrainComponent::kFlagRoad |
                      Runtime::TerrainComponent::kFlagPad)) == 0;
        const bool inHollow = checkHollow && IsLocalSnowHollow(terrain, worldX, worldZ);
        return ClassifyTerrain(flags, biome, false, inHollow);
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
