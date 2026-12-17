implementing PathTracing;

#ifndef GK_NEXT_BSDF_SLANG
#define GK_NEXT_BSDF_SLANG

#include "PreProcessor.slang"

// Shared material evaluation for tracing direct lighting. PerceptualRoughness follows
// glTF; GGX alpha is roughness^2 everywhere in this file.
public static const float BSDF_MIN_ROUGHNESS = 0.001f;
public static const float BSDF_DELTA_ROUGHNESS = 0.02f;

public static const uint BSDF_LOBE_NONE = 0u;
public static const uint BSDF_LOBE_DIFFUSE = 1u << 0;
public static const uint BSDF_LOBE_REFLECTION = 1u << 1;
public static const uint BSDF_LOBE_TRANSMISSION = 1u << 2;
public static const uint BSDF_LOBE_DELTA = 1u << 3;

public struct FBSDFContext
{
    public float3 Position;
    public float3 Normal;
    public float3 Wo;
    public float3 BaseColor;
    public float PerceptualRoughness;
    public float Metalness;
    public float EtaOutside;
    public float EtaInside;
    public uint MaterialModel;
    public bool FrontFace;
    // Mixture diffuse shaping (Material::Surface): subsurface wrap and fabric sheen, [0,1].
    // Zero for every other model, so their direct lighting is unchanged.
    public float Subsurface;
    public float Sheen;
    // Primary hit only: how far its sun / light shadow rays start along Normal so that they leave
    // the smooth surface the shading normals describe rather than the flat triangle
    // (Shader/SurfaceBuffer.slang, shadow-terminator offset). Zero on every other vertex.
    public float TerminatorOffset;
};

// Origin of the shadow rays (and the CSM receiver point) for this shading point.
public float3 BSDFShadowOrigin(FBSDFContext context)
{
    return context.Position + context.Normal * context.TerminatorOffset;
}

public struct FBSDFEval
{
    // Diffuse excludes BaseColor because RT_SINGLE_DIFFUSE is albedo-demodulated.
    public float3 DiffuseDemodulated;
    // Specular contains the complete BRDF/BTDF value.
    public float3 Specular;
    public float DiffusePdf;
    public float SpecularPdf;
    public uint Flags;

    public __init()
    {
        DiffuseDemodulated = float3(0, 0, 0);
        Specular = float3(0, 0, 0);
        DiffusePdf = 0.0f;
        SpecularPdf = 0.0f;
        Flags = BSDF_LOBE_NONE;
    }
};

public struct FDirectLighting
{
    public float3 DiffuseDemodulated;
    public float3 SpecularRadiance;

    public __init()
    {
        DiffuseDemodulated = float3(0, 0, 0);
        SpecularRadiance = float3(0, 0, 0);
    }
};

public float3 BSDFDielectricF0(float eta)
{
    const float e = max(eta, 1.0001f);
    const float f = (e - 1.0f) / (e + 1.0f);
    return float3(f * f);
}

// ---------------------------------------------------------------------------
// Mixture diffuse shaping, shared by every direct-light site (tracing sun and lights,
// NoAmbient). Lightweight analytic modifiers of the diffuse term only: the sampled
// BSDF, its pdfs and secondary rays are untouched.
// ---------------------------------------------------------------------------

public float MaterialSubsurface(Material material)
{
    return material.MaterialModel == MaterialMixture ? clamp(material.Reserved2, -1.0f, 1.0f) : 0.0f;
}

public float MaterialSheen(Material material)
{
    return material.MaterialModel == MaterialMixture ? saturate(material.Reserved3) : 0.0f;
}

// Light that wraps past the terminator has crossed flesh/wax (positive subsurface -> warm red-amber)
// or polar snow/ice (negative subsurface -> glacial cyan-blue). The diffuse result is albedo-demodulated.
public static const float3 BSDF_SUBSURFACE_TINT = float3(1.0f, 0.42f, 0.30f);
public static const float3 BSDF_COLD_SUBSURFACE_TINT = float3(0.58f, 0.84f, 1.0f);

