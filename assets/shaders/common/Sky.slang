implementing PathTracing;

namespace Common
{
    public bool AtmosphereEnabled(UniformBufferObject camera)
    {
        if (camera.AtmosphereParams == 0)
        {
            return false;
        }
        const FAtmosphereParams params = ((FAtmosphereParams*)camera.AtmosphereParams)[0];
        return (params.Flags & ATMOSPHERE_FLAG_SKY) != 0;
    }

    float2 SkyViewUv(float3 direction, float3 sunDirection)
    {
        direction = normalize(direction);
        sunDirection = normalize(sunDirection);
        const float3 directionHorizontal = Atmosphere.HorizontalDirection(direction);
        const float3 sunHorizontal = Atmosphere.HorizontalDirection(sunDirection);
        const float azimuthCos = clamp(dot(directionHorizontal, sunHorizontal), -1.0f, 1.0f);
        const float mappedElevation = sign(direction.y) * sqrt(abs(direction.y));
        return float2(azimuthCos * 0.5f + 0.5f, mappedElevation * 0.5f + 0.5f);
    }

    public float4 SampleSkyRadiance(float3 direction, float roughness)
    {
        const UniformBufferObject camera = Bindless.GetGpuscene().Camera[0];
        if (!AtmosphereEnabled(camera))
        {
            return camera.HasSky
                ? Common.SampleIBL(camera.SkyIdx, direction, camera.SkyRotation, roughness) *
                    camera.SkyColor * camera.SkyIntensity
                : float4(0.0f, 0.0f, 0.0f, 1.0f);
        }

        const FAtmosphereParams params = ((FAtmosphereParams*)camera.AtmosphereParams)[0];
        const float2 uv = SkyViewUv(direction, camera.SunDirection.xyz);
        const float3 lutRadiance =
            Bindless.GetSampleTexture(params.SkyViewLutId).SampleLevel(uv, 0.0f).rgb;
        const float3 cameraWorld =
            mul(camera.ModelViewInverse, float4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
        const float cameraAltitude =
            params.WorldOriginAltitude + cameraWorld.y / max(params.WorldUnitsPerKm, 1.0e-3f);
        const float altitudeUv =
            saturate(cameraAltitude / max(params.TopRadius - params.BottomRadius, 1.0f));
        const float3 viewTransmittance =
            Bindless.GetSampleTexture(params.TransmittanceLutId).SampleLevel(
                float2(saturate(direction.y * 0.5f + 0.5f), altitudeUv), 0.0f).rgb;
        const float3 sunTransmittance =
            Bindless.GetSampleTexture(params.TransmittanceLutId).SampleLevel(
                float2(saturate(camera.SunDirection.y * 0.5f + 0.5f), altitudeUv), 0.0f).rgb;
        const float3 scattering = params.RayleighScattering + params.MieScattering;
        const float3 extinction = scattering + params.MieAbsorption + params.OzoneAbsorption;
        const float cosTheta = dot(normalize(direction), normalize(camera.SunDirection.xyz));
        const float phase =
            Atmosphere.RayleighPhase(cosTheta) + Atmosphere.MiePhase(cosTheta, params.MiePhaseG);
        const float3 analyticSingleScatter =
            (1.0f - viewTransmittance) * (scattering / max(extinction, float3(1.0e-4f))) *
            sunTransmittance * phase;
        const float3 unitRadiance = max(lutRadiance, analyticSingleScatter);
        const float3 sharpRadiance = max(unitRadiance, float3(0.0f)) * camera.SunColor.rgb *
            camera.SkyColor.rgb * params.SkyLuminanceScale;
        if (roughness <= 0.0f)
        {
            return float4(sharpRadiance, 1.0f);
        }

        // There is no prefiltered mip chain for the procedural sky, but AtmosphereSubsystem projects
        // it into SH (slot SkyIdx) whenever the sun moves. Convolve the SH bands with the GGX lobe and
        // fade whatever the SH cannot represent (sharpRadiance minus its own SH reconstruction) by
        // the lobe's next band, so roughness 0 returns the LUT exactly and a rough lobe the SH alone.
        float bandResidual;
        const float3 bandWeights = SkySpecularShBandWeights(roughness, bandResidual);
        const float shRotation = 0.0f; // the atmosphere SH is already in world space
        const float3 shSharp = EvaluateSH(
            Bindless.GetGpuscene().HDRSHs[camera.SkyIdx].coefficients, direction, shRotation);
        const float3 shLobe = EvaluateSHWithBandWeights(
            Bindless.GetGpuscene().HDRSHs[camera.SkyIdx].coefficients, direction, shRotation,
            bandWeights);
        const float3 skyColor = camera.SkyColor.rgb;
        return float4(
            max(shLobe * skyColor + (sharpRadiance - shSharp * skyColor) * bandResidual, float3(0.0f)),
            1.0f);
    }

    // SH band attenuation of a GGX reflection lobe (N = V = R) at perceptual roughness `roughness`,
    // through a normalised Phong lobe cos^s around R: lambda_l = (s+1) * integral_0^1 P_l(x) x^s dx.
    // s = (1/alpha^2 - 1)/2 is the Blinn-Phong match of GGX moved from half-vector to reflection
    // space; s >= 1 keeps the roughest lobe no wider than the cosine one. `residual` is band 3, the
    // weight for detail above what three bands hold.
    float3 SkySpecularShBandWeights(float roughness, out float residual)
    {
        const float alpha = max(roughness * roughness, 1.0e-3f);
        const float s = clamp(0.5f * (1.0f / (alpha * alpha) - 1.0f), 1.0f, 1.0e5f);
        residual = saturate((s + 1.0f) * (s - 1.0f) / ((s + 2.0f) * (s + 4.0f)));
        return float3(1.0f, (s + 1.0f) / (s + 2.0f), s / (s + 3.0f));
    }

    public float4 SampleVisibleBackground(float3 direction)
    {
        const UniformBufferObject camera = Bindless.GetGpuscene().Camera[0];
        if (camera.ForceBlackBackground)
        {
            return float4(0.0f, 0.0f, 0.0f, 1.0f);
        }

        if (camera.BackgroundMode == BACKGROUND_MODE_STUDIO)
        {
            direction = normalize(direction);

            // Keep the gradient in the same pre-tonemap scene-color space as the existing no-sky
            // clear. The lower hemisphere is only slightly brighter than the horizon, while the
            // zenith falls off enough to make the camera orientation legible without becoming a
            // visible band or a second light source.
            const float baseSceneValue = camera.HDR
                ? 0.0316466f * max(camera.PaperWhiteNit, 1.0f) / 20.0f
                : 0.62f;
            const float horizonBlend = smoothstep(-0.18f, 0.12f, direction.y);
            const float zenithBlend = smoothstep(0.0f, 0.8f, max(direction.y, 0.0f));
            const float brightness = 1.04f - 0.04f * horizonBlend - 0.10f * zenithBlend;
            const float exposure = max(camera.PaperWhiteNit / 40000.0f, 1.0e-6f);
            const float3 sceneColor = float3(baseSceneValue * brightness);
            return float4(sceneColor / exposure, 1.0f);
        }

        return SampleSkyRadiance(direction, 0.0f);
    }

    // Cosine-convolved sky arriving around `normal`, divided by pi: what a white Lambertian surface
    // with an unoccluded view of the sky reflects. Both sources read the SH in slot SkyIdx - the
    // HDRI's projection, or the atmosphere's (AtmosphereSubsystem keeps it current; it holds sky
    // radiance before SkyColor and in world space).
    public float3 SampleSkyDiffuse(float3 normal)
    {
        const UniformBufferObject camera = Bindless.GetGpuscene().Camera[0];
        if (!AtmosphereEnabled(camera))
        {
            return camera.HasSky
                ? Common.SampleIBLDiffuse(camera.SkyIdx, normal, camera.SkyRotation).rgb *
                    camera.SkyColor.rgb * camera.SkyIntensity
                : float3(0.0f);
        }
        return Common.SampleIBLDiffuse(camera.SkyIdx, normal, 0.0f).rgb * camera.SkyColor.rgb;
    }
}
