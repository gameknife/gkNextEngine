import Shader.Types;

#include "common/AtmosphereRay.slang"
#include "common/NextWanderingSnowfall.slang"

// These grids match the instance count in World/Snowfall.cpp.
static const uint nearGridSize = 15;
static const uint middleGridSize = 21;
static const uint farGridSize = 25;
static const uint nearCount = nearGridSize * nearGridSize * nearGridSize;
static const uint middleCount = middleGridSize * middleGridSize * middleGridSize;
static const uint farCount = farGridSize * farGridSize * farGridSize;
static const uint flakeCount = nearCount + middleCount + farCount;
static const float3 wind = float3(7.4, -1.65, 2.2);
static const float kWheelAxleX[4] = { 3.80f, 1.55f, -1.55f, -3.80f };
static const float kWheelHalfTrackZ = 1.55f;

uint Hash(uint n)
{
    n = (n ^ (n >> 16)) * 0x7feb352du;
    n = (n ^ (n >> 15)) * 0x846ca68bu;
    return n ^ (n >> 16);
}

float Random(uint seed)
{
    return float(Hash(seed) >> 8u) * (1.0f / 16777216.0f);
}

float3 FlakePosition(float3 origin, float time, float phase, float flutter)
{
    const float slow = dot(origin.xz, float2(0.09, 0.057)) + time * 1.4f;
    const float fast = time * (1.4f + flutter * 3.5f) + phase;
    return origin + wind * time + float3(
        1.5f * sin(slow) + 0.2f * sin(fast),
        (0.12f + flutter * 0.24f) * sin(fast * 0.63f),
        0.66f * sin(slow * 1.2f) + 0.35f * cos(fast));
}

float3 TruckLocalPosition(float3 world)
{
    const float3 q = -push.TruckRotation.xyz;
    const float3 relative = world - push.TruckGround.xyz;
    const float3 crossTerm = 2.0f * cross(q, relative);
    return relative + push.TruckRotation.w * crossTerm + cross(q, crossTerm);
}

float3 TruckWorldPosition(float3 local)
{
    const float3 q = push.TruckRotation.xyz;
    const float3 crossTerm = 2.0f * cross(q, local);
    return push.TruckGround.xyz + local + push.TruckRotation.w * crossTerm + cross(q, crossTerm);
}

float Headlight(float3 local)
{
    // The CN171-11 lights face local +X. Positions follow the authored left/right lenses.
    const float3 fromLamp = float3(local.x - 5.93f, local.y - 1.42f, abs(local.z) - 1.08f);
    const float forward = fromLamp.x;
    const float spread = 0.17f + max(forward, 0.0f) * 0.27f;
    return smoothstep(0.0f, 0.7f, forward) * (1.0f - smoothstep(9.0f, 27.0f, forward)) *
        (1.0f - smoothstep(spread * 0.45f, spread, length(fromLamp.yz)));
}

float Taillight(float3 local)
{
    // Rear twin brake/tail clusters sit at local X ≈ -5.25, Y ≈ 1.25, Z ≈ ±1.15 facing -X.
    const float3 fromLamp = float3(-5.25f - local.x, local.y - 1.25f, abs(local.z) - 1.15f);
    const float rearward = fromLamp.x;
    const float spread = 0.35f + max(rearward, 0.0f) * 0.55f;
    return smoothstep(-0.35f, 0.55f, rearward) * (1.0f - smoothstep(3.5f, 11.5f, rearward)) *
        (1.0f - smoothstep(spread * 0.35f, spread, length(fromLamp.yz)));
}