// Replaces saturate(N.L) in a diffuse term. Energy-conserving wrap,
// saturate((N.L + w) / (1 + w)^2) with w = 0.45 * |subsurface|. Exactly saturate(N.L) at zero.
public float3 BSDFWrappedDiffuseCosine(float cosL, float subsurface)
{
    const float lit = saturate(cosL);
    const float amount = abs(subsurface);
    if (amount <= 0.0f)
    {
        return float3(lit);
    }
    const float w = 0.45f * amount;
    const float wrapped = saturate((cosL + w) / ((1.0f + w) * (1.0f + w)));
    const float band = max(wrapped - lit, 0.0f);
    const float3 tint = subsurface >= 0.0f ? BSDF_SUBSURFACE_TINT : BSDF_COLD_SUBSURFACE_TINT;
    return float3(wrapped) - band * (float3(1.0f) - tint);
}

// Lowest N.L that still receives wrapped diffuse light.
public float BSDFWrapLimit(float subsurface)
{
    return -0.45f * abs(subsurface);
}

float SnowGlintHash(float3 p)
{
    p = frac(p * 0.3183099f + float3(0.1f, 0.2f, 0.3f));
    p *= 17.0f;
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
}

// Scale-adaptive polar snow micro-crystal glint: sparkles gently under near headlights & sunlight,
// and cleanly attenuates to zero with distance so far mountains never shimmer.
float3 EvaluateSnowMicroGlint(FBSDFContext context, float3 N, float3 H, float NoL)
{
    if (context.Subsurface >= -0.01f || NoL <= 0.02f)
    {
        return float3(0.0f);
    }
    const float3 camPos = mul(Bindless.GetGpuscene().Camera[0].ModelViewInverse, float4(0.0f, 0.0f, 0.0f, 1.0f)).xyz;
    const float dist = length(context.Position - camPos);
    const float distFade = 1.0f - smoothstep(10.0f, 40.0f, dist);
    if (distFade <= 1.0e-4f)
    {
        return float3(0.0f);
    }
    const float3 cell = floor(context.Position * 12.0f);
    const float h0 = SnowGlintHash(cell);
    const float h1 = SnowGlintHash(cell + float3(19.3f, 7.1f, 31.7f));
    const float h2 = SnowGlintHash(cell + float3(41.9f, 13.7f, 5.3f));
    const float3 upRef = abs(N.y) < 0.99f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f);
    const float3 t = normalize(cross(upRef, N));
    const float3 b = cross(N, t);
    const float3 microN = normalize(N + (t * (h0 - 0.5f) + b * (h1 - 0.5f)) * 0.42f);
    const float spec = pow(max(dot(microN, H), 0.0f), 190.0f);
    const float densityMask = smoothstep(0.58f, 0.96f, h2);
    const float strength = abs(context.Subsurface) * distFade * densityMask * 0.55f;
    return float3(0.86f, 0.95f, 1.0f) * (spec * strength);
}

// Fabric micro-fibre sheen: radiance per unit incident radiance, added on top of the
// diffuse term. Matte face-on, a soft glow along the silhouette.
public float3 BSDFSheen(float cosL, float NoV, float sheen, float3 baseColor)
{
    if (sheen <= 0.0f)
    {
        return float3(0.0f);
    }
    const float m = 1.0f - saturate(NoV);
    const float rim = (m * m) * (m * m);
    return sheen * 0.25f * M_1_PI * lerp(float3(1.0f), baseColor, 0.5f) * rim * saturate(cosL + 0.3f);
}

public float3 BSDFFresnelSchlick(float cosTheta, float3 f0)
{
    const float m = 1.0f - saturate(cosTheta);
    const float m2 = m * m;
    return f0 + (1.0f - f0) * (m2 * m2 * m);
}

