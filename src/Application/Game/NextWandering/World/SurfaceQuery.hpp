#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/Subsystems/NextPhysicsTypes.hpp"

#include <cstdint>
#include <unordered_set>
#include <vector>

#include <glm/vec3.hpp>

namespace Runtime
{
    class TerrainComponent;
}

namespace NextWandering
{
    enum class ESurfaceType : uint8_t
    {
        PackedRoad = 0,
        BlackIce = 1,
        ShallowSnow = 2,
        DeepSnow = 3,
    };

    struct FArcticSurfaceSpec
    {
        ESurfaceType Type = ESurfaceType::ShallowSnow;
        const char* Code = "shallow_snow";
        const char* DisplayName = "浅雪硬壳";
        float LongitudinalFriction = 0.78f;
        float LateralFriction = 0.76f;
        float ViscousDragPerWheel = 950.0f; // N opposing wheel travel at nominal speed
        float VisualSinkMeters = 0.07f;     // downward visual wheel offset in meters
        float FuelSlipPenalty = 1.15f;
    };

    class FSurfaceQuery final
    {
    public:
        // Pure classifier for deterministic unit testing and runtime per-wheel lookup.
        // Roads/pads give packed grip unless flooded by a wet snow trough (kFlagWater / Bed).
        // Open snowfields default to driveable shallow snow; only gullies, terrain hollows, and
        // localized wet/drift zones (inSnowHollow = true) bog down into DeepSnow.
        static ESurfaceType ClassifyTerrain(uint8_t surfaceFlags, uint8_t biomeId, bool onIceBridgeBody,
                                            bool inSnowHollow = false);
        static FArcticSurfaceSpec ParamsFor(ESurfaceType surface);
        static const char* SurfaceCode(ESurfaceType surface);

        // Evaluates terrain flags, biome, and local hollow/trough geometry at a world XZ position.
        static ESurfaceType SampleTerrain(const Runtime::TerrainComponent& terrain, float worldX, float worldZ);

        // Contact with an ice-bridge body reads as black ice, with a deck body (metadata deck = true) as
        // packed road; anything else falls through to the terrain under the wheel.
        static ESurfaceType SampleWheel(const std::vector<Runtime::TerrainComponent*>& terrains,
                                        NextBodyID contactBody,
                                        const glm::vec3& wheelWorldPos,
                                        const std::unordered_set<uint32_t>& iceBridgeBodies,
                                        const std::unordered_set<uint32_t>* deckBodies = nullptr);
    };
}
