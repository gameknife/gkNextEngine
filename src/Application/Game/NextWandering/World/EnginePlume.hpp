#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"

#include <vector>

namespace NextWandering
{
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
