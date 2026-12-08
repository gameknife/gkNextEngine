import Shader.Bindless;
import Shader.Types;

#include "common/AtmosphereRay.slang"

struct PlasmaPushConstants
{
    uint4 ViewHeader;
    uint64_t CameraAddress;
    uint Field;
    float Time;
    float4 OriginRadius;
    float Ignition;
};

[[vk::push_constant]] ConstantBuffer<PlasmaPushConstants> push;

static const uint ignitionField = 1u;
static const uint pilotCount = 22u;
static const uint orbitalCount = 300u;
static const uint neighborCount = 12u;
static const uint fullBeamCount = 226u;
static const float goldenAngle = 2.39996323f;
static const float haloSupport = 2.5f;

struct PlasmaPlume
{
    float3 Base;
    float Height;
    float3 Axis;
    float Radius;
    float Power;
    float Phase;
};

groupshared uint tilePlumeCount;
groupshared uint tilePlumes[orbitalCount];

float RandomPlume(uint index, float channel)
{
    return CloudHash(float3(float(index) + 7.0f, channel + 22.0f, float(index % 17u) + channel));
}

PlasmaPlume MakePlume(uint index)
{
    PlasmaPlume plume;
    plume.Base = push.OriginRadius.xyz;
    plume.Axis = float3(0.0f, 1.0f, 0.0f);
    plume.Phase = RandomPlume(index, 1.0f);
    if (push.Field == ignitionField)
    {
        const float ignition = push.Ignition;
        if (index == 0u)
        {
            plume.Height = lerp(48.0f, 2520.0f, pow(ignition, 1.6f));
            plume.Radius = lerp(21.0f, 88.0f, ignition);
            plume.Power = 65.0f + ignition * 1500.0f;
            return plume;
        }

        // Short, offset bursts lift from around the ignition well before the main front arrives.
        const float angle = float(index) * goldenAngle;
        const float ring = lerp(52.0f, 217.0f, sqrt(RandomPlume(index, 3.0f)));
        const float phase = frac(push.Time * (1.45f + plume.Phase * 0.72f) + RandomPlume(index, 4.0f));
        const float charge = smoothstep(25.7f, 26.5f, push.Time);
        plume.Base += float3(cos(angle) * ring, -26.0f + phase * 130.0f, sin(angle) * ring);
        plume.Height = lerp(24.0f, 160.0f, phase) + ignition * 250.0f;
        plume.Radius = lerp(4.0f, 8.0f, plume.Phase) + ignition * 10.0f;
        plume.Power = (20.0f + charge * 108.0f + ignition * 115.0f) *
            smoothstep(0.0f, 0.22f, phase) * (1.0f - smoothstep(0.55f, 1.0f, phase));
        return plume;
    }

    const float radius = push.OriginRadius.w;
    const float worldScale = radius / 4600.0f;
    if (index == 0u)
    {
        plume.Height = 2300.0f * worldScale;
        plume.Radius = 55.0f * worldScale;
        plume.Power = 620.0f;
    }
    else
    {
        // The nearby tall engines come into view over the limb while the field beyond them fills in.
        const bool neighbor = index <= neighborCount;
        const bool fullBeam = index <= fullBeamCount;
        const float theta = neighbor
            ? lerp(0.026f, 0.107f, (float(index) - 0.5f) / float(neighborCount))
            : acos(lerp(0.990f, 0.50f, (float(index) - float(neighborCount) - 0.5f) /
                float(orbitalCount - neighborCount)));
        const float angle = float(index) * goldenAngle + RandomPlume(index, 7.0f) * 0.16f;
        const float horizontal = sin(theta);
        plume.Axis = float3(horizontal * cos(angle), cos(theta), horizontal * sin(angle));
        const float appears = lerp(neighbor ? 29.76f : 30.18f, neighbor ? 30.41f : 31.73f, RandomPlume(index, 9.0f));
        const float visible = smoothstep(appears, appears + (neighbor ? 0.63f : 0.98f), push.Time);
        const float height = neighbor ? lerp(1070.0f, 1820.0f, plume.Phase) :
            (fullBeam ? lerp(215.0f, 580.0f, plume.Phase) : lerp(24.0f, 78.0f, plume.Phase));
        plume.Height = height * worldScale * lerp(0.65f, 1.0f, visible);
        plume.Radius = (neighbor ? lerp(15.0f, 27.0f, plume.Phase) : lerp(13.5f, 24.0f, plume.Phase)) * worldScale;
        plume.Power = visible * (neighbor ? lerp(105.0f, 177.0f, plume.Phase) : (fullBeam ? 205.0f : 115.0f));
    }
    plume.Base += plume.Axis * (radius + 1.5f * worldScale);
    return plume;
}

