#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"

namespace Assets
{
    class Scene;
}

namespace NextWandering
{
    // Applies the -84 C Wandering Earth twilight sky, dim low sun, and cold height fog.
    class FAtmosphere
    {
    public:
        static void Apply(Assets::Scene& scene, const FAtmosphereConfig& config);
    };
}
