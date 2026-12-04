#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/Atmosphere.hpp"

#include "Engine/Assets/Core/Scene.hpp"

#include <glm/glm.hpp>

namespace NextWandering
{
    void FAtmosphere::Apply(Assets::Scene& scene, const FAtmosphereConfig& config)
    {
        Assets::EnvironmentSetting& env = scene.GetEnvSettings();
        env.HasSky = true;
        env.HasSun = true;
        env.SkyIdx = config.SkyIdx;
        env.SkyIntensity = config.SkyIntensity;
        env.SkyColor = config.SkyColor;
        env.SunIntensity = config.SunIntensity;
        env.SunColor = config.SunColor;
        env.SunRotation = config.SunRotation;
        env.SunElevation = glm::radians(config.SunElevationDeg);

        env.HeightFogEnabled = config.HeightFogEnabled;
        env.Atmosphere.FogInscatteringColor = config.FogColor;
        env.Atmosphere.FogDensity = config.FogDensity;
        env.Atmosphere.FogHeightFalloff = config.FogHeightFalloff;
        env.Atmosphere.FogBaseHeight = config.FogBaseHeight;
        env.Atmosphere.FogStartDistance = config.FogStartDistance;
        env.Atmosphere.FogMaxOpacity = config.FogMaxOpacity;
    }
}
