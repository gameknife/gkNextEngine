implementing PathTracing;

bool HasMountainSnow(Material material)
{
    // Matches Assets::Material::mountainSnowProfile, outside the [0, 1] sheen range.
    return material.MaterialModel == MaterialMixture && (material.Reserved3 == -1.0f || material.Reserved3 == -0.75f);
}

struct FMountainSnowSample
{
    float3 Albedo;
    float3 Normal;
    float Roughness;
};

float MountainSnowHash(int2 cell)
{
    uint h = uint(cell.x) * 0x8da6b343u ^ uint(cell.y) * 0xd8163841u;
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    return float(h >> 8u) * (2.0f / 16777216.0f) - 1.0f;
}

// Value and analytic spatial derivative of a continuous value-noise field.
float3 MountainSnowNoise(float2 p)
{
    const int2 i = int2(floor(p));
    const float2 f = frac(p);
    const float2 u = f * f * (3.0f - 2.0f * f);
    const float2 du = 6.0f * f * (1.0f - f);
    const float a = MountainSnowHash(i);
    const float b = MountainSnowHash(i + int2(1, 0));
    const float c = MountainSnowHash(i + int2(0, 1));
    const float d = MountainSnowHash(i + int2(1, 1));
    const float lo = lerp(a, b, u.x);
    const float hi = lerp(c, d, u.x);
    return float3(lerp(lo, hi, u.y), du.x * lerp(b - a, d - c, u.y), du.y * (hi - lo));
}

// Rotating each octave breaks the value-noise lattice. Return the value and
// its world-space gradient so colour and shallow relief use the same features.
float4 MountainSnowFractal(float3 position, float3 axisU, float3 axisV, float2 offset, float pixelSpan)
{
    const float frequency = 2.07f;
    const float2x2 rotation = float2x2(0.80f, -0.60f, 0.60f, 0.80f);
    float2 uv = float2(dot(position, axisU), dot(position, axisV)) + offset;
    float2 basis = float2(1.0f, 0.0f);
    float weight = 0.55f;
    float3 sum = float3(0.0f);
    for (int octave = 0; octave < 5 && pixelSpan < 0.87f; ++octave)
    {
        const float3 sample = MountainSnowNoise(uv);
        const float2 gradient = float2(dot(sample.yz, basis), dot(sample.yz, float2(-basis.y, basis.x)));
        sum += weight * (1.0f - smoothstep(0.27f, 0.87f, pixelSpan)) * float3(sample.x, gradient);
        uv = frequency * mul(rotation, uv) + float2(14.7f, 29.1f);
        basis = frequency * mul(rotation, basis);
        weight *= 0.51f;
        pixelSpan *= frequency;
    }
    return float4(sum.x, sum.y * axisU + sum.z * axisV);
}

// Project the camera pixel onto the local terrain plane. Each texture keeps
// the octaves its projection can resolve, including at oblique shot angles.
float MountainSnowPixelSpan(float3 axisU, float3 axisV, float3 ray, float3 planeShear, float pixelWidth)
{
    const float3 pixelU = axisU * pixelWidth - planeShear * dot(axisU, ray);
    const float3 pixelV = axisV * pixelWidth - planeShear * dot(axisV, ray);
    return max(length(pixelU), length(pixelV));
}

// A narrow ridge around the noise zero contour, widened and diminished when
// the fissure is smaller than a pixel. The gradient gives each side a slope.
float4 MountainSnowFissure(float3 position, float3 axisU, float3 axisV, float2 offset, float pixelSpan)
{
    if (pixelSpan >= 0.70f)
    {
        return float4(0.0f);
    }
    const float2 uv = float2(dot(position, axisU), dot(position, axisV)) + offset;
    const float3 sample = MountainSnowNoise(uv);
    const float halfWidth = 0.082f;
    const float filter = clamp(0.55f * pixelSpan * length(sample.yz), 0.024f, 0.27f);
    const float inner = max(halfWidth - filter, 0.0f);
    const float outer = halfWidth + filter;
    const float t = saturate((abs(sample.x) - inner) / (outer - inner));
    const float attenuation = min(1.0f, halfWidth / filter) * (1.0f - smoothstep(0.32f, 0.70f, pixelSpan));
    const float3 slope = sample.y * axisU + sample.z * axisV;
    const float derivative = -sign(sample.x) * 6.0f * t * (1.0f - t) / (outer - inner);
    return float4(1.0f - t * t * (3.0f - 2.0f * t), derivative * slope) * attenuation;
}

