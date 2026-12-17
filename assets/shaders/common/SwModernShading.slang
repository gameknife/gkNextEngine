#ifndef GK_NEXT_SW_MODERN_SHADING_SLANG
#define GK_NEXT_SW_MODERN_SHADING_SLANG

// Deferred raster shading for the SoftwareModern family, shared by the scheduler bucket entries
// (Core.SwModernStandard, Core.SwModernNoAmbientStandard, Core.SwModern{Background,Emissive}).
//
// SoftwareModern and SoftwareModernNoAmbient light a surface identically - CSM sun, every finite
// light of the light-grid cell with deterministic area quadrature, the path tracer's BSDF - and differ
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

// Roughness floor for the analytic lights. A point light has no extent to widen a near-mirror
// lobe over, so below this its highlight collapses to an aliasing single-pixel spark; the sun and
// area lights are widened by their own size on top of it (DiskLightSpecular).
static const float SW_MODERN_MIN_ROUGHNESS = 0.04f;

// Split-sum environment BRDF, analytic fit (Karis, "Physically Based Shading on Mobile"): the
// directional albedo of the GGX lobe as f0 * x + f90 * y.
float2 EnvironmentBRDF(float NoV, float roughness)
{
    const float4 c0 = float4(-1.0f, -0.0275f, -0.572f, 0.022f);
    const float4 c1 = float4(1.0f, 0.0425f, 1.04f, -0.04f);
    const float4 r = roughness * c0 + c1;
    const float a004 = min(r.x * r.x, exp2(-9.28f * NoV)) * r.x + r.y;
    return float2(-1.04f, 1.04f) * a004 + r.zw;
}

// Directional albedo of the surface's specular lobe: the share of light arriving from every
// direction that it reflects, and so what it withholds from whatever lies beneath it (the
// diffuse lobe of a Mixture, the refracted ray of a Dielectric). f90 is the Schlick edge of
// BSDFFresnelConductorF82; a Lambertian has no specular lobe at all, as in EvaluateSurfaceBSDF.
float3 SpecularDirectionalAlbedo(FBSDFContext context, float NoV)
{
    if (context.MaterialModel == MaterialLambertian)
    {
        return float3(0.0f);
    }
    const float3 f0 = BSDFMaterialF0(context);
    const float alpha = context.PerceptualRoughness * context.PerceptualRoughness;
    const float3 f90 = lerp(float3(1.0f), f0, alpha);
    const float2 scaleBias = EnvironmentBRDF(NoV, context.PerceptualRoughness);
    return saturate(f0 * scaleBias.x + f90 * scaleBias.y);
}

// Specular reflection of a disk-shaped light of angular radius asin(sinAngularRadius) around
// `centerDirection`, per unit irradiance from it. Evaluated at the point of the disk closest to
// the mirror direction (Karis 2013, representative point), with the lobe normalised as if widened
// to alpha + sinAngularRadius / 2: a lobe much wider than the disk keeps the point-light answer,
// and a mirror reflects the disk at its own radiance, E / solid angle.
float3 DiskLightSpecular(FBSDFContext context, float3 R, float3 centerDirection,
                         float sinAngularRadius)
{
    const float3 toCenter = normalize(centerDirection);
    float3 L = toCenter;
    if (sinAngularRadius > 0.0f)
    {
        const float cosAngularRadius = sqrt(max(1.0f - sinAngularRadius * sinAngularRadius, 0.0f));
        const float cosToCenter = dot(R, toCenter);
        const float3 perpendicular = R - cosToCenter * toCenter;
        const float perpendicularLength = length(perpendicular);
        if (cosToCenter >= cosAngularRadius)
        {
            L = R;
        }
        else if (perpendicularLength > 1e-5f)
        {
            L = normalize(toCenter * cosAngularRadius +
                          perpendicular * (sinAngularRadius / perpendicularLength));
        }
    }
    const float NoL = dot(context.Normal, L);
    if (NoL <= 0.0f)
    {
        return float3(0.0f);
    }
    const FBSDFEval eval = EvaluateSurfaceBSDF(context, L);
    const float alpha = max(context.PerceptualRoughness * context.PerceptualRoughness,
                            BSDF_MIN_ROUGHNESS * BSDF_MIN_ROUGHNESS);
    const float widenedAlpha = alpha + 0.5f * sinAngularRadius;
    const float normalization = (alpha / widenedAlpha) * (alpha / widenedAlpha);
    return eval.Specular * (NoL * normalization);
}

