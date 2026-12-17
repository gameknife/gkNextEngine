implementing PathTracing;

#include "PreProcessor.slang"

// Probe baker for ambient cubes.
// Split out of AmbientCube.slang: AmbientCube.slang owns sampler interfaces, the channel layout
// and runtime fetch helpers; this file owns the bake-side logic that writes back into the
// cube/voxel buffers (probe ray tracing, distance/inside detection).
//
// Each update traces one set of rays over the whole sphere and shares every ray between the
// three faces it falls in front of, weighted by its cosine to each face axis, so a face holds
// the cosine-weighted mean radiance over its hemisphere (irradiance / pi). A ray that hits a
// surface carries what that surface reflects: albedo / pi times the direct light there (sun and
// one sampled finite light, both shadowed from the hit) plus the probes' own estimate of the
// indirect light there (interpolateAmbientCubesStable on last pass's pool). Every pass therefore
// adds one bounce, and the running average converges to all of them; there is no separate
// propagation pass.

uint AmbientBakeHash(uint value)
{
    value ^= value >> 16u;
    value *= 0x7feb352du;
    value ^= value >> 15u;
    value *= 0x846ca68bu;
    value ^= value >> 16u;
    return value;
}

float AmbientBakeHash01(uint value)
{
    return float(AmbientBakeHash(value) & 0x00FFFFFFu) / 16777216.0f;
}

float3 AmbientBakeUniformSphere(float2 u)
{
    const float z = 1.0f - 2.0f * u.x;
    const float r = sqrt(max(0.0f, 1.0f - z * z));
    const float phi = M_TWO_PI * u.y;
    return float3(r * cos(phi), r * sin(phi), z);
}

// Point `index` of the R2 sequence (Roberts 2018), rotated by a per-probe shift. A probe draws
// passIndex * raysPerPass + ray, so its passes continue one low-discrepancy set instead of each
// restarting a randomly shifted copy: after the convergence passes the union is as evenly spread
// as a single bake with all those rays, which is what keeps a bright, rarely seen patch (a sunlit
// floor through a doorway) from turning into blotches.
float2 AmbientBakeSequence2D(uint index, uint scramble)
{
    const float2 alpha = float2(0.7548776662466927f, 0.5698402909980532f);
    const float2 shift = float2(AmbientBakeHash01(scramble), AmbientBakeHash01(scramble ^ 0x9e3779b9u));
    return frac(shift + float(index) * alpha);
}

float AmbientCubeAccumulationWeight(uint sampleCount)
{
    return 1.0f / float(min(sampleCount, 254u) + 1u);
}

// Weight for the bounce faces: a linearly weighted mean (pass k counts k + 1 times). The bounce a
// pass carries is read from probes that are themselves still converging, so early passes see too
// little light; a plain mean would keep that deficit, in a pattern that follows the bake order.
// Costs about a third more variance than the plain mean.
float AmbientCubeBounceAccumulationWeight(uint sampleCount)
{
    return 2.0f / float(min(sampleCount, 254u) + 2u);
}

// Rays per probe update, over the whole sphere; each one feeds the three faces it is in front of.
// Probes converge over many scheduler passes, so Android keeps a pass short.
#ifdef PLATFORM_ANDROID
static const uint AMBIENT_BAKE_PROBE_RAYS = 12;
#else
static const uint AMBIENT_BAKE_PROBE_RAYS = 32;
#endif

void AdvanceAmbientCubeSampleCount(inout uint4 skyvis_pxnxs0s1, uint sampleCount)
{
    skyvis_pxnxs0s1.z = min(sampleCount + 1u, 255u);
}

// Running-average update of one 8-bit face sky-visibility byte. The step is 1/(n+1) of the
// difference and soon falls below one unit, so truncating it (a plain uint()) dropped the fraction
// on every update: a probe whose samples vary at all settled about (n+1)/2 units under its mean,
// close to half the range at the 254-sample cap. Rounding stochastically keeps the mean exact.
uint AmbientBakeBlendSkyVisibility(uint previous, float faceVisibility, float weight, uint seed)
{
    const float blended = lerp(float(previous), 255.0f * faceVisibility, weight);
    return min(uint(blended + AmbientBakeHash01(seed)), 255u);
}

