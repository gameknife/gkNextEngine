#ifndef SW_MODERN_REFLECTION_SLANG
#define SW_MODERN_REFLECTION_SLANG

// Screen-space reflections for the SoftwareModern family, shared by Core.SwModernReflection (the
// half-resolution trace) and Core.SwModernReflectionResolve (the full-resolution resolve).
//
// Core Shading leaves the indirect specular in its own channel, RT_SINGLE_SPECULAR: what the probes
// (or the sky) say arrives along the mirror direction, already weighted by the lobe's directional
// albedo and its specular occlusion. Next to it, in RT_SPECULAR_ALBEDO (which SurfaceBuild does not
// write for this family), it leaves the weight itself and the perceptual roughness. These passes
// replace the probe answer with what the camera actually saw along a reflected ray wherever the ray
// finds it in the depth buffer, and leave the probe answer where the ray leaves the screen.
//
// One ray per 2x2 block per frame, from a pixel of the block that rotates every frame. The ray follows
// a GGX visible-normal sample, a new one each frame, so a glossy surface converges to its blurred
// reflection under temporal upscaling or progressive accumulation; below roughness 0.1 the lobe is
// narrow enough to trace the mirror direction. The resolve gives every pixel the rays of the four
// blocks around it that left a surface like its own. The radiance found at a hit is the lighting
// the hit pixel already holds this frame - direct, its own direct specular, and its indirect diffuse
// - but not its indirect specular, which the resolve is writing.
//
// A registered area or point light's emitter is a hit that returns nothing: its light already reaches
// the surface through the analytic direct terms, and the emissive pixels say so with a negative
// roughness. Unregistered emitters (a screen, a glowing sign) are reflected like any other surface.
//
// The trace result lives in RT_DISOCCLUSION_PING's top-left quarter: that image belongs to the
// tracing renderers' disocclusion filter, which never runs in this family. rgb is the radiance found,
// a the confidence of the hit; a negative a marks a block whose ray left a surface that has no
// reflection to trace, so the resolve leaves it out instead of counting it a miss.

static const float kMirrorRoughness = 0.1f;

float ReflectionHash(uint2 pixel, uint salt)
{
    uint h = pixel.x * 0x8da6b343u ^ pixel.y * 0xd8163841u ^ salt * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return float(h >> 8) * (1.0f / 16777216.0f);
}

// A GGX visible normal for view direction `wi` in the surface's tangent frame (Heitz 2018).
float3 SampleVisibleNormal(float alpha, float3 wi, float2 u)
{
    const float3 vh = normalize(float3(alpha * wi.x, alpha * wi.y, wi.z));
    const float lensq = vh.x * vh.x + vh.y * vh.y;
    const float3 t1 = lensq > 0.0f ? float3(-vh.y, vh.x, 0.0f) * rsqrt(lensq) : float3(1.0f, 0.0f, 0.0f);
    const float3 t2 = cross(vh, t1);
    const float r = sqrt(u.x);
    const float phi = 2.0f * 3.14159265f * u.y;
    const float p1 = r * cos(phi);
    const float s = 0.5f * (1.0f + vh.z);
    const float p2 = (1.0f - s) * sqrt(max(1.0f - p1 * p1, 0.0f)) + s * r * sin(phi);
    const float3 nh = p1 * t1 + p2 * t2 + sqrt(max(0.0f, 1.0f - p1 * p1 - p2 * p2)) * vh;
    return normalize(float3(alpha * nh.x, alpha * nh.y, max(0.0f, nh.z)));
}

float3 ReflectionDirection(float3 N, float3 V, float roughness, float2 u)
{
    const float3 R = reflect(-V, N);
    if (roughness < kMirrorRoughness)
    {
        return R;
    }
    const float3 up = abs(N.z) < 0.999f ? float3(0.0f, 0.0f, 1.0f) : float3(1.0f, 0.0f, 0.0f);
    const float3 T = normalize(cross(up, N));
    const float3 B = cross(N, T);
    const float3 localV = float3(dot(V, T), dot(V, B), dot(V, N));
    const float3 m = SampleVisibleNormal(roughness * roughness, localV, u);
    const float3 H = m.x * T + m.y * B + m.z * N;
    const float3 L = reflect(-V, H);
    return dot(L, N) > 0.0f ? L : R;
}

