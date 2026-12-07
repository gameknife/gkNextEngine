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
    };

    struct FShotPlasma
    {
        glm::vec3 Origin{};
        float PlanetRadius = 0.0f;
        float Time = 0.0f;
        float Ignition = 0.0f;
        EPlasmaField Field = EPlasmaField::None;
    };

    void RegisterShotPlasmaPass();

    // Pure-function pulsation & subtle axial swirl on Planetary Engine plasma plume nodes.
    // Driven by DecorTime() so plumes stay alive even while ShotClock is frozen during roam.
    class FEnginePlume
    {
    public:
        void Bind(const std::vector<FPlumeNode>& plumes);
        void Clear();
        void Update(float decorTimeSeconds);

    private:
        std::vector<FPlumeNode> plumes_;
    };
}
