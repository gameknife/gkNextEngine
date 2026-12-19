implementing PathTracing;

#include "PreProcessor.slang"

// The four IRayTracer concrete strategies:
//   - FHiVoxelDDARayTracer  : voxel DDA walking the cascades finest-first
//   - FAmbientCubeRayTracer : probe-only fake "trace" for cheap GI lookups
//   - FHardwareRayTracer    : RayQuery hardware ray tracing
//   - FSoftwareRayTracer    : screen-space + DDA hybrid
// IPrimaryRayCaster impls live in PrimaryRayCasters.slang; the IRayTracer /
// IDirectIlluminator / IRenderer interfaces in Interfaces.slang.

// Upper bound on DDA iterations for a single grid walk. The real budget is derived per ray from
// the clipped span; this only guards against degenerate configurations. A full diagonal across a
// CUBE_SIZE_XY^2 * CUBE_SIZE_Z cascade crosses 2 * 192 + 48 = 432 cell boundaries, so a walk that
// reaches this ceiling has already left anything the grid can represent.
static const uint kVoxelDDAMaxSteps = 768;
// Cells in front of an area light that a voxel shadow segment leaves untested, as SoftwareModern's
// direct shadow does (kSwModernVoxelShadowLayerCells): the voxels holding the emitter also hold
// the ceiling it is mounted in, under that surface's material.
static const float kVoxelLightLayerCells = 2.5f;
static const float kAmbientCubeSkyVisibilityThresholdMin = 0.20f;
static const float kAmbientCubeSkyVisibilityThresholdMax = 0.45f;

float AmbientCubeSkyVisibilityThreshold(float3 rayOrigin, float3 rayDirection)
{
    const UniformBufferObject camera = Bindless.GetGpuscene().Camera[0];
    uint4 jitterSeed = InitRandomSeed(
        asuint(rayOrigin.x) ^ asuint(rayDirection.x),
        asuint(rayOrigin.y) ^ asuint(rayDirection.y),
        camera.TotalFrames ^ asuint(rayOrigin.z) ^ asuint(rayDirection.z));
    const float jitter = RandomFloat(jitterSeed);
    return lerp(kAmbientCubeSkyVisibilityThresholdMin,
                kAmbientCubeSkyVisibilityThresholdMax, jitter);
}

// Called by the voxel walk at every empty cell it passes, with the distance travelled from the ray
// origin and that cell's clearance (the L-infinity distance field, in cells; at least 1). Returning
// true ends the walk as if the ray had hit something. A solid cell of material `materialIndex` ends
// the walk only when StopsAt says so; otherwise the walk steps through it.
public interface IVoxelWalkVisitor
{
    [mutating] bool VisitEmptyCell(float travelDistance, float clearanceVoxels, float cubeUnit);
    bool StopsAt(uint materialIndex);
}

public struct FNoVoxelWalkVisitor : IVoxelWalkVisitor
{
    [mutating] public bool VisitEmptyCell(float travelDistance, float clearanceVoxels, float cubeUnit)
    {
        return false;
    }
    public bool StopsAt(uint materialIndex)
    {
        return true;
    }
}

public struct FHiVoxelDDARayTracer : IRayTracer
{
    // Reseeds the DDA at `travelDistance` along the ray and returns the distance the rebuilt
    // state actually starts from. Every tMax produced afterwards is measured from that point,
    // so callers must keep adding it back: assigning a raw step result to the running travel
    // distance silently rebases the ray onto its own origin.
    float RebuildVoxelDDAState(float3 rayOrigin, float3 rayDir, float travelDistance, float cubeUnit, float3 cubeOffset,
                               out float3 voxelPos, out float3 tMax, out float3 tDelta, out float3 stepSign)
    {
        stepSign = sign(rayDir);
        tDelta = abs(cubeUnit / rayDir);

        float rebuildBias = max(cubeUnit * 0.01f, 0.0001f);
        float baseDistance = travelDistance + rebuildBias;
        float3 worldPos = rayOrigin + rayDir * baseDistance;
        voxelPos = (worldPos - cubeOffset) / cubeUnit;

        tMax = float3(1e30f, 1e30f, 1e30f);
        if (rayDir.x != 0) tMax.x = (stepSign.x > 0 ? ceil(voxelPos.x) - voxelPos.x : voxelPos.x - floor(voxelPos.x)) * tDelta.x;
        if (rayDir.y != 0) tMax.y = (stepSign.y > 0 ? ceil(voxelPos.y) - voxelPos.y : voxelPos.y - floor(voxelPos.y)) * tDelta.y;
        if (rayDir.z != 0) tMax.z = (stepSign.z > 0 ? ceil(voxelPos.z) - voxelPos.z : voxelPos.z - floor(voxelPos.z)) * tDelta.z;
        return baseDistance;
    }

    // World-space bounds of a cascade's traversable voxel volume. `inSolid` reports empty for
    // anything outside (0, CUBE_SIZE - 2], so the walk has to stop at that boundary instead of
    // spending its whole step budget on cells that can never produce a hit.
    void GetVoxelGridBounds(float cubeUnit, float3 cubeOffset, out float3 gridMin, out float3 gridMax)
    {
        gridMin = cubeOffset;
        gridMax = cubeOffset + float3(CUBE_SIZE_XY - 2, CUBE_SIZE_Z - 2, CUBE_SIZE_XY - 2) * cubeUnit;
    }