// Distance from the camera of the point at screen position `pixel` and NDC depth `depth`.
float ViewDistance(UniformBufferObject Camera, float2 pixel, uint2 size, float depth)
{
    const float2 ndc = (pixel / float2(size)) * 2.0f - 1.0f;
    const float4 view = mul(Camera.ProjectionInverse, float4(ndc, depth, 1.0f));
    return length(view.xyz / view.w);
}

// In sparse checkerboard lighting only one parity holds this frame's lighting.
int2 LitPixel(int2 pixel, uint2 size, bool sparse, uint totalFrames)
{
    if (!sparse || Scheduler.IsActiveParity(uint2(pixel), true, totalFrames))
    {
        return pixel;
    }
    const int x = pixel.x + 1 < int(size.x) ? pixel.x + 1 : pixel.x - 1;
    return int2(max(x, 0), pixel.y);
}

// Marches the reflected ray through the depth buffer. Returns the confidence of the hit (0 for a
// miss) and the pixel it landed on. Steps are uniform in screen space and jittered per pixel and
// frame; a step that crosses behind the depth buffer is refined by bisection.
//
// A crossing is a hit only if the surface found there can be one, and the march goes on past one
// that cannot:
// - it lies above the receiver's tangent plane. The whole ray does (it leaves the surface), so
//   nothing at or below that plane is reachable. This is exact, and it is what keeps a surface from
//   reflecting itself: a ray just above a receding plane is behind the depth the plane has at the
//   pixel centre, by more than its height above the plane, for many pixels after it leaves.
// - the ray is within `thickness` of it on both sides of the crossing: behind it after, in front
//   of the surface there before. Otherwise it passed behind a foreground object instead;
// - it faces the ray, or the ray went in through the back of what the camera sees there.
float MarchReflection(UniformBufferObject Camera, uint viewBase, uint2 size, float3 position,
                      float3 normal, float planeBias, float3 direction, float jitter,
                      uint maxSteps, out int2 hitPixel)
{
    hitPixel = int2(0);
    const float minClipW = 0.05f;
    const float maxDistance = 1000.0f;
    const float3 origin = position + normal * planeBias;
    const float4 clipStart = mul(Camera.ViewProjection, float4(origin, 1.0f));
    float4 clipEnd = mul(Camera.ViewProjection, float4(origin + direction * maxDistance, 1.0f));
    if (clipStart.w <= minClipW)
    {
        return 0.0f;
    }
    if (clipEnd.w < minClipW)
    {
        clipEnd = lerp(clipStart, clipEnd, (minClipW - clipStart.w) / (clipEnd.w - clipStart.w));
    }

    // The NDC position of a point on a line is linear in its screen position, depth included.
    const float3 ndcStart = clipStart.xyz / clipStart.w;
    const float3 ndcEnd = clipEnd.xyz / clipEnd.w;
    const float2 screenStart = (ndcStart.xy * 0.5f + 0.5f) * float2(size);
    const float2 screenDelta = (ndcEnd.xy * 0.5f + 0.5f) * float2(size) - screenStart;

    // Clip to the screen.
    float tEnd = 1.0f;
    [unroll]
    for (uint axis = 0u; axis < 2u; ++axis)
    {
        if (screenDelta[axis] > 1e-4f)
        {
            tEnd = min(tEnd, (float(size[axis]) - 0.5f - screenStart[axis]) / screenDelta[axis]);
        }
        else if (screenDelta[axis] < -1e-4f)
        {
            tEnd = min(tEnd, (0.5f - screenStart[axis]) / screenDelta[axis]);
        }
    }
    const float screenLength = length(screenDelta) * tEnd;
    if (tEnd <= 0.0f || screenLength < 2.0f)
    {
        return 0.0f;
    }
    const uint stepCount = clamp(uint(screenLength * 0.5f), 4u, max(maxSteps, 4u));

    // Which way NDC depth grows away from the camera: twice as far along the same view ray.
    const float4 viewOrigin = mul(Camera.ModelView, float4(origin, 1.0f));
    const float4 fartherClip = mul(Camera.Projection, float4(viewOrigin.xyz * 2.0f, 1.0f));
    const float awaySign = fartherClip.z / fartherClip.w > ndcStart.z ? 1.0f : -1.0f;

    float previousT = 0.0f;
    for (uint i = 0u; i < stepCount; ++i)
    {
        const float t = tEnd * (float(i) + jitter) / float(stepCount);
        const int2 samplePixel = int2(screenStart + screenDelta * t);
        const float sceneDepth = Surface.LoadDepth(viewBase, samplePixel);
        const float rayDepth = lerp(ndcStart.z, ndcEnd.z, t);
        const float lowT = previousT;
        previousT = t;
        if (!Surface.IsValid(sceneDepth) || (rayDepth - sceneDepth) * awaySign <= 0.0f)
        {
            continue;
        }
        const float3 scenePosition = Surface.ReconstructPosition(
            Camera.ProjectionInverse, Camera.ModelViewInverse, samplePixel, size, sceneDepth);
        if (dot(scenePosition - position, normal) <= planeBias)
        {
            continue;
        }

        // Behind the depth buffer: find where it crossed.
        float low = lowT;
        float high = t;
        [unroll]
        for (uint refine = 0u; refine < 5u; ++refine)
        {
            const float middle = 0.5f * (low + high);
            const float middleDepth = Surface.LoadDepth(viewBase, int2(screenStart + screenDelta * middle));
            const float middleRay = lerp(ndcStart.z, ndcEnd.z, middle);
            if (Surface.IsValid(middleDepth) && (middleRay - middleDepth) * awaySign > 0.0f)
            {
                high = middle;
            }
            else
            {
                low = middle;
            }
        }

        const float2 hitScreen = screenStart + screenDelta * high;
        const int2 candidate = int2(hitScreen);
        const Surface.FSurfaceGeometry hit = Surface.LoadGeometry(viewBase, candidate);
        if (!Surface.IsValid(hit.Depth) || dot(hit.Normal, hit.Normal) < 1e-8f)
        {
            continue;
        }
        const float3 hitPosition = Surface.ReconstructPosition(
            Camera.ProjectionInverse, Camera.ModelViewInverse, candidate, size, hit.Depth);
        if (dot(hitPosition - position, normal) <= planeBias)
        {
            continue;
        }
        // A crossing is a crossing on both sides: just before it the ray was in front of a surface
        // within the same thickness it may be behind one after. A ray that slips behind a nearer
        // object's silhouette - under a flag, past a chair back - was in front of whatever lies far
        // behind that object, and only the thickness on the near side made it a hit.
        const float surfaceDistance = ViewDistance(Camera, hitScreen, size, hit.Depth);
        const float rayDistance = ViewDistance(Camera, hitScreen, size, lerp(ndcStart.z, ndcEnd.z, high));
        const float thickness = max(0.05f, 0.02f * surfaceDistance);
        if (rayDistance - surfaceDistance >= thickness)
        {
            continue;
        }
        const float2 frontScreen = screenStart + screenDelta * low;
        const float frontDepth = Surface.LoadDepth(viewBase, int2(frontScreen));
        if (Surface.IsValid(frontDepth) &&
            ViewDistance(Camera, frontScreen, size, frontDepth) -
                    ViewDistance(Camera, frontScreen, size, lerp(ndcStart.z, ndcEnd.z, low)) >= thickness)
        {
            continue;
        }
        const float3 eye = mul(Camera.ModelViewInverse, float4(0, 0, 0, 1)).xyz;
        float3 hitNormal = normalize(hit.Normal);
        if (dot(hitNormal, eye - hitPosition) < 0.0f)
        {
            hitNormal = -hitNormal;
        }
        if (dot(hitNormal, direction) >= 0.0f)
        {
            continue;
        }

        hitPixel = candidate;
        // Fade a hit near the frame border: it is about to scroll out of the depth buffer.
        const float2 uv = (hitScreen + 0.5f) / float2(size);
        const float2 border = min(uv, 1.0f - uv);
        return saturate(min(border.x, border.y) / 0.06f);
    }
    return 0.0f;
}


// The pixel of 2x2 block `block` that traces this frame, rotating through the block. Under sparse
// checkerboard lighting only one parity holds this frame's weight, and each block has one pixel of it
// in each row.
static const int2 kReflectionBlockOffsets[4] = { int2(0, 0), int2(1, 1), int2(1, 0), int2(0, 1) };

int2 ReflectionTracedPixel(int2 block, uint2 size, bool sparse, uint totalFrames)
{
    int2 pixel = block * 2 + kReflectionBlockOffsets[totalFrames & 3u];
    if (sparse && !Scheduler.IsActiveParity(uint2(pixel), true, totalFrames))
    {
        pixel.x ^= 1;
    }
    return min(pixel, int2(size) - 1);
}

#endif
