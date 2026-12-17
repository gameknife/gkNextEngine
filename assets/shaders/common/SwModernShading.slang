#ifndef GK_NEXT_SW_MODERN_SHADING_SLANG
#define GK_NEXT_SW_MODERN_SHADING_SLANG

// Deferred raster shading for the SoftwareModern family, shared by the scheduler bucket entries
// (Core.SwModernStandard, Core.SwModernNoAmbientStandard, Core.SwModern{Background,Emissive}).
//
// SoftwareModern and SoftwareModernNoAmbient light a surface identically - CSM sun, every finite
// light of the light-grid cell with deterministic area quadrature, a Cook-Torrance lobe - and differ
// only in where the indirect light comes from (ISwModernIndirect below): the sky IBL, or the
// ambient-cube probes. Neither draws a random direction, so neither needs a denoiser; the only
// per-frame variation is the shadow-filter rotation and area-light shadow corner that temporal
// upscaling integrates.
//
// The split is the whole point of the surface refactor: this file knows how to light a resolved
// surface and nothing about where that surface came from. Anything that decodes the visibility
// buffer belongs in Core.SurfaceBuild, never here.
//
// Requires: Shader.Bindless, Shader.PathTracing, Shader.SurfaceBuffer and common/PreProcessor.slang.

#include "common/GTAOUpsample.slang"

float3 FresnelSchlick(float cosTheta, float3 f0)
{
    float f = 1.0f - saturate(cosTheta);
    float f2 = f * f;
    return f0 + (1.0f - f0) * (f2 * f2 * f);
}

float3 FresnelSchlickRoughness(float cosTheta, float3 f0, float roughness)
{
    float f = 1.0f - saturate(cosTheta);
    float f2 = f * f;
    return f0 + (max(float3(1.0f - roughness), f0) - f0) * (f2 * f2 * f);
}

float DistributionGGX(float NoH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = NoH * NoH * (a2 - 1.0f) + 1.0f;
    return a2 / max(M_PI * denom * denom, 1e-5f);
}

float GeometrySchlickGGX(float NoV, float roughness)
{
    float r = roughness + 1.0f;
    float k = (r * r) * 0.125f;
    return NoV / max(NoV * (1.0f - k) + k, 1e-5f);
}

float GeometrySmith(float NoV, float NoL, float roughness)
{
    return GeometrySchlickGGX(NoV, roughness) * GeometrySchlickGGX(NoL, roughness);
}

float3 DielectricF0(float refractionIndex)
{
    float f = (refractionIndex - 1.0f) / max(refractionIndex + 1.0f, 1e-5f);
    return float3(f * f);
}

// Cook-Torrance specular, shared by the sun and every finite light so both analytic light types
// reflect off a surface the same way.
float3 SpecularBRDF(float3 N, float3 V, float3 L, float NoV, float NoL, float roughness, float3 f0)
{
    const float3 H = normalize(V + L);
    const float NoH = max(dot(N, H), 0.0f);
    const float VoH = max(dot(V, H), 0.0f);
    const float D = DistributionGGX(NoH, roughness);
    const float G = GeometrySmith(NoV, NoL, roughness);
    const float3 F = FresnelSchlick(VoH, f0);
    return (D * G * F) / max(4.0f * NoV * NoL, 1e-5f);
}

// Perceived brightness a light lands on the receiver before shadowing, used both to skip lights
// that cannot change the pixel and to rank which ones deserve a screen-space shadow trace.
float LightContribution(float3 incidentWeight, float NoL)
{
    return dot(incidentWeight * NoL, float3(0.2126f, 0.7152f, 0.0722f));
}

// A 2x2 Gauss-Legendre rule integrates a rectangular emitter over its actual p0/p1/p3
// footprint. Unlike a centre sample, these four directions produce near-field diffuse falloff and
// a spatial penumbra while remaining deterministic for the temporal pass.
float2 AreaLightQuadratureUV(uint sampleIndex)
{
    const float low = 0.2113248654f;
    const float high = 0.7886751346f;
    return float2((sampleIndex & 1u) != 0u ? high : low,
                  (sampleIndex & 2u) != 0u ? high : low);
}

