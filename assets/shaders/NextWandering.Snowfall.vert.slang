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
static const uint sprayParticlesPerWheel = 64u; // matches World/Snowfall.cpp
static const float gravity = 9.81f;

// Spray looks, ESprayLook in World/GroundFinish.hpp.
static const uint sprayPowder = 1u;
static const uint sprayDeepSnow = 2u;
static const uint sprayMud = 3u;
static const uint sprayDust = 4u;
static const uint sprayRoadMist = 5u;
static const uint sprayFrost = 6u;

// How one ground throws: soft puffs that billow and drift, and a share of ballistic clods (snow
// chunks, mud, grit, ice crystals) that arc up and fall back within their life.
struct FSprayStyle
{
    float Rate;       // puff cycles per second
    float Slots;      // live particles per wheel at full intensity
    float3 Albedo;
    float Lift;       // rise of a puff over its life (m)
    float LiftSpread;
    float Travel;     // backward drift relative to the truck (m)
    float Outward;    // lateral spread (m)
    float RadiusStart;
    float RadiusEnd;
    float Opacity;
    float ClodShare;  // fraction of the particles thrown as clods
    float ClodSpeed;  // launch speed (m/s)
    float ClodRadius;
    float Drift;      // how far the blizzard wind carries an old puff
    float Glint;      // brightness boost (ice crystals)
};