uint AmbientBakeVisibilitySeed(float3 origin, uint iterate)
{
    return AmbientBakeHash(asuint(origin.x) ^ (asuint(origin.y) * 0x9e3779b9u) ^
                           (asuint(origin.z) * 0x85ebca6bu) ^ (iterate * 0xc2b2ae35u));
}

// Does a light use `materialIndex` as its emitter? The renderers light registered emitters
// themselves, so the faces must not hand their radiance back as bounce; it goes to the isotropic
// SkyEmissiveDirect instead, for the consumers that do not. Matched by material, not by point on
// the quad: a voxel hit lands on the emitter voxel's face, not on the emitter's own plane.
bool AmbientBakeIsRegisteredEmitter(float3 position, uint materialIndex)
{
    GPUScene scene = Bindless.GetGpuscene();
    if (scene.Camera[0].LightCount == 0u || scene.SoftMeshShader.Lights == 0)
    {
        return false;
    }
    const Common.FLightCell cell = Common.GetLightCell(position);
    for (uint slot = 0u; slot < cell.Count; ++slot)
    {
        if (scene.Lights[cell.GetLightIndex(slot)].lightMatIdx == materialIndex)
        {
            return true;
        }
    }
    if (cell.UsesGlobalFallback)
    {
        return false;
    }
    // The grid culls lights far from the cell; identity must not depend on that.
    const Common.FLightCell everyLight = Common.GetGlobalLightCell();
    for (uint lightIndex = 0u; lightIndex < everyLight.Count; ++lightIndex)
    {
        if (scene.Lights[lightIndex].lightMatIdx == materialIndex)
        {
            return true;
        }
    }
    return false;
}

// Direct light reflected by a Lambertian surface at `position` per unit albedo (irradiance / pi):
// the sun, and one finite light drawn from the light grid, each shadowed by the bake tracer.
float3 AmbientBakeHitDirect(IRayTracer tracer, float3 position, float3 normal, float lightSelector,
                            float2 lightUv)
{
    GPUScene scene = Bindless.GetGpuscene();
    const UniformBufferObject camera = scene.Camera[0];
    float3 irradiance = float3(0.0f);
    if (camera.HasSun)
    {
        const float3 L = normalize(camera.SunDirection.xyz);
        const float NoL = dot(normal, L);
        if (NoL > 0.0f)
        {
            const float3 origin = tracer.GetAreaLightShadowOrigin(position, normal, position + L, EPS2);
            if (!tracer.TraceOcclusion(origin, L))
            {
                irradiance += camera.SunColor.rgb * NoL;
            }
        }
    }

    uint lightIndex;
    float lightPdf;
    if (camera.LightCount > 0u && scene.SoftMeshShader.Lights != 0 &&
        Common.SelectLightAt(position, lightSelector, lightIndex, lightPdf))
    {
        const LightObject light = scene.Lights[lightIndex];
        float3 L;
        float3 incident;
        float3 lightPosition;
        if (Common.GetLightSampleMeasure(light) > 0.0f &&
            Common.EvaluateLightIncident(lightIndex, Common.CanonicalizeLightUV(light, lightUv),
                                         position, L, incident, lightPosition))
        {
            const float NoL = dot(normal, L);
            if (NoL > 0.0f)
            {
                const float3 origin =
                    tracer.GetAreaLightShadowOrigin(position, normal, lightPosition, EPS2);
                const float3 target = Common.GetLightVisibilityTarget(lightIndex, origin, lightPosition);
                if (!tracer.TraceAreaLightSegment(origin, target, EPS, lightIndex))
                {
                    irradiance += incident * (NoL / lightPdf);
                }
            }
        }
    }
    return irradiance * M_1_PI;
}