SnowVertex BuildWheelSprayVertex(UniformBufferObject camera, float3 eye, uint vertex, uint sprayIdx)
{
    SnowVertex output = (SnowVertex)0;
    output.Position = float4(2.0f, 2.0f, 0.0f, 1.0f);
    const float strength = push.WheelSpray.x;
    if (push.TruckGround.w <= 0.0f || strength <= 0.001f)
    {
        return output;
    }

    const uint wheelIdx = sprayIdx % 8u;
    const uint axle = wheelIdx / 2u;
    const uint side = wheelIdx % 2u;
    const uint slot = sprayIdx / 8u;
    const float sideSign = side == 0u ? -1.0f : 1.0f;
    const float speed = push.WheelSpray.y;
    const float absSpeed = abs(speed);
    const float dirSign = speed >= -0.05f ? 1.0f : -1.0f;
    const float slip = saturate(push.WheelSpray.z);
    const float brake = saturate(push.WheelSpray.w);

    const uint seed = Hash(sprayIdx * 1664525u + wheelIdx * 1013904223u + 0x51a7c3d9u);
    const float r0 = Random(seed);
    const float r1 = Random(seed + 1u);
    const float r2 = Random(seed + 2u);
    const float r3 = Random(seed + 3u);
    const float r4 = Random(seed + 4u);
    const float rate = 1.05f + 0.55f * r0 + 0.045f * absSpeed + 0.35f * slip;
    const float cycle = push.Time * rate + (float(slot) + r1) / 48.0f;
    const float age = frac(cycle);
    const uint puffSeed = Hash(seed ^ (uint(floor(cycle)) * 2654435761u));
    const float p0 = Random(puffSeed);
    const float p1 = Random(puffSeed + 1u);
    const float p2 = Random(puffSeed + 2u);

    // Rear axles throw denser, taller rooster-tails than front steering axles.
    const float axleBoost = axle >= 2u ? 1.0f : 0.72f;
    const float rearTravel = (1.15f + 0.42f * absSpeed + 2.6f * slip) * age * (0.65f + 0.65f * p0);
    const float lift = (0.48f + 0.95f * p1 + 0.85f * slip) * pow(age, 0.76f) * axleBoost;
    const float outward = sideSign * (0.28f + (0.65f + 0.95f * p2) * age);
    const float swirl = sin(age * 6.2831853f + r3 * 6.2831853f) * (0.22f + 0.38f * age);

    const float3 localPos = float3(
        kWheelAxleX[axle] - dirSign * (0.72f + rearTravel),
        0.22f + lift + 0.14f * swirl,
        sideSign * kWheelHalfTrackZ + outward + 0.25f * swirl);

    // Advect older puffs with the ambient polar blizzard wind so the wake shears naturally downwind.
    const float3 world = TruckWorldPosition(localPos) + wind * (age * age * 0.38f);
    const float4 stable = mul(camera.ViewProjectionUnJit, float4(world, 1.0f));
    const float viewDepth = stable.w;
    const float distance = length(world - eye);
    if (viewDepth <= 0.45f || distance > 85.0f || any(abs(stable.xy) > stable.w * 1.35f))
    {
        return output;
    }

    // Keep snow spray out of the open cabin interior window box.
    const float3 cabCheck = TruckLocalPosition(world);
    if (cabCheck.x >= 1.45f && cabCheck.x <= 4.75f && cabCheck.y >= 2.15f && cabCheck.y <= 3.95f && abs(cabCheck.z) <= 1.65f)
    {
        return output;
    }

    const float2 size = push.ColorAndDepthExtent.xy;
    const float displayScale = size.y / 1080.0f;
    const float physicalRadius = lerp(0.24f, 1.15f + 0.45f * r4, pow(age, 0.62f)) * axleBoost;
    const float projectedRadius = physicalRadius * abs(camera.Projection[1][1]) * (size.y * 0.5f) / viewDepth;
    const float radius = clamp(projectedRadius, 2.0f * displayScale, 150.0f * displayScale);

    const float phase = r2 * 6.2831853f + age * 2.4f * (r0 < 0.5f ? -1.0f : 1.0f);
    const float2 axis = float2(cos(phase), sin(phase));
    const float2 sideAxis = float2(-axis.y, axis.x);
    const float2 local = corners[vertex] * (radius * 1.15f);
    const float4 clip = push.Weather.z > 0.0f ? stable : mul(camera.ViewProjection, float4(world, 1.0f));
    const float2 ndc = clip.xy / clip.w + (local.x * axis + local.y * sideAxis) * 2.0f / size;
    output.Position = float4(ndc, saturate(clip.z / clip.w), 1.0f);
    output.Local = local;
    output.Shape = float4(radius, 0.0f, phase, 2.0f);
    output.ViewDepth = viewDepth;

    float3 radiance = max(camera.SkyColor.rgb, float3(0.32f, 0.37f, 0.48f)) *
        (camera.SkyIntensity * lerp(0.82f, 1.25f, p1));
    const float headScatter = Headlight(cabCheck) +
        smoothstep(2.0f, 5.2f, cabCheck.x) * (1.0f - smoothstep(1.8f, 4.2f, length(cabCheck.yz))) * 0.28f;
    radiance += float3(1.0f, 0.93f, 0.80f) * (headScatter * 165.0f);
    const float tailScatter = Taillight(cabCheck);
    radiance += float3(1.0f, 0.13f, 0.05f) * (tailScatter * (75.0f + 135.0f * brake));

    if (camera.AtmosphereParams != 0)
    {
        const FAtmosphereParams atmosphere = ((FAtmosphereParams*)camera.AtmosphereParams)[0];
        if ((atmosphere.Flags & ATMOSPHERE_FLAG_HEIGHT_FOG) != 0)
        {
            const float transmittance = HeightFogTransmittance(atmosphere, eye, (world - eye) / max(distance, 1.0e-4f), distance, false);
            radiance = lerp(atmosphere.FogInscatteringColor, radiance, transmittance);
        }
    }

    const float lifeFade = smoothstep(0.0f, 0.14f, age) * (1.0f - smoothstep(0.42f, 1.0f, age));
    const float distFade = smoothstep(0.55f, 2.2f, viewDepth) * (1.0f - smoothstep(55.0f, 85.0f, distance));
    const float opacity = strength * axleBoost * lifeFade * distFade * lerp(0.11f, 0.24f, 0.5f * p2 + 0.5f * slip);
    output.RadianceOpacity = float4(radiance * max(camera.PaperWhiteNit / 40000.0f, 1.0e-6f), opacity);
    return output;
}