public float BSDFDistributionGGX(float NoH, float perceptualRoughness)
{
    const float alpha = max(perceptualRoughness * perceptualRoughness,
                            BSDF_MIN_ROUGHNESS * BSDF_MIN_ROUGHNESS);
    const float alpha2 = alpha * alpha;
    const float d = NoH * NoH * (alpha2 - 1.0f) + 1.0f;
    return alpha2 / max(M_PI * d * d, 1e-7f);
}

public float BSDFGeometrySmithG1(float NoX, float perceptualRoughness)
{
    if (NoX <= 0.0f)
    {
        return 0.0f;
    }
    const float alpha = max(perceptualRoughness * perceptualRoughness,
                            BSDF_MIN_ROUGHNESS * BSDF_MIN_ROUGHNESS);
    const float alpha2 = alpha * alpha;
    return (2.0f * NoX) /
           max(NoX + sqrt(alpha2 + (1.0f - alpha2) * NoX * NoX), 1e-7f);
}

// Height-correlated Smith G2 shadowing-masking function (Heitz 2014)
public float BSDFGeometrySmithCorrelated(float NoV, float NoL, float perceptualRoughness)
{
    if (NoV <= 0.0f || NoL <= 0.0f)
    {
        return 0.0f;
    }
    const float alpha = max(perceptualRoughness * perceptualRoughness,
                            BSDF_MIN_ROUGHNESS * BSDF_MIN_ROUGHNESS);
    const float alpha2 = alpha * alpha;
    const float lambdaV = NoL * sqrt(alpha2 + (1.0f - alpha2) * NoV * NoV);
    const float lambdaL = NoV * sqrt(alpha2 + (1.0f - alpha2) * NoL * NoL);
    return (2.0f * NoV * NoL) / max(lambdaV + lambdaL, 1e-7f);
}

public float BSDFGeometrySmith(float NoV, float NoL, float perceptualRoughness)
{
    return BSDFGeometrySmithCorrelated(NoV, NoL, perceptualRoughness);
}

// Generalized Schlick with automatic F82 conductor edge tint (Gulbrandsen / Kulla-Conty)
// For dielectrics (metalness == 0), evaluates exact Schlick with roughness attenuation.
// For conductors (metalness > 0), blends in the Gulbrandsen F82 edge tint (F82 = sqrt(F0)).
public float3 BSDFFresnelConductorF82(float cosTheta, float3 f0, float metalness, float perceptualRoughness)
{
    const float mu = clamp(cosTheta, 0.0f, 1.0f);
    const float m = 1.0f - mu;
    const float m2 = m * m;
    const float m5 = m2 * m2 * m;
    const float3 f90 = lerp(float3(1.0f), f0, perceptualRoughness * perceptualRoughness);
    const float3 schlick = f0 + (f90 - f0) * m5;

    if (metalness <= 0.0f)
    {
        return saturate(schlick);
    }

    const float3 autoF82 = sqrt(max(f0, 0.0f));
    const float3 a = (autoF82 - f0 - (f90 - f0) * 0.46518f) / max(0.07635f, 1e-5f);
    const float3 conductorF = schlick + a * mu * (m2 * m2);
    return saturate(lerp(schlick, conductorF, metalness));
}

