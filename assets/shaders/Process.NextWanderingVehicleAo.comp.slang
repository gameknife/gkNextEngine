import Shader.Bindless;
import Shader.Types;
import Shader.ShadingScheduler;

#include "common/AtmosphereRay.slang"

struct FVehicleOccluder
{
    float4 BellyCenterAndRadius; // xyz = world belly centre, w = conservative bounding radius
    float4 Rotation;             // xyzw = unit quaternion (local -> world)
    float4 HalfExtentsAndHeight; // x = halfLength, y = halfWidth, z = bellyClearance, w = strengthScale
    float4 WheelGeom;            // x = halfTrackZ, y = wheelRadius, z = wheelWidth, w = axleCount (0..4)
    float4 AxleX;                // up to 4 axle local X coordinates relative to belly centre
};

struct FVehicleAoPushConstants
{
    uint4 ViewHeader;
    uint64_t CameraAddress;
    uint64_t OccluderAddress;
    uint OccluderCount;
    float Strength;
    float DirectStrength;
    uint Flags;
};

[[vk::push_constant]] ConstantBuffer<FVehicleAoPushConstants> push;

static const uint kMaxTileOccluders = 64u;
static const uint kFlagNoAmbient = 1u << 0u;
static const float kInvPi = 0.318309886f;

groupshared uint gTileCount;
groupshared uint gTileIndices[kMaxTileOccluders];

float3 QuatRotate(float4 q, float3 v)
{
    const float3 t = 2.0f * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}

float3 QuatRotateInv(float4 q, float3 v)
{
    return QuatRotate(float4(-q.xyz, q.w), v);
}

bool SphereOverlapsTile(float3 center, float radius, UniformBufferObject camera, float2 tileMin, float2 tileMax)
{
    const float4 viewPos = mul(camera.ModelView, float4(center, 1.0f));
    if (viewPos.z > radius)
    {
        return false;
    }
    const float depth = -viewPos.z;
    if (depth <= radius + 0.15f)
    {
        return true;
    }
    const float4 clip = mul(camera.Projection, viewPos);
    if (clip.w <= 1.0e-5f)
    {
        return true;
    }
    const float2 ndc = clip.xy / clip.w;
    const float2 projScale = abs(float2(camera.Projection[0][0], camera.Projection[1][1]));
    const float tanR = radius * rsqrt(max(depth * depth - radius * radius, 1.0e-4f));
    const float2 extent = projScale * tanR + 0.02f;
    return all(ndc + extent >= tileMin) && all(ndc - extent <= tileMax);
}