// Each pixel starts at a decorrelated corner and rotates through all four quadrature samples.
// Native TAAU integrates the resulting binary visibility into a stable penumbra. Without temporal
// jitter use the centre so a non-temporal renderer gets a stable, conservative approximation.
float2 AreaLightShadowUV(uint2 pixel, uint frame, bool temporalDither)
{
    if (!temporalDither)
    {
        return float2(0.5f);
    }
    const float seed = dot(float2(pixel), float2(0.06711056f, 0.00583715f));
    const uint spatialOffset = uint(frac(52.9829189f * frac(seed)) * 4.0f);
    return AreaLightQuadratureUV((spatialOffset + frame) & 3u);
}

float3 MaterialF0(Material material, float3 albedo, float metalness)
{
    // A Mixture keeps the historical 0.04 unless its IOR was authored (gk_material ior):
    // matching IOR 1.45 exactly would shift every existing glossy surface slightly.
    const bool authoredIor = material.MaterialModel == MaterialMixture &&
                             abs(material.RefractionIndex - 1.45f) > 1e-3f;
    float3 dielectricF0 = material.MaterialModel == MaterialDielectric || authoredIor
        ? DielectricF0(max(material.RefractionIndex, 1.0f))
        : float3(0.04f);
    return lerp(dielectricF0, albedo, metalness);
}

float4 VisibleBackground(float3 direction)
{
    return Common.SampleVisibleBackground(direction);
}

// A surface resolved far enough to be lit, as Core.SurfaceBuild left it.
struct FSwModernShadingInput
{
    float3 Position;
    float3 Normal;      // world shading normal, normal map already applied
    float Roughness;    // perceptual, MRA already applied
    float Metalness;    // effective, MRA and material-model override already applied
    float4 Albedo;      // base color, diffuse texture already multiplied in
    uint MaterialId;    // resolved GPUScene material index
    // GTAO multiplier for the indirect diffuse term, strength already applied. GTAO runs before
    // shading, so the caller upsamples it here and Process.GTAOCompose never does.
    float AmbientOcclusion;
    // Shadow-terminator lift along Normal for the sun shadow lookup (Shader/SurfaceBuffer.slang).
    float TerminatorOffset;
};

struct FSwModernShadingOutput
{
    float4 Diffuse; // RT_SINGLE_DIFFUSE payload: direct + specular (+ transmission), or sky/emitter
    float4 Ambient; // RT_AMBIENT payload: indirect diffuse, GTAO already applied
};

// Where a surface's indirect light comes from: the one thing the two renderers do differently.
// Every method returns incident radiance before any BSDF weight.
interface ISwModernIndirect
{
    // Cosine-convolved radiance arriving around `normal` (irradiance / pi).
    float3 Diffuse(float3 position, float3 normal);
    // Radiance arriving along `direction`, prefiltered to `roughness`. `normal` is the surface's.
    float3 Specular(float3 position, float3 normal, float3 direction, float roughness);
    // Radiance arriving through a transmissive surface along `direction`; zero when the source has
    // no notion of what lies behind the surface.
    float3 Transmission(float3 position, float3 direction, float roughness);
}

// SoftwareModernNoAmbient: the sky IBL, occluded only by the GTAO the caller applies to diffuse.
struct FSkyIndirect : ISwModernIndirect
{
    float3 Diffuse(float3 position, float3 normal)
    {
        return Common.SampleSkyDiffuse(normal);
    }

    float3 Specular(float3 position, float3 normal, float3 direction, float roughness)
    {
        return Bindless.GetGpuscene().Camera[0].HasSky
            ? Common.SampleSkyRadiance(direction, roughness).rgb
            : float3(0.0f);
    }

    float3 Transmission(float3 position, float3 direction, float roughness)
    {
        return float3(0.0f);
    }
}