    // Slab clip. tEnter / tExit arrive pre-seeded with the caller's own range and are narrowed in
    // place; returns false when nothing survives, i.e. the ray never overlaps the box.
    bool ClipRayToBox(float3 rayOrigin, float3 rayDir, float3 boxMin, float3 boxMax,
                      inout float tEnter, inout float tExit)
    {
        // An exactly-zero direction component would give 0 * inf = NaN in the slab test. The
        // nudge keeps it finite and stays far below one voxel over any usable trace distance.
        const float minComponent = 1e-6f;
        float3 safeDir;
        safeDir.x = abs(rayDir.x) < minComponent ? (rayDir.x < 0.0f ? -minComponent : minComponent) : rayDir.x;
        safeDir.y = abs(rayDir.y) < minComponent ? (rayDir.y < 0.0f ? -minComponent : minComponent) : rayDir.y;
        safeDir.z = abs(rayDir.z) < minComponent ? (rayDir.z < 0.0f ? -minComponent : minComponent) : rayDir.z;

        float3 t0 = (boxMin - rayOrigin) / safeDir;
        float3 t1 = (boxMax - rayOrigin) / safeDir;
        float3 tNear = min(t0, t1);
        float3 tFar = max(t0, t1);

        tEnter = max(tEnter, max(max(tNear.x, tNear.y), tNear.z));
        tExit = min(tExit, min(min(tFar.x, tFar.y), tFar.z));
        return tExit > tEnter;
    }

    float StepVoxelDDA(inout float3 voxelPos, inout float3 tMax, float3 tDelta, float3 stepSign, inout float3 normal)
    {
        normal = float3(0, 0, 0);
        if (tMax.x < tMax.y && tMax.x < tMax.z)
        {
            float stepDistance = tMax.x;
            voxelPos.x += stepSign.x;
            tMax.x += tDelta.x;
            normal.x = -stepSign.x;
            return stepDistance;
        }
        if (tMax.y < tMax.z)
        {
            float stepDistance = tMax.y;
            voxelPos.y += stepSign.y;
            tMax.y += tDelta.y;
            normal.y = -stepSign.y;
            return stepDistance;
        }

        float stepDistance = tMax.z;
        voxelPos.z += stepSign.z;
        tMax.z += tDelta.z;
        normal.z = -stepSign.z;
        return stepDistance;
    }

    // Occlusion is the same walk as TraceRayDDA, only the hit payload is thrown away. Keeping it
    // on one implementation is what gives shadow rays the distance-field skip and the grid clip;
    // the hand-rolled copy this replaced single-stepped every cell for the whole 80m range.
    public bool TraceOcclusionDDA(float3 rayOrigin, float3 rayDir, float maxDistance)
    {
        Vertex outVertex;
        NodeProxy outNode;
        return TraceRayDDA(rayOrigin, rayDir, maxDistance, outVertex, outNode);
    }

    public bool TraceOcclusion(float3 rayOrigin, float3 rayDir)
    {
        return TraceOcclusionDDA(rayOrigin, rayDir, 80.0f);
    }
    public bool TraceSegment(float3 rayOrigin, float3 rayTarget, float epsilon)
    {
        float rayLength = length(rayTarget - rayOrigin);
        Vertex outVertex;
        NodeProxy outNode;
        float4 tempColor;
        float hitDist = 0;
        return TraceRay(rayOrigin, (rayTarget - rayOrigin) / rayLength, rayLength - epsilon, outVertex, outNode, tempColor, hitDist);
    }
    // Voxel / probe / screen-space tracing never sees triangles, so there is no LOD to reconcile.
    public float3 ResolvePrimaryOrigin(int2 pixel, float3 position, float3 normal,
                                       float3 viewDirection, float surfaceOffset)
    {
        return position;
    }
    public float3 GetAreaLightShadowOrigin(float3 position, float3 normal, float3 lightPosition,
                                           float minimumNormalOffset)
    {
        const float cubeUnit = max(GetAmbientCubeUnitAtPosition(position), 0.0001f);
        const float3 lightDirection = normalize(lightPosition - position);
        const float normalOffset = max(cubeUnit, minimumNormalOffset);
        return position + normalize(normal) * normalOffset + lightDirection * cubeUnit;
    }
    bool IsTargetAreaLightHit(Vertex hitVertex, float3 rayOrigin, float3 rayDirection,
                              float rayLength, uint targetLightIndex)
    {
        GPUScene gpuScene = Bindless.GetGpuscene();
        UniformBufferObject camera = gpuScene.Camera[0];
        if (targetLightIndex >= camera.LightCount)
        {
            return false;
        }

        LightObject light = gpuScene.Lights[targetLightIndex];
        if (light.lightType != LightTypeArea ||
            hitVertex.MaterialIndex != light.lightMatIdx)
        {
            return false;
        }

        // The voxel hit lies on the plane the voxel's corner distances describe, or on the face of
        // a cell whose corner is inside the emitter -- not on the exact triangle. Accept it only when
        // it is close to the requested endpoint and projects onto the target rectangle; another
        // object remains a real occluder.
        const float cubeUnit = max(GetAmbientCubeUnitAtPosition(rayOrigin), 0.0001f);
        const float endpointTolerance = max(cubeUnit * 2.5f, EPS2);
        const float hitDistance = dot(hitVertex.Position - rayOrigin, rayDirection);
        if (rayLength - hitDistance > endpointTolerance)
        {
            return false;
        }

        const float3 edgeU = light.p1.xyz - light.p0.xyz;
        const float3 edgeV = light.p3.xyz - light.p0.xyz;
        const float3 relative = hitVertex.Position - light.p0.xyz;
        const float denominator = dot(edgeU, edgeU) * dot(edgeV, edgeV) -
                                  dot(edgeU, edgeV) * dot(edgeU, edgeV);
        if (denominator <= EPS * EPS)
        {
            return false;
        }

        const float du = dot(relative, edgeU);
        const float dv = dot(relative, edgeV);
        const float u = (du * dot(edgeV, edgeV) - dv * dot(edgeU, edgeV)) / denominator;
        const float v = (dv * dot(edgeU, edgeU) - du * dot(edgeU, edgeV)) / denominator;
        const float planeDistance = abs(dot(relative, normalize(light.normal_area.xyz)));
        return planeDistance <= endpointTolerance &&
               u >= -0.5f && u <= 1.5f && v >= -0.5f && v <= 1.5f;
    }