bool OverlapsTile(PlasmaPlume plume, UniformBufferObject camera, float2 tileMin, float2 tileMax)
{
    if (plume.Power <= 0.01f)
    {
        return false;
    }
    const float support = plume.Radius * haloSupport * 1.24f;
    const float4 a = mul(camera.Projection, mul(camera.ModelView, float4(plume.Base, 1.0f)));
    const float4 b = mul(camera.Projection, mul(camera.ModelView, float4(plume.Base + plume.Axis * plume.Height, 1.0f)));
    if (max(a.w, b.w) <= -support)
    {
        return false;
    }
    // Test the expanded axis against the tile's clip planes. Homogeneous tests
    // still cull when the camera is close enough that one endpoint is behind it.
    const float2 projection = abs(float2(camera.Projection[0][0], camera.Projection[1][1]));
    const float2 low = max(a.xy - tileMin * a.w, b.xy - tileMin * b.w);
    const float2 high = min(a.xy - tileMax * a.w, b.xy - tileMax * b.w);
    return all(low >= -(projection + abs(tileMin) + 0.02f) * support) &&
           all(high <= (projection + abs(tileMax) + 0.02f) * support);
}

float3 PlumeRadiance(PlasmaPlume plume, float3 origin, float3 ray, float surfaceDistance,
                     float footprint, out float beamDistance)
{
    beamDistance = 0.0f;
    const float3 relative = origin - plume.Base;
    const float axialOrigin = dot(relative, plume.Axis);
    const float axialRay = dot(ray, plume.Axis);
    float start = 0.0f;
    float end = surfaceDistance;
    if (abs(axialRay) > 1.0e-5f)
    {
        const float a = -axialOrigin / axialRay;
        const float b = (plume.Height - axialOrigin) / axialRay;
        start = max(start, min(a, b));
        end = min(end, max(a, b));
    }
    else if (axialOrigin < 0.0f || axialOrigin > plume.Height)
    {
        return float3(0.0f);
    }
    if (start >= end)
    {
        return float3(0.0f);
    }

    const float3 acrossRay = ray - plume.Axis * axialRay;
    const float3 acrossOrigin = relative - plume.Axis * axialOrigin;
    const float acrossSpeedSquared = dot(acrossRay, acrossRay);
    const float closest = -dot(acrossOrigin, acrossRay) / max(acrossSpeedSquared, 1.0e-6f);
    beamDistance = acrossSpeedSquared > 1.0e-6f ? clamp(closest, start, end) : start;
    const float height = max(axialOrigin + beamDistance * axialRay, 0.0f);
    const float u = saturate(height / plume.Height);
    const bool warm = push.Field == ignitionField;
    const float taper = warm ? lerp(0.82f, 1.12f, u) : lerp(1.0f, 0.50f, u);
    const float baseGlow = exp(-16.0f * u);
    const float haloWidth = plume.Radius * (taper + baseGlow * 0.22f);
    const float3 across = acrossOrigin + beamDistance * acrossRay;
    const float radialSquared = dot(across, across);
    const float haloDistanceSquared = radialSquared / (haloWidth * haloWidth);
    if (haloDistanceSquared >= haloSupport * haloSupport)
    {
        return float3(0.0f);
    }

    // Both components are emissive profiles. The footprint broadens the hot core only
    // when it falls below a pixel, conserving its across-screen energy in distant views.
    const float coreWidth = haloWidth * (warm ? 0.40f : 0.19f);
    const float pixelRadius = beamDistance * footprint * 0.60f;
    const float filteredWidth = sqrt(coreWidth * coreWidth + pixelRadius * pixelRadius);
    const float core = exp(-radialSquared / (filteredWidth * filteredWidth)) * (coreWidth / filteredWidth);
    const float halo = (exp(-haloDistanceSquared) - exp(-haloSupport * haloSupport)) *
        (0.14f + 0.22f * baseGlow);
    const float tip = 1.0f - smoothstep(warm ? 0.62f : 0.48f, 1.0f, u);
    const float baseFade = smoothstep(0.0f, min(15.0f, plume.Height * 0.22f), height);
    const float turbulence = sin(height * 0.045f - push.Time * 34.0f + plume.Phase * 21.0f) *
        cos(height * 0.012f - push.Time * 13.0f + plume.Phase * 7.0f);
    const float pulse = (warm ? 0.86f : 0.96f) + turbulence * (warm ? 0.14f : 0.04f);
    const float pathWidth = haloWidth / sqrt(max(acrossSpeedSquared, 0.005f));
    const float path = saturate((min(end, beamDistance + pathWidth) - max(start, beamDistance - pathWidth)) /
                                max(pathWidth * 1.5f, 1.0e-4f));
    const float3 coreColor = warm ? lerp(float3(1.0f, 0.66f, 0.27f), float3(1.0f, 0.91f, 0.83f),
        smoothstep(12.0f, 280.0f, height)) : float3(0.40f, 0.68f, 1.0f);
    const float3 haloColor = warm ? lerp(float3(1.0f, 0.23f, 0.042f), float3(0.66f, 0.42f, 1.0f),
        smoothstep(60.0f, 570.0f, height)) : float3(0.10f, 0.35f, 1.0f);
    return (coreColor * core + haloColor * halo) * (plume.Power * path * pulse * baseFade * tip);
}

