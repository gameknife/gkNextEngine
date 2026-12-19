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
// Directional albedo of the surface's specular lobe: the share of light arriving from every
// direction that it reflects, and so what it withholds from whatever lies beneath it (the
// diffuse lobe of a Mixture, the refracted ray of a Dielectric). f90 is the Schlick edge of
// BSDFFresnelConductorF82; a Lambertian has no specular lobe at all, as in EvaluateSurfaceBSDF.
// It includes the light the lobe reflects after several bounces between microfacets
// (BSDFMultipleScatteringScale), as EvaluateSurfaceBSDF does.
float3 SpecularDirectionalAlbedo(FBSDFContext context, float NoV)
{
    if (context.MaterialModel == MaterialLambertian)
    {
        return float3(0.0f);
    }
    const float3 f0 = BSDFMaterialF0(context);
    const float alpha = context.PerceptualRoughness * context.PerceptualRoughness;
    const float3 f90 = lerp(float3(1.0f), f0, alpha);
    const float2 scaleBias = BSDFEnvironmentBRDF(NoV, context.PerceptualRoughness);
    return saturate((f0 * scaleBias.x + f90 * scaleBias.y) *
                    BSDFMultipleScatteringScale(f0, NoV, context.PerceptualRoughness));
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

// The 2x2 Gauss-Legendre points of a rectangular emitter, the points its shadow is tested towards.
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
// A continuous point on the rectangle (R2 over frames) softens the voxel staircase of a world-space
// shadow further, but TAAU leaves it as visible stipple on a still frame; four points stay stable.
float2 AreaLightShadowUV(uint2 pixel, uint frame, bool temporalDither)
{
    if (!temporalDither)
    {
        return float2(0.5f);
    }
    const float seed = dot(float2(pixel), float2(0.06711056f, 0.00583715f));
    const uint spatialOffset = uint(frac(52.9829189f * frac(seed)) * 4.0f);
    // frame + frame / 2 rather than frame: the checkerboard rate shades a pixel on every other
    // frame only, and stepping by two would leave each pixel two of the four points, a static
    // diagonal hatching across every penumbra. This visits all four in any 8 frames at either rate.
    return AreaLightQuadratureUV((spatialOffset + frame + (frame >> 1u)) & 3u);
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
    // RT_SINGLE_SPECULAR payload: indirect specular from the probes or the sky, weighted and
    // occluded. Core.SwModernReflection replaces it wherever a reflected ray finds the scene on
    // screen.
    float4 Specular;
    // RT_SPECULAR_ALBEDO payload (SurfaceBuild leaves that plane to this family): the specular
    // lobe's directional albedo and the perceptual roughness, for Core.SwModernReflection. A
    // negative roughness marks a registered emitter, whose light the direct terms already carry.
    float4 ReflectionWeight;
};

FSwModernShadingOutput NoSwModernShadingOutput()
{
    FSwModernShadingOutput result;
    result.Diffuse = float4(0, 0, 0, 1);
    result.Ambient = float4(0, 0, 0, 1);
    result.Specular = float4(0, 0, 0, 1);
    result.ReflectionWeight = float4(0, 0, 0, 0);
    return result;
}

void StoreSwModernShadingOutput(int2 pixel, FSwModernShadingOutput lighting)
{
    Bindless.GetViewStorageTexture<float4>(Bindless.RT_SINGLE_DIFFUSE).Store(pixel, lighting.Diffuse);
    Bindless.GetViewStorageTexture<float4>(Bindless.RT_AMBIENT).Store(pixel, lighting.Ambient);
    Bindless.GetViewStorageTexture<float4>(Bindless.RT_SINGLE_SPECULAR).Store(pixel, lighting.Specular);
    Bindless.GetViewStorageTexture<float4>(Bindless.RT_SPECULAR_ALBEDO).Store(pixel, lighting.ReflectionWeight);
}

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
    // Radiance arriving at `position` along the refracted `direction`, through a surface of material
    // `materialId`; zero when the source has no notion of what lies behind the surface.
    float3 Transmission(float3 position, float3 direction, float roughness, uint materialId);
    // Whether the source holds a scene that finite-light shadows can be traced through.
    bool HasLightVisibility();
    // Visibility of the point `lightPosition` on light `lightIndex` from a surface, traced through
    // that scene: geometry off screen or behind other surfaces still blocks it. 1 without one.
    // `untestedNear` is how far from the surface the trace left untested, for the caller to cover.
    float LightVisibility(float3 position, float3 normal, float3 lightPosition, uint lightIndex,
                          float sourceRadius, out float untestedNear);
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

    float3 Transmission(float3 position, float3 direction, float roughness, uint materialId)
    {
        return float3(0.0f);
    }

    bool HasLightVisibility()
    {
        return false;
    }

    float LightVisibility(float3 position, float3 normal, float3 lightPosition, uint lightIndex,
                          float sourceRadius, out float untestedNear)
    {
        untestedNear = 0.0f;
        return 1.0f;
    }
}