// One probe update's worth of rays, before it is blended into the probe.
struct FProbeBakeSample
{
    float3 FaceRadiance[6];  // order: +Y -Y +X -X +Z -Z
    float FaceSky[6];
    float FaceWeight[6];
    float3 RegisteredEmitters;
};

public struct FGpuProbeGenerator : IProbeGenerator
{
    FProbeBakeSample TraceProbe(IRayTracer tracer, float3 origin, uint iterate, uint bakeCascadeIndex,
                                uint passIndex)
    {
        UniformBufferObject Camera = Bindless.GetGpuscene().Camera[0];
        const float cubeUnit = GetAmbientCubeUnitAtCascade(bakeCascadeIndex);

        FProbeBakeSample bake;
        for (uint face = 0u; face < 6u; ++face)
        {
            bake.FaceRadiance[face] = float3(0.0f);
            bake.FaceSky[face] = 0.0f;
            bake.FaceWeight[face] = 0.0f;
        }
        bake.RegisteredEmitters = float3(0.0f);

        // The direction shift stays fixed per probe so its passes extend one sequence; the light
        // samples at the hits are independent per pass.
        uint scramble = AmbientBakeHash(asuint(origin.x) ^ (asuint(origin.y) * 0x9e3779b9u) ^
                                        (asuint(origin.z) * 0x85ebca6bu));
        scramble ^= AmbientBakeHash(bakeCascadeIndex * 17u + 1u);
        const uint passScramble = scramble ^ AmbientBakeHash(iterate * 131u + Camera.TotalFrames * 8191u);

        // Bake rays reach a fixed number of cells rather than a fixed distance, so a coarse cascade
        // still sees the occluders that are several of its cells away and every cascade pays about
        // the same per ray. Cascade 0 at the default 0.25 m keeps the old 20 m reach.
        const float bakeRayLength = clamp(80.0f * cubeUnit, 20.0f, 200.0f);

        for (uint i = 0; i < AMBIENT_BAKE_PROBE_RAYS; i++)
        {
            const float3 rayDir = AmbientBakeUniformSphere(
                AmbientBakeSequence2D(passIndex * AMBIENT_BAKE_PROBE_RAYS + i, scramble));

            float3 radiance = float3(0.0f);
            float sky = 0.0f;
            Vertex hitVertex;
            NodeProxy hitNode;
            float4 tempColor = float4(0.0);
            float hitDist = 0;
            if (tracer.TraceRay(origin + rayDir * (cubeUnit * 0.25f), rayDir, bakeRayLength,
                                hitVertex, hitNode, tempColor, hitDist))
            {
                const Material hitMaterial = Bindless.GetGpuscene().GetMaterial(hitVertex.MaterialIndex);
                const float3 albedo = Common.SampleSurfaceMaterial(hitMaterial, hitVertex).Albedo.rgb;
                if (hitMaterial.MaterialModel == MaterialDiffuseLight)
                {
                    if (AmbientBakeIsRegisteredEmitter(hitVertex.Position, hitVertex.MaterialIndex))
                    {
                        bake.RegisteredEmitters += albedo;
                    }
                    else
                    {
                        radiance = albedo;
                    }
                }
                else if (dot(hitVertex.Normal, rayDir) < 0.0f)
                {
                    const float3 normal = normalize(hitVertex.Normal);
                    const uint lightSeed = AmbientBakeHash(passScramble ^ (i * 0x9e3779b9u + 0x632be5abu));
                    const float3 direct = AmbientBakeHitDirect(
                        tracer, hitVertex.Position, normal, AmbientBakeHash01(lightSeed),
                        float2(AmbientBakeHash01(lightSeed ^ 0x85ebca6bu),
                               AmbientBakeHash01(lightSeed ^ 0xc2b2ae35u)));
                    // The surface's own indirect light, read the way a shading point reads it: a
                    // cell off the surface so the lower corners are not buried under it.
                    const float3 gatherPosition =
                        hitVertex.Position + normal * GetAmbientCubeUnitAtPosition(hitVertex.Position);
                    const float4 indirect = interpolateAmbientCubesStable<FacesAmbientCubeSampler>(
                        gatherPosition, normal, bakeCascadeIndex);
                    radiance = albedo * (direct + indirect.rgb + Common.SampleSkyDiffuse(normal) * indirect.a);
                }
            }
            else
            {
                sky = 1.0f;
            }

            const float faceCosine[6] = {
                max(rayDir.y, 0.0f), max(-rayDir.y, 0.0f),
                max(rayDir.x, 0.0f), max(-rayDir.x, 0.0f),
                max(rayDir.z, 0.0f), max(-rayDir.z, 0.0f),
            };
            for (uint face = 0u; face < 6u; ++face)
            {
                bake.FaceRadiance[face] += radiance * faceCosine[face];
                bake.FaceSky[face] += sky * faceCosine[face];
                bake.FaceWeight[face] += faceCosine[face];
            }
        }

        // Ratio estimate per face: dividing by the cosine weight the rays actually drew, rather
        // than its expectation, keeps visibility in [0, 1] and a lit hemisphere from flickering
        // with how many rays happened to land in it.
        for (uint face = 0u; face < 6u; ++face)
        {
            const float invWeight = bake.FaceWeight[face] > 0.0f ? 1.0f / bake.FaceWeight[face] : 0.0f;
            bake.FaceRadiance[face] *= invWeight;
            bake.FaceSky[face] *= invWeight;
        }
        bake.RegisteredEmitters *= 1.0f / float(AMBIENT_BAKE_PROBE_RAYS);
        return bake;
    }