// Sparse, angular scree fragments in jittered cells. Their support is smaller
// than a cell so by the time the sample crosses a cell edge the mask is zero.
float MountainSnowScree(float2 uv, float pixelSpan)
{
    if (pixelSpan >= 0.32f)
    {
        return 0.0f;
    }
    const int2 cell = int2(floor(uv));
    const float occupancy = smoothstep(-0.25f, 0.18f, MountainSnowHash(cell + int2(41, 79)));
    const float radiusNoise = MountainSnowHash(cell + int2(29, 43));
    const float radius = lerp(0.07f, 0.22f, radiusNoise * 0.5f + 0.5f);
    const float2 jitter = 0.076f * float2(MountainSnowHash(cell), MountainSnowHash(cell + int2(91, 23)));
    const float2 point = frac(uv) - 0.5f - jitter;
    const float skew = 0.65f * MountainSnowHash(cell + int2(53, 73));
    const float2 q = abs(float2(point.x + skew * point.y, point.y));
    const float distance = max(q.y, 0.86f * q.x + 0.42f * q.y);
    const float filter = min(0.48f * pixelSpan + 0.010f, 0.062f);
    return occupancy * (1.0f - smoothstep(max(radius - filter, 0.0f), radius + filter, distance)) *
           (1.0f - smoothstep(0.11f, 0.32f, pixelSpan));
}

