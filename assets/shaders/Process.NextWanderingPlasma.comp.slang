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
    float Pad0;
    float Pad1;
    float Pad2;
    float4 AxisAurora;   // Polar: xyz pole axis (centre -> pole), w aurora strength
    float4 IgniteWave;   // Polar: xyz ignition wave origin (centre -> origin), w wave start time
    float4 PolarParams;  // Polar: surface glow, longest jet (m), night city lights, wave seconds per quarter turn
};

[[vk::push_constant]] ConstantBuffer<PlasmaPushConstants> push;

static const uint ignitionField = 1u;
static const uint polarField = 3u;
static const uint pilotCount = 22u;
static const uint orbitalCount = 300u;
// Polar array: clusters of two jets on concentric rings around the pole (colatitude in degrees).
static const uint polarRingCount = 9u;
static const float polarRingColat[9] = { 4.5f, 9.5f, 15.5f, 22.0f, 29.5f, 38.0f, 47.5f, 58.5f, 71.0f };
static const uint polarRingClusters[9] = { 24u, 52u, 84u, 120u, 158u, 196u, 236u, 272u, 300u };
static const uint polarClusterCount = 1450u;
static const uint polarBeamCount = polarClusterCount * 2u;
static const uint maxTilePlumes = 1024u;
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
groupshared uint tilePlumes[maxTilePlumes];

float RandomPlume(uint index, float channel)
{
    return CloudHash(float3(float(index) + 7.0f, channel + 22.0f, float(index % 17u) + channel));
}

struct PolarFrame
{
    float3 Axis;
    float3 U;
    float3 V;
};

PolarFrame MakePolarFrame()
{
    PolarFrame frame;
    frame.Axis = normalize(push.AxisAurora.xyz);
    const float3 helper = abs(frame.Axis.y) < 0.9f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
    frame.U = normalize(cross(frame.Axis, helper));
    frame.V = cross(frame.Axis, frame.U);
    return frame;
}

float3 PolarDirection(PolarFrame frame, float colatitude, float azimuth)
{
    return frame.Axis * cos(colatitude) + (frame.U * cos(azimuth) + frame.V * sin(azimuth)) * sin(colatitude);
}

// Seconds after the wave start at which the ground at `normal` ignites.
float PolarIgnitionDelay(float3 normal)
{
    const float angle = acos(clamp(dot(normal, normalize(push.IgniteWave.xyz)), -1.0f, 1.0f));
    return angle / 1.5707963f * push.PolarParams.w;
}