float3 PlumeBaseRadiance(PlasmaPlume plume, float3 origin, float3 ray, float surfaceDistance, out float distance)
{
    const float3 offset = plume.Base + plume.Axis * (plume.Radius * 0.42f) - origin;
    distance = clamp(dot(offset, ray), 0.0f, surfaceDistance);
    const float3 radial = ray * distance - offset;
    const float width = plume.Radius * 0.95f;
    const float r2 = dot(radial, radial) / (width * width);
    if (r2 > haloSupport * haloSupport)
    {
        return float3(0.0f);
    }
    const float glow = (exp(-r2) - exp(-haloSupport * haloSupport)) * plume.Power * 0.26f;
    return float3(0.11f, 0.36f, 1.0f) * glow;
}

float PlasmaTransmittance(UniformBufferObject camera, float3 origin, float3 ray, float distance)
{
    if (camera.AtmosphereParams == 0)
    {
        return 1.0f;
    }
    const FAtmosphereParams params = ((FAtmosphereParams*)camera.AtmosphereParams)[0];
    float transmittance = (params.Flags & ATMOSPHERE_FLAG_HEIGHT_FOG) != 0
        ? HeightFogTransmittance(params, origin, ray, distance, false) : 1.0f;
    if ((params.Flags & ATMOSPHERE_FLAG_LOCAL_CLOUDS) != 0u)
    {
        float cloudDepth = 0.0f;
        [unroll]
        for (uint i = 0u; i < ATMOSPHERE_MAX_LOCAL_CLOUDS; ++i)
        {
            const FLocalCloudLayer cloud = params.LocalClouds[i];
            const float2 interval = CloudRayInterval(cloud, origin, ray, distance);
            if (interval.x >= interval.y)
            {
                continue;
            }
            const uint samples = 6u;
            const float stepSize = (interval.y - interval.x) / float(samples);
            [loop]
            for (uint j = 0u; j < samples; ++j)
            {
                const float3 position = origin + ray * (interval.x + (float(j) + 0.5f) * stepSize);
                cloudDepth += CloudExtinction(cloud, position - cloud.Center) * stepSize;
            }
        }
        transmittance *= exp(-cloudDepth);
    }
    return transmittance;
}