    // A voxel hit on an emitter can lie up to a cell off its surface (a corner inside the emitter
    // stops the walk at that cell's face): the same tolerance IsTargetAreaLightHit grants a shadow ray that
    // ends on the light.
    public float EmitterHitTolerance(float3 position)
    {
        return max(GetAmbientCubeUnitAtPosition(position) * 2.5f, EPS10);
    }
    // A voxel walk sees neither the housing of a recessed light nor the emitter apart from the surface
    // it is mounted in. The housing is the analytic one shading uses (Common.GetAreaLightVisibleUV,
    // GetAreaLightGrilleTransmission): a light point its walls hide from the receiver is blocked,
    // and so is a fixed part of the emitter, as large as what its louvres hide from there. The walk stops where the segment enters the
    // emitter's layer -- a mounting surface cannot shadow its own light -- and, as TraceRay starts
    // two cells out, it is shortened by those cells instead of running past the light.
    public bool TraceAreaLightSegment(float3 receiver, float3 rayOrigin, float3 rayTarget, float epsilon,
                                      uint targetLightIndex)
    {
        const float3 segment = rayTarget - rayOrigin;
        const float rayLength = length(segment);
        if (rayLength <= epsilon)
        {
            return false;
        }

        const float3 rayDirection = segment / rayLength;
        float walkEnd = rayLength - epsilon;
        GPUScene gpuScene = Bindless.GetGpuscene();
        if (targetLightIndex < gpuScene.Camera[0].LightCount)
        {
            const LightObject light = gpuScene.Lights[targetLightIndex];
            if (light.lightType == LightTypeArea)
            {
                float2 visibleMin;
                float2 visibleMax;
                if (!Common.GetAreaLightVisibleUV(light, receiver, visibleMin, visibleMax))
                {
                    return true;
                }
                const float3 edgeU = light.p1.xyz - light.p0.xyz;
                const float3 edgeV = light.p3.xyz - light.p0.xyz;
                const float3 relative = rayTarget - light.p0.xyz;
                const float uu = dot(edgeU, edgeU);
                const float uv = dot(edgeU, edgeV);
                const float vv = dot(edgeV, edgeV);
                const float determinant = uu * vv - uv * uv;
                if (determinant > EPS * EPS)
                {
                    const float du = dot(relative, edgeU);
                    const float dv = dot(relative, edgeV);
                    const float2 lightUv = float2((du * vv - dv * uv) / determinant,
                                                  (dv * uu - du * uv) / determinant);
                    if (any(lightUv < visibleMin - 1e-4f) || any(lightUv > visibleMax + 1e-4f))
                    {
                        return true;
                    }
                    // Diagonal stripes over the emitter: light points fall in them with the hidden
                    // fraction's probability, however the sampler spreads them.
                    const float hidden = 1.0f - Common.GetAreaLightGrilleTransmission(light, receiver);
                    if (frac(dot(lightUv, float2(17.0f, 29.0f))) < hidden)
                    {
                        return true;
                    }
                }
                const float facing = abs(dot(rayDirection, normalize(light.normal_area.xyz)));
                const float layer = kVoxelLightLayerCells * GetAmbientCubeUnitAtPosition(rayTarget);
                walkEnd = min(walkEnd, rayLength - layer / max(facing, 1e-3f));
            }
        }

        const float startSkip = 2.0f * max(GetAmbientCubeUnitAtPosition(rayOrigin), 0.0001f);
        if (walkEnd <= startSkip)
        {
            return false;
        }
        Vertex hitVertex;
        NodeProxy hitNode;
        if (!TraceRayDDA(rayOrigin + rayDirection * startSkip, rayDirection, walkEnd - startSkip,
                         hitVertex, hitNode))
        {
            return false;
        }
        return !IsTargetAreaLightHit(hitVertex, rayOrigin, rayDirection,
                                     rayLength, targetLightIndex);
    }
    // Walks one cascade's voxel grid over the ray span [tMin, tMax], measured from `rayOrigin`.
    // The span is further clipped to the cascade volume, so the caller can hand over whatever part
    // of the ray it wants this cascade to cover.
    bool TraceRayDDAInCascade<TVisitor : IVoxelWalkVisitor>(uint cascadeIndex, float3 rayOrigin, float3 rayDir,
                                                          float tMin, float tMax, inout Vertex outVertex,
                                                          inout TVisitor visitor)
    {
        VoxelData* Voxels = Bindless.GetGpuscene().Voxels;
        float cubeUnit = GetAmbientCubeUnitAtCascade(cascadeIndex);
        float3 cubeOffset = GetAmbientCubeOffsetAtCascade(cascadeIndex);
        FAmbientCascadeAddress address = GetAmbientCascadeAddress(cascadeIndex);

        // Clip to the cascade volume up front rather than testing the bounds every step. The box
        // is convex, so a ray that leaves the span can never come back into it, and the cells
        // outside are empty by construction -- stepping through them can only burn budget.
        float3 gridMin;
        float3 gridMax;
        GetVoxelGridBounds(cubeUnit, cubeOffset, gridMin, gridMax);

        float tEnter = tMin;
        float tExit = tMax;
        if (!ClipRayToBox(rayOrigin, rayDir, gridMin, gridMax, tEnter, tExit))
        {
            return false;
        }

        float3 voxelPos = float3(0);
        float3 tDelta = float3(0, 0, 0);
        float3 tMaxAxis = float3(0, 0, 0);
        float3 stepSign = float3(0, 0, 0);
        // ddaBase is the travel distance the current DDA state was seeded at. Every tMax the walk
        // yields is relative to it, so it has to be added back on each step -- dropping it is what
        // made a second skip teleport the ray back towards its origin and lose the geometry ahead.
        float ddaBase = RebuildVoxelDDAState(rayOrigin, rayDir, tEnter, cubeUnit, cubeOffset,
                                             voxelPos, tMaxAxis, tDelta, stepSign);

        // A unit ray crosses at most sqrt(3) cell boundaries per cell of travel.
        uint maxSteps = min(uint((tExit - tEnter) / cubeUnit * 1.7321f) + 2u, kVoxelDDAMaxSteps);

        uint hitMatId = 0;
        float3 normal = float3(0, 0, 0);
        float travelDistance = ddaBase;

        for (uint i = 0; i < maxSteps; ++i)
        {
            if (travelDistance > tExit)
            {
                break;
            }

            float offsetDist = 0;
            float clearanceVoxels = 1;
            float3 hitNormal = normal;
            const float3 cellMin = floor(voxelPos) * cubeUnit + cubeOffset;
            const float cellExit = ddaBase + min(tMaxAxis.x, min(tMaxAxis.y, tMaxAxis.z));
            const float3 entry = rayOrigin + rayDir * travelDistance;
            const bool solid = inSolid(voxelPos, rayDir, (entry - cellMin) / cubeUnit,
                                       (cellExit - travelDistance) / cubeUnit, offsetDist, hitNormal, hitMatId,
                                       clearanceVoxels, Voxels, address, cubeUnit);
            if (solid && visitor.StopsAt(hitMatId))
            {
                outVertex.Normal = dot(hitNormal, hitNormal) > 0.0f ? normalize(hitNormal) : normalize(-rayDir);
                outVertex.Position = entry + rayDir * offsetDist;
                outVertex.MaterialIndex = hitMatId;
                outVertex.TexCoord = float2(0.5, 0.5);
                return true;
            }
            if (!solid && visitor.VisitEmptyCell(travelDistance, clearanceVoxels, cubeUnit))
            {
                outVertex.Normal = normalize(-rayDir);
                outVertex.Position = rayOrigin + rayDir * travelDistance;
                outVertex.MaterialIndex = 0;
                outVertex.TexCoord = float2(0.5, 0.5);
                return true;
            }

            // clearanceVoxels is an L-infinity distance in cells (see RebuildDistanceField in
            // ProbeBaker.cpp), so every cell whose index differs from this one by less than that
            // on all three axes is empty. Travelling (clearance - 1) cells moves each axis index
            // by at most that much, whichever way the ray points, so the jump can never land past
            // a solid cell. A Euclidean field would only support clearance/sqrt(3) here, which is
            // why the old fixed 1.5-cell margin tunnelled through thin geometry.
            float safeSkipVoxels = clearanceVoxels - 1.0f;
            if (safeSkipVoxels >= 1.0f)
            {
                ddaBase = RebuildVoxelDDAState(rayOrigin, rayDir, travelDistance + safeSkipVoxels * cubeUnit,
                                               cubeUnit, cubeOffset, voxelPos, tMaxAxis, tDelta, stepSign);
                travelDistance = ddaBase;
                // The jump lands mid-cell, so there is no crossed face left to report as a normal.
                normal = float3(0, 0, 0);
                continue;
            }

            travelDistance = ddaBase + StepVoxelDDA(voxelPos, tMaxAxis, tDelta, stepSign, normal);
        }
        return false;
    }

