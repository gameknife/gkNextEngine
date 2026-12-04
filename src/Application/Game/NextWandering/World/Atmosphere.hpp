#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"

namespace Assets
{
    class Scene;
}

namespace NextWandering
{
    // Drives bright arctic snowstorm daylight on the ground, smoothly transitioning through
    // cobalt stratosphere into pitch-black deep space as the 54 s pull-out shot ascends.
    class FAtmosphere
    {
    public:
        static void Apply(Assets::Scene& scene, const FAtmosphereConfig& config);
        static void ApplyForShot(Assets::Scene& scene, const FAtmosphereConfig& config,
                                 float shotTimeSeconds, bool spaceTransitionEnabled);
    };
}