public FBSDFContext BuildBSDFContext(Vertex vertex, Material material, float3 incomingRayDirection)
{
    FBSDFContext context;
    context.Position = vertex.Position;
    context.FrontFace = dot(incomingRayDirection, vertex.Normal) <= 0.0f;
    context.Normal = normalize(context.FrontFace ? vertex.Normal : -vertex.Normal);
    context.Wo = normalize(-incomingRayDirection);
    const Common.FSurfaceSample sampled = Common.SampleSurfaceMaterial(material, vertex);
    context.BaseColor = sampled.Albedo.rgb;
    context.PerceptualRoughness = sampled.Roughness;
    context.Metalness = saturate(sampled.Metalness);
    context.EtaOutside = 1.0f;
    // Mixture is an opaque dielectric/metal blend and stores its surface IOR in
    // RefractionIndex. RefractionIndex2 is the transmitted medium used by Dielectric.
    const float surfaceIor = material.MaterialModel == MaterialDielectric
        ? material.RefractionIndex2
        : material.RefractionIndex;
    context.EtaInside = max(surfaceIor, 1.0001f);
    context.MaterialModel = material.MaterialModel;
    context.Subsurface = MaterialSubsurface(material);
    context.Sheen = MaterialSheen(material);
    context.TerminatorOffset = 0.0f;

    if (HasMountainSnow(material))
    {
        const FMountainSnowSample surface = SampleMountainSnow(vertex, incomingRayDirection);
        context.BaseColor = surface.Albedo;
        context.PerceptualRoughness = surface.Roughness;
        context.Normal = context.FrontFace ? surface.Normal : -surface.Normal;
    }
    if (material.MaterialModel == MaterialMetallic)
    {
        context.Metalness = 1.0f;
    }
    else if (material.MaterialModel == MaterialDielectric)
    {
        context.Metalness = 0.0f;
    }

    context.PerceptualRoughness = saturate(context.PerceptualRoughness);
    return context;
}

// Build a BSDF context from an already-resolved Primary Surface. Identical to BuildBSDFContext
// except that base color, roughness and metalness are supplied rather than sampled: a surface
// reconstructed from depth has no TexCoord, and those three values are precisely what the texture
// samples in BuildBSDFContext produce. The material is still needed for the IOR and the model.
public FBSDFContext BuildBSDFContextFromSurface(
    float3 position, float3 normal, float3 incomingRayDirection, Material material,
    float3 baseColor, float perceptualRoughness, float metalness)
{
    FBSDFContext context;
    context.Position = position;
    context.FrontFace = dot(incomingRayDirection, normal) <= 0.0f;
    context.Normal = normalize(context.FrontFace ? normal : -normal);
    context.Wo = normalize(-incomingRayDirection);
    context.BaseColor = baseColor;
    context.PerceptualRoughness = saturate(perceptualRoughness);
    context.Metalness = saturate(metalness);
    context.EtaOutside = 1.0f;
    const float surfaceIor = material.MaterialModel == MaterialDielectric
        ? material.RefractionIndex2
        : material.RefractionIndex;
    context.EtaInside = max(surfaceIor, 1.0001f);
    context.MaterialModel = material.MaterialModel;
    context.Subsurface = MaterialSubsurface(material);
    context.Sheen = MaterialSheen(material);
    context.TerminatorOffset = 0.0f;
    return context;
}

// Albedo-demodulated diffuse weight of a Mixture, for directions past the terminator
// where EvaluateSurfaceBSDF has nothing (only reached with subsurface wrap).
public float3 BSDFWrapDiffuseWeight(FBSDFContext context)
{
    const float3 f0 = BSDFDielectricF0(context.EtaInside / context.EtaOutside);
    return (1.0f - f0) * (1.0f - context.Metalness) * M_1_PI;
}

public float3 BSDFMaterialF0(FBSDFContext context)
{
    const float3 dielectricF0 = BSDFDielectricF0(context.EtaInside / context.EtaOutside);
    return lerp(dielectricF0, context.BaseColor, context.Metalness);
}

// Karis's analytic fit of the GGX lobe's split-sum DFG terms: its directional albedo is
// f0 * x + f90 * y.
public float2 BSDFEnvironmentBRDF(float NoV, float perceptualRoughness)
{
    const float4 c0 = float4(-1.0f, -0.0275f, -0.572f, 0.022f);
    const float4 c1 = float4(1.0f, 0.0425f, 1.04f, -0.04f);
    const float4 r = perceptualRoughness * c0 + c1;
    const float a004 = min(r.x * r.x, exp2(-9.28f * NoV)) * r.x + r.y;
    return float2(-1.04f, 1.04f) * a004 + r.zw;
}