    // Walks the ray through the cascades, always in the finest one that holds the current point:
    // a segment ends where the ray leaves that cascade or enters a finer one, and the walk resumes
    // there. Far travel therefore happens in coarse cells, where the distance field skips whole
    // metres per step, which is what bounds a long ray's cost now that there is no page index.
    // Outside every cascade the walk jumps to the next cascade the ray enters, if any.
    public bool TraceRayDDA(float3 rayOrigin, float3 rayDir, float maxDistance,
                            inout Vertex outVertex, inout NodeProxy outNode)
    {
        FNoVoxelWalkVisitor visitor;
        return TraceRayDDA(rayOrigin, rayDir, maxDistance, outVertex, outNode, visitor);
    }

    // The same walk, showing `visitor` every empty cell it passes.
    public bool TraceRayDDA<TVisitor : IVoxelWalkVisitor>(float3 rayOrigin, float3 rayDir, float maxDistance,
                                                       inout Vertex outVertex, inout NodeProxy outNode,
                                                       inout TVisitor visitor)
    {
        uint cascadeCount = GetAmbientCubeCascadeCount();
        // Every transition either leaves a cascade or enters a finer one, so a ray can make at most
        // a couple per cascade before it is out of the grids for good.
        uint maxSegments = cascadeCount * 2u + 2u;
        float boundaryEpsilon = GetAmbientCubeUnitAtCascade(0) * 0.01f;

        float t = 0.0f;
        for (uint segment = 0; segment < maxSegments && t < maxDistance; ++segment)
        {
            float3 position = rayOrigin + rayDir * t;
            uint walkCascade = cascadeCount;
            float segmentEnd = maxDistance;
            float nextEntry = maxDistance;
            for (uint cascadeIndex = 0; cascadeIndex < cascadeCount; ++cascadeIndex)
            {
                float3 gridMin;
                float3 gridMax;
                GetVoxelGridBounds(GetAmbientCubeUnitAtCascade(cascadeIndex), GetAmbientCubeOffsetAtCascade(cascadeIndex),
                                   gridMin, gridMax);
                float tEnter = t;
                float tExit = maxDistance;
                if (!ClipRayToBox(rayOrigin, rayDir, gridMin, gridMax, tEnter, tExit))
                {
                    continue;
                }
                bool inside = all(position >= gridMin) && all(position <= gridMax);
                if (inside && walkCascade == cascadeCount)
                {
                    // Finest cascade holding the point: walk it until the ray leaves it ...
                    walkCascade = cascadeIndex;
                    segmentEnd = min(segmentEnd, tExit);
                }
                else if (!inside && walkCascade == cascadeCount)
                {
                    // ... or until it enters a finer one (only cascades before walkCascade are finer).
                    nextEntry = min(nextEntry, tEnter);
                }
            }

            if (walkCascade == cascadeCount)
            {
                // Outside every cascade: resume where the ray first enters one, if it ever does.
                if (nextEntry >= maxDistance)
                {
                    break;
                }
                t = nextEntry + boundaryEpsilon;
                continue;
            }

            segmentEnd = min(segmentEnd, nextEntry);
            if (TraceRayDDAInCascade(walkCascade, rayOrigin, rayDir, t, segmentEnd, outVertex, visitor))
            {
                return true;
            }
            t = segmentEnd + boundaryEpsilon;
        }
        return false;
    }