    // Blend one update into the probe and advance its sample count.
    void BakeProbe(IRayTracer tracer, float3 origin, int cubeIdx, uint sampleCount)
    {
        AmbientCube* Cubes = Bindless.GetGpuscene().Cubes;
        const uint iterate = Bindless.GetGpuscene().Camera[0].TotalFrames;
        const uint bakeCascadeIndex = Bindless.GetGpuscene().CustomData1;
        const FProbeBakeSample bake = TraceProbe(tracer, origin, iterate, bakeCascadeIndex, sampleCount);

        uint4 skyvis_pznzpyny = UnpackBytes(Cubes[cubeIdx].SkyVisibilityPZNZPYNY);
        uint4 skyvis_pxnxs0s1 = UnpackBytes(Cubes[cubeIdx].SkyVisibilityPXNXS0S1);
        const float currWeight = AmbientCubeAccumulationWeight(sampleCount);
        const float bounceWeight = AmbientCubeBounceAccumulationWeight(sampleCount);
        uint visibilitySeed = AmbientBakeVisibilitySeed(origin, iterate);

        Cubes[cubeIdx].PosY = LerpPackedColorAlt(Cubes[cubeIdx].PosY, float4(bake.FaceRadiance[0], 0), bounceWeight);
        Cubes[cubeIdx].NegY = LerpPackedColorAlt(Cubes[cubeIdx].NegY, float4(bake.FaceRadiance[1], 0), bounceWeight);
        Cubes[cubeIdx].PosX = LerpPackedColorAlt(Cubes[cubeIdx].PosX, float4(bake.FaceRadiance[2], 0), bounceWeight);
        Cubes[cubeIdx].NegX = LerpPackedColorAlt(Cubes[cubeIdx].NegX, float4(bake.FaceRadiance[3], 0), bounceWeight);
        Cubes[cubeIdx].PosZ = LerpPackedColorAlt(Cubes[cubeIdx].PosZ, float4(bake.FaceRadiance[4], 0), bounceWeight);
        Cubes[cubeIdx].NegZ = LerpPackedColorAlt(Cubes[cubeIdx].NegZ, float4(bake.FaceRadiance[5], 0), bounceWeight);
        skyvis_pznzpyny.z = AmbientBakeBlendSkyVisibility(skyvis_pznzpyny.z, bake.FaceSky[0], currWeight, visibilitySeed++);
        skyvis_pznzpyny.w = AmbientBakeBlendSkyVisibility(skyvis_pznzpyny.w, bake.FaceSky[1], currWeight, visibilitySeed++);
        skyvis_pxnxs0s1.x = AmbientBakeBlendSkyVisibility(skyvis_pxnxs0s1.x, bake.FaceSky[2], currWeight, visibilitySeed++);
        skyvis_pxnxs0s1.y = AmbientBakeBlendSkyVisibility(skyvis_pxnxs0s1.y, bake.FaceSky[3], currWeight, visibilitySeed++);
        skyvis_pznzpyny.x = AmbientBakeBlendSkyVisibility(skyvis_pznzpyny.x, bake.FaceSky[4], currWeight, visibilitySeed++);
        skyvis_pznzpyny.y = AmbientBakeBlendSkyVisibility(skyvis_pznzpyny.y, bake.FaceSky[5], currWeight, visibilitySeed++);

        Cubes[cubeIdx].SunDirect = 0u;
        Cubes[cubeIdx].SkyEmissiveDirect = LerpPackedColorAlt(
            Cubes[cubeIdx].SkyEmissiveDirect, float4(bake.RegisteredEmitters, 0), currWeight);
        AdvanceAmbientCubeSampleCount(skyvis_pxnxs0s1, sampleCount);
        Cubes[cubeIdx].SkyVisibilityPZNZPYNY = PackBytes(skyvis_pznzpyny);
        Cubes[cubeIdx].SkyVisibilityPXNXS0S1 = PackBytes(skyvis_pxnxs0s1);
    }