// SoftwareModern: the ambient-cube probes supply the bounce and how much of the sky is visible, the
// sky IBL supplies what the visible sky looks like (the probes keep only an isotropic average of
// it). One trilinear gather per query at a fixed position and direction - no scattered ray, no
// position jitter, no random sky test - so the term is exactly as stable as the probes are.
struct FAmbientCubeIndirect : ISwModernIndirect
{
    // Lift off the surface before the gather, in cells of the cascade that holds the point. A full
    // cell puts the lower layer of the trilinear corners above the surface: a corner probe under
    // it sees no sky through its upward face, and at half a cell flat open ground came out a third
    // darker than its sky. The tracing renderers hid that behind a randomised visibility threshold.
    float SurfaceOffsetCells;

    float3 Lift(float3 position, float3 normal)
    {
        return position + normal * (SurfaceOffsetCells * GetAmbientCubeUnitAtPosition(position));
    }

    float3 Gather(float3 position, float3 direction, float roughness)
    {
        const float4 probe =
            interpolateAmbientCubes<IndirectSkyVisibilityAmbientCubeSampler>(position, direction);
        const float3 sky = Bindless.GetGpuscene().Camera[0].HasSky
            ? Common.SampleSkyRadiance(direction, roughness).rgb
            : float3(0.0f);
        return probe.rgb + sky * probe.a;
    }

    // The probe faces already hold cosine-weighted bounce light; the sky they let through is
    // cosine-convolved from its SH rather than read as one blurred direction.
    float3 Diffuse(float3 position, float3 normal)
    {
        const float4 probe = interpolateAmbientCubes<IndirectSkyVisibilityAmbientCubeSampler>(
            Lift(position, normal), normal);
        return probe.rgb + Common.SampleSkyDiffuse(normal) * probe.a;
    }

    float3 Specular(float3 position, float3 normal, float3 direction, float roughness)
    {
        return Gather(Lift(position, normal), direction, roughness);
    }

    float3 Transmission(float3 position, float3 direction, float roughness)
    {
        return Gather(position, direction, roughness);
    }
}

// Background shading method: the sky the primary ray escaped into. Its own scheduler bucket.
FSwModernShadingOutput ShadeSwModernBackground(float3 primaryRayDir)
{
    FSwModernShadingOutput result;
    result.Diffuse = VisibleBackground(primaryRayDir);
    result.Ambient = float4(0, 0, 0, 0);
    return result;
}

// Emissive shading method: emitted radiance, no BRDF, no lights, no ambient. Its own scheduler
// bucket, and the reason Background/Emissive were the first real buckets - they already existed as
// early-outs inside every Core Shading kernel.
FSwModernShadingOutput ShadeSwModernEmissive(float4 albedo)
{
    FSwModernShadingOutput result;
    result.Diffuse = min(albedo, float4(1000, 1000, 1000, 1));
    result.Ambient = float4(0, 0, 0, 0);
    return result;
}