void EvaluateVehicleOcclusion(
    FVehicleOccluder occ, float3 worldPos, float3 worldNormal, float noAmbientBoost,
    inout float maxDiffuseOcc, inout float maxSpecOcc, inout float maxDirectOcc)
{
    const float3 relWorld = worldPos - occ.BellyCenterAndRadius.xyz;
    const float maxR = occ.BellyCenterAndRadius.w;
    if (dot(relWorld, relWorld) > maxR * maxR)
    {
        return;
    }

    const float3 vehicleUp = QuatRotate(occ.Rotation, float3(0.0f, 1.0f, 0.0f));
    const float nUp = dot(worldNormal, vehicleUp);
    const float normalMask = smoothstep(0.08f, 0.52f, nUp);
    if (normalMask <= 1.0e-4f)
    {
        return;
    }

    const float3 localP = QuatRotateInv(occ.Rotation, relWorld);
    const float hx = occ.HalfExtentsAndHeight.x;
    const float hz = occ.HalfExtentsAndHeight.y;
    const float bellyH = max(occ.HalfExtentsAndHeight.z, 0.20f);
    const float strengthScale = occ.HalfExtentsAndHeight.w;

    // h > 0 means the surface is below the chassis belly; h <= 0 is the chassis/cab itself.
    const float h = -localP.y;
    const float belowChassis = smoothstep(bellyH * 0.16f, bellyH * 0.48f, h);
    const float aboveCutoff = 1.0f - smoothstep(bellyH + 0.85f, bellyH + 2.35f, h);
    const float heightMask = belowChassis * aboveCutoff;
    if (heightMask <= 1.0e-4f)
    {
        return;
    }

    // Smooth boundary fade matching the conservative bounding sphere so tiles never show a seam.
    const float cornerR = min(hz * 0.35f, 0.55f);
    const float2 qOuter = abs(localP.xz) - max(float2(hx, hz) - cornerR, float2(0.05f));
    const float outerSdf = length(max(qOuter, float2(0.0f))) + min(max(qOuter.x, qOuter.y), 0.0f) - cornerR;
    const float maxReach = bellyH * 1.85f + 0.90f;
    const float reachFade = 1.0f - smoothstep(maxReach * 0.62f, maxReach, outerSdf);
    if (reachFade <= 1.0e-4f)
    {
        return;
    }

    // Analytical 2D solid-angle form factor for a finite horizontal slab at height h above the point.
    // Scaling effective height well below h models the tall vertical hull volume (cab, bumpers, bed)
    // blocking low-elevation sky light, not just an infinitely thin belly plate.
    const float hEff = max(h, 0.14f) * 0.58f;
    const float fx = (atan((hx - localP.x) / hEff) + atan((hx + localP.x) / hEff)) * kInvPi;
    const float fz = (atan((hz - localP.z) / hEff) + atan((hz + localP.z) / hEff)) * kInvPi;
    const float bodyCov = saturate(fx * fz);
    const float bodyOcc = (1.0f - pow(1.0f - bodyCov, 1.95f)) * reachFade;

    // Per-wheel tight contact shadow where the tyres meet the ground.
    float wheelOcc = 0.0f;
    const uint axleCount = min(uint(occ.WheelGeom.w + 0.5f), 4u);
    if (axleCount > 0u)
    {
        const float halfTrackZ = occ.WheelGeom.x;
        const float wheelRadius = max(occ.WheelGeom.y, 0.25f);
        const float wheelWidth = max(occ.WheelGeom.z, 0.20f);
        const float dy = abs(h - bellyH);
        const float wheelHeightMask = 1.0f - smoothstep(0.10f, wheelRadius * 0.85f, dy);
        if (wheelHeightMask > 1.0e-4f)
        {
            const float rx = wheelRadius * 0.96f;
            const float rz = wheelWidth * 0.76f + 0.18f;
            const float dz = abs(localP.z) - halfTrackZ;
            const float dzNorm2 = (dz / rz) * (dz / rz);
            if (dzNorm2 < 4.5f)
            {
                const float axles[4] = { occ.AxleX.x, occ.AxleX.y, occ.AxleX.z, occ.AxleX.w };
                [unroll]
                for (uint a = 0u; a < 4u; ++a)
                {
                    if (a >= axleCount)
                    {
                        break;
                    }
                    const float dx = localP.x - axles[a];
                    const float dist2 = (dx / rx) * (dx / rx) + dzNorm2;
                    wheelOcc = max(wheelOcc, exp(-dist2 * 1.25f));
                }
                wheelOcc *= wheelHeightMask * 0.90f;
            }
        }
    }

    const float mask = normalMask * heightMask * strengthScale;
    const float combinedIndirect = saturate(1.0f - (1.0f - bodyOcc) * (1.0f - wheelOcc * 0.85f));
    const float diffuseOcc = saturate(combinedIndirect * noAmbientBoost * mask);
    const float specOcc = saturate(combinedIndirect * 0.95f * mask);

    // Core footprint direct-light attenuation: suppresses unshadowed local lamp / garage light bleed
    // directly beneath the chassis without touching sunlit ground or headlamp cones outside the hull.
    const float2 innerHalf = max(float2(hx, hz) - float2(0.06f, 0.06f) - cornerR, float2(0.05f));
    const float2 qInner = abs(localP.xz) - innerHalf;
    const float innerSdf = length(max(qInner, float2(0.0f))) + min(max(qInner.x, qInner.y), 0.0f) - cornerR;
    const float coreMask = (1.0f - smoothstep(-0.35f, 0.22f, innerSdf)) * smoothstep(0.16f, 0.52f, bodyCov);
    const float directOcc = saturate(max(coreMask, wheelOcc * 0.82f) * push.DirectStrength * mask);

    maxDiffuseOcc = max(maxDiffuseOcc, diffuseOcc);
    maxSpecOcc = max(maxSpecOcc, specOcc);
    maxDirectOcc = max(maxDirectOcc, directOcc);
}