// The single-scattering GGX lobe drops what its microfacets shadow from one another; a real rough
// surface reflects that light after more than one bounce between them. Turquin (2019) gives it back
// by scaling the lobe by 1 + f0 (1 / E - 1), E being the lobe's directional albedo at f0 = 1: a
// white rough metal then reflects everything (the furnace test), a dielectric's 4% barely changes.
// The path tracer's indirect glossy bounce never lost that energy (it weights a reflected ray by the
// Fresnel colour alone), so this is what makes its next-event estimate agree with it.
public float3 BSDFMultipleScatteringScale(float3 f0, float NoV, float perceptualRoughness)
{
    const float2 dfg = BSDFEnvironmentBRDF(NoV, perceptualRoughness);
    const float albedo = clamp(dfg.x + dfg.y, 0.2f, 1.0f);
    return 1.0f + f0 * (1.0f / albedo - 1.0f);
}

public FBSDFEval EvaluateSurfaceBSDF(FBSDFContext context, float3 wi)
{
    FBSDFEval result = FBSDFEval();
    const float3 N = context.Normal;
    const float3 V = normalize(context.Wo);
    const float3 L = normalize(wi);
    const float NoV = max(dot(N, V), 0.0f);
    const float NoL = dot(N, L);
    if (NoV <= 0.0f || NoL <= 0.0f)
    {
        return result;
    }

    if (context.MaterialModel == MaterialLambertian)
    {
        result.DiffuseDemodulated = float3(M_1_PI);
        result.DiffusePdf = NoL * M_1_PI;
        result.Flags = BSDF_LOBE_DIFFUSE;
        return result;
    }
    if (context.MaterialModel == MaterialDiffuseLight ||
        context.MaterialModel == MaterialIsotropic)
    {
        return result;
    }

    const float3 H = normalize(V + L);
    const float NoH = max(dot(N, H), 0.0f);
    const float VoH = max(dot(V, H), 0.0f);
    const float3 f0 = BSDFMaterialF0(context);
    const float3 F = BSDFFresnelConductorF82(VoH, f0, context.Metalness, context.PerceptualRoughness);
    const float D = BSDFDistributionGGX(NoH, context.PerceptualRoughness);
    const float G = BSDFGeometrySmithCorrelated(NoV, NoL, context.PerceptualRoughness);

    result.Specular = (D * G * F) / max(4.0f * NoV * NoL, 1e-7f) *
                          BSDFMultipleScatteringScale(f0, NoV, context.PerceptualRoughness) +
                      EvaluateSnowMicroGlint(context, N, H, NoL);
    result.SpecularPdf = D * NoH / max(4.0f * VoH, 1e-7f);
    result.Flags |= BSDF_LOBE_REFLECTION;
    if (context.PerceptualRoughness <= BSDF_DELTA_ROUGHNESS)
    {
        result.Flags |= BSDF_LOBE_DELTA;
    }

    if (context.MaterialModel == MaterialMixture)
    {
        const float3 kD = (1.0f - F) * (1.0f - context.Metalness);
        result.DiffuseDemodulated = kD * M_1_PI;
        result.DiffusePdf = NoL * M_1_PI;
        result.Flags |= BSDF_LOBE_DIFFUSE;
    }
    return result;
}

public float PowerHeuristic(float pdfA, float pdfB)
{
    const float a2 = pdfA * pdfA;
    const float b2 = pdfB * pdfB;
    return a2 / max(a2 + b2, 1e-12f);
}

/*
public float MIS(float pdfA, float pdfB)
{
    return PowerHeuristic(pdfA, pdfB);
}
*/

static const float M_LOG_1EM6 = 13.815510558f; // -ln(1e-6), scale matched to the natural log()
static const float M_INV_LOG_1EM6 = 1.0f / M_LOG_1EM6;