[shader("compute")]
[numthreads(16, 16, 1)]
void main(uint3 pixel : SV_DispatchThreadID, uint3 tile : SV_GroupID, uint thread : SV_GroupIndex)
{
    const int sceneSlot = Bindless.ViewRT(push.ViewHeader.y, Bindless.RT_SCENE_COLOR);
    const uint2 size = Bindless.GetStorageTextureDimensions<float4>(sceneSlot);
    const UniformBufferObject camera = ((UniformBufferObject*)push.CameraAddress)[0];
    if (thread == 0u)
    {
        tilePlumeCount = 0u;
    }
    GroupMemoryBarrierWithGroupSync();

    const uint count = push.Field == ignitionField ? pilotCount : orbitalCount;
    for (uint index = thread; index < count; index += 256u)
    {
        const float2 tileMin = float2(tile.xy * 16u) / float2(size) * 2.0f - 1.0f;
        const float2 tileMax = float2((tile.xy + 1u) * 16u) / float2(size) * 2.0f - 1.0f;
        if (OverlapsTile(MakePlume(index), camera, tileMin, tileMax))
        {
            uint slot;
            InterlockedAdd(tilePlumeCount, 1u, slot);
            tilePlumes[slot] = index;
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if (tilePlumeCount == 0u || any(pixel.xy >= size))
    {
        return;
    }

    const float3 origin = mul(camera.ModelViewInverse, float4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
    const int depthSlot = Bindless.ViewRT(push.ViewHeader.y, Bindless.RT_PREV_DEPTHBUFFER);
    const float depth = Bindless.GetStorageTexture<float>(depthSlot)[pixel.xy];
    const bool hasSurface = depth >= 0.0f && depth <= 1.0f;
    const float3 toSurface = hasSurface ? ReconstructWorldPosition(camera, int2(pixel.xy), size, depth) - origin :
        float3(0.0f);
    const float surfaceDistance = hasSurface ? length(toSurface) : 1.0e20f;
    const float3 ray = hasSurface ? toSurface / max(surfaceDistance, 1.0e-5f) :
        WorldRayDirection(camera, int2(pixel.xy), size);
    const float footprint = 2.0f / (float(size.y) * max(abs(camera.Projection[1][1]), 1.0e-4f));

    float3 emission = float3(0.0f);
    [loop]
    for (uint i = 0u; i < tilePlumeCount; ++i)
    {
        const PlasmaPlume plume = MakePlume(tilePlumes[i]);
        float beamDistance;
        const float3 beam = PlumeRadiance(plume, origin, ray, surfaceDistance, footprint, beamDistance);
        if (max(beam.x, max(beam.y, beam.z)) > 0.03f)
        {
            emission += beam * PlasmaTransmittance(camera, origin, ray, beamDistance);
        }
        if (push.Field != ignitionField)
        {
            float baseDistance;
            const float3 base = PlumeBaseRadiance(plume, origin, ray, surfaceDistance, baseDistance);
            if (base.z > 0.03f)
            {
                emission += base * PlasmaTransmittance(camera, origin, ray, baseDistance);
            }
        }
    }
    if (any(emission > 0.0f))
    {
        const float exposure = max(camera.PaperWhiteNit / 40000.0f, 1.0e-6f);
        const float3 added = emission * exposure;
        RWTexture2D<float4> sceneColor = Bindless.GetStorageTexture<float4>(sceneSlot);
        const float4 scene = sceneColor[pixel.xy];
        sceneColor[pixel.xy] = float4(scene.rgb + added, scene.a);

        // Protect thin sub-pixel planetary engine needles from temporal upscaler smearing/dimming.
        const float peak = max(added.r, max(added.g, added.b));
        const float reactiveBoost = clamp(peak * 0.6f, 0.0f, 0.85f);
        if (reactiveBoost > 0.01f)
        {
            const int reactiveSlot = Bindless.ViewRT(push.ViewHeader.y, Bindless.RT_UPSCALER_REACTIVE);
            RWTexture2D<float> reactiveMask = Bindless.GetStorageTexture<float>(reactiveSlot);
            reactiveMask[pixel.xy] = max(reactiveMask[pixel.xy], reactiveBoost);
        }
    }
}