// Standard shading method: indirect light + finite lights + sun, with a Cook-Torrance specular
// lobe. Contains no miss and no emissive branch, which is exactly what the scheduler buys.
FSwModernShadingOutput ShadeSwModernStandard<TIndirect : ISwModernIndirect>(
    FSwModernShadingInput surface, int2 pixel, TIndirect indirect)
{
    let Camera = Bindless.GetGpuscene().Camera[0];
    const float3 eye = mul(Camera.ModelViewInverse, float4(0, 0, 0, 1)).xyz;
    const Material material = Bindless.GetGpuscene().GetMaterial(surface.MaterialId);

    FSwModernShadingOutput result;
    result.Diffuse = float4(0, 0, 0, 1);
    result.Ambient = float4(0, 0, 0, 0);

    float4 specularColor = float4(0);
    const float3 N = normalize(surface.Normal);
    const float3 V = normalize(eye - surface.Position);
    const float3 R = reflect(-V, N);
    const float roughness = clamp(surface.Roughness, 0.04f, 1.0f);
    const float metalness = saturate(surface.Metalness);

    const float3 albedo = Camera.DebugDraw_Lighting ? float3(1.0f, 1.0f, 1.0f) : surface.Albedo.rgb;
    const float3 f0 = MaterialF0(material, albedo, metalness);
    const float NoV = max(dot(N, V), 0.001f);
    const float subsurface = MaterialSubsurface(material);
    const float sheen = MaterialSheen(material);
    const float3 kS = FresnelSchlickRoughness(NoV, f0, roughness);
    float3 kD = (1.0f - kS) * (1.0f - metalness);
    if (material.MaterialModel == MaterialDielectric)
    {
        kD = float3(0.0f);
    }

    float3 direct = float3(0);

    // Indirect light. GTAO occludes the indirect diffuse and nothing else: applying it here rather
    // than to the composed total keeps CSM sun light, specular and emissive out of its reach.
    const float3 ambient = kD * albedo * indirect.Diffuse(surface.Position, N);
    result.Ambient = float4(ambient * surface.AmbientOcclusion, 1.0f);
    specularColor.rgb += indirect.Specular(surface.Position, N, R, roughness) * kS;
    if (material.MaterialModel == MaterialDielectric)
    {
        // A dielectric has no diffuse lobe (kD is zero); what it lets through takes that place.
        // Thin-surface approximation: one refraction, no exit interface.
        const float3 T = refract(-V, N, 1.0f / max(material.RefractionIndex, 1.0f));
        if (dot(T, T) > 1e-6f)
        {
            direct += (1.0f - kS) * albedo *
                      indirect.Transmission(surface.Position, normalize(T), roughness);
        }
    }

    // Finite lights (GPUScene LightObjects, point or quad emitters). Point lights retain a
    // single delta sample. Quad lights use deterministic 2x2 Gaussian quadrature across
    // p0/p1/p3, so their declared extent and orientation affect diffuse, GGX highlights,
    // falloff and the optional coarse screen-space penumbra.
    GPUScene lightScene = Bindless.GetGpuscene();
    if (Camera.LightCount > 0 && lightScene.SoftMeshShader.Lights != 0)
    {
        const float shadowDistance = max(Camera.LightObjectShadowDistance, 0.0f);
        const bool traceShadow =
            Camera.LightObjectScreenSpaceShadow && shadowDistance > 0.0f &&
            Camera.LightObjectMaxShadowedLights > 0u;

        // Resolve the lights that matter here once. Inside the light grid this is a
        // bounded set; outside every cascade the cell reports a global fallback and both
        // loops below degrade to the full scene, which stays correct but unaccelerated.
        const Common.FLightCell lightCell = Common.GetLightCell(surface.Position);

        // Shadow marching dominates this pass. Select exactly the two strongest lights at
        // this pixel instead of using a relative threshold that can admit every similarly
        // bright light in a cell. Lighting still sums the full cell; only visibility is
        // budgeted. The ranking stays per pixel because cell-centre ordering is too coarse
        // near cell borders.
        uint shadowLight0 = 0xFFFFFFFFu;
        uint shadowLight1 = 0xFFFFFFFFu;
        float shadowWeight0 = 0.0f;
        float shadowWeight1 = 0.0f;
        if (traceShadow)
        {
            for (uint probeSlot = 0; probeSlot < lightCell.Count; ++probeSlot)
            {
                const uint probeLightIndex = lightCell.GetLightIndex(probeSlot);
                const uint probeSampleCount =
                    Common.GetLightQuadratureSampleCount(probeLightIndex);
                float3 probeIrradiance = float3(0.0f);
                for (uint probeSample = 0u; probeSample < probeSampleCount; ++probeSample)
                {
                    const float2 probeUV = probeSampleCount == 1u
                        ? float2(0.5f)
                        : AreaLightQuadratureUV(probeSample);
                    float3 probeL;
                    float3 probeIncident;
                    float3 probePosition;
                    if (Common.EvaluateLightIncident(probeLightIndex, probeUV,
                                                     surface.Position, probeL,
                                                     probeIncident, probePosition))
                    {
                        probeIrradiance += probeIncident * (max(dot(N, probeL), 0.0f) +
                                           Common.FoliageDirectWeight(material, N, probeL)) /
                                           float(probeSampleCount);
                    }
                }
                const float probeWeight = LightContribution(probeIrradiance, 1.0f);
                if (probeWeight > shadowWeight0)
                {
                    shadowWeight1 = shadowWeight0;
                    shadowLight1 = shadowLight0;
                    shadowWeight0 = probeWeight;
                    shadowLight0 = probeLightIndex;
                }
                else if (probeWeight > shadowWeight1)
                {
                    shadowWeight1 = probeWeight;
                    shadowLight1 = probeLightIndex;
                }
            }
        }

        for (uint lightSlot = 0; lightSlot < lightCell.Count; ++lightSlot)
        {
            const uint lightIndex = lightCell.GetLightIndex(lightSlot);
            const uint lightSampleCount =
                Common.GetLightQuadratureSampleCount(lightIndex);
            float lightVisibility = 1.0f;
            float foliageVisibility = 1.0f;
            if (traceShadow &&
                (lightIndex == shadowLight0 ||
                 (Camera.LightObjectMaxShadowedLights > 1u && lightIndex == shadowLight1)))
            {
                const float2 shadowUV = lightSampleCount == 1u
                    ? float2(0.5f)
                    : AreaLightShadowUV(uint2(pixel), Camera.TotalFrames,
                                        Camera.PrimaryRayJitter);
                float3 shadowL;
                float3 shadowIncident;
                float3 shadowPosition;
                if (Common.EvaluateLightIncident(lightIndex, shadowUV,
                                                 surface.Position, shadowL,
                                                 shadowIncident, shadowPosition))
                {
                    lightVisibility = Common.ScreenSpaceShadowVisibility(
                        surface.Position, N, shadowPosition, shadowDistance,
                        uint2(pixel), Camera.PrimaryRayJitter);
                    if (Common.FoliageDirectWeight(material, N, shadowL) > 0.0f)
                    {
                        const float3 origin = Common.FoliageShadowOrigin(
                            surface.Position, N, shadowL, material.Reserved3);
                        foliageVisibility = Common.ScreenSpaceShadowVisibility(
                            origin, -N, shadowPosition, shadowDistance,
                            uint2(pixel), Camera.PrimaryRayJitter);
                    }
                }
            }

            for (uint lightSample = 0u; lightSample < lightSampleCount; ++lightSample)
            {
                const float2 lightUV = lightSampleCount == 1u
                    ? float2(0.5f)
                    : AreaLightQuadratureUV(lightSample);
                float3 L;
                float3 incident;
                float3 lightPosition;
                if (!Common.EvaluateLightIncident(lightIndex, lightUV, surface.Position,
                                                  L, incident, lightPosition))
                {
                    continue;
                }

                const float cosL = dot(N, L);
                const float NoL = max(cosL, 0.0f);
                const float3 wrapped = BSDFWrappedDiffuseCosine(cosL, subsurface);
                const float transmission = Common.FoliageDirectWeight(material, N, L);
                const float contribution = LightContribution(incident, max(NoL, wrapped.x) + transmission);
                if (contribution < 1e-4f)
                {
                    continue;
                }

                const float3 radiance =
                    incident * (NoL * lightVisibility / float(lightSampleCount));

                direct += kD * albedo * incident * wrapped *
                          (lightVisibility * M_1_PI / float(lightSampleCount));
                specularColor.rgb += incident * BSDFSheen(cosL, NoV, sheen, albedo) *
                                     (lightVisibility / float(lightSampleCount));
                direct += kD * albedo * incident *
                          (transmission * foliageVisibility * M_1_PI / float(lightSampleCount));
                if (lightSampleCount == 1u && NoL > 0.0f)
                {
                    specularColor.rgb +=
                        SpecularBRDF(N, V, L, NoV, NoL, roughness, f0) * radiance;
                }
            }

            if (lightSampleCount > 1u)
            {
                // Glossy area-light response uses a continuous representative point on
                // the declared rectangle. Diffuse and visibility above remain integrated
                // over its area; separating the two prevents four discrete GGX highlights.
                const float2 specularUV =
                    Common.GetAreaLightSpecularUV(lightIndex, surface.Position, R);
                float3 specularL;
                float3 specularIncident;
                float3 specularPosition;
                if (Common.EvaluateLightIncident(lightIndex, specularUV,
                                                 surface.Position, specularL,
                                                 specularIncident, specularPosition))
                {
                    const float specularNoL = max(dot(N, specularL), 0.0f);
                    const float specularContribution =
                        LightContribution(specularIncident, specularNoL);
                    if (specularContribution >= 1e-4f)
                    {
                        const float3 specularRadiance =
                            specularIncident * (specularNoL * lightVisibility);
                        specularColor.rgb += SpecularBRDF(
                            N, V, specularL, NoV, specularNoL, roughness, f0) *
                            specularRadiance;
                    }
                }
            }
        }
    }

    // 太阳：Lambert + CSM 阴影
    if (Camera.HasSun)
    {
        float3 L = normalize(Camera.SunDirection.xyz);
        const float cosL = dot(L, N);
        float NoL = max(cosL, 0.0f);
        float viewDist = -mul(Camera.ModelView, float4(surface.Position, 1.0f)).z;
        float shadow = Common.SampleSunShadowCSM(
            surface.Position + N * surface.TerminatorOffset, N, viewDist);
        float3 sunRadiance = Camera.SunColor.rgb * (NoL * shadow);

        direct += kD * albedo * Camera.SunColor.rgb * BSDFWrappedDiffuseCosine(cosL, subsurface) *
                  (shadow * M_1_PI);
        specularColor.rgb += Camera.SunColor.rgb * BSDFSheen(cosL, NoV, sheen, albedo) * shadow;
        specularColor.rgb += SpecularBRDF(N, V, L, NoV, NoL, roughness, f0) * sunRadiance;
        const float transmission = Common.FoliageDirectWeight(material, N, L);
        if (transmission > 0.0f)
        {
            const float3 origin = Common.FoliageShadowOrigin(surface.Position, N, L, material.Reserved3);
            const float visibility = Common.SampleSunShadowCSM(origin, -N, viewDist);
            direct += kD * albedo * Camera.SunColor.rgb * (transmission * visibility * M_1_PI);
        }
    }

    // Direct sun, specular and transmission stay out of GTAO's reach (see result.Ambient above).
    result.Diffuse = float4(direct + specularColor.rgb, 1.0f);
    return result;
}