    float DetectDistance(IRayTracer tracer, float3 origin, float3 rayDir)
    {
        float cubeUnit = GetAmbientCubeUnit();
        Vertex hitVertex;
        NodeProxy hitNode;
        float4 tempColor = float4(0.0);
        uint TempInstanceId;
        float hitDist = 0;
        if (tracer.TraceRay(origin, rayDir, cubeUnit * 64, hitVertex, hitNode, tempColor, hitDist))
        {
            return hitDist;
        }
        return 255;
    }

    bool InsideGeometry(IRayTracer tracer, inout float3 origin, float3 rayDir, inout uint OutMaterialId, inout float OutDistanceToSolid)
    {
        float cubeUnit = GetAmbientCubeUnit();
        // 求交测试
        Vertex hitVertex;
        NodeProxy hitNode;
        float4 tempColor;
        float hitDist = 0;
        if (tracer.TraceRay(origin, rayDir, cubeUnit * 64, hitVertex, hitNode, tempColor, hitDist))
        {
            OutDistanceToSolid = hitDist;

            if (OutDistanceToSolid <= cubeUnit)
            {
                Material hitMaterial = Bindless.GetGpuscene().GetMaterial(hitVertex.MaterialIndex);
                OutMaterialId = hitVertex.MaterialIndex;

                if (dot(hitVertex.Normal, rayDir) > 0.0 || ((hitMaterial.MaterialModel == MaterialDiffuseLight)))// && hitDist < 0.02f)) //voxel inclusive
                {
                    OutDistanceToSolid = 0;
                    return true;
                }
            }
        }
        return false;
    }