    public bool TraceRay(float3 rayOrigin, float3 rayDir, float maxDistance, inout Vertex outVertex, inout NodeProxy outNode, inout float4 inoutRayColor, out float outHitDist)
    {
        float startUnit = max(GetAmbientCubeUnitAtPosition(rayOrigin), 0.0001f);
        rayOrigin = rayOrigin + rayDir * startUnit * 2;
        outHitDist = 0;
        if (!TraceRayDDA(rayOrigin, rayDir, maxDistance, outVertex, outNode))
        {
            return false;
        }
        outHitDist = distance(outVertex.Position, rayOrigin);
        return true;
    }
}

public struct FAmbientCubeRayTracer : IRayTracer
{
    public bool TraceOcclusion(float3 rayOrigin, float3 rayDir)
    {
        return false;
    }

    public bool TraceSegment(float3 rayOrigin, float3 rayTarget, float epsilon)
    {
        return false;
    }
    // Voxel / probe / screen-space tracing never sees triangles, so there is no LOD to reconcile.
    public float3 ResolvePrimaryOrigin(int2 pixel, float3 position, float3 normal,
                                       float3 viewDirection, float surfaceOffset)
    {
        return position;
    }
    public float3 GetAreaLightShadowOrigin(float3 position, float3 normal, float3 lightPosition,
                                           float minimumNormalOffset)
    {
        return position;
    }
    public bool TraceAreaLightSegment(float3 receiver, float3 rayOrigin, float3 rayTarget, float epsilon,
                                      uint targetLightIndex)
    {
        return false;
    }
    public float EmitterHitTolerance(float3 position)
    {
        return EPS10;
    }

    public bool TraceRay(float3 rayOrigin, float3 rayDir, float maxDistance, inout Vertex outVertex, inout NodeProxy outNode, inout float4 inoutRayColor, out float outHitDist)
    {
        float4 probeData = interpolateAmbientCubesRadiance(rayOrigin, rayDir);
        inoutRayColor.rgb = probeData.rgb;
        outHitDist = 100.0f; // Fake hit distance for ambient
        return probeData.a < 0.;
    }
}

// Indirect-only 版本：从 ambient cube probe 只读取间接反弹通道，跳过 `_D` 中的太阳直射部分。
// 配合独立的直接光照器使用，避免太阳光被 probe baked direct 和 shadow map 双重计算。
public struct FAmbientCubeRayTracerIndirect : IRayTracer
{
    public bool TraceOcclusion(float3 rayOrigin, float3 rayDir)
    {
        return false;
    }