// Standard-bucket entry shared by both renderers: loads the surface Core.SurfaceBuild resolved,
// upsamples GTAO, shades with `indirect` and stores both lighting channels.
void ShadeSwModernStandardPixel<TIndirect : ISwModernIndirect>(int2 pixel, TIndirect indirect)
{
    let Camera = Bindless.GetGpuscene().Camera[0];
    const uint viewBase = Bindless.GetGpuscene().CustomData0;

    const uint2 size = Surface.Dimensions(viewBase);
    const Surface.FSurfaceShading s = Surface.LoadShading(viewBase, pixel);

    FSwModernShadingInput shadingInput;
    shadingInput.Position = Surface.ReconstructPosition(
        Camera.ProjectionInverse, Camera.ModelViewInverse, pixel, size, s.Depth);
    shadingInput.Normal = s.Normal;
    shadingInput.Roughness = s.Roughness;
    shadingInput.Metalness = s.Metalness;
    shadingInput.Albedo = s.Albedo;
    shadingInput.MaterialId = s.MaterialId;
    shadingInput.TerminatorOffset = s.TerminatorOffset;
    // GTAO is upsampled and applied here, not at compose time. The nine-tap bilateral is more
    // expensive inside an already register-heavy shading kernel, but this kernel only runs on the
    // pixels the shading rate actually claims, while compose runs on every pixel.
    shadingInput.AmbientOcclusion = GTAOSkyOcclusion(Camera, pixel, size, s.Depth, s.Normal);

    const FSwModernShadingOutput lighting = ShadeSwModernStandard(shadingInput, pixel, indirect);
    Bindless.GetViewStorageTexture<float4>(Bindless.RT_SINGLE_DIFFUSE).Store(pixel, lighting.Diffuse);
    Bindless.GetViewStorageTexture<float4>(Bindless.RT_AMBIENT).Store(pixel, lighting.Ambient);
}

#endif