FMountainSnowSample SampleMountainSnow(Vertex vertex, float3 rayDirection)
{
    const float3 p = vertex.Position;
    const float3 n = vertex.Normal;
    const float3 wind = float3(0.958f, 0.0f, 0.285f);
    const float normalDotRay = dot(n, rayDirection);
    const float facing = abs(normalDotRay);
    let camera = Bindless.GetGpuscene().Camera;
    const float3 eye = mul(camera[0].ModelViewInverse, float4(0, 0, 0, 1)).xyz;
    const float pixelsPerRadian = 0.5f * camera[0].ViewportRect.w * abs(camera[0].ProjectionUnJit[1][1]);
    const float pixelWidth = length(p - eye) / max(pixelsPerRadian, 1.0f);
    const float footprint = pixelWidth / max(facing, 0.20f);
    const float3 planeShear = n * (normalDotRay <= 0.0f ? -footprint : footprint);

    // Broad snowfields with narrower tongues running down the faces. World-space
    // coordinates keep both fields continuous across biome and terrain tile edges.
    const float2 warp = float2(MountainSnowNoise(p.xz / 84.0f).x,
                              MountainSnowNoise((p.xz + 158.0f) / 59.0f).x);
    const float broad = MountainSnowNoise((p.xz + warp * 27.0f) / 64.0f).x *
                        (1.0f - smoothstep(18.0f, 64.0f, footprint));
    const float2 runnel = float2(p.x + 0.29f * p.z + 0.19f * p.y, p.y + 0.41f * p.z);
    const float gullyNoise = MountainSnowNoise(runnel / float2(17.0f, 68.0f) + warp * 0.75f).x;
    const float gullies = gullyNoise * (1.0f - smoothstep(5.0f, 17.0f, footprint));
    const float3 edgeU = float3(1.0f, 0.41f, 0.0f) / 5.5f;
    const float3 edgeV = float3(0.0f, -0.26f, 1.0f) / 5.5f;
    const float edgeSpan = MountainSnowPixelSpan(edgeU, edgeV, rayDirection, planeShear, pixelWidth);
    const float edges = MountainSnowFractal(p, edgeU, edgeV, warp, edgeSpan).x;

    // Broken bedding gives the snow smaller ledges to collect on and varies
    // the shape of the exposed rock between the larger snow tongues.
    const float3 bedU = float3(0.74f, 0.0f, -0.67f) / 6.8f;
    const float3 bedV = float3(0.24f, 1.0f, 0.19f) / 2.0f;
    const float bedSpan = MountainSnowPixelSpan(bedU, bedV, rayDirection, planeShear, pixelWidth);
    const float4 bed = MountainSnowFractal(p, bedU, bedV, 1.5f * warp, bedSpan);
    const float3 breakU = float3(0.68f, 0.32f, 0.74f) / 4.6f;
    const float3 breakV = float3(-0.29f, 0.90f, 0.36f) / 3.8f;
    const float breakSpan = MountainSnowPixelSpan(breakU, breakV, rayDirection, planeShear, pixelWidth);
    const float4 breaks = MountainSnowFractal(p, breakU, breakV, warp, breakSpan);
    const float3 grainU = float3(1.0f, 0.31f, 0.0f) / 2.7f;
    const float3 grainV = float3(0.0f, -0.27f, 1.0f) / 2.2f;
    const float grainSpan = MountainSnowPixelSpan(grainU, grainV, rayDirection, planeShear, pixelWidth);
    const float4 grain = MountainSnowFractal(p, grainU, grainV, 2.0f * warp + 31.0f, grainSpan);
    const float slope = max(n.y, 0.0f);
    const float exposed = 1.0f - smoothstep(0.78f, 0.99f, slope);
    const float ledges = smoothstep(0.06f, 0.40f, 0.50f * bed.x + 0.30f * breaks.x + 0.20f * grain.x);
    const float thinSnow = 0.29f * broad + 0.24f * gullies + 0.19f * edges + 0.10f * breaks.x + 0.055f * grain.x;
    const float coverage = slope - 0.74f + thinSnow * lerp(0.45f, 1.0f, exposed) + 0.07f * dot(n, wind) +
                           0.07f * smoothstep(650.0f, 960.0f, p.y);
    const float softEdge = 0.025f + 0.10f * smoothstep(0.8f, 20.0f, footprint);

    // Gapped bedding fractures and shorter cross fractures. Domain warp bends
    // the lines and the rock fields interrupt them before they join into a grid.
    const float3 seamU = float3(0.74f, 0.0f, -0.67f) / 15.0f;
    const float3 seamV = float3(0.27f, 1.0f, 0.18f) / 6.3f;
    const float seamSpan = MountainSnowPixelSpan(seamU, seamV, rayDirection, planeShear, pixelWidth);
    const float3 jointU = breakU * 0.61f;
    const float3 jointV = breakV * 0.85f;
    const float jointSpan = MountainSnowPixelSpan(jointU, jointV, rayDirection, planeShear, pixelWidth);
    const float seamMask = smoothstep(-0.26f, 0.22f, breaks.x + 0.52f * grain.x);
    const float jointMask = smoothstep(-0.09f, 0.29f, 0.55f * edges - grain.x);
    const float4 seams = seamMask * MountainSnowFissure(p, seamU, seamV, 1.7f * warp + 83.0f, seamSpan);
    const float4 joints = 0.72f * jointMask * MountainSnowFissure(p, jointU, jointV, 1.9f * warp - 48.0f, jointSpan);
    const float4 fractures = float4(seams.x + joints.x * (1.0f - seams.x),
        seams.yzw * (1.0f - joints.x) + joints.yzw * (1.0f - seams.x));

    const float transition = smoothstep(0.015f, 0.078f, coverage) * (1.0f - smoothstep(0.18f, 0.32f, coverage));
    const float clusters = smoothstep(0.055f, 0.29f,
        0.70f * breaks.x + 0.65f * edges + 0.14f * gullies + 0.09f * exposed);
    const float2 screeUv = float2(dot(p, edgeU), dot(p, edgeV)) + 1.26f * warp + 19.2f +
                          float2(0.48f * gullyNoise, 0.36f * warp.x);
    const float scree = transition * clusters * MountainSnowScree(screeUv, edgeSpan);
    const float frost = smoothstep(0.10f, 0.42f, 0.72f * grain.x + 0.28f * breaks.x);
    const float dust = 0.49f * ledges * smoothstep(-0.30f, -0.03f, coverage) +
                       (0.25f * frost + 0.12f * fractures.x) * smoothstep(-0.45f, -0.06f, coverage);
    const float snow = max(dust, smoothstep(-softEdge, softEdge, coverage)) * (1.0f - 0.82f * scree);

    const float fissures = smoothstep(0.12f, 0.35f, -grain.x);
    const float rockShade = saturate(0.46f + 0.22f * bed.x + 0.40f * breaks.x + 0.16f * edges +
                                     0.48f * grain.x - 0.19f * fissures);
    const float3 rock = lerp(float3(0.085f, 0.099f, 0.108f), float3(0.24f, 0.258f, 0.270f), rockShade) *
                        (1.0f - 0.43f * fractures.x);

    // Broad drifts and subdued wind ripples in the snow crust.
    const float3 rippleU = wind / 1.5f;
    const float3 rippleV = float3(-wind.z, 0.18f, wind.x) / 0.74f;
    const float rippleSpan = MountainSnowPixelSpan(rippleU, rippleV, rayDirection, planeShear, pixelWidth);
    const float4 ripples = MountainSnowFractal(p, rippleU, rippleV, warp, rippleSpan);
    const float drift = 0.48f + 0.19f * broad + 0.13f * gullies + 0.10f * edges +
                        0.12f * ripples.x + 0.10f * grain.x;
    const float3 powder = lerp(float3(0.45f, 0.51f, 0.57f), float3(0.73f, 0.76f, 0.78f), drift) *
                          (1.0f - 0.15f * transition * fractures.x);

    const float3 rockGradient = 0.19f * bed.yzw + 0.24f * breaks.yzw + 0.092f * grain.yzw - 0.082f * fractures.yzw;
    const float3 snowGradient = 0.008f * ripples.yzw + 0.021f * grain.yzw - 0.027f * transition * fractures.yzw;
    const float3 gradient = lerp(rockGradient, snowGradient, snow);
    FMountainSnowSample surface;
    surface.Albedo = lerp(rock, powder, snow);
    surface.Normal = normalize(n - (gradient - dot(gradient, n) * n) * smoothstep(0.2f, 0.6f, facing));
    surface.Roughness = lerp(0.91f + 0.033f * grain.x, 0.76f + 0.040f * ripples.x, snow);
    return surface;
}