    public bool TraceSegment(float3 rayOrigin, float3 rayTarget, float epsilon)
    {
        return false;
    }
    // Voxel / probe / screen-space tracing never sees triangles, so there is no LOD to reconcile.
    public float3 ResolvePrimaryOrigin(int2 pixel, float3 position, float3 normal,
                                       float3 viewDirection, float surfaceOffset)
    {
        return position;
    }
    public float3 GetAreaLightShadowOrigin(float3 position, float3 normal, float3 lightPosition,
                                           float minimumNormalOffset)
    {
        return position;
    }
    public bool TraceAreaLightSegment(float3 receiver, float3 rayOrigin, float3 rayTarget, float epsilon,
                                      uint targetLightIndex)
    {
        return false;
    }
    public float EmitterHitTolerance(float3 position)
    {
        return EPS10;
    }

    public bool TraceRay(float3 rayOrigin, float3 rayDir, float maxDistance, inout Vertex outVertex, inout NodeProxy outNode, inout float4 inoutRayColor, out float outHitDist)
    {
        float4 probeData = interpolateAmbientCubesRadiance(rayOrigin, rayDir);
        inoutRayColor.rgb = probeData.rgb;
        outHitDist = 100.0f;
        return probeData.a < AmbientCubeSkyVisibilityThreshold(rayOrigin, rayDir);
    }
}
public bool IsPointOnAreaLight(float3 position, LightObject light, float planeTolerance)
{
    return IsPointOnAreaLight(position, light, planeTolerance, 0.0f);
}

// edgeTolerance widens the rectangle by that many world units on every side, for tracers whose
// hits on an emitter are only accurate to a cell (IRayTracer.EmitterHitTolerance).
public bool IsPointOnAreaLight(float3 position, LightObject light, float planeTolerance,
                               float edgeTolerance)
{
    const float3 edge1 = light.p1.xyz - light.p0.xyz;
    const float3 edge3 = light.p3.xyz - light.p0.xyz;
    const float3 relative = position - light.p0.xyz;
    const float d00 = dot(edge1, edge1);
    const float d01 = dot(edge1, edge3);
    const float d11 = dot(edge3, edge3);
    const float d20 = dot(relative, edge1);
    const float d21 = dot(relative, edge3);
    const float denominator = d00 * d11 - d01 * d01;
    const float normalLengthSquared = dot(light.normal_area.xyz, light.normal_area.xyz);
    if (abs(denominator) <= EPS * EPS || normalLengthSquared <= EPS * EPS)
    {
        return false;
    }

    const float u = (d11 * d20 - d01 * d21) / denominator;
    const float v = (d00 * d21 - d01 * d20) / denominator;
    const float planeDistance = abs(dot(relative, light.normal_area.xyz)) * rsqrt(normalLengthSquared);
    const float uMargin = EPS + edgeTolerance * rsqrt(d00);
    const float vMargin = EPS + edgeTolerance * rsqrt(d11);
    return u >= -uMargin && u <= 1.0f + uMargin && v >= -vMargin && v <= 1.0f + vMargin &&
           planeDistance <= planeTolerance;
}

public struct FMaskedHardwareRayTracer<let visibilityMask : uint, let sunMask : uint> : IRayTracer
{
    public bool TraceOcclusion(float3 rayOrigin, float3 rayDir)
    {
        RayDesc ray;
        ray.Origin = rayOrigin;
        ray.TMin = EPS;
        ray.Direction = rayDir;
        ray.TMax = PT_MAX_TRACE_DISTANCE;
        RayQuery<RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES |
                 RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
        let rayFlags = RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES |
                       RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH;

        q.TraceRayInline(
            Bindless.GetGpuscene().GetTLAS(),
            rayFlags,
            sunMask,
            ray);

        q.Proceed();
        return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
    }

    public bool TraceSegment(float3 rayOrigin, float3 rayTarget, float epsilon)
    {
        float3 dir = rayTarget - rayOrigin;
        float len = length(dir);
        RayDesc ray;
        ray.Origin = rayOrigin;
        ray.TMin = epsilon;
        ray.TMax = len - epsilon;
        ray.Direction = dir / len;

        RayQuery<RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES |
                 RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
        let rayFlags = RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES |
                       RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH;

        q.TraceRayInline(
            Bindless.GetGpuscene().GetTLAS(),
            rayFlags,
            visibilityMask,
            ray);

        q.Proceed();
        return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
    }

    public float3 GetAreaLightShadowOrigin(float3 position, float3 normal, float3 lightPosition,
                                           float minimumNormalOffset)
    {
        return position + normalize(normal) * max(EPS2, minimumNormalOffset);
    }