static const float2 corners[6] = {
    float2(-1.0f, -1.0f), float2(1.0f, -1.0f), float2(-1.0f, 1.0f),
    float2(-1.0f, 1.0f), float2(1.0f, -1.0f), float2(1.0f, 1.0f),
};

[shader("vertex")]
SnowVertex main(uint vertex : SV_VertexID, uint instance : SV_InstanceID)
{
    SnowVertex output = (SnowVertex)0;
    output.Position = float4(2.0f, 2.0f, 0.0f, 1.0f);
    const UniformBufferObject camera = ((UniformBufferObject*)push.CameraAddress)[0];
    const float3 eye = mul(camera.ModelViewInverse, float4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
    if (instance >= flakeCount)
    {
        return BuildWheelSprayVertex(camera, eye, vertex, instance - flakeCount);
    }
    if (push.Weather.x <= 0.001f)
    {
        return output;
    }
    const bool near = instance < nearCount;
    const bool far = instance >= nearCount + middleCount;
    const uint gridSize = near ? nearGridSize : (far ? farGridSize : middleGridSize);
    const float cellSize = near ? 0.82f : (far ? 3.0f : 1.7f);
    const uint index = near ? instance : (far ? instance - nearCount - middleCount : instance - nearCount);
    const int3 offset = int3(index % gridSize, (index / gridSize) % gridSize, index / (gridSize * gridSize));
    // Enumerate cells in advected space. Traversing a cell boundary only changes the cells at the
    // edge of the draw volume; neither the flake seeds nor their trajectories follow the camera.
    const int3 cell = int3(floor((eye - wind * push.Time) / cellSize)) + offset - int(gridSize / 2u);
    const uint seed = Hash(uint(cell.x) * 73856093u ^ uint(cell.y) * 19349663u ^ uint(cell.z) * 83492791u ^
                           (near ? 0xec745bc1u : (far ? 0x792fa35du : 0x9e3779b9u)));
    const float3 origin = (float3(cell) + float3(Random(seed), Random(seed + 1u), Random(seed + 2u))) * cellSize;
    const float phase = Random(seed + 3u) * 6.2831853f;
    const float flutter = Random(seed + 4u);
    const float gust = 0.5f + 0.5f * sin(dot(origin.xz, float2(0.23f, -0.11f)) + push.Time * 1.8f);
    const float density = push.Weather.x * lerp(0.68f, 1.0f, gust);
    const float coverage = 1.0f - smoothstep(density - 0.18f, density + 0.09f, Random(seed + 5u));
    if (coverage <= 0.001f)
    {
        return output;
    }

    const float3 world = FlakePosition(origin, push.Time, phase, flutter);
    const float4 stable = mul(camera.ViewProjectionUnJit, float4(world, 1.0f));
    const float viewDepth = stable.w;
    const float distance = length(world - eye);
    const float foregroundFade = smoothstep(2.8f, 4.3f, distance);
    const float middleFade = smoothstep(10.0f, 15.0f, distance);
    const float layer = near ? 1.0f - foregroundFade :
        (far ? middleFade * (1.0f - smoothstep(26.0f, 35.0f, distance)) : foregroundFade * (1.0f - middleFade));
    if (viewDepth <= 0.32f || layer <= 0.0f || any(abs(stable.xy) > stable.w * 1.27f))
    {
        return output;
    }

    float headlight = 0.0f;
    if (push.TruckGround.w > 0.0f)
    {
        const float3 cab = TruckLocalPosition(world);
        // Glass and the open camera views do not provide opaque depth across the cabin windows.
        if (cab.x >= 1.55f && cab.x <= 4.63f && cab.y >= 2.30f && cab.y <= 3.86f && abs(cab.z) <= 1.59f)
        {
            return output;
        }
        headlight = Headlight(cab);
    }

    const float2 size = push.ColorAndDepthExtent.xy;
    const float displayScale = size.y / 1080.0f;
    const float physicalRadius = near ? lerp(0.006f, 0.028f, flutter * flutter) : lerp(0.010f, 0.026f, flutter);
    const float projectedRadius = physicalRadius * abs(camera.Projection[1][1]) * (size.y * 0.5f) / viewDepth;
    const float defocus = near ? (1.0f - smoothstep(0.65f, 4.0f, distance)) * 4.8f * displayScale : 0.0f;
    const float radius = clamp(sqrt(projectedRadius * projectedRadius + defocus * defocus), 0.65f, max(0.65f, 17.0f * displayScale));
    float2 streak = 0.0f;
    if (push.Weather.y > 0.0f)
    {
        const float3 previousWorld = FlakePosition(origin, push.Time - push.FrameSeconds, phase, flutter);
        const float4 previous = mul(camera.PrevViewProjectionUnJit, float4(previousWorld, 1.0f));
        if (previous.w > 0.15f)
        {
            streak = (stable.xy / stable.w - previous.xy / previous.w) * (size * 0.5f * push.Weather.y);
        }
    }
    const float trail = length(streak);
    const float2 axis = trail > 0.3f ? streak / trail : float2(cos(phase), sin(phase));
    const float2 side = float2(-axis.y, axis.x);
    const float halfTrail = 0.5f * min(trail, (near ? 43.0f : 22.0f) * displayScale);
    const float2 local = corners[vertex] * float2(radius * 1.3f + halfTrail, radius * 1.3f);
    const float4 clip = push.Weather.z > 0.0f ? stable : mul(camera.ViewProjection, float4(world, 1.0f));
    const float2 ndc = clip.xy / clip.w + (local.x * axis + local.y * side) * 2.0f / size;
    output.Position = float4(ndc, saturate(clip.z / clip.w), 1.0f);
    output.Local = local;
    output.Shape = float4(radius, halfTrail, phase + push.Time * (2.0f + flutter * 6.0f), near ? 1.0f : 0.0f);
    output.ViewDepth = viewDepth;

    float3 radiance = max(camera.SkyColor.rgb, float3(0.28f, 0.32f, 0.45f)) *
        (camera.SkyIntensity * lerp(0.91f, 1.92f, Random(seed + 6u)));
    radiance += float3(0.80f, 0.92f, 1.0f) * (headlight * 340.0f);
    if (camera.AtmosphereParams != 0)
    {
        const FAtmosphereParams atmosphere = ((FAtmosphereParams*)camera.AtmosphereParams)[0];
        if ((atmosphere.Flags & ATMOSPHERE_FLAG_HEIGHT_FOG) != 0)
        {
            const float transmittance = HeightFogTransmittance(atmosphere, eye, (world - eye) / distance, distance, false);
            radiance = lerp(atmosphere.FogInscatteringColor, radiance, transmittance);
        }
    }
    const float opacity = layer * coverage * smoothstep(0.0f, 0.25f, push.Weather.x) *
        smoothstep(0.32f, 0.9f, viewDepth) * lerp(0.34f, 0.87f, Random(seed + 7u)) *
        sqrt(radius / (radius + 0.92f * halfTrail)) * saturate(projectedRadius * 1.8f);
    output.RadianceOpacity = float4(radiance * max(camera.PaperWhiteNit / 40000.0f, 1.0e-6f), opacity);
    return output;
}