[shader("compute")]
[numthreads(16, 16, 1)]
void main(uint3 pixel : SV_DispatchThreadID, uint3 tile : SV_GroupID, uint thread : SV_GroupIndex)
{
    const int sceneSlot = Bindless.ViewRT(push.ViewHeader.y, Bindless.RT_SCENE_COLOR);
    const uint2 size = Bindless.GetStorageTextureDimensions<float4>(sceneSlot);
    const UniformBufferObject camera = ((UniformBufferObject*)push.CameraAddress)[0];
    if (camera.ShowHeatmap != 0u)
    {
        return;
    }

    if (thread == 0u)
    {
        gTileCount = 0u;
    }
    GroupMemoryBarrierWithGroupSync();

    const uint count = min(push.OccluderCount, kMaxTileOccluders);
    FVehicleOccluder* occluders = (FVehicleOccluder*)push.OccluderAddress;
    const float2 tileMin = float2(tile.xy * 16u) / float2(size) * 2.0f - 1.0f;
    const float2 tileMax = float2((tile.xy + 1u) * 16u) / float2(size) * 2.0f - 1.0f;
    for (uint i = thread; i < count; i += 256u)
    {
        const FVehicleOccluder occ = occluders[i];
        if (SphereOverlapsTile(occ.BellyCenterAndRadius.xyz, occ.BellyCenterAndRadius.w, camera, tileMin, tileMax))
        {
            uint slot;
            InterlockedAdd(gTileCount, 1u, slot);
            if (slot < kMaxTileOccluders)
            {
                gTileIndices[slot] = i;
            }
        }
    }
    GroupMemoryBarrierWithGroupSync();

    if (gTileCount == 0u || any(pixel.xy >= size))
    {
        return;
    }

    if (Scheduler.ShouldSkipPixel(pixel.xy, camera.CheckerboardSparseLighting, true, camera.TotalFrames))
    {
        return;
    }

    const int2 ipos = int2(pixel.xy);
    const int depthSlot = Bindless.ViewRT(push.ViewHeader.y, Bindless.RT_PREV_DEPTHBUFFER);
    const float depth = Bindless.GetStorageTexture<float>(depthSlot)[ipos];
    if (depth < 0.0f || depth > 1.0f)
    {
        return;
    }

    const int normalSlot = Bindless.ViewRT(push.ViewHeader.y, Bindless.RT_NORMAL);
    const float3 rawNormal = Bindless.GetStorageTexture<float4>(normalSlot)[ipos].xyz;
    const float normalLen2 = dot(rawNormal, rawNormal);
    if (normalLen2 < 0.25f)
    {
        return;
    }
    const float3 worldNormal = rawNormal * rsqrt(normalLen2);
    const float3 worldPos = ReconstructWorldPosition(camera, ipos, size, depth);

    const float noAmbientBoost = (push.Flags & kFlagNoAmbient) != 0u ? 1.08f : 1.02f;
    float maxDiffuseOcc = 0.0f;
    float maxSpecOcc = 0.0f;
    float maxDirectOcc = 0.0f;
    const uint tileOccluders = min(gTileCount, kMaxTileOccluders);
    [loop]
    for (uint t = 0u; t < tileOccluders; ++t)
    {
        EvaluateVehicleOcclusion(occluders[gTileIndices[t]], worldPos, worldNormal, noAmbientBoost,
                                 maxDiffuseOcc, maxSpecOcc, maxDirectOcc);
    }

    maxDiffuseOcc = saturate(maxDiffuseOcc * push.Strength);
    maxSpecOcc = saturate(maxSpecOcc * push.Strength);
    maxDirectOcc = saturate(maxDirectOcc * push.Strength);
    if (max(maxDiffuseOcc, max(maxSpecOcc, maxDirectOcc)) <= 1.0e-4f)
    {
        return;
    }

    RWTexture2D<float4> sceneColorTex = Bindless.GetStorageTexture<float4>(sceneSlot);
    const float4 sceneColor = sceneColorTex[ipos];

    if (camera.GTAODebugMode == 1u)
    {
        sceneColorTex[ipos] = float4(sceneColor.rgb * (1.0f - maxDiffuseOcc), sceneColor.a);
        return;
    }

    const float exposure = max(camera.PaperWhiteNit / 40000.0f, 1.0e-6f);
    float fogTransmittance = 1.0f;
    if (camera.AtmosphereParams != 0 && camera.GTAODebugMode == 0u)
    {
        const FAtmosphereParams params = ((FAtmosphereParams*)camera.AtmosphereParams)[0];
        if ((params.Flags & ATMOSPHERE_FLAG_HEIGHT_FOG) != 0u)
        {
            const float3 cameraPos = mul(camera.ModelViewInverse, float4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
            const float3 toSurface = worldPos - cameraPos;
            const float dist = length(toSurface);
            const float3 rayDir = toSurface / max(dist, 1.0e-5f);
            fogTransmittance = HeightFogTransmittance(params, cameraPos, rayDir, dist, false);
        }
    }

    const int ambientSlot = Bindless.ViewRT(push.ViewHeader.y, Bindless.RT_AMBIENT);
    const float3 ambient = max(Bindless.GetStorageTexture<float4>(ambientSlot)[ipos].rgb, float3(0.0f));

    if (camera.GTAODebugMode == 2u)
    {
        const float3 delta = ambient * (maxDiffuseOcc * exposure);
        sceneColorTex[ipos] = float4(max(sceneColor.rgb - delta, float3(0.0f)), sceneColor.a);
        return;
    }

    const int specSlot = Bindless.ViewRT(push.ViewHeader.y, Bindless.RT_SINGLE_SPECULAR);
    const int directSlot = Bindless.ViewRT(push.ViewHeader.y, Bindless.RT_SINGLE_DIFFUSE);
    const float3 indirectSpec = max(Bindless.GetStorageTexture<float4>(specSlot)[ipos].rgb, float3(0.0f));
    const float3 direct = max(Bindless.GetStorageTexture<float4>(directSlot)[ipos].rgb, float3(0.0f));

    // Cap the maximum diffuse ambient reduction so shadowed snow under a truck stays rich rather than pure #000.
    const float3 removed =
        ambient * min(maxDiffuseOcc, 0.92f) +
        indirectSpec * min(maxSpecOcc, 0.92f) +
        direct * min(maxDirectOcc, 0.80f);
    const float3 delta = removed * (exposure * fogTransmittance);
    sceneColorTex[ipos] = float4(max(sceneColor.rgb - delta, float3(0.0f)), sceneColor.a);
}