// Thickness, in cells, of the layer around a receiver or an emitter that a voxel shadow ray does not
// test. The walk stops on the plane a voxel's corner distances describe, but a corner inside a solid
// makes its whole cell solid, so a surface reads as solid up to a cell off it on the positive side of
// each axis (inSolid). The layer was sized when every marked corner's cell read as solid, two cells
// off the surface, and has not been narrowed since.
static const float kSwModernVoxelShadowLayerCells = 2.5f;

// Irradiance at a point from every finite light of its light-grid cell, without shadows: the
// rectangle integrated exactly (Common.IntegrateAreaLight), a point light at its centre.
float3 SwModernUnshadowedLightIrradiance(float3 position, float3 normal)
{
    float3 irradiance = float3(0.0f);
    let Camera = Bindless.GetGpuscene().Camera[0];
    if (Camera.LightCount == 0u || Bindless.GetGpuscene().SoftMeshShader.Lights == 0)
    {
        return irradiance;
    }
    const Common.FLightCell lightCell = Common.GetLightCell(position);
    for (uint lightSlot = 0u; lightSlot < lightCell.Count; ++lightSlot)
    {
        const uint lightIndex = lightCell.GetLightIndex(lightSlot);
        float3 radiance;
        float solidAngle;
        float3 vectorIrradiance;
        if (Common.IntegrateAreaLight(lightIndex, position, normal, radiance, solidAngle, vectorIrradiance))
        {
            irradiance += radiance * max(dot(vectorIrradiance, normal), 0.0f);
            continue;
        }
        float3 L;
        float3 incident;
        float3 lightPosition;
        if (Common.EvaluateLightIncident(lightIndex, float2(0.5f), position, L, incident, lightPosition))
        {
            irradiance += incident * max(dot(L, normal), 0.0f);
        }
    }
    return irradiance;
}

// A refracted ray walks through at most this many cells of its own glass (each crossing restarts the
// walk one cell further on) before it gives up and reads the probes, and no farther than this.
static const uint kSwModernTransmissionSegments = 16u;
static const float kSwModernTransmissionDistance = 32.0f;

// Soft visibility of a disc-shaped light sample through the voxels, by cone tracing the distance
// field (as UE's distance field shadows do): the least, along the walk, of each empty cell's
// clearance over the radius the cone from the receiver to the light has reached there. A binary
// walk drew a voxel staircase into every penumbra, and under a 3 m panel gave each small object the
// hard shadow of a quarter of it, where the path tracer's continuous light shows a faint, wide one.
// The penumbra is one-sided: wherever the cone's axis enters a solid cell the sample is occluded.
// The clearance counts whole cells, so a cone only a cell or two wide would draw the field's
// contours into the penumbra; the soft term fades in as the cone widens from one cell to three, and
// below that the walk is the binary one it was. Two solids are not occluders: the receiver's own
// surface, the nearest solid to every cell at the start of the walk, and an area light's mounting
// surface at its end. A cell whose clearance reaches the plane of either is passed over, the plane's
// distance taken in the field's L-infinity metric (its Euclidean distance over the normal's L1 norm),
// or a tilted receiver would find itself nearer than its own plane and shade itself.
struct FSwModernVoxelCone : IVoxelWalkVisitor
{
    float3 Origin;          // where the walk starts
    float3 Direction;
    float StartDistance;    // from the receiver to Origin
    float TanHalfAngle;     // the sample's radius over its distance
    float3 ReceiverPosition;
    float3 ReceiverNormal;
    float3 LightPosition;
    float3 LightNormal;
    bool HasLightPlane;
    float Visibility;