PlasmaPlume MakePolarPlume(uint index)
{
    PlasmaPlume plume;
    const uint cluster = index / 2u;
    const uint member = index % 2u;
    plume.Phase = RandomPlume(cluster, 1.0f);
    const float radius = push.OriginRadius.w;
    const float worldScale = radius / 6371.0f;

    // First 8 clusters are hero near-field twin-jet batteries placed right around the ignition wave
    // origin so 67.3-68.6 s opens with dramatic close-up cyan plasma columns streaking across the clouds.
    if (cluster < 8u)
    {
        const float3 igniteAxis = normalize(push.IgniteWave.xyz);
        const float3 helper = abs(igniteAxis.y) < 0.9f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
        const float3 iu = normalize(cross(igniteAxis, helper));
        const float3 iv = cross(igniteAxis, iu);
        const float2 offsetsDeg[8] = {
            float2( 0.0f,  0.0f),
            float2( 1.6f,  1.2f),
            float2(-1.1f,  1.4f),
            float2(-2.6f, -0.8f),
            float2(-3.2f,  1.0f),
            float2(-3.8f, -1.8f),
            float2(-4.4f,  0.2f),
            float2(-2.0f, -2.2f),
        };
        const float2 off = radians(offsetsDeg[cluster]);
        const float pairStep = (float(member) - 0.5f) * radians(0.32f);
        const float3 normal = normalize(igniteAxis + iu * (off.x + pairStep) + iv * off.y);
        plume.Axis = normal;
        plume.Base = push.OriginRadius.xyz + normal * (radius + 1.0f * worldScale);
        const float appear = push.IgniteWave.w + float(cluster) * 0.14f;
        const float age = push.Time - appear;
        const float visible = smoothstep(0.0f, 0.25f, age);
        const float grow = smoothstep(0.0f, 0.85f, age);
        const float flash = visible * exp(-max(age, 0.0f) * 1.6f);
        plume.Height = push.PolarParams.y * lerp(0.55f, 0.95f, RandomPlume(cluster, 4.0f)) * lerp(0.18f, 1.0f, grow);
        plume.Radius = lerp(14.0f, 22.0f, plume.Phase) * worldScale;
        plume.Power = visible * (240.0f + 420.0f * flash);
        return plume;
    }

    uint ring = 0u;
    uint start = 8u;
    [loop]
    for (; ring < polarRingCount - 1u; ++ring)
    {
        if (cluster < start + polarRingClusters[ring])
        {
            break;
        }
        start += polarRingClusters[ring];
    }
    const float slots = float(polarRingClusters[ring]);
    const float slot = float(cluster - start);
    const float colatitude = radians(polarRingColat[ring] + (RandomPlume(cluster, 11.0f) - 0.5f) * 1.1f);
    float azimuth = (slot + 0.5f + (RandomPlume(cluster, 12.0f) - 0.5f) * 0.55f) * 6.2831853f / slots +
        float(ring) * 0.37f;
    // The two jets of a cluster stand side by side along the ring, ~0.28 deg apart.
    azimuth += (float(member) - 0.5f) * radians(0.28f) / max(sin(colatitude), 0.05f);

    const PolarFrame frame = MakePolarFrame();
    const float3 normal = PolarDirection(frame, colatitude, azimuth);
    plume.Axis = normal;
    plume.Base = push.OriginRadius.xyz + normal * (radius + 1.0f * worldScale);

    const float appear = push.IgniteWave.w + PolarIgnitionDelay(normal) + RandomPlume(cluster, 13.0f) * 0.32f;
    const float age = push.Time - appear;
    const float visible = smoothstep(0.0f, 0.35f, age);
    const float grow = smoothstep(0.0f, 1.4f, age);
    const float flash = visible * exp(-max(age, 0.0f) * 2.2f);
    // Longer, softer streaming plumes further out and in directional gusts for the dramatic feathered corona.
    const float gust = 0.68f + 0.55f * pow(0.5f + 0.5f * cos(azimuth - 0.45f), 2.0f);
    plume.Height = push.PolarParams.y * lerp(0.45f, 1.15f, RandomPlume(cluster, 14.0f)) * gust * lerp(0.10f, 1.0f, grow);
    plume.Radius = lerp(7.0f, 13.5f, plume.Phase) * worldScale;
    plume.Power = visible * (155.0f + 290.0f * flash) * lerp(0.72f, 1.10f, RandomPlume(index, 15.0f));
    return plume;
}