FSprayStyle SprayStyle(uint look)
{
    FSprayStyle s;
    // A thin layer of powder rolls off the tread close to the ground.
    s.Rate = 1.9f; s.Slots = 36.0f; s.Albedo = float3(0.95f, 0.96f, 0.98f);
    s.Lift = 0.10f; s.LiftSpread = 0.30f; s.Travel = 0.65f; s.Outward = 0.34f;
    s.RadiusStart = 0.10f; s.RadiusEnd = 0.58f; s.Opacity = 0.085f;
    s.ClodShare = 0.0f; s.ClodSpeed = 0.0f; s.ClodRadius = 0.0f; s.Drift = 0.16f; s.Glint = 1.0f;
    if (look == sprayDeepSnow)
    {
        s.Rate = 1.55f; s.Slots = 52.0f; s.Albedo = float3(0.97f, 0.98f, 1.0f);
        s.Lift = 0.18f; s.LiftSpread = 0.52f; s.Travel = 0.80f; s.Outward = 0.50f;
        s.RadiusStart = 0.14f; s.RadiusEnd = 0.80f; s.Opacity = 0.11f;
        s.ClodShare = 0.40f; s.ClodSpeed = 2.7f; s.ClodRadius = 0.052f; s.Drift = 0.22f;
    }
    else if (look == sprayMud)
    {
        s.Rate = 1.5f; s.Slots = 56.0f; s.Albedo = float3(0.15f, 0.10f, 0.065f);
        s.Lift = 0.22f; s.LiftSpread = 0.30f; s.Travel = 0.8f; s.Outward = 0.45f;
        s.RadiusStart = 0.16f; s.RadiusEnd = 0.55f; s.Opacity = 0.11f;
        s.ClodShare = 0.70f; s.ClodSpeed = 3.8f; s.ClodRadius = 0.075f; s.Drift = 0.08f;
    }
    else if (look == sprayDust)
    {
        s.Rate = 0.55f; s.Slots = 44.0f; s.Albedo = float3(0.52f, 0.48f, 0.42f);
        s.Lift = 0.65f; s.LiftSpread = 1.3f; s.Travel = 1.7f; s.Outward = 1.15f;
        s.RadiusStart = 0.36f; s.RadiusEnd = 2.3f; s.Opacity = 0.10f;
        s.ClodShare = 0.10f; s.ClodSpeed = 2.6f; s.ClodRadius = 0.035f; s.Drift = 0.95f;
    }
    else if (look == sprayRoadMist)
    {
        s.Rate = 1.4f; s.Slots = 30.0f; s.Albedo = float3(0.86f, 0.89f, 0.94f);
        s.Lift = 0.10f; s.LiftSpread = 0.32f; s.Travel = 1.5f; s.Outward = 0.55f;
        s.RadiusStart = 0.18f; s.RadiusEnd = 0.85f; s.Opacity = 0.08f;
        s.Drift = 0.25f;
    }
    else if (look == sprayFrost)
    {
        s.Rate = 2.2f; s.Slots = 18.0f; s.Albedo = float3(1.0f, 1.0f, 1.0f);
        s.Lift = 0.15f; s.LiftSpread = 0.4f; s.Travel = 0.6f; s.Outward = 0.4f;
        s.RadiusStart = 0.03f; s.RadiusEnd = 0.05f; s.Opacity = 0.55f;
        s.ClodShare = 1.0f; s.ClodSpeed = 2.3f; s.ClodRadius = 0.028f; s.Drift = 0.2f; s.Glint = 3.0f;
    }
    return s;
}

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
    if (push.TruckGround.w <= 0.0f || push.WheelSpray.x <= 0.001f)
    {
        return output;
    }

    const uint wheelIdx = sprayIdx % 8u;
    const uint slot = sprayIdx / 8u;
    const uint emitter = push.WheelEmitters[wheelIdx / 4u][wheelIdx % 4u];
    const uint look = emitter & 15u;
    const float intensity = float((emitter >> 4u) & 63u) / 63.0f;
    if (look == 0u || intensity <= 0.0f)
    {
        return output;
    }
    const float slip = float((emitter >> 10u) & 63u) / 63.0f;
    const float2 wheelLocal = float2(float((emitter >> 16u) & 255u) / 16.0f - 8.0f, float(emitter >> 24u) / 32.0f - 4.0f);
    const FSprayStyle style = SprayStyle(look);
    // A light roll shows a few wisps rather than a faint copy of the full tail.
    if (float(slot) >= style.Slots * lerp(0.3f, 1.0f, intensity))
    {
        return output;
    }

    const float sideSign = wheelLocal.y < 0.0f ? -1.0f : 1.0f;
    const float speed = push.WheelSpray.y;
    const float absSpeed = abs(speed);
    const float dirSign = speed >= -0.05f ? 1.0f : -1.0f;
    const float brake = saturate(push.WheelSpray.w);

    const uint seed = Hash(sprayIdx * 1664525u + wheelIdx * 1013904223u + 0x51a7c3d9u);
    const float r0 = Random(seed);
    const float r1 = Random(seed + 1u);
    const float r2 = Random(seed + 2u);
    const float r3 = Random(seed + 3u);
    const float r4 = Random(seed + 4u);
    // Keep phase independent of changing speed/slip, including during hard braking.
    // Random phases spread the first few active slots over the entire lifetime.
    const float rate = style.Rate * (0.8f + 0.42f * r0);
    const float cycle = push.Time * rate + r1;
    const float age = frac(cycle);
    const uint puffSeed = Hash(seed ^ (uint(floor(cycle)) * 2654435761u));
    const float p0 = Random(puffSeed);
    const float p1 = Random(puffSeed + 1u);
    const float p2 = Random(puffSeed + 2u);
    const bool clod = Random(puffSeed + 3u) < style.ClodShare;

    // Rear axles run in the front wheels' wake and throw denser, taller tails.
    const float axleBoost = wheelLocal.x < 0.0f ? 1.0f : 0.72f;
    float3 localPos;
    float physicalRadius;
    float shapeOpacity;
    if (clod)
    {
        // Tread throws a lump back and up; it keeps the ground's speed relative to the truck and
        // falls under gravity until it lands.
        const float t = age / rate;
        const float kick = style.ClodSpeed * (0.45f + 0.75f * p0) * (0.55f + 0.9f * slip);
        const float back = 0.8f * absSpeed + 0.75f * kick;
        const float up = style.ClodSpeed * (0.55f + 0.6f * p1) * (0.6f + 0.6f * slip + 0.25f * saturate(absSpeed / 8.0f));
        const float spread = style.ClodSpeed * 0.28f * (p2 - 0.25f);
        const float height = 0.22f + up * t - 0.5f * gravity * t * t;
        if (height <= 0.0f)
        {
            return output;
        }
        localPos = float3(wheelLocal.x - dirSign * (0.65f + back * t), height, wheelLocal.y + sideSign * (0.18f + spread * t));
        physicalRadius = style.ClodRadius * (0.6f + 0.8f * r4);
        shapeOpacity = smoothstep(0.0f, 0.06f, age) * smoothstep(0.0f, 0.10f, height) *
            (1.0f - smoothstep(0.8f, 1.0f, age)) * lerp(0.75f, 1.0f, p2);
    }
    else
    {
        const float rearTravel = (style.Travel + 0.42f * absSpeed + 2.6f * slip) * age * (0.65f + 0.65f * p0);
        const float lift = (style.Lift + style.LiftSpread * (p1 + 0.9f * slip)) * pow(age, 0.76f) * axleBoost;
        const float outward = sideSign * (0.28f + style.Outward * (1.0f + 1.45f * p2) * age);
        const float swirl = sin(age * 6.2831853f + r3 * 6.2831853f) * (0.22f + 0.38f * age);
        localPos = float3(wheelLocal.x - dirSign * (0.72f + rearTravel), 0.22f + lift + 0.14f * swirl,
                          wheelLocal.y + outward + 0.25f * swirl);
        physicalRadius = lerp(style.RadiusStart, style.RadiusEnd * (1.0f + 0.4f * r4), pow(age, 0.62f)) * axleBoost;
        shapeOpacity = smoothstep(0.0f, 0.14f, age) * (1.0f - smoothstep(0.42f, 1.0f, age)) *
            lerp(0.65f, 1.4f, 0.5f * p2 + 0.5f * slip) * axleBoost;
    }

    // Advect older puffs with the ambient polar blizzard wind so the wake shears naturally downwind.
    const float3 world = TruckWorldPosition(localPos) + wind * (age * age * style.Drift);
    const float4 stable = mul(camera.ViewProjectionUnJit, float4(world, 1.0f));
    const float viewDepth = stable.w;
    const float distance = length(world - eye);
    if (viewDepth <= 0.45f || distance > 85.0f || any(abs(stable.xy) > stable.w * 1.35f))
    {
        return output;
    }

    // Keep spray out of the open cabin interior window box.
    const float3 cabCheck = TruckLocalPosition(world);
    if (cabCheck.x >= 1.45f && cabCheck.x <= 4.75f && cabCheck.y >= 2.15f && cabCheck.y <= 3.95f && abs(cabCheck.z) <= 1.65f)
    {
        return output;
    }

    const float2 size = push.ColorAndDepthExtent.xy;
    const float displayScale = size.y / 1080.0f;
    const float projectedRadius = physicalRadius * abs(camera.Projection[1][1]) * (size.y * 0.5f) / viewDepth;
    const float radius = clod ? clamp(projectedRadius, 1.1f * displayScale, 40.0f * displayScale)
                              : clamp(projectedRadius, 2.0f * displayScale, 150.0f * displayScale);

    const float phase = r2 * 6.2831853f + age * 2.4f * (r0 < 0.5f ? -1.0f : 1.0f);
    const float2 axis = float2(cos(phase), sin(phase));
    const float2 sideAxis = float2(-axis.y, axis.x);
    const float2 local = corners[vertex] * (radius * 1.15f);
    const float4 clip = push.Weather.z > 0.0f ? stable : mul(camera.ViewProjection, float4(world, 1.0f));
    const float2 ndc = clip.xy / clip.w + (local.x * axis + local.y * sideAxis) * 2.0f / size;
    output.Position = float4(ndc, saturate(clip.z / clip.w), 1.0f);
    output.Local = local;
    output.Shape = float4(radius, 0.0f, phase, clod ? 3.0f : 2.0f);
    output.ViewDepth = viewDepth;

    float3 radiance = max(camera.SkyColor.rgb, float3(0.32f, 0.37f, 0.48f)) *
        (camera.SkyIntensity * lerp(0.82f, 1.25f, p1));
    // Thin puffs scatter the lamps forward; solid lumps only catch them on their face.
    const float scatter = clod ? 0.45f : 1.0f;
    // Overlapping snow wisps from all eight wheels see mostly shaded ground.
    if (look == sprayPowder || look == sprayDeepSnow || look == sprayRoadMist)
        radiance *= clod ? 0.62f : 0.38f;
    const float headScatter = Headlight(cabCheck) +
        smoothstep(2.0f, 5.2f, cabCheck.x) * (1.0f - smoothstep(1.8f, 4.2f, length(cabCheck.yz))) * 0.28f;
    radiance += float3(1.0f, 0.93f, 0.80f) * (headScatter * 165.0f * scatter);
    const float tailScatter = Taillight(cabCheck);
    radiance += float3(1.0f, 0.13f, 0.05f) * (tailScatter * (36.0f + 48.0f * brake) * scatter);
    radiance *= style.Albedo * style.Glint;

    if (camera.AtmosphereParams != 0)
    {
        const FAtmosphereParams atmosphere = ((FAtmosphereParams*)camera.AtmosphereParams)[0];
        if ((atmosphere.Flags & ATMOSPHERE_FLAG_HEIGHT_FOG) != 0)
        {
            const float transmittance = HeightFogTransmittance(atmosphere, eye, (world - eye) / max(distance, 1.0e-4f), distance, false);
            radiance = lerp(atmosphere.FogInscatteringColor, radiance, transmittance);
        }
    }

    const float distFade = smoothstep(0.55f, 2.2f, viewDepth) * (1.0f - smoothstep(55.0f, 85.0f, distance));
    float opacity = shapeOpacity * distFade;
    if (clod)
    {
        // Crystals twinkle as they tumble; lumps stay solid.
        const float twinkle = look == sprayFrost ? 0.45f + 0.55f * abs(sin(push.Time * 23.0f + r3 * 40.0f)) : 1.0f;
        opacity *= (look == sprayFrost ? style.Opacity : 0.92f) * twinkle * sqrt(intensity);
    }
    else
    {
        opacity *= style.Opacity * pow(intensity, 0.7f);
    }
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
    // Concentrate the same instance budget in the first 20 m for close blizzard shots.
    const float cellSize = lerp(near ? 0.82f : (far ? 3.0f : 1.7f),
                                near ? 0.63f : (far ? 1.94f : 1.12f), push.Weather.w);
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
    // Fade before the edge of each smaller grid, even on the upwind side.
    const float layerDistance = distance * lerp(1.0f, 1.65f, push.Weather.w);
    const float foregroundFade = smoothstep(2.8f, 4.3f, layerDistance);
    const float middleFade = smoothstep(10.0f, 15.0f, layerDistance);
    const float layer = near ? 1.0f - foregroundFade :
        (far ? middleFade * (1.0f - smoothstep(26.0f, 35.0f, layerDistance)) : foregroundFade * (1.0f - middleFade));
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
    const float physicalRadius = (near ? lerp(0.006f, 0.028f, flutter * flutter) : lerp(0.010f, 0.026f, flutter))
                               * lerp(1.0f, 1.58f, push.Weather.w);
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