    public bool TraceAreaLightSegment(float3 receiver, float3 rayOrigin, float3 rayTarget, float epsilon,
                                      uint targetLightIndex)
    {
        // Hardware ray queries already use an endpoint margin; the target light index is kept
        // in the interface so software voxel tracing can filter the emitter's own voxel hit.
        const float3 segment = rayTarget - rayOrigin;
        const float segmentLength = length(segment);
        // Visibility is evaluated on the open segment between the shading point and the sampled
        // emitter point.  A slightly wider endpoint margin absorbs ray/triangle rounding without
        // ever classifying an in-segment hit by material or projected position.
        const float endpointEpsilon = max(epsilon * 4.0f, segmentLength * 1.0e-5f);
        if (segmentLength <= epsilon + endpointEpsilon)
        {
            return false;
        }

        RayDesc ray;
        ray.Origin = rayOrigin;
        ray.TMin = epsilon;
        ray.TMax = segmentLength - endpointEpsilon;
        ray.Direction = segment / segmentLength;

        RayQuery<RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES |
                 RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
        let rayFlags = RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES |
                       RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH;

        q.TraceRayInline(Bindless.GetGpuscene().GetTLAS(), rayFlags, visibilityMask, ray);
        q.Proceed();
        return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
    }

    public float EmitterHitTolerance(float3 position)
    {
        return EPS10;
    }

    // The primary vertex comes from the visibility buffer, so it lies on the LOD level the raster
    // drew, while the proxy's TLAS instance holds the level Task.RayTracingLodSelect picked. For the
    // main view the two are the same level unless r.lod.rayTracingBias asks for a coarser proxy;
    // other views draw at their own levels. Where they differ, rays leaving the drawn surface start
    // inside or just above the traced proxy and shadow themselves, so the origin moves onto the
    // proxy. Only that proxy's triangles are searched, from the visible side down the surface
    // normal and only as far as the two levels' simplification error allows. The search runs along
    // the normal, not the view ray, because that is the direction the error bounds: along a
    // grazing view ray the gap between two levels grows without limit, which is exactly where the
    // silhouettes of a coarser level sit.
    public float3 ResolvePrimaryOrigin(int2 pixel, float3 position, float3 normal,
                                       float3 viewDirection, float surfaceOffset)
    {
        let scene = Bindless.GetGpuscene();
        const uint2 visibilityId = Visibility.Load(pixel, scene.CustomData0);
        if (!Visibility.IsValid(visibilityId))
        {
            return position;
        }
        const uint proxyIndex = Visibility.ProxyIndex(visibilityId);
        const uint drawnLod = min(Visibility.LodLevel(visibilityId), uint(MAX_MODEL_LOD_COUNT) - 1u);
        const uint tracedLod = min(scene.RayTracingLods[proxyIndex], uint(MAX_MODEL_LOD_COUNT) - 1u);
        if (drawnLod == tracedLod)
        {
            return position;
        }

        const NodeProxy node = scene.Nodes[proxyIndex];
        const ModelData model = scene.Offsets[node.modelId];
        const float worldScale = max(max(length(mul(node.worldTS, float4(1, 0, 0, 0)).xyz),
                                         length(mul(node.worldTS, float4(0, 1, 0, 0)).xyz)),
                                     length(mul(node.worldTS, float4(0, 0, 1, 0)).xyz));
        // meshopt reports the quadric error of its collapses, which tracks but does not bound how
        // far a face can bulge from the original: keep a generous margin.
        const float window = (model.lodError[drawnLod] + model.lodError[tracedLod]) * worldScale * 4.0f + EPS2;
        const float3 drawnSurface = position + viewDirection * surfaceOffset;
        const float3 visibleNormal = dot(normal, viewDirection) < 0.0f ? normalize(normal) : -normalize(normal);

        RayDesc ray;
        ray.Origin = drawnSurface + visibleNormal * window;
        ray.Direction = -visibleNormal;
        ray.TMin = 0.0f;
        ray.TMax = window * 2.0f;

        RayQuery<RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES | RAY_FLAG_FORCE_NON_OPAQUE> q;
        let rayFlags = RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES | RAY_FLAG_FORCE_NON_OPAQUE;
        q.TraceRayInline(scene.GetTLAS(), rayFlags, visibilityMask, ray);
        while (q.Proceed())
        {
            // Instance i is NodeProxy i; any other instance in the window is a different object.
            if (q.CandidateInstanceIndex() == proxyIndex)
            {
                q.CommitNonOpaqueTriangleHit();
            }
        }
        if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT)
        {
            return position;
        }
        // The topmost proxy surface over the drawn point, with the caller's standoff kept.
        return ray.Origin + ray.Direction * q.CommittedRayT() - viewDirection * surfaceOffset;
    }

    public bool TraceRay(float3 rayOrigin, float3 rayDir, float maxDistance, inout Vertex outVertex, inout NodeProxy outNode, inout float4 inoutRayColor, out float outHitDist)
    {
        RayDesc ray;
        ray.Origin = rayOrigin;
        ray.TMin = EPS;
        ray.Direction = rayDir;
        ray.TMax = maxDistance;
        RayQuery<RAY_FLAG_NONE> q;
        let rayFlags = RAY_FLAG_NONE;

        q.TraceRayInline(
            Bindless.GetGpuscene().GetTLAS(),
            rayFlags,
            visibilityMask,
            ray);

        q.Proceed();
        outHitDist = 0;
        if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
        {
            float t = q.CommittedRayT();
            outHitDist = t;

            float2 TwoBaryCoords = q.CommittedRayBarycentrics();
            float3 BaryCoords = float3(1.0 - TwoBaryCoords.x - TwoBaryCoords.y, TwoBaryCoords.x, TwoBaryCoords.y);

            const uint instanceIndex = q.CommittedRayInstanceId();
            outNode = Bindless.GetGpuscene().Nodes[instanceIndex];
            outNode.instanceId = q.CommittedRayInstanceCustomIndex();
            const ModelData offsets = Bindless.GetGpuscene().Offsets[outNode.modelId];
            // The primitive index counts within the BLAS this instance was pointed at this frame,
            // which is the LOD level Task.RayTracingLodSelect recorded for it -- not always LOD0.
            const uint tracedLod = min(Bindless.GetGpuscene().RayTracingLods[instanceIndex],
                                       uint(MAX_MODEL_LOD_COUNT) - 1u);
            const uint indexOffset = offsets.lodIndexOffset[tracedLod] + q.CommittedPrimitiveIndex() * 3;
            const uint vertexOffset = offsets.vertexOffset;
            const Vertex v0 = UnpackVertex(Bindless.GetGpuscene().Vertices[vertexOffset + Bindless.GetGpuscene().Indices[indexOffset]]);
            const Vertex v1 = UnpackVertex(Bindless.GetGpuscene().Vertices[vertexOffset + Bindless.GetGpuscene().Indices[indexOffset + 1]]);
            const Vertex v2 = UnpackVertex(Bindless.GetGpuscene().Vertices[vertexOffset + Bindless.GetGpuscene().Indices[indexOffset + 2]]);
            outVertex.MaterialIndex = FetchMaterialId(outNode, v0.MaterialIndex);
            outVertex.Normal = normalize(TransformAffineNormal(
                outNode.worldTS, Mix(v0.Normal, v1.Normal, v2.Normal, BaryCoords)));
            outVertex.TexCoord = Mix(v0.TexCoord, v1.TexCoord, v2.TexCoord, BaryCoords);
            outVertex.Position = rayOrigin + rayDir * t;// * (t - EPS2);
            return true;
        }
        return false;
    }
}

