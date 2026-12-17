import Shader.Bindless;
import Shader.Types;
import Shader.GpuScene;
import Shader.SurfaceBuffer;
import Shader.ShadingScheduler;
#include "common/SwModernReflection.slang"

// Half-resolution trace of the SoftwareModern screen-space reflections (common/SwModernReflection.slang):
// one ray per 2x2 block into RT_DISOCCLUSION_PING.
//
// GPUScene.CustomData1: maximum march steps. CustomData2: asfloat, the roughness at which reflections
// stop.

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    const GPUScene scene = Bindless.GetGpuscene();
    const UniformBufferObject Camera = scene.Camera[0];
    const uint viewBase = scene.CustomData0;
    const uint2 size = Surface.Dimensions(viewBase);
    const int2 block = int2(DTid.xy);
    if (any(DTid.xy * 2u >= size))
    {
        return;
    }
    let tracePlane = Bindless.GetViewStorageTexture<float4>(Bindless.RT_DISOCCLUSION_PING);
    const int2 pixel = ReflectionTracedPixel(block, size, Camera.CheckerboardSparseLighting, Camera.TotalFrames);

    const float4 weight = Bindless.GetViewStorageTexture<float4>(Bindless.RT_SPECULAR_ALBEDO)[pixel];
    const float roughness = weight.a;
    const float maxRoughness = asfloat(scene.CustomData2);
    const Surface.FSurfaceGeometry geometry = Surface.LoadGeometry(viewBase, pixel);
    if (roughness <= 0.0f || roughness >= maxRoughness || all(weight.rgb <= float3(0.0f)) ||
        !Surface.IsValid(geometry.Depth) || dot(geometry.Normal, geometry.Normal) < 1e-8f)
    {
        tracePlane[block] = float4(0.0f, 0.0f, 0.0f, -1.0f);
        return;
    }

    const float3 position = Surface.ReconstructPosition(
        Camera.ProjectionInverse, Camera.ModelViewInverse, pixel, size, geometry.Depth);
    const float3 eye = mul(Camera.ModelViewInverse, float4(0, 0, 0, 1)).xyz;
    const float3 V = normalize(eye - position);
    float3 N = normalize(geometry.Normal);
    if (dot(N, V) < 0.0f)
    {
        N = -N;
    }

    const uint frame = Camera.TotalFrames & 4095u;
    const float2 u = frac(float2(ReflectionHash(uint2(block), 1u), ReflectionHash(uint2(block), 2u)) +
                          float(frame) * float2(0.7548776662f, 0.5698402910f));
    const float3 L = ReflectionDirection(N, V, roughness, u);
    const float jitter = frac(ReflectionHash(uint2(block), 3u) + float(frame) * 0.6180339887f);

    // Lift the origin off its own surface by a distance that stays a similar number of pixels.
    const float planeBias = 0.004f * max(length(position - eye), 1.0f);
    int2 hitPixel;
    const float confidence = MarchReflection(Camera, viewBase, size, position, N, planeBias, L, jitter,
                                             scene.CustomData1, hitPixel);
    if (confidence <= 0.0f)
    {
        tracePlane[block] = float4(0.0f);
        return;
    }

    const int2 litPixel = LitPixel(hitPixel, size, Camera.CheckerboardSparseLighting, Camera.TotalFrames);
    const float3 radiance = Bindless.GetViewStorageTexture<float4>(Bindless.RT_SPECULAR_ALBEDO)[litPixel].a < 0.0f
        ? float3(0.0f)
        : Bindless.GetViewStorageTexture<float4>(Bindless.RT_SINGLE_DIFFUSE)[litPixel].rgb +
          Bindless.GetViewStorageTexture<float4>(Bindless.RT_AMBIENT)[litPixel].rgb;
    tracePlane[block] = float4(radiance, confidence);
}
