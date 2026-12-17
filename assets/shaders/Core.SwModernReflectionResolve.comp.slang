import Shader.Bindless;
import Shader.Types;
import Shader.GpuScene;
import Shader.SurfaceBuffer;
import Shader.ShadingScheduler;
#include "common/SwModernReflection.slang"

// Full-resolution resolve of the SoftwareModern screen-space reflections (common/SwModernReflection.slang).
// Each pixel takes the rays of the 3x3 blocks around it, weighted by a Gaussian of the distance to the
// pixel each left from, keeping those that left a surface like its own (same plane, similar normal),
// and blends their radiance over the probe answer by how many of them found the scene. The Gaussian
// widens with roughness: a mirror keeps the rays of its nearest pixels, a glossy lobe averages its
// nine samples, which is where its noise goes.
//
// GPUScene.CustomData2: asfloat, the roughness at which reflections stop; they fade out over the last
// quarter below it.

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    const GPUScene scene = Bindless.GetGpuscene();
    const UniformBufferObject Camera = scene.Camera[0];
    const uint viewBase = scene.CustomData0;
    const uint2 size = Surface.Dimensions(viewBase);
    const int2 pixel = int2(DTid.xy);
    if (any(DTid.xy >= size) ||
        Scheduler.ShouldSkipPixel(DTid.xy, Camera.CheckerboardSparseLighting, true, Camera.TotalFrames))
    {
        return;
    }

    const float4 weight = Bindless.GetViewStorageTexture<float4>(Bindless.RT_SPECULAR_ALBEDO)[pixel];
    const float roughness = weight.a;
    const float maxRoughness = asfloat(scene.CustomData2);
    if (roughness <= 0.0f || roughness >= maxRoughness || all(weight.rgb <= float3(0.0f)))
    {
        return;
    }
    const Surface.FSurfaceGeometry geometry = Surface.LoadGeometry(viewBase, pixel);
    if (!Surface.IsValid(geometry.Depth) || dot(geometry.Normal, geometry.Normal) < 1e-8f)
    {
        return;
    }
    const float3 position = Surface.ReconstructPosition(
        Camera.ProjectionInverse, Camera.ModelViewInverse, pixel, size, geometry.Depth);
    const float3 N = normalize(geometry.Normal);
    const float3 eye = mul(Camera.ModelViewInverse, float4(0, 0, 0, 1)).xyz;
    const float planeTolerance = 0.02f * length(position - eye) + 0.02f;

    let tracePlane = Bindless.GetViewStorageTexture<float4>(Bindless.RT_DISOCCLUSION_PING);
    const int2 blockCount = int2((size + 1u) / 2u);
    const int2 centerBlock = pixel / 2;
    const float sigma = lerp(0.6f, 2.0f, saturate(roughness / maxRoughness));
    const float falloff = -0.5f / (sigma * sigma);

    float3 radianceSum = float3(0.0f);
    float hitSum = 0.0f;
    float weightSum = 0.0f;
    [unroll]
    for (uint tap = 0u; tap < 9u; ++tap)
    {
        const int2 block = centerBlock + int2(int(tap % 3u) - 1, int(tap / 3u) - 1);
        if (any(block < int2(0)) || any(block >= blockCount))
        {
            continue;
        }
        const float4 traced = tracePlane[block];
        if (traced.a < 0.0f)
        {
            continue;
        }
        const int2 source = ReflectionTracedPixel(block, size, Camera.CheckerboardSparseLighting, Camera.TotalFrames);
        const Surface.FSurfaceGeometry sourceGeometry = Surface.LoadGeometry(viewBase, source);
        const float3 sourcePosition = Surface.ReconstructPosition(
            Camera.ProjectionInverse, Camera.ModelViewInverse, source, size, sourceGeometry.Depth);
        const float planeDistance = abs(dot(sourcePosition - position, N));
        const float normalAgreement = saturate(dot(normalize(sourceGeometry.Normal), N));
        const float2 separation = float2(source - pixel);
        float w = exp(dot(separation, separation) * falloff);
        w *= saturate(1.0f - planeDistance / planeTolerance);
        w *= pow(normalAgreement * normalAgreement, 8.0f);
        radianceSum += traced.rgb * (traced.a * w);
        hitSum += traced.a * w;
        weightSum += w;
    }
    if (hitSum <= 0.0f)
    {
        return;
    }

    const float confidence = hitSum / weightSum *
        (1.0f - smoothstep(0.75f * maxRoughness, maxRoughness, roughness));
    let specularPlane = Bindless.GetViewStorageTexture<float4>(Bindless.RT_SINGLE_SPECULAR);
    const float3 probe = specularPlane[pixel].rgb;
    specularPlane[pixel] = float4(lerp(probe, radianceSum / hitSum * weight.rgb, confidence), 1.0f);
}