PlasmaPlume MakePlume(uint index)
{
    if (push.Field == polarField)
    {
        return MakePolarPlume(index);
    }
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
    const bool polar = push.Field == polarField;
    // Polar plumes need wider soft feathered halos and slightly less needle-sharp core at orbital range.
    const float coreWidth = haloWidth * (warm ? 0.40f : (polar ? 0.14f : 0.19f));
    const float pixelRadius = beamDistance * footprint * 0.60f;
    const float filteredWidth = sqrt(coreWidth * coreWidth + pixelRadius * pixelRadius);
    const float core = exp(-radialSquared / (filteredWidth * filteredWidth)) * (coreWidth / filteredWidth);
    const float halo = (exp(-haloDistanceSquared) - exp(-haloSupport * haloSupport)) *
        ((polar ? 0.24f : 0.14f) + 0.24f * baseGlow);
    const float tip = 1.0f - smoothstep(warm ? 0.62f : (polar ? 0.28f : 0.48f), 1.0f, u);
    const float baseFade = smoothstep(0.0f, min(15.0f, plume.Height * 0.22f), height);
    const float turbulence = sin(height * 0.045f - push.Time * 34.0f + plume.Phase * 21.0f) *
        cos(height * 0.012f - push.Time * 13.0f + plume.Phase * 7.0f);
    const float pulse = (warm ? 0.86f : 0.96f) + turbulence * (warm ? 0.14f : 0.04f);
    const float pathWidth = haloWidth / sqrt(max(acrossSpeedSquared, 0.005f));
    const float path = saturate((min(end, beamDistance + pathWidth) - max(start, beamDistance - pathWidth)) /
                                max(pathWidth * 1.5f, 1.0e-4f));
    const float3 coreColor = warm ? lerp(float3(1.0f, 0.66f, 0.27f), float3(1.0f, 0.91f, 0.83f),
        smoothstep(12.0f, 280.0f, height)) : (polar ? float3(0.55f, 0.88f, 1.0f) : float3(0.40f, 0.68f, 1.0f));
    const float3 haloColor = warm ? lerp(float3(1.0f, 0.23f, 0.042f), float3(0.66f, 0.42f, 1.0f),
        smoothstep(60.0f, 570.0f, height)) : (polar ? float3(0.10f, 0.56f, 0.95f) : float3(0.10f, 0.35f, 1.0f));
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

float Square(float x)
{
    return x * x;
}

// The engine network seen on the surface: bright ring bands of densely packed engines, radial
// spokes between them and a sparkle of individual nozzles, lit by the ignition wave. Before the
// wave, a few warm city lights on the night side.
float3 PolarSurfaceRadiance(float3 position, float distance, float footprint)
{
    const float3 centre = push.OriginRadius.xyz;
    const float radius = push.OriginRadius.w;
    const float3 offset = position - centre;
    const float r = length(offset);
    if (r > radius * 1.03f || r < radius * 0.9f)
    {
        return float3(0.0f);
    }
    const float worldScale = radius / 6371.0f;
    const float3 normal = offset / r;
    const PolarFrame frame = MakePolarFrame();
    const float colatitude = acos(clamp(dot(normal, frame.Axis), -1.0f, 1.0f));
    const float azimuth = atan2(dot(normal, frame.V), dot(normal, frame.U));
    const float pixel = max(distance * footprint, 1.0e-3f);

    float3 radiance = float3(0.0f);
    const float age = push.Time - push.IgniteWave.w - PolarIgnitionDelay(normal);
    const float active = smoothstep(-0.2f, 0.9f, age);
    if (active > 0.0f && push.PolarParams.x > 0.0f)
    {
        // High-contrast concentric megastructure rings with segmented dark gaps and bright core rings
        // (matching reference 70-78 s where 5 distinct structured bands read clearly on the globe).
        const float majorRings[5] = { 9.0f, 21.0f, 34.5f, 49.0f, 66.0f };
        const float ringWidths[5] = { 130.0f, 150.0f, 170.0f, 190.0f, 220.0f };
        float bands = 0.0f;
        [unroll]
        for (uint k = 0u; k < 5u; ++k)
        {
            const float across = (colatitude - radians(majorRings[k])) * radius;
            const float width = ringWidths[k] * worldScale;
            const float segAngle = azimuth * float(12u + k * 6u) + float(k) * 1.7f;
            const float segment = 0.55f + 0.45f * smoothstep(-0.35f, 0.25f, sin(segAngle) * cos(segAngle * 0.5f + 0.9f));
            bands += exp(-Square(across) / (width * width + pixel * pixel)) * segment;
        }
        // Dark concentric moats between major rings so the rings read with strong mechanical contrast.
        const float moat1 = 1.0f - 0.82f * exp(-Square((colatitude - radians(15.0f)) / radians(2.6f)));
        const float moat2 = 1.0f - 0.78f * exp(-Square((colatitude - radians(28.0f)) / radians(3.0f)));
        const float moat3 = 1.0f - 0.74f * exp(-Square((colatitude - radians(42.0f)) / radians(3.2f)));
        const float moat4 = 1.0f - 0.70f * exp(-Square((colatitude - radians(57.5f)) / radians(3.4f)));
        const float contrast = moat1 * moat2 * moat3 * moat4;

        // 36 structural spokes radiating from the pole.
        const float spokeCell = azimuth / 6.2831853f * 36.0f;
        const float spokeAcross = (frac(spokeCell) - 0.5f) / 36.0f * 6.2831853f * sin(colatitude) * radius;
        const float spokeWidth = 22.0f * worldScale;
        const float filteredSpoke = sqrt(spokeWidth * spokeWidth + pixel * pixel);
        const float spokes = exp(-Square(spokeAcross / filteredSpoke)) * (spokeWidth / filteredSpoke) *
            smoothstep(radians(3.0f), radians(9.0f), colatitude);
        // Individual nozzles: crisp bright cyan-white dots concentrated along the rings.
        const float cellSize = radians(0.36f);
        const float2 cellCoord = float2(colatitude / cellSize, azimuth * sin(colatitude) / cellSize);
        const float2 cell = floor(cellCoord);
        const float occupied = step(0.42f, CloudHash(float3(cell, 3.7f)));
        const float2 jitter = float2(CloudHash(float3(cell, 5.1f)), CloudHash(float3(cell, 8.3f))) * 0.6f + 0.2f;
        const float dotDistance = length(cellCoord - cell - jitter) * cellSize * radius;
        const float dotRadius = 7.5f * worldScale;
        const float filteredDot = sqrt(dotRadius * dotRadius + pixel * pixel);
        const float sparkle = occupied * exp(-Square(dotDistance / filteredDot)) *
            Square(dotRadius / filteredDot) * lerp(0.5f, 1.8f, CloudHash(float3(cell, 9.9f)));
        const float flash = exp(-max(age, 0.0f) * 1.8f);
        const float glow = (0.04f + bands * (0.62f + 2.6f * sparkle) + spokes * 0.50f + sparkle * 0.9f) * contrast;
        radiance += float3(0.40f, 0.82f, 1.0f) * (glow * (1.0f + flash) * active * push.PolarParams.x);
    }
    if (push.PolarParams.z > 0.0f && active < 1.0f)
    {
        // Only a handful of sparse warm-red pre-ignition beacons on the dark cloud deck (ref 64-66.5 s).
        const float cellSize = radians(2.6f);
        const float2 cellCoord = float2(colatitude / cellSize, azimuth * sin(colatitude) / cellSize);
        const float2 cell = floor(cellCoord);
        const float lit = step(0.965f, CloudHash(float3(cell, 21.4f)));
        const float dotDistance = length(cellCoord - cell - 0.5f) * cellSize * radius;
        const float dotRadius = 5.5f * worldScale;
        const float filteredDot = sqrt(dotRadius * dotRadius + pixel * pixel);
        radiance += float3(1.0f, 0.38f, 0.14f) * (lit * exp(-Square(dotDistance / filteredDot)) *
            Square(dotRadius / filteredDot) * push.PolarParams.z * (1.0f - active));
    }
    return radiance;
}

// Aurora ribbons sprawling across the polar cloud deck (58.5-63.5 s): undulating sheets of pink-magenta
// with faint cyan-teal lower edges that weave across the whole foreground atmosphere, not just one limb ring.
float3 PolarAuroraRadiance(float3 origin, float3 ray, float surfaceDistance)
{
    const float strength = push.AxisAurora.w;
    if (strength <= 0.0f)
    {
        return float3(0.0f);
    }
    const float3 centre = push.OriginRadius.xyz;
    const float radius = push.OriginRadius.w;
    const float worldScale = radius / 6371.0f;
    const float bottom = radius * 1.007f;
    const float top = radius * 1.042f;
    const float3 relative = origin - centre;
    const float b = dot(relative, ray);
    const float c = dot(relative, relative) - top * top;
    const float discriminant = b * b - c;
    if (discriminant <= 0.0f)
    {
        return float3(0.0f);
    }
    const float root = sqrt(discriminant);
    const float start = max(0.0f, -b - root);
    const float end = min(surfaceDistance, -b + root);
    if (start >= end)
    {
        return float3(0.0f);
    }
    const PolarFrame frame = MakePolarFrame();
    const uint steps = 28u;
    const float stepSize = (end - start) / float(steps);
    const float jitter = CloudHash(float3(ray * 913.0f + push.Time));
    float3 radiance = float3(0.0f);
    [loop]
    for (uint i = 0u; i < steps; ++i)
    {
        const float3 p = relative + ray * (start + (float(i) + jitter) * stepSize);
        const float r = length(p);
        if (r < bottom || r > top)
        {
            continue;
        }
        const float3 normal = p / r;
        const float colatitude = acos(clamp(dot(normal, frame.Axis), -1.0f, 1.0f));
        if (colatitude > radians(44.0f))
        {
            continue;
        }
        const float azimuth = atan2(dot(normal, frame.V), dot(normal, frame.U));
        const float t = push.Time;

        // 6 broad, silky aurora ribbons spanning colatitudes 4..34 deg so they weave smoothly across
        // the foreground cloud sea without vertical picket-fence striping (ref 59.5-63 s).
        float sheet = 0.0f;
        const float baseLats[6] = { 5.0f, 10.0f, 15.5f, 21.0f, 27.0f, 33.0f };
        [unroll]
        for (uint k = 0u; k < 6u; ++k)
        {
            const float fk = float(k);
            const float wave = radians(baseLats[k]) +
                radians(3.4f) * sin(2.0f * azimuth + fk * 1.4f + 0.5f) +
                radians(1.9f) * sin(5.0f * azimuth - t * 0.14f + fk * 2.1f) +
                radians(0.85f) * sin(9.0f * azimuth + t * 0.24f - fk);
            const float across = (colatitude - wave) * radius;
            const float width = (52.0f + fk * 12.0f) * worldScale;
            const float patch = 0.35f + 0.65f * sin(azimuth * (2.0f + fk * 0.7f) + fk * 2.0f + t * 0.08f);
            sheet += exp(-Square(across / width)) * saturate(patch);
        }
        const float rays = 0.76f + 0.24f * sin(azimuth * 34.0f + 2.5f * sin(azimuth * 11.0f + t * 0.35f));
        const float z = (r - bottom) / (top - bottom);
        const float profile = smoothstep(0.0f, 0.12f, z) * exp(-z * 2.6f);
        // Subtle cyan-teal lower rim blending smoothly into silky pink-magenta curtains.
        const float3 lowCol = float3(0.42f, 0.90f, 0.86f);
        const float3 midCol = float3(1.00f, 0.46f, 0.74f);
        const float3 hiCol = float3(0.84f, 0.16f, 0.52f);
        const float3 colour = lerp(lerp(lowCol, midCol, smoothstep(0.02f, 0.25f, z)), hiCol, saturate((z - 0.25f) * 1.5f));
        radiance += colour * (sheet * rays * profile);
    }
    return radiance * (strength * stepSize / (worldScale * 3.2f));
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

    const bool polar = push.Field == polarField;
    const uint count = push.Field == ignitionField ? pilotCount : (polar ? polarBeamCount : orbitalCount);
    for (uint index = thread; index < count; index += 256u)
    {
        const float2 tileMin = float2(tile.xy * 16u) / float2(size) * 2.0f - 1.0f;
        const float2 tileMax = float2((tile.xy + 1u) * 16u) / float2(size) * 2.0f - 1.0f;
        if (OverlapsTile(MakePlume(index), camera, tileMin, tileMax))
        {
            uint slot;
            InterlockedAdd(tilePlumeCount, 1u, slot);
            if (slot < maxTilePlumes)
            {
                tilePlumes[slot] = index;
            }
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if ((tilePlumeCount == 0u && !polar) || any(pixel.xy >= size))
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
    const uint plumeCount = min(tilePlumeCount, maxTilePlumes);
    [loop]
    for (uint i = 0u; i < plumeCount; ++i)
    {
        const PlasmaPlume plume = MakePlume(tilePlumes[i]);
        float beamDistance;
        const float3 beam = PlumeRadiance(plume, origin, ray, surfaceDistance, footprint, beamDistance);
        if (max(beam.x, max(beam.y, beam.z)) > 0.03f)
        {
            // The polar array is seen from space: no fog or local cloud between the camera and it.
            emission += polar ? beam : beam * PlasmaTransmittance(camera, origin, ray, beamDistance);
        }
        if (push.Field != ignitionField)
        {
            float baseDistance;
            const float3 base = PlumeBaseRadiance(plume, origin, ray, surfaceDistance, baseDistance);
            if (base.z > 0.03f)
            {
                emission += polar ? base : base * PlasmaTransmittance(camera, origin, ray, baseDistance);
            }
        }
    }
    if (polar)
    {
        if (hasSurface)
        {
            emission += PolarSurfaceRadiance(origin + toSurface, surfaceDistance, footprint);
        }
        emission += PolarAuroraRadiance(origin, ray, surfaceDistance);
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