// Generalized power heuristic with a variable exponent β, rather than a
// blend of two different formulas. β moves smoothly between 2 (divergent pdfs --
// Veach's classic power heuristic, suppresses fireflies from a rarely
// hitting technique) and 1 (comparable pdfs -- balance heuristic, proven to be
// minimum-variance in exactly this regime). The sum MIS(a,b)+MIS(b,a)=1 holds
// automatically for any β -- it is the same property as in the original
// power heuristic, just generalized, not a separate proof for a hybrid.
public float MIS(float a, float b)
{
    float maxVal = max(a, b);
    if(maxVal <= 1e-10f) 
        return 0.5f; // Return 0.5f instead of 0.0f to keep rare events unbiased

    float minVal = min(a, b);
    float ratio  = minVal / maxVal;              // 0 -- strongly divergent pdfs; 1 -- identical

    // t approaches 0 linearly in log(ratio), not in ratio itself --
    // pdfs that differ by orders of magnitude (the typical path tracing case)
    // now get a smooth, rather than abrupt, transition to β=2
    float logRatio  = log(max(ratio, 1e-6f));
    float t         = saturate(1.0f + logRatio * M_INV_LOG_1EM6);
    float beta      = lerp(2.0f, 1.0f, t);

    float weightedRatio = pow(ratio, beta);

    return (a >= b) ? (rcp(1.0f + weightedRatio)) : (weightedRatio / (1.0f + weightedRatio));
}

// Bounded VNDF PDF: matches ggx_sample_vndf() in ConstFunc.slang
public float EvaluateGlossyProposalPdf(FBSDFContext context, float3 wi)
{
    if (context.PerceptualRoughness <= BSDF_DELTA_ROUGHNESS)
    {
        return 0.0f;
    }

    const float3 N = context.Normal;
    const float3 V = normalize(context.Wo);
    const float3 L = normalize(wi);
    const float NoV = max(dot(N, V), 0.0f);
    const float NoL = max(dot(N, L), 0.0f);

    if (NoV <= 0.0f || NoL <= 0.0f)
    {
        return 0.0f;
    }

    const float3 H = normalize(V + L);
    const float NoH = max(dot(N, H), 0.0f);
    const float VoH = max(dot(V, H), 0.0f);

    if (NoH <= 0.0f || VoH <= 0.0f)
    {
        return 0.0f;
    }

    const float alpha = max(context.PerceptualRoughness * context.PerceptualRoughness,
                            BSDF_MIN_ROUGHNESS * BSDF_MIN_ROUGHNESS);
    const float alpha2 = alpha * alpha;
    const float D = BSDFDistributionGGX(NoH, context.PerceptualRoughness);

    const float t = sqrt(alpha2 + (1.0f - alpha2) * NoV * NoV);
    const float a = saturate(alpha);
    const float a2 = a * a;
    const float s = 1.0f + sqrt(max(1.0f - NoV * NoV, 0.0f));
    const float s2 = s * s;
    const float k = (1.0f - a2) * s2 / max(s2 + a2 * NoV * NoV, 1e-7f);

    return (0.5f * D) / max(k * NoV + t, 1e-7f);
}

public float3 SampleGlossyProposal(inout uint4 randomSeed, FBSDFContext context, out float pdf)
{
    pdf = 0.0f;
    const float3 V = normalize(context.Wo);
    const float3 N = context.Normal;
    if (context.PerceptualRoughness <= BSDF_DELTA_ROUGHNESS)
    {
        return normalize(reflect(-V, N));
    }
    float3 tangent, bitangent;
    ONB(N, tangent, bitangent);
    const float alpha = max(context.PerceptualRoughness * context.PerceptualRoughness, BSDF_MIN_ROUGHNESS * BSDF_MIN_ROUGHNESS);
    const float3 localV = to_local(V, tangent, bitangent, N);
    const float3 localH = ggx_sample_vndf(float2(alpha), localV, RandomFloat2(randomSeed));
    const float3 H = normalize(to_world(localH, tangent, bitangent, N));
    const float3 wi = normalize(reflect(-V, H));
    if (dot(N, wi) <= 0.0f)
    {
        return float3(0, 0, 0);
    }
    pdf = EvaluateGlossyProposalPdf(context, wi);
    return wi;
}

#endif
