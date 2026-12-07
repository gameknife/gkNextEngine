import Shader.Bindless;
import Shader.Types;
import Shader.GpuScene;
import Shader.ShadingScheduler;

#include "common/AtmosphereRay.slang"

float3 CompositeLocalClouds(FAtmosphereParams params, UniformBufferObject camera, int2 pixel,
                            float3 origin, float3 direction, float distance, bool surface,
                            float fogTransmittance, float exposure, float3 background)
{
    const float3 fogRadiance = params.FogInscatteringColor * exposure;
    const float rayLimit = surface ? distance : 1.0e20f;
    float start = rayLimit;
    float end = 0.0f;
    float2 intervals[ATMOSPHERE_MAX_LOCAL_CLOUDS];
    [unroll]
    for (uint i = 0u; i < ATMOSPHERE_MAX_LOCAL_CLOUDS; ++i)
    {
        intervals[i] = CloudRayInterval(params.LocalClouds[i], origin, direction, rayLimit);
        if (intervals[i].x < intervals[i].y)
        {
            start = min(start, intervals[i].x);
            end = max(end, intervals[i].y);
        }
    }
    if (start >= end)
    {
        return lerp(fogRadiance, background, fogTransmittance);
    }

    const bool hasFog = (params.Flags & ATMOSPHERE_FLAG_HEIGHT_FOG) != 0;
    const float frontFog = hasFog ? HeightFogTransmittance(params, origin, direction, start, false) : 1.0f;
    const float endFog = hasFog ? HeightFogTransmittance(params, origin, direction, end, false) : 1.0f;
    const uint stepCount = uint(clamp(ceil((end - start) / 8.0f), 8.0f, 64.0f));
    const float stepSize = (end - start) / float(stepCount);
    // Share extinction and source radiance over the overlap with height fog. The entry and exit
    // transmittance retain the analytic fog on either side of the cloud bounds.
    const float fogOpticalDepth = -log(clamp(endFog / max(frontFog, 1.0e-7f), 1.0e-7f, 1.0f)) /
        float(stepCount);
    const float3 sunDirection = normalize(camera.SunDirection.xyz);
    const float sunCosine = saturate(dot(direction, sunDirection));
    const float phase = 0.70f + 1.6f * pow(sunCosine, 4.0f);
    const float3 ambient = lerp(float3(1.0f), camera.SkyColor.rgb, 0.55f) * 15.0f;
    const float sampleOffset = lerp(0.34f, 0.66f, CloudHash(float3(float2(pixel), 19.0f)));
    float3 scatter = fogRadiance * (1.0f - frontFog);
    float transmittance = frontFog;

    for (uint step = 0u; step < stepCount; ++step)
    {
        const float t = start + (float(step) + sampleOffset) * stepSize;
        const float3 position = origin + direction * t;
        float opticalDepth = fogOpticalDepth;
        float3 source = fogRadiance * fogOpticalDepth;
        [unroll]
        for (uint i = 0u; i < ATMOSPHERE_MAX_LOCAL_CLOUDS; ++i)
        {
            if (t < intervals[i].x || t >= intervals[i].y)
            {
                continue;
            }
            const FLocalCloudLayer cloud = params.LocalClouds[i];
            const float3 localPosition = position - cloud.Center;
            const float cloudOpticalDepth = CloudExtinction(cloud, localPosition) * stepSize;
            if (cloudOpticalDepth <= 1.0e-4f)
            {
                continue;
            }
            const float sunDepth = 24.0f * CloudExtinction(cloud, localPosition + sunDirection * 12.0f) +
                64.0f * CloudExtinction(cloud, localPosition + sunDirection * 56.0f);
            const float3 sunlight = camera.SunColor.rgb * phase * (0.025f + 0.30f * exp(-sunDepth));
            float3 cloudRadiance;
            if (cloud.PlanetRadius > 0.0f)
            {
                const float radialDistance = length(localPosition);
                const float sunUp = dot(localPosition / radialDistance, sunDirection);
                const float horizon = -sqrt(saturate(1.0f - pow(cloud.PlanetRadius / radialDistance, 2.0f)));
                const float day = smoothstep(horizon - 0.025f, horizon + 0.025f, sunUp);
                const float twilight = smoothstep(horizon - 0.12f, 0.42f, sunUp);
                cloudRadiance = (ambient * 1.45f + float3(7.5f, 11.0f, 17.0f)) * twilight + sunlight * day;
            }
            else
            {
                const float innerLight = 1.0f - smoothstep(0.0f, max(cloud.InnerLightRadius, 1.0f),
                    length(localPosition * float3(1.0f, 2.0f, 1.0f)));
                const float skyFill = lerp(0.75f, 1.35f, saturate(0.5f + 0.5f * localPosition.y / cloud.HalfHeight));
                cloudRadiance = ambient * skyFill + sunlight + cloud.InnerLightRadiance * innerLight;
            }
            source += cloudRadiance * (exposure * cloudOpticalDepth);
            opticalDepth += cloudOpticalDepth;
        }
        if (opticalDepth > 1.0e-6f)
        {
            const float stepTransmittance = exp(-opticalDepth);
            scatter += transmittance * (1.0f - stepTransmittance) * (source / opticalDepth);
            transmittance *= stepTransmittance;
            if (transmittance < 0.003f)
            {
                return scatter;
            }
        }
    }

    const float rearFog = saturate(fogTransmittance / max(endFog, 1.0e-7f));
    return scatter + transmittance * lerp(fogRadiance, background, rearFog);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 dispatchThreadId : SV_DispatchThreadID)
{
    const UniformBufferObject camera = Bindless.GetGpuscene().Camera[0];
    if (camera.AtmosphereParams == 0)
    {
        return;
    }
    const FAtmosphereParams params = ((FAtmosphereParams*)camera.AtmosphereParams)[0];
    const uint2 size = Bindless.GetViewStorageTextureDimensions<float4>(Bindless.RT_SCENE_COLOR);
    if (any(dispatchThreadId.xy >= size))
    {
        return;
    }

    const int2 pixel = int2(dispatchThreadId.xy);

    // Sparse checkerboard lighting: the parity Core Shading did not write is left untouched all the
    // way to Native TAAU, which reconstructs it from history instead of from a neighbour copy.
    if (Scheduler.ShouldSkipPixel(uint2(pixel), camera.CheckerboardSparseLighting, true,
                                  camera.TotalFrames))
    {
        return;
    }

    const float depth = Bindless.GetViewStorageTexture<float>(Bindless.RT_PREV_DEPTHBUFFER)[pixel];
    const bool surface = depth >= 0.0f && depth <= 1.0f;
    if (!surface && (camera.ForceBlackBackground || camera.BackgroundMode == BACKGROUND_MODE_STUDIO ||
        (!camera.HasSky && (params.Flags & ATMOSPHERE_FLAG_SKY) == 0)))
    {
        return;
    }

    const float4 originalColor =
        Bindless.GetViewStorageTexture<float4>(Bindless.RT_SCENE_COLOR)[pixel];
    const float3 cameraPosition =
        mul(camera.ModelViewInverse, float4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
    const float3 worldPosition = surface
        ? ReconstructWorldPosition(camera, pixel, size, depth) : cameraPosition;
    const float distance = length(worldPosition - cameraPosition);
    const float3 direction = surface
        ? (worldPosition - cameraPosition) / max(distance, 1.0e-5f)
        : WorldRayDirection(camera, pixel, size);

    // Compose/GTAOCompose already pre-exposed RT_SCENE_COLOR. LUT radiance and
    // artist-authored fog radiance must enter that same space before blending.
    const float exposure = max(camera.PaperWhiteNit / 40000.0f, 1.0e-6f);

    float3 color = originalColor.rgb;
    float3 aerialInScatter = float3(0.0f);
    float aerialTransmittance = 1.0f;
    const bool hasAerialVolume = Bindless.GetGpuscene().CustomData1 != 0;
    // Sky radiance already includes its atmospheric scattering in the sky LUT.
    if (surface && hasAerialVolume && (params.Flags & ATMOSPHERE_FLAG_AERIAL_PERSPECTIVE) != 0)
    {
        const float3 uvw = float3(
            (float2(pixel) + 0.5f) / float2(size),
            saturate(distance / max(params.AerialPerspectiveMaxDistance, 1.0f)));
        const float4 aerial =
            Bindless.GetSampleTexture3D(params.AerialPerspectiveLutId).SampleLevel(uvw, 0.0f);
        aerialInScatter = aerial.rgb * camera.SunColor.rgb *
            camera.SkyColor.rgb * params.SkyLuminanceScale * exposure;
        aerialTransmittance = saturate(aerial.a);
        color = aerialInScatter + color * aerialTransmittance;
    }

    float fogTransmittance = 1.0f;
    if ((params.Flags & ATMOSPHERE_FLAG_HEIGHT_FOG) != 0)
    {
        fogTransmittance =
            HeightFogTransmittance(params, cameraPosition, direction, distance, !surface);
    }
    if ((params.Flags & ATMOSPHERE_FLAG_LOCAL_CLOUDS) != 0)
    {
        color = CompositeLocalClouds(params, camera, pixel, cameraPosition, direction, distance, surface,
                                     fogTransmittance, exposure, color);
    }
    else if (fogTransmittance < 1.0f)
    {
        color = lerp(params.FogInscatteringColor * exposure, color, fogTransmittance);
    }

    const uint debugMode = Bindless.GetGpuscene().CustomData2;
    if (debugMode == 1u)
    {
        color = aerialInScatter;
    }
    else if (debugMode == 2u)
    {
        color = float3(aerialTransmittance * fogTransmittance);
    }
    else if (debugMode == 3u)
    {
        const float3 worldDirection = WorldRayDirection(camera, pixel, size);
        const float3 directionHorizontal = Atmosphere.HorizontalDirection(worldDirection);
        const float3 sunHorizontal =
            Atmosphere.HorizontalDirection(normalize(camera.SunDirection.xyz));
        const float2 skyUv = float2(
            dot(directionHorizontal, sunHorizontal) * 0.5f + 0.5f,
            sign(worldDirection.y) * sqrt(abs(worldDirection.y)) * 0.5f + 0.5f);
        color = Bindless.GetSampleTexture(params.SkyViewLutId).SampleLevel(skyUv, 0.0f).rgb;
    }

    // Preserve scene coverage for downstream consumers; background color is already real data.
    Bindless.GetViewStorageTexture<float4>(Bindless.RT_SCENE_COLOR)[pixel] =
        float4(max(color, float3(0.0f)), originalColor.a);
}
