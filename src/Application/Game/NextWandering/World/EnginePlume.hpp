#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"

#include <vector>

namespace NextWandering
{
    enum class EPlasmaField : uint32_t
    {
        None,
        Ignition,
        Orbital,
        // Second take: the southern hemisphere's engine array (concentric rings around the pole),
        // its surface glow network, and the aurora curtains over the polar oval.
        Polar,
    };

    struct FShotPlasma
    {
        glm::vec3 Origin{};
        float PlanetRadius = 0.0f;
        float Time = 0.0f;
        float Ignition = 0.0f;
        EPlasmaField Field = EPlasmaField::None;
        // Polar field only. Axis: planet centre -> the pole the array surrounds (engine space).
        glm::vec3 Axis{0.0f, 1.0f, 0.0f};
        float Aurora = 0.0f;
        // Ignition wave: starts at IgniteDir (planet centre -> wave origin) at IgniteStart seconds.
        glm::vec3 IgniteDir{0.0f, 1.0f, 0.0f};
        float IgniteStart = 1.0e6f;
        float SurfaceGlow = 0.0f;   // engine network glowing on the surface
        float BeamLength = 0.0f;    // longest jet, metres
        float CityLights = 0.0f;    // sparse warm lights on the night side
        float WaveSeconds = 3.5f;   // time for the wave to cross a quarter turn of the globe
    };

    void RegisterShotPlasmaPass();

    // Pure-function pulsation & subtle axial swirl on Planetary Engine plasma plume nodes.
    // Driven by DecorTime() so plumes stay alive even while ShotClock is frozen during roam.
    class FEnginePlume
    {
    public:
        void Bind(const std::vector<FPlumeNode>& plumes);
        void Clear();
        void Update(float decorTimeSeconds, float radiusScale = 1.0f);

    private:
        std::vector<FPlumeNode> plumes_;
    };
}