    // cubeIdx is the cube-pool element index for this probe (-1 when its brick is unallocated, in
    // which case only the dense voxel fields at voxelIdx are written). voxelIdx is the dense voxel index.
    public void Render(IRayTracer tracer, float3 origin, int cubeIdx, uint voxelIdx, inout uint4 RandomSeed)
    {
        AmbientCube* Cubes = Bindless.GetGpuscene().Cubes;
        VoxelData* Voxels = Bindless.GetGpuscene().Voxels;
        float cubeUnit = GetAmbientCubeUnit();



        float distPY = 255.0f;
        float distNY = 255.0f;
        float distPX = 255.0f;
        float distNX = 255.0f;
        float distPZ = 255.0f;
        float distNZ = 255.0f;

        // this will be filled by cpu, may trigger crash on amd gpu,
        // Voxels[voxelIdx].matId = 0;
        // InsideGeometry(tracer, origin, float3(0, 1, 0), Voxels[voxelIdx].matId, distPY);
        // InsideGeometry(tracer, origin, float3(0, -1, 0), Voxels[voxelIdx].matId, distNY);
        // InsideGeometry(tracer, origin, float3(1, 0, 0), Voxels[voxelIdx].matId, distPX);
        // InsideGeometry(tracer, origin, float3(-1, 0, 0), Voxels[voxelIdx].matId, distNX);
        // InsideGeometry(tracer, origin, float3(0, 0, 1), Voxels[voxelIdx].matId, distPZ);
        // InsideGeometry(tracer, origin, float3(0, 0, -1), Voxels[voxelIdx].matId, distNZ);

        float minDist = min(min(min(distPY, distNY), min(distPX, distNX)), min(distPZ, distNZ));
        if (minDist > 254.0f)
        {
            minDist = min( minDist, DetectDistance(tracer, origin, float3(1, 1, 1)) );
            minDist = min( minDist, DetectDistance(tracer, origin, float3(-1, 1, 1)) );
            minDist = min( minDist, DetectDistance(tracer, origin, float3(-1, -1, 1)) );
            minDist = min( minDist, DetectDistance(tracer, origin, float3(-1, 1, 1)) );
            minDist = min( minDist, DetectDistance(tracer, origin, float3(1, 1, -1)) );
            minDist = min( minDist, DetectDistance(tracer, origin, float3(-1, 1, -1)) );
            minDist = min( minDist, DetectDistance(tracer, origin, float3(-1, -1, -1)) );
            minDist = min( minDist, DetectDistance(tracer, origin, float3(-1, 1, -1)) );
        }

        distPY = saturate(distPY * 4.0);
        distNY = saturate(distNY * 4.0);
        distPX = saturate(distPX * 4.0);
        distNX = saturate(distNX * 4.0);
        distPZ = saturate(distPZ * 4.0);
        distNZ = saturate(distNZ * 4.0);

        float inside = distPY * distNY * distPX * distNX * distPZ * distNZ;

        Voxels[voxelIdx].distanceToSolid = PackNibbles(
            uint4(min(uint(minDist / cubeUnit), 15u), uint(inside * 15.0f), uint(distPZ * 15.0f), uint(distNZ * 15.0f)),
            uint4(uint(distPX * 15.0f), uint(distNX * 15.0f), uint(distPY * 15.0f), uint(distNY * 15.0f)));

        if (minDist < 8 && cubeIdx >= 0) // 只处理表面，增值算法的时候可以具体的把他做好
        {
            const uint sampleCount = (Cubes[cubeIdx].SkyVisibilityPXNXS0S1 >> 16u) & 0xFFu;
            BakeProbe(tracer, origin, cubeIdx, sampleCount);
        }
    }

    public void RenderAmbientCubeOnly(IRayTracer tracer, float3 origin, int cubeIdx, uint voxelIdx, uint bakePasses,
                                      inout uint4 RandomSeed)
    {
        AmbientCube* Cubes = Bindless.GetGpuscene().Cubes;
        VoxelData* Voxels = Bindless.GetGpuscene().Voxels;

        uint4 unpacked = UnpackNibblesLow(Voxels[voxelIdx].distanceToSolid);
        if (unpacked.x < 15 && cubeIdx >= 0) // 只处理表面，增值算法的时候可以具体的把他做好
        {
            // A geometry requeue lowers the CPU passes while keeping the old radiance published.
            // Apply that limit here, where the probe is already in GPU memory. Never increase a
            // fresh/previously skipped probe's count; it still needs its first real samples.
            const uint storedCount = (Cubes[cubeIdx].SkyVisibilityPXNXS0S1 >> 16u) & 0xFFu;
            BakeProbe(tracer, origin, cubeIdx, min(storedCount, max(bakePasses, 1u)));
        }
    }
}
