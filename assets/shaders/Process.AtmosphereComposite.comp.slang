import Shader.Bindless;
import Shader.Types;
import Shader.GpuScene;
import Shader.ShadingScheduler;

#include "common/AtmosphereRay.slang"

uint VolumetricPcg(uint v)
{
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

// Per-frame dynamic PCG jitter avoids static Bayer/R2 patterns that non-RR upscalers lock as flicker.
float VolumetricJitter(int2 pixel, uint frame)
{
    const uint h = VolumetricPcg(uint(pixel.x) * 1973u + uint(pixel.y) * 9277u + frame * 26699u);
    return float(h) * (1.0f / 4294967296.0f);
}

float SampleVolumetricSunShadow(UniformBufferObject camera, float3 worldPos, float viewDist)
{
    if (!camera.HasSun)
    {
        return 1.0f;
    }
    uint c = 3u;
    if (viewDist < camera.CascadeSplits.x)
    {
        c = 0u;
    }
    else if (viewDist < camera.CascadeSplits.y)
    {
        c = 1u;
    }
    else if (viewDist < camera.CascadeSplits.z)
    {
        c = 2u;
    }

    const float4 lightPos = mul(camera.SunCascadeViewProjection[c], float4(worldPos, 1.0f));
    if (abs(lightPos.w) < 1.0e-6f)
    {
        return 1.0f;
    }
    const float3 proj = lightPos.xyz / lightPos.w;
    const float2 uv = proj.xy * 0.5f + 0.5f;
    if (any(uv < float2(0.0f)) || any(uv > float2(1.0f)) || proj.z < 0.0f || proj.z > 1.0f)
    {
        return 1.0f;
    }
    const float closest = Bindless.GetShadowMap(int(c)).SampleLevel(uv, 0).r;
    const float bias = max(camera.CascadeTexelWorldSize[c] * 1.5f, 0.05f) /
        max(camera.CascadeDepthRange[c], 1.0f);
    return (proj.z - bias) > closest ? 0.0f : 1.0f;
}

float3 CompositeVolumetricHeightFog(
    FAtmosphereParams params, UniformBufferObject camera, int2 pixel,
    float3 origin, float3 direction, float distance, bool surface,
    float fogTransmittance, float exposure, float3 background)
{
    const float3 baseFogRad = params.FogInscatteringColor * exposure;
    const float maxDist = max(params.VolumetricMaxDistance, 1.0f);
    const float tStart = max(params.FogStartDistance, 0.0f);
    const float tEnd = surface ? min(distance, maxDist) : maxDist;
    if (tEnd <= tStart + 0.25f || params.FogDensity <= 0.0f)
    {
        return lerp(baseFogRad, background, fogTransmittance);
    }

    const float3 sunDir = normalize(camera.SunDirection.xyz);
    const float cosTheta = dot(direction, sunDir);
    const float g = clamp(params.VolumetricScatteringG, 0.0f, 0.92f);
    // Normalize Henyey-Greenstein so isotropic average = 1.0, clamped to keep direct sun silver-edged.
    const float hgNorm = min(4.0f * 3.14159265f * Atmosphere.MiePhase(cosTheta, g), 4.0f);
    const float3 sunTint = lerp(float3(1.0f),
        normalize(max(camera.SunColor.rgb, float3(0.01f))) * 1.73205f, 0.45f);
    const float3 ambientFogRad = baseFogRad * float3(0.56f, 0.60f, 0.68f);
    const float3 sunlitFogRad = baseFogRad * sunTint * lerp(0.52f, 1.48f, saturate((hgNorm - 0.18f) / 2.8f));

    const float3 camForward = normalize(mul(camera.ModelViewInverse, float4(0.0f, 0.0f, -1.0f, 0.0f)).xyz);
    const float jitter = VolumetricJitter(pixel, camera.TotalFrames);
    const uint kSteps = params.LowQuality > 0.5f ? 6u : 16u;
    const float span = tEnd - tStart;

    float3 scatter = float3(0.0f);
    float transmittance = 1.0f;
    const float minTransmittance = 1.0f - params.FogMaxOpacity;
    const bool groundBlizzard = params.GroundBlizzardStrength > 1.0e-3f && params.FogHeightFalloff > 1.0e-4f;
    const float3 wind = float3(7.4f, -1.65f, 2.2f);

    for (uint i = 0u; i < kSteps; ++i)
    {
        const float f0 = float(i) / float(kSteps);
        const float f1 = float(i + 1u) / float(kSteps);
        const float u0 = pow(f0, 1.65f);
        const float u1 = pow(f1, 1.65f);
        const float t0 = tStart + span * u0;
        const float t1 = tStart + span * u1;
        const float dt = t1 - t0;
        const float t = lerp(t0, t1, jitter);
        const float3 pos = origin + direction * t;

        float density = params.FogDensity * exp(clamp(
            -params.FogHeightFalloff * (pos.y - params.FogBaseHeight), -80.0f, 80.0f));
        if (groundBlizzard)
        {
            const float h = pos.y - params.FogBaseHeight;
            if (h > -10.0f && h < 16.0f)
            {
                const float groundMask =
                    (1.0f - smoothstep(0.0f, 8.0f, max(h, 0.0f))) * smoothstep(-10.0f, -1.0f, h);
                const float3 np = (pos - wind * params.FogWindTime) * 0.065f;
                const float n = params.LowQuality > 0.5f ? CloudNoise(np) : CloudNoise(np) * 0.65f +
                    CloudNoise(np * 2.3f + float3(5.2f, 1.7f, 9.1f)) * 0.35f;
                density *= max(0.25f, 1.0f + groundMask * params.GroundBlizzardStrength * (n * 1.55f - 0.45f));
            }
        }

        const float opticalDepth = max(density * dt, 0.0f);
        if (opticalDepth > 1.0e-6f)
        {
            const float viewDist = max(dot(pos - origin, camForward), 0.0f);
            const float sunVis = SampleVolumetricSunShadow(camera, pos, viewDist);
            const float3 stepRad = ambientFogRad + sunlitFogRad * sunVis;
            const float stepT = exp(-opticalDepth);
            const float nextT = max(transmittance * stepT, minTransmittance);
            const float deltaT = max(transmittance - nextT, 0.0f);
            scatter += deltaT * stepRad;
            transmittance = nextT;
            if (transmittance <= minTransmittance + 1.0e-4f)
            {
                break;
            }
        }
    }

    // Seamlessly stitch analytical height fog beyond VolumetricMaxDistance.
    const float nearAnalyticT = HeightFogTransmittance(params, origin, direction, tEnd, false);
    const float farT = saturate(fogTransmittance / max(nearAnalyticT, 1.0e-6f));
    const float3 farRad = baseFogRad * lerp(0.90f, 1.25f, saturate((hgNorm - 0.25f) / 2.8f));
    const float3 farColor = lerp(farRad, background, farT);
    return scatter + transmittance * farColor;
}

float3 EvaluateVolumetricSpotCones(
    FAtmosphereParams params, UniformBufferObject camera, int2 pixel,
    float3 origin, float3 direction, float surfaceDistance, bool surface, float exposure)
{
    const float maxRay = surface ? min(surfaceDistance, 140.0f) : 140.0f;
    if (maxRay <= 0.25f)
    {
        return float3(0.0f);
    }
    const float jitter = VolumetricJitter(pixel, camera.TotalFrames ^ 0x51f15e5u);
    const float baseDensity = max(params.FogDensity, 0.004f);
    float3 totalScatter = float3(0.0f);

    [unroll]
    for (uint s = 0u; s < ATMOSPHERE_MAX_VOLUMETRIC_SPOTS; ++s)
    {
        const FVolumetricSpotLight spot = params.VolumetricSpots[s];
        if (spot.FogGain <= 1.0e-4f || spot.Range <= 0.5f)
        {
            continue;
        }
        // Tight bounding sphere around the spotlight cone for rapid rejection.
        const float halfRange = spot.Range * 0.5f;
        const float3 sphereCenter = spot.Origin + spot.Direction * halfRange;
        const float sphereRadius = spot.Range * 0.60f;
        const float3 oc = origin - sphereCenter;
        const float b = dot(oc, direction);
        const float c = dot(oc, oc) - sphereRadius * sphereRadius;
        const float disc = b * b - c;
        if (disc <= 0.0f)
        {
            continue;
        }
        const float root = sqrt(disc);
        const float t0 = max(0.25f, -b - root);
        const float t1 = min(maxRay, -b + root);
        if (t1 <= t0 + 0.05f)
        {
            continue;
        }

        const uint kConeSteps = params.LowQuality > 0.5f ? 4u : 8u;
        const float dt = (t1 - t0) / float(kConeSteps);
        const float innerCos = lerp(spot.CosHalfAngle, 1.0f, 0.62f);
        float3 coneAccum = float3(0.0f);
        for (uint i = 0u; i < kConeSteps; ++i)
        {
            const float t = t0 + (float(i) + jitter) * dt;
            const float3 pos = origin + direction * t;
            const float3 fromLamp = pos - spot.Origin;
            const float dist = length(fromLamp);
            if (dist < 0.25f || dist > spot.Range)
            {
                continue;
            }
            const float3 lampDir = fromLamp / dist;
            const float axisCos = dot(lampDir, spot.Direction);
            if (axisCos <= spot.CosHalfAngle)
            {
                continue;
            }
            const float angular = smoothstep(spot.CosHalfAngle, innerCos, axisCos);
            const float radialFade = 1.0f - smoothstep(spot.Range * 0.55f, spot.Range, dist);
            const float invSq = 1.0f / (1.0f + 0.042f * dist * dist);
            // Forward-peaked + side-visible phase so beams read cleanly both head-on and from the flank.
            const float viewCos = saturate(dot(-direction, lampDir));
            const float phase = 0.38f + 0.92f * pow(viewCos, 2.2f);
            const float hDensity = baseDensity * exp(clamp(
                -params.FogHeightFalloff * (pos.y - params.FogBaseHeight), -20.0f, 20.0f));
            const float extinction = exp(-hDensity * t * 0.65f);
            coneAccum += spot.Radiance * (angular * radialFade * invSq * phase * hDensity * dt * extinction);
        }
        totalScatter += coneAccum * (spot.FogGain * exposure);
    }
    return totalScatter;
}

float3 EvaluatePlanetaryAtmosphereLimb(
    FAtmosphereParams params, UniformBufferObject camera,
    float3 origin, float3 direction, float distance, bool surface, float exposure)
{
    float3 limbScatter = float3(0.0f);
    const float3 sunDir = normalize(camera.SunDirection.xyz);
    const float cosSun = dot(direction, sunDir);
    const float mieForward = pow(saturate(cosSun), 6.0f);

    [unroll]
    for (uint i = 0u; i < ATMOSPHERE_MAX_LOCAL_CLOUDS; ++i)
    {
        const FLocalCloudLayer cloud = params.LocalClouds[i];
        if (cloud.PlanetRadius <= 0.0f || cloud.Extinction <= 0.0f)
        {
            continue;
        }
        const float R = cloud.PlanetRadius;
        const float outerR = R * 1.058f;
        const float3 relOrigin = origin - cloud.Center;
        const float closestT = -dot(relOrigin, direction);
        const float3 closestPt = relOrigin + direction * closestT;
        const float impactDist = length(closestPt);

        // Case A: Ray grazes the spherical atmosphere corona above the planet horizon.
        if (!surface && closestT > 0.0f && impactDist >= R * 0.992f && impactDist < outerR)
        {
            const float altFrac = saturate((impactDist - R) / (outerR - R));
            const float shellProfile = exp(-altFrac * 3.2f) * (1.0f - smoothstep(0.72f, 1.0f, altFrac));
            const float3 radial = closestPt / max(impactDist, 1.0f);
            const float sunUp = dot(radial, sunDir);
            const float dayLit = smoothstep(-0.24f, 0.35f, sunUp);
            const float sunsetBand = smoothstep(-0.28f, -0.02f, sunUp) * (1.0f - smoothstep(0.08f, 0.42f, sunUp));
            const float3 rayleighBlue = float3(0.10f, 0.42f, 1.0f);
            const float3 terminatorAmber = float3(1.0f, 0.38f, 0.10f);
            const float3 limbTint = lerp(rayleighBlue, terminatorAmber, sunsetBand * 0.62f);
            const float sunBoost = 1.0f + 1.4f * mieForward * smoothstep(-0.18f, 0.25f, sunUp);
            limbScatter += limbTint * (shellProfile * dayLit * sunBoost * 54.0f * exposure);
        }

        // Case B: Ray hits the planet surface -> add grazing atmospheric Rayleigh veil & sunset terminator tint.
        if (surface)
        {
            const float3 hitRel = relOrigin + direction * distance;
            const float hitRadius = length(hitRel);
            if (abs(hitRadius - R) < R * 0.045f)
            {
                const float3 surfaceN = hitRel / max(hitRadius, 1.0f);
                const float grazing = pow(1.0f - saturate(dot(surfaceN, -direction)), 3.4f);
                const float sunUp = dot(surfaceN, sunDir);
                const float dayLit = smoothstep(-0.22f, 0.30f, sunUp);
                const float sunsetBand = smoothstep(-0.25f, 0.0f, sunUp) * (1.0f - smoothstep(0.08f, 0.38f, sunUp));
                const float3 rayleighBlue = float3(0.14f, 0.46f, 1.0f);
                const float3 terminatorAmber = float3(1.0f, 0.38f, 0.10f);
                const float3 veilColor = lerp(rayleighBlue, terminatorAmber, sunsetBand * 0.72f);
                limbScatter += veilColor * ((grazing * 0.78f + sunsetBand * 0.20f) * dayLit * 68.0f * exposure);
            }
        }
    }
    return limbScatter;
}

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
        if ((params.Flags & ATMOSPHERE_FLAG_VOLUMETRIC_SHADOW) != 0 && fogTransmittance < 1.0f)
        {
            return CompositeVolumetricHeightFog(params, camera, pixel, origin, direction, distance, surface,
                                                fogTransmittance, exposure, background);
        }
        return lerp(fogRadiance, background, fogTransmittance);
    }

    const bool hasFog = (params.Flags & ATMOSPHERE_FLAG_HEIGHT_FOG) != 0;
    const float frontFog = hasFog ? HeightFogTransmittance(params, origin, direction, start, false) : 1.0f;
    const float endFog = hasFog ? HeightFogTransmittance(params, origin, direction, end, false) : 1.0f;
    const uint stepCount = params.LowQuality > 0.5f
        ? uint(clamp(ceil((end - start) / 16.0f), 4.0f, 24.0f))
        : uint(clamp(ceil((end - start) / 8.0f), 8.0f, 64.0f));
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
            const float sunDepth = params.LowQuality > 0.5f
                ? 64.0f * CloudExtinction(cloud, localPosition + sunDirection * 24.0f)
                : 24.0f * CloudExtinction(cloud, localPosition + sunDirection * 12.0f) +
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
                const float shadow = saturate(cloud.Coverage);
                cloudRadiance = ambient * skyFill * (1.0f - 0.60f * shadow) + sunlight * (1.0f - shadow) +
                                cloud.InnerLightRadiance * innerLight;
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
        color += EvaluatePlanetaryAtmosphereLimb(params, camera, cameraPosition, direction, distance, surface, exposure);
    }
    else if (fogTransmittance < 1.0f)
    {
        if ((params.Flags & ATMOSPHERE_FLAG_VOLUMETRIC_SHADOW) != 0)
        {
            color = CompositeVolumetricHeightFog(params, camera, pixel, cameraPosition, direction, distance, surface,
                                                 fogTransmittance, exposure, color);
        }
        else
        {
            color = lerp(params.FogInscatteringColor * exposure, color, fogTransmittance);
        }
    }

    if ((params.Flags & ATMOSPHERE_FLAG_HEIGHT_FOG) != 0)
    {
        color += EvaluateVolumetricSpotCones(params, camera, pixel, cameraPosition, direction, distance, surface, exposure);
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