// Diffuse lobe weight (albedo-demodulated, cosine excluded) for one light direction, including the
// subsurface wrap a Mixture takes past its terminator - the same split EvaluateLightDirectSample
// and AccumulateSunBSDF make.
float3 DiffuseLobeWeight(FBSDFContext context, FBSDFEval eval, float cosL)
{
    return cosL > 0.0f ? eval.DiffuseDemodulated : BSDFWrapDiffuseWeight(context);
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
    // Diffuse and Specular together, for a source that can share work between them.
    void DiffuseAndSpecular(float3 position, float3 normal, float3 direction, float roughness,
                            out float3 diffuse, out float3 specular);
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

    // SampleSkyRadiance is zero without an HDR sky or an atmosphere; HasSky alone says nothing
    // about the atmosphere.
    float3 Specular(float3 position, float3 normal, float3 direction, float roughness)
    {
        return Common.SampleSkyRadiance(direction, roughness).rgb;
    }

    void DiffuseAndSpecular(float3 position, float3 normal, float3 direction, float roughness,
                            out float3 diffuse, out float3 specular)
    {
        diffuse = Diffuse(position, normal);
        specular = Specular(position, normal, direction, roughness);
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
        return probe.rgb + Common.SampleSkyRadiance(direction, roughness).rgb * probe.a;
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

    // One gather for both: the two reads differ only in direction, so they share the corner fetches.
    void DiffuseAndSpecular(float3 position, float3 normal, float3 direction, float roughness,
                            out float3 diffuse, out float3 specular)
    {
        float4 specularProbe;
        const float4 diffuseProbe = interpolateAmbientCubes2<IndirectSkyVisibilityAmbientCubeSampler>(
            Lift(position, normal), normal, direction, specularProbe);
        diffuse = diffuseProbe.rgb + Common.SampleSkyDiffuse(normal) * diffuseProbe.a;
        specular = specularProbe.rgb + Common.SampleSkyRadiance(direction, roughness).rgb * specularProbe.a;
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

// Standard shading method: indirect light + finite lights + sun through the path tracer's BSDF.
// Contains no miss and no emissive branch, which is exactly what the scheduler buys.
FSwModernShadingOutput ShadeSwModernStandard<TIndirect : ISwModernIndirect>(
    FSwModernShadingInput surface, int2 pixel, TIndirect indirect)
{
    let Camera = Bindless.GetGpuscene().Camera[0];
    const float3 eye = mul(Camera.ModelViewInverse, float4(0, 0, 0, 1)).xyz;
    const Material material = Bindless.GetGpuscene().GetMaterial(surface.MaterialId);

    FSwModernShadingOutput result;
    result.Diffuse = float4(0, 0, 0, 1);
    result.Ambient = float4(0, 0, 0, 1);

    // The surface as the path tracer's BSDF sees it (common/BSDF.slang): Smith height-correlated
    // shadowing, F82 Fresnel, f0 from the material IOR, the diffuse lobe weighted by 1 - F(VoH),
    // and no specular lobe on a Lambertian. Sharing it leaves visibility and the source of
    // indirect light as the only differences between the two renderers.
    const float3 albedo = Camera.DebugDraw_Lighting ? float3(1.0f, 1.0f, 1.0f) : surface.Albedo.rgb;
    const float3 V = normalize(eye - surface.Position);
    const FBSDFContext bsdf = BuildBSDFContextFromSurface(
        surface.Position, normalize(surface.Normal), -V, material, albedo,
        clamp(surface.Roughness, SW_MODERN_MIN_ROUGHNESS, 1.0f), saturate(surface.Metalness));
    const float3 N = bsdf.Normal;
    const float3 R = reflect(-V, N);
    const float roughness = bsdf.PerceptualRoughness;
    const float NoV = max(dot(N, V), 0.001f);
    const float subsurface = bsdf.Subsurface;
    const float sheen = bsdf.Sheen;
    const bool hasDiffuseLobe = material.MaterialModel == MaterialMixture ||
                                material.MaterialModel == MaterialLambertian;

    float3 specular = float3(0);
    float3 direct = float3(0);

    // Indirect light, split by the specular lobe's directional albedo: what it reflects comes from
    // the mirror direction, what it lets through reaches the diffuse lobe (or, for a dielectric,
    // the refracted ray). GTAO occludes the indirect diffuse and nothing else: applying it here
    // rather than to the composed total keeps CSM sun light, specular and emissive out of its reach.
    const float3 specularAlbedo = SpecularDirectionalAlbedo(bsdf, NoV);
    const float3 transmittedWeight = 1.0f - specularAlbedo;
    const bool hasIndirectSpecular = any(specularAlbedo > float3(0.0f));
    float3 indirectDiffuse = float3(0.0f);
    float3 indirectSpecular = float3(0.0f);
    if (hasDiffuseLobe && hasIndirectSpecular)
    {
        indirect.DiffuseAndSpecular(surface.Position, N, R, roughness, indirectDiffuse, indirectSpecular);
    }
    else if (hasDiffuseLobe)
    {
        indirectDiffuse = indirect.Diffuse(surface.Position, N);
    }
    else if (hasIndirectSpecular)
    {
        indirectSpecular = indirect.Specular(surface.Position, N, R, roughness);
    }
    if (hasDiffuseLobe)
    {
        const float3 ambient = transmittedWeight * (1.0f - bsdf.Metalness) * albedo * indirectDiffuse;
        result.Ambient = float4(ambient * surface.AmbientOcclusion, 1.0f);
    }
    specular += indirectSpecular * specularAlbedo;
    if (material.MaterialModel == MaterialDielectric)
    {
        // Thin-surface approximation: one refraction into the transmitted medium, no exit interface.
        const float3 T = refract(-V, N, bsdf.EtaOutside / bsdf.EtaInside);
        if (dot(T, T) > 1e-6f)
        {
            direct += transmittedWeight * albedo *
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

                const FBSDFEval eval = EvaluateSurfaceBSDF(bsdf, L);
                const float sampleWeight = lightVisibility / float(lightSampleCount);
                direct += albedo * incident * DiffuseLobeWeight(bsdf, eval, cosL) * wrapped *
                          sampleWeight;
                specular += incident * BSDFSheen(cosL, NoV, sheen, albedo) * sampleWeight;
                direct += albedo * incident *
                          (transmission * foliageVisibility * M_1_PI / float(lightSampleCount));
                if (lightSampleCount == 1u)
                {
                    specular += incident * eval.Specular * (NoL * lightVisibility);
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
                    if (LightContribution(specularIncident, specularNoL) >= 1e-4f)
                    {
                        specular += specularIncident * EvaluateSurfaceBSDF(bsdf, specularL).Specular *
                                    (specularNoL * lightVisibility);
                    }
                }
            }
        }
    }

    // Sun: CSM shadow; the 0.25-degree disk widens the highlight of a smooth surface.
    if (Camera.HasSun)
    {
        const float3 L = normalize(Camera.SunDirection.xyz);
        const float cosL = dot(L, N);
        const float viewDist = -mul(Camera.ModelView, float4(surface.Position, 1.0f)).z;
        const float shadow = Common.SampleSunShadowCSM(
            surface.Position + N * surface.TerminatorOffset, N, viewDist);
        if (shadow > 0.0f && cosL > BSDFWrapLimit(subsurface))
        {
            const float3 sunIrradiance = Camera.SunColor.rgb * shadow;
            const FBSDFEval eval = EvaluateSurfaceBSDF(bsdf, L);
            direct += albedo * sunIrradiance * DiffuseLobeWeight(bsdf, eval, cosL) *
                      BSDFWrappedDiffuseCosine(cosL, subsurface);
            specular += sunIrradiance * BSDFSheen(cosL, NoV, sheen, albedo);
            const float sinSunRadius = sqrt(max(1.0f - Common.SunCosAngularRadius() *
                                                       Common.SunCosAngularRadius(), 0.0f));
            specular += sunIrradiance * DiskLightSpecular(bsdf, R, L, sinSunRadius);
        }
        const float transmission = Common.FoliageDirectWeight(material, N, L);
        if (transmission > 0.0f)
        {
            const float3 origin = Common.FoliageShadowOrigin(surface.Position, N, L, material.Reserved3);
            const float visibility = Common.SampleSunShadowCSM(origin, -N, viewDist);
            direct += albedo * Camera.SunColor.rgb * (transmission * visibility * M_1_PI);
        }
    }

    // Direct sun, specular and transmission stay out of GTAO's reach (see result.Ambient above).
    result.Diffuse = float4(direct + specular, 1.0f);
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