// Paired with the instance masks in VulkanBaseRenderer.
public typealias FHardwareRayTracer = FMaskedHardwareRayTracer<0xff, 0x01>;
public typealias FHardwareBakeRayTracer = FMaskedHardwareRayTracer<0x08, 0x04>;
public struct FSoftwareRayTracer : IRayTracer
{
    public bool TraceOcclusion(float3 rayOrigin, float3 rayDir)
    {
        float3 offsetPos = rayOrigin;

        if (DDARayTracer.TraceOcclusion(offsetPos, rayDir))
        {
            return true;
        }

        return false;
    }
    public bool TraceSegment(float3 rayOrigin, float3 rayTarget, float epsilon)
    {
        return DDARayTracer.TraceSegment(rayOrigin, rayTarget, epsilon);
    }
    // Voxel / probe / screen-space tracing never sees triangles, so there is no LOD to reconcile.
    public float3 ResolvePrimaryOrigin(int2 pixel, float3 position, float3 normal,
                                       float3 viewDirection, float surfaceOffset)
    {
        return position;
    }
    public float3 GetAreaLightShadowOrigin(float3 position, float3 normal, float3 lightPosition,
                                           float minimumNormalOffset)
    {
        return DDARayTracer.GetAreaLightShadowOrigin(
            position, normal, lightPosition, minimumNormalOffset);
    }
    public bool TraceAreaLightSegment(float3 receiver, float3 rayOrigin, float3 rayTarget, float epsilon,
                                      uint targetLightIndex)
    {
        return DDARayTracer.TraceAreaLightSegment(receiver, rayOrigin, rayTarget, epsilon, targetLightIndex);
    }
    // Screen-space hits sit on the depth buffer; the voxel walk's are the looser bound.
    public float EmitterHitTolerance(float3 position)
    {
        return DDARayTracer.EmitterHitTolerance(position);
    }
    public bool TraceRay(float3 rayOrigin, float3 rayDir, float maxDistance, inout Vertex outVertex, inout NodeProxy outNode, inout float4 inoutRayColor, out float outHitDist)
    {
        if (maxDistance <= 0.0f)
        {
            outHitDist = 0.0f;
            return false;
        }

        float3 offsetPos = rayOrigin;
        UniformBufferObject Camera = Bindless.GetGpuscene().Camera[0];
        float3 viewRayDir = mul(Camera.ModelView, float4(rayDir, 0.0f)).xyz;
        float clampedTraceDistance = min(maxDistance, FAST_MAX_TRACE_DISTANCE);

        // Near field tracing parameters
        const float longDistanceInit = 0.5; // Far field starting distance (to avoid self-intersection)
        const float depthToleration = 0.2;         // Near field depth toleration
        const bool allowScreenSpaceTrace = (viewRayDir.z < -0.05f);

        if (allowScreenSpaceTrace &&
            Common.TraceInScreenSpace(offsetPos, rayDir, min(longDistanceInit, clampedTraceDistance), depthToleration, outVertex.Position, outVertex.Normal, outVertex.MaterialIndex))
        {
            outVertex.TexCoord = float2(0.5, 0.5);
            outHitDist = distance(outVertex.Position, rayOrigin);
            return true;
        }

        // use dda directly
        // offsetPos = offsetPos + rayDir * longDistanceInit; no need to offset, dda tracing will handle it
        if (DDARayTracer.TraceRay(offsetPos, rayDir, clampedTraceDistance, outVertex, outNode, inoutRayColor, outHitDist))
        {
            return true;
        }

        outHitDist = 0;
        return false;
    }

    FHiVoxelDDARayTracer DDARayTracer;
}