    [mutating] bool VisitEmptyCell(float travelDistance, float clearanceVoxels, float cubeUnit)
    {
        const float3 position = Origin + Direction * travelDistance;
        // Every cell nearer than clearanceVoxels (L-infinity) is empty; the point lies somewhere in
        // its own cell, so the nearest solid is about half a cell less than that away.
        const float clearance = (clearanceVoxels - 0.5f) * cubeUnit;
        const float receiverPlane = dot(position - ReceiverPosition, ReceiverNormal) /
                                    dot(abs(ReceiverNormal), float3(1.0f));
        const float lightPlane = HasLightPlane
            ? abs(dot(position - LightPosition, LightNormal)) / dot(abs(LightNormal), float3(1.0f))
            : 1e30f;
        if (clearance >= min(receiverPlane, lightPlane) - cubeUnit)
        {
            return false;
        }
        const float radius = (StartDistance + travelDistance) * TanHalfAngle;
        const float softness = saturate((radius / cubeUnit - 1.0f) * 0.5f);
        Visibility = min(Visibility, lerp(1.0f, clearance / max(radius, 1e-4f), softness));
        return Visibility < 0.02f;
    }

    // Glass does not stop the light. The path tracer brings what crosses it to the receiver as a
    // caustic; without caustics, blocking it lost that light altogether (MaterialShowcase floor).
    bool StopsAt(uint materialIndex)
    {
        return Bindless.GetGpuscene().GetMaterial(materialIndex).MaterialModel != MaterialDielectric;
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

    // The refracted ray through the voxels, shaded where it lands: what lies behind the glass, not
    // the probe light around it, which read every glass object as milky white. Cells of the glass's
    // own material are walked through (its shell, front and back: the thin-surface model has no
    // exit interface); an emitter returns its emission, anything else is lit as a Lambertian the way
    // this renderer lights its own surfaces: the probe faces and visible sky (Diffuse) plus every
    // light of its cell integrated over the rectangle, unshadowed. Coarse - the cell is the
    // resolution of what shows through, and the hit's normal is a voxel face's - but at the right
    // place and colour. A ray that finds nothing keeps the probe and sky lookup.
    float3 Transmission(float3 position, float3 direction, float roughness, uint materialId)
    {
        FHiVoxelDDARayTracer tracer;
        float3 origin = position;
        for (uint segment = 0u; segment < kSwModernTransmissionSegments; ++segment)
        {
            Vertex hit;
            NodeProxy hitNode;
            if (!tracer.TraceRayDDA(origin, direction, kSwModernTransmissionDistance, hit, hitNode))
            {
                break;
            }
            const float cell = GetAmbientCubeUnitAtPosition(hit.Position);
            if (hit.MaterialIndex == materialId)
            {
                origin = hit.Position + direction * cell;
                continue;
            }
            const Material hitMaterial = Bindless.GetGpuscene().GetMaterial(hit.MaterialIndex);
            const float3 albedo = Common.SampleSurfaceMaterial(hitMaterial, hit).Albedo.rgb;
            if (hitMaterial.MaterialModel == MaterialDiffuseLight)
            {
                return albedo;
            }
            const float3 normal = normalize(hit.Normal);
            return albedo * (Diffuse(hit.Position, normal) + SwModernUnshadowedLightIrradiance(hit.Position, normal) * M_1_PI);
        }
        return Gather(position, direction, roughness);
    }

    // The voxels the probes are baked from. A surface's voxels reach up to two cells off it, so a
    // ray that leaves a surface at a grazing angle runs inside them for a long way, and so does a
    // ray that reaches an area light along the ceiling it is mounted in. Both ends of the segment
    // are therefore left untested: the walk starts where the ray clears the receiver's own layer
    // (reported back as untestedNear, for the screen-space contact shadow) and stops where it
    // enters the emitter's. A mounting surface cannot shadow its own light.
    bool HasLightVisibility()
    {
        return true;
    }

    float LightVisibility(float3 position, float3 normal, float3 lightPosition, uint lightIndex,
                          float sourceRadius, out float untestedNear)
    {
        const float3 target = Common.GetLightVisibilityTarget(lightIndex, position, lightPosition);
        const float3 segment = target - position;
        const float distance = length(segment);
        const float NoL = dot(normal, segment);
        untestedNear = distance;
        if (distance <= EPS || NoL <= 0.0f)
        {
            return 1.0f;
        }
        const float3 direction = segment / distance;

        const float layer = kSwModernVoxelShadowLayerCells * GetAmbientCubeUnitAtPosition(position);
        const float start = min(layer * distance / NoL, distance);
        untestedNear = start;
        float end = distance;
        float3 lightNormal;
        const bool areaLight = Common.GetAreaLightNormal(lightIndex, lightNormal);
        if (areaLight)
        {
            const float facing = abs(dot(direction, lightNormal));
            const float lightLayer = kSwModernVoxelShadowLayerCells * GetAmbientCubeUnitAtPosition(target);
            end -= lightLayer / max(facing, 1e-3f);
        }
        if (end <= start)
        {
            return 1.0f;
        }

        FSwModernVoxelCone cone;
        cone.Origin = position + direction * start;
        cone.Direction = direction;
        cone.StartDistance = start;
        cone.TanHalfAngle = sourceRadius / distance;
        cone.ReceiverPosition = position;
        cone.ReceiverNormal = normal;
        cone.LightPosition = target;
        cone.LightNormal = lightNormal;
        cone.HasLightPlane = areaLight;
        cone.Visibility = 1.0f;

        FHiVoxelDDARayTracer tracer;
        Vertex hitVertex;
        NodeProxy hitNode;
        if (tracer.TraceRayDDA(cone.Origin, direction, end - start, hitVertex, hitNode, cone))
        {
            return 0.0f;
        }
        return smoothstep(0.0f, 1.0f, cone.Visibility);
    }
}

// Background shading method: the sky the primary ray escaped into. Its own scheduler bucket.
FSwModernShadingOutput ShadeSwModernBackground(float3 primaryRayDir)
{
    FSwModernShadingOutput result = NoSwModernShadingOutput();
    result.Diffuse = VisibleBackground(primaryRayDir);
    result.Ambient = float4(0, 0, 0, 0);
    return result;
}

// Emissive shading method: emitted radiance, no BRDF, no lights, no ambient. Its own scheduler
// bucket, and the reason Background/Emissive were the first real buckets - they already existed as
// early-outs inside every Core Shading kernel.
FSwModernShadingOutput ShadeSwModernEmissive(float4 albedo, bool registeredEmitter)
{
    FSwModernShadingOutput result = NoSwModernShadingOutput();
    result.Diffuse = min(albedo, float4(1000, 1000, 1000, 1));
    result.Ambient = float4(0, 0, 0, 0);
    result.ReflectionWeight.a = registeredEmitter ? -1.0f : 0.0f;
    return result;
}

// What one finite light adds to a surface before shadowing, split by the visibility each part waits
// for: reflection by the light's own, foliage transmission by the visibility through the leaf.
struct FSwModernLightTerms
{
    float3 Reflected;
    float3 Transmitted;
    float Weight; // perceived brightness, ranks the light for a shadow trace
};

FSwModernLightTerms NoSwModernLightTerms()
{
    FSwModernLightTerms terms;
    terms.Reflected = float3(0.0f);
    terms.Transmitted = float3(0.0f);
    terms.Weight = 0.0f;
    return terms;
}

// Diffuse, sheen and foliage terms of `incident` (radiance times solid angle) arriving around the
// mean direction L with mean cosine cosL.
void AddSwModernLightDiffuse(inout FSwModernLightTerms terms, FBSDFContext bsdf, Material material,
                             float3 albedo, float NoV, float3 L, float cosL, float3 incident)
{
    const float3 wrapped = BSDFWrappedDiffuseCosine(cosL, bsdf.Subsurface);
    const FBSDFEval eval = EvaluateSurfaceBSDF(bsdf, L);
    terms.Reflected += (albedo * DiffuseLobeWeight(bsdf, eval, cosL) * wrapped +
                        BSDFSheen(cosL, NoV, bsdf.Sheen, albedo)) * incident;
    terms.Weight += LightContribution(incident, max(max(cosL, 0.0f), wrapped.x));
}

// A point light is one delta direction. A rectangle is integrated exactly for the diffuse lobe:
// clipped to the receiver's horizon and summed over its edges (Common.IntegrateAreaLight), so a
// receiver right next to a large panel gets the panel's true irradiance rather than four point
// samples' 1/d^2. The BSDF is evaluated once, along the cosine-weighted mean direction. Specular
// reads the GGX lobe at the rectangle's most representative point, the point nearest the mirror
// direction, as if the whole clipped solid angle arrived from there, scaled by Karis's
// normalization (alpha / alpha')^2 with alpha' widened by the light's angular radius: without it a
// smooth surface takes the lobe's peak times the whole panel. The lobe itself keeps its own
// roughness; evaluating it at alpha' instead spread a bright halo a panel's width around every
// highlight. Bounded by what the lobe can reflect of a source that covers it (its directional
// albedo). Against a 256-point integral of the same GGX over conf_room's panels this lands within
// 10% (table 0.295 vs 0.266, frame 0.152 vs 0.142); the widened lobe read 0.388 on the table.
FSwModernLightTerms EvaluateSwModernLight(FBSDFContext bsdf, Material material, uint lightIndex,
                                          float3 albedo, float3 R, float NoV)
{
    const float3 position = bsdf.Position;
    const float3 N = bsdf.Normal;
    FSwModernLightTerms terms = NoSwModernLightTerms();

    if (Common.GetLightQuadratureSampleCount(lightIndex) == 1u)
    {
        float3 L;
        float3 incident;
        float3 lightPosition;
        if (!Common.EvaluateLightIncident(lightIndex, float2(0.5f), position, L, incident, lightPosition))
        {
            return terms;
        }
        const float cosL = dot(N, L);
        if (cosL > BSDFWrapLimit(bsdf.Subsurface))
        {
            AddSwModernLightDiffuse(terms, bsdf, material, albedo, NoV, L, cosL, incident);
            terms.Reflected += incident * EvaluateSurfaceBSDF(bsdf, L).Specular * max(cosL, 0.0f);
        }
        const float transmission = Common.FoliageDirectWeight(material, N, L);
        terms.Transmitted = albedo * incident * (transmission * M_1_PI);
        terms.Weight += LightContribution(incident, transmission);
        return terms;
    }

    float3 radiance;
    float solidAngle;
    float3 vectorIrradiance;
    float2 visibleMin;
    float2 visibleMax;
    if (Common.IntegrateAreaLight(lightIndex, position, N, radiance, solidAngle, vectorIrradiance,
                                  visibleMin, visibleMax))
    {
        const float projected = max(dot(vectorIrradiance, N), 0.0f);
        const float3 L = vectorIrradiance * rsqrt(max(dot(vectorIrradiance, vectorIrradiance), 1e-20f));
        const float3 incident = radiance * solidAngle;
        AddSwModernLightDiffuse(terms, bsdf, material, albedo, NoV, L, projected / solidAngle, incident);

        // The representative point stays on the part the housing leaves visible.
        const float2 specularUV =
            clamp(Common.GetAreaLightSpecularUV(lightIndex, position, R), visibleMin, visibleMax);
        float3 specularL;
        float3 unused;
        float3 specularPosition;
        if (Common.EvaluateLightIncident(lightIndex, specularUV, position, specularL, unused,
                                         specularPosition))
        {
            const float specularNoL = max(dot(N, specularL), 0.0f);
            const float alpha = max(bsdf.PerceptualRoughness * bsdf.PerceptualRoughness, 1e-3f);
            const float widenedAlpha = saturate(alpha + 0.5f * sqrt(solidAngle * M_1_PI));
            const float normalization = (alpha / widenedAlpha) * (alpha / widenedAlpha);
            const float3 lobe = EvaluateSurfaceBSDF(bsdf, specularL).Specular *
                                (specularNoL * solidAngle * normalization);
            terms.Reflected += radiance * min(lobe, SpecularDirectionalAlbedo(bsdf, NoV));
        }
    }

    // Foliage transmission is lit from behind: the same integral over the back hemisphere.
    const float foliage = Common.FoliageDirectWeight(material, N, -N);
    if (foliage > 0.0f &&
        Common.IntegrateAreaLight(lightIndex, position, -N, radiance, solidAngle, vectorIrradiance))
    {
        const float3 transmitted = radiance * (max(dot(vectorIrradiance, -N), 0.0f) * foliage);
        terms.Transmitted = albedo * transmitted * M_1_PI;
        terms.Weight += LightContribution(transmitted, 1.0f);
    }
    return terms;
}

// One light's terms after its shadow. Visibility is binary per frame: an area light is tested at one
// quadrature point, rotated per pixel and frame (AreaLightShadowUV), and Native TAAU integrates the
// rotation into a penumbra. The world trace and the screen-space march multiply: the first sees
// occluders the screen does not hold, the second the contact layer the world trace leaves untested,
// or r.lightObject.screenSpaceShadowDistance when that shadow is switched on.
float3 ShadowSwModernLight<TIndirect : ISwModernIndirect>(
    FSwModernLightTerms terms, uint lightIndex, FBSDFContext bsdf, Material material, int2 pixel,
    TIndirect indirect, bool voxelShadow, bool screenShadow, float shadowDistance)
{
    let Camera = Bindless.GetGpuscene().Camera[0];
    const float3 position = bsdf.Position;
    const float3 N = bsdf.Normal;
    const bool quadrature = Common.GetLightQuadratureSampleCount(lightIndex) != 1u && Camera.PrimaryRayJitter;
    float2 shadowUV = quadrature
        ? AreaLightShadowUV(uint2(pixel), Camera.TotalFrames, true)
        : float2(0.5f);
    // Shadow points on the part of the emitter the housing leaves visible.
    float2 visibleMin;
    float2 visibleMax;
    if (Common.GetAreaLightVisibleUV(lightIndex, position, visibleMin, visibleMax))
    {
        shadowUV = lerp(visibleMin, visibleMax, shadowUV);
    }
    const float sourceRadius = Common.GetLightSampleRadius(lightIndex, quadrature ? 0.25f : 1.0f);
    float3 L;
    float3 incident;
    float3 lightPosition;
    if (!Common.EvaluateLightIncident(lightIndex, shadowUV, position, L, incident, lightPosition))
    {
        return terms.Reflected + terms.Transmitted;
    }

    float reflected = 1.0f;
    float contact = 0.0f;
    if (voxelShadow)
    {
        reflected = indirect.LightVisibility(BSDFShadowOrigin(bsdf), N, lightPosition, lightIndex,
                                             sourceRadius, contact);
    }
    // The contact layer is short: the shortest march (4 steps) resolves it, and it is the larger
    // part of this shadow's cost.
    float screenDistance = screenShadow ? shadowDistance : min(contact, shadowDistance);
    const uint screenSteps = screenShadow ? Camera.LightObjectShadowSteps : 4u;
    if (screenDistance > 0.0f && reflected > 0.0f)
    {
        reflected *= Common.ScreenSpaceShadowVisibility(position, N, lightPosition, screenDistance,
                                                        screenSteps, uint2(pixel), Camera.PrimaryRayJitter);
    }

    float transmitted = 1.0f;
    if (any(terms.Transmitted > float3(0.0f)))
    {
        const float3 origin = Common.FoliageShadowOrigin(position, N, L, material.Reserved3);
        contact = 0.0f;
        if (voxelShadow)
        {
            transmitted = indirect.LightVisibility(origin, -N, lightPosition, lightIndex, sourceRadius,
                                                   contact);
        }
        screenDistance = screenShadow ? shadowDistance : min(contact, shadowDistance);
        if (screenDistance > 0.0f && transmitted > 0.0f)
        {
            transmitted *= Common.ScreenSpaceShadowVisibility(origin, -N, lightPosition, screenDistance,
                                                              screenSteps, uint2(pixel), Camera.PrimaryRayJitter);
        }
    }
    return terms.Reflected * reflected + terms.Transmitted * transmitted;
}

// Standard shading method: indirect light + finite lights + sun through the path tracer's BSDF.
// Contains no miss and no emissive branch, which is exactly what the scheduler buys.
FSwModernShadingOutput ShadeSwModernStandard<TIndirect : ISwModernIndirect>(
    FSwModernShadingInput surface, int2 pixel, TIndirect indirect)
{
    let Camera = Bindless.GetGpuscene().Camera[0];
    const float3 eye = mul(Camera.ModelViewInverse, float4(0, 0, 0, 1)).xyz;
    const Material material = Bindless.GetGpuscene().GetMaterial(surface.MaterialId);

    FSwModernShadingOutput result = NoSwModernShadingOutput();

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
    // the refracted ray). GTAO occludes the indirect diffuse fully and the indirect specular through
    // the cone it leaves open (below); applying it here rather than to the composed total keeps CSM
    // sun light, direct specular and emissive out of its reach.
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
    if (hasIndirectSpecular)
    {
        // Specular occlusion from the GTAO visibility (Lagarde & de Rousiers 2014): the occluded
        // fraction of a narrow lobe depends on how the reflected direction sits against the
        // occluders, approximated from the cosine-weighted visibility, NoV and roughness. The probes
        // already see occluders larger than a cell, and the sky term none indoors at all under
        // NoAmbient; this restores the creases and contact regions below either. The reflection
        // pass replaces the whole term wherever it finds the scene on screen.
        const float ao = surface.AmbientOcclusion;
        const float alpha = roughness * roughness;
        const float specularOcclusion = saturate(pow(NoV + ao, exp2(-16.0f * alpha - 1.0f)) - 1.0f + ao);
        result.Specular = float4(indirectSpecular * specularAlbedo * specularOcclusion, 1.0f);
        result.ReflectionWeight = float4(specularAlbedo, roughness);
    }
    if (material.MaterialModel == MaterialDielectric)
    {
        // Thin-surface approximation: one refraction into the transmitted medium, no exit interface.
        const float3 T = refract(-V, N, bsdf.EtaOutside / bsdf.EtaInside);
        if (dot(T, T) > 1e-6f)
        {
            direct += transmittedWeight * albedo *
                      indirect.Transmission(surface.Position, normalize(T), roughness, surface.MaterialId);
        }
    }

    // Finite lights (GPUScene LightObjects, point or quad emitters), in one pass: every light in the
    // cell is evaluated once, unshadowed, and the strongest at this pixel are held back until the
    // loop ends, then shadowed. Shadow traces dominate this pass, so visibility is budgeted to
    // exactly r.lightObject.maxShadowedLights lights rather than a relative threshold that can admit
    // every similarly bright light in a cell; the ranking stays per pixel because cell-centre
    // ordering is too coarse near cell borders. A light pushed out of the held set is added
    // unshadowed at that moment.
    GPUScene lightScene = Bindless.GetGpuscene();
    if (Camera.LightCount > 0 && lightScene.SoftMeshShader.Lights != 0)
    {
        const float shadowDistance = max(Camera.LightObjectShadowDistance, 0.0f);
        const bool screenShadow = Camera.LightObjectScreenSpaceShadow && shadowDistance > 0.0f;
        const bool voxelShadow = indirect.HasLightVisibility() && Camera.LightObjectVoxelShadow != 0u;
        const uint heldCount = (screenShadow || voxelShadow) ? Camera.LightObjectMaxShadowedLights : 0u;

        // Inside the light grid this is a bounded set; outside every cascade the cell reports a
        // global fallback and the loop degrades to the full scene, correct but unaccelerated.
        const Common.FLightCell lightCell = Common.GetLightCell(surface.Position);

        uint heldLight0 = 0xFFFFFFFFu;
        uint heldLight1 = 0xFFFFFFFFu;
        FSwModernLightTerms held0 = NoSwModernLightTerms();
        FSwModernLightTerms held1 = NoSwModernLightTerms();
        for (uint lightSlot = 0; lightSlot < lightCell.Count; ++lightSlot)
        {
            const uint lightIndex = lightCell.GetLightIndex(lightSlot);
            const FSwModernLightTerms terms =
                EvaluateSwModernLight(bsdf, material, lightIndex, albedo, R, NoV);
            if (heldCount > 0u && terms.Weight > held0.Weight)
            {
                const FSwModernLightTerms released = heldCount > 1u ? held1 : held0;
                direct += released.Reflected + released.Transmitted;
                if (heldCount > 1u)
                {
                    held1 = held0;
                    heldLight1 = heldLight0;
                }
                held0 = terms;
                heldLight0 = lightIndex;
            }
            else if (heldCount > 1u && terms.Weight > held1.Weight)
            {
                direct += held1.Reflected + held1.Transmitted;
                held1 = terms;
                heldLight1 = lightIndex;
            }
            else
            {
                direct += terms.Reflected + terms.Transmitted;
            }
        }

        if (heldLight0 != 0xFFFFFFFFu)
        {
            direct += ShadowSwModernLight(held0, heldLight0, bsdf, material, pixel, indirect,
                                          voxelShadow, screenShadow, shadowDistance);
        }
        if (heldLight1 != 0xFFFFFFFFu)
        {
            direct += ShadowSwModernLight(held1, heldLight1, bsdf, material, pixel, indirect,
                                          voxelShadow, screenShadow, shadowDistance);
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

// The shading normal of a neighbouring pixel, or `normal` itself where there is none.
float3 SwModernNeighbourNormal(uint viewBase, int2 pixel, uint2 size, float3 normal)
{
    if (any(pixel < int2(0)) || any(pixel >= int2(size)))
    {
        return normal;
    }
    const float3 neighbour = Surface.LoadGeometry(viewBase, pixel).Normal;
    const float lengthSquared = dot(neighbour, neighbour);
    return lengthSquared > 1e-8f ? neighbour * rsqrt(lengthSquared) : normal;
}

// Geometric specular antialiasing (Tokuyoshi & Kaplanyan 2019). The pixel's footprint covers a
// spread of shading normals - a normal map's sub-pixel bumps, a small sphere's curvature - that a
// single sample at its centre cannot see; the path tracer averages them over its samples, a raster
// pass aliases them into single-pixel highlights that crawl under the temporal upscaler. Their
// variance, read from the change of the normal across the pixel, widens alpha^2 (by at most 0.18,
// their kappa). Each axis uses the smaller one-sided difference, so a silhouette, where one
// neighbour belongs to another surface, does not widen the lobe.
float SwModernFilteredRoughness(uint viewBase, int2 pixel, uint2 size, float3 normal, float roughness)
{
    const float3 N = normalize(normal);
    const float3 left = N - SwModernNeighbourNormal(viewBase, pixel - int2(1, 0), size, N);
    const float3 right = SwModernNeighbourNormal(viewBase, pixel + int2(1, 0), size, N) - N;
    const float3 up = N - SwModernNeighbourNormal(viewBase, pixel - int2(0, 1), size, N);
    const float3 down = SwModernNeighbourNormal(viewBase, pixel + int2(0, 1), size, N) - N;
    const float dx = min(dot(left, left), dot(right, right));
    const float dy = min(dot(up, up), dot(down, down));
    const float kernel = min((dx + dy) * M_1_PI, 0.18f);
    const float alpha = roughness * roughness;
    return sqrt(sqrt(saturate(alpha * alpha + kernel)));
}

// Standard-bucket entry shared by both renderers: loads the surface Core.SurfaceBuild resolved,
// filters its roughness against specular aliasing, upsamples GTAO, shades with `indirect` and
// stores the lighting channels.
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
    shadingInput.Roughness = SwModernFilteredRoughness(viewBase, pixel, size, s.Normal, s.Roughness);
    shadingInput.Metalness = s.Metalness;
    shadingInput.Albedo = s.Albedo;
    shadingInput.MaterialId = s.MaterialId;
    shadingInput.TerminatorOffset = s.TerminatorOffset;
    // GTAO is upsampled and applied here, not at compose time. The nine-tap bilateral is more
    // expensive inside an already register-heavy shading kernel, but this kernel only runs on the
    // pixels the shading rate actually claims, while compose runs on every pixel.
    shadingInput.AmbientOcclusion = GTAOSkyOcclusion(Camera, pixel, size, s.Depth, s.Normal);

    StoreSwModernShadingOutput(pixel, ShadeSwModernStandard(shadingInput, pixel, indirect));
}

#endif
