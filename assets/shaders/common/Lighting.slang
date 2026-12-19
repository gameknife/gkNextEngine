implementing PathTracing;

#include "PreProcessor.slang"

// Direct-lighting layer shared by the path tracer and software tracing:
//   - Common sun-disk + finite/delta-light NEE sampling helpers (SelectLight,
//     EvaluateLightDirectSample / EvaluateLightDiffuseSample, AccumulateSunBSDF, ...)
//   - Common CSM sun-shadow sampling (SelectSunCascade / SampleSunShadowCSM)
//   - FShadowMapDirectIlluminator : legacy sun-only Lambert + CSM fallback
//   - ISunShadowPolicy + FTracingDirectIlluminator<TTracer, TSun>, aliased as
//     FHardwareDirectIlluminator (ray-query) and FSoftwareTracingDirectIlluminator
//     (CSM sun + voxel-DDA visibility)
// The multi-bounce FPathTracingRenderer that drives these lives in
// PathTracingRenderer.slang.

namespace Common
{
    // SelectLight, GetLightSampleMeasure and GetLightSelectionPdf live in LightGrid.slang: light
    // *selection* and its pdf are the grid's responsibility, and this file consumes them to decide how
    // much light arrives. Calls into them stay Common-qualified - unqualified lookup inside a
    // namespace does not reach declarations from another file of the same module.

    public float2 CanonicalizeLightUV(LightObject light, float2 uv)
    {
        return light.lightType == LightTypePoint ? float2(0, 0) : uv;
    }

    public float3 SampleLightPosition(LightObject light, float2 uv)
    {
        return light.lightType == LightTypePoint
            ? light.p0.xyz
            : light.p0.xyz + uv.x * (light.p1.xyz - light.p0.xyz) +
                             uv.y * (light.p3.xyz - light.p0.xyz);
    }

    // Forward renderers test a point record's shadow towards its one position and an area record's
    // towards one of four points rotated over frames. Keep the type inspection in this module
    // because LightObject's raw layout is intentionally not exposed to shader entry points.
    public uint GetLightQuadratureSampleCount(uint lightIndex)
    {
        LightObject light = Bindless.GetGpuscene().Lights[lightIndex];
        return light.lightType == LightTypeArea ? 4u : 1u;
    }

    // Most-representative-point approximation for glossy reflection from a rectangle. Intersect
    // the perfect reflection ray with the emitter plane, then clamp that point to the p0/p1/p3
    // parallelogram. Evaluating GGX towards this point makes the highlight cover the continuous
    // projected emitter instead of exposing a small set of discrete quadrature directions.
    public float2 GetAreaLightSpecularUV(uint lightIndex, float3 position,
                                         float3 reflectionDirection)
    {
        LightObject light = Bindless.GetGpuscene().Lights[lightIndex];
        if (light.lightType != LightTypeArea)
        {
            return float2(0.5f);
        }

        const float3 edgeU = light.p1.xyz - light.p0.xyz;
        const float3 edgeV = light.p3.xyz - light.p0.xyz;
        const float3 lightNormal = normalize(light.normal_area.xyz);
        const float planeDenominator = dot(reflectionDirection, lightNormal);
        if (abs(planeDenominator) <= EPS)
        {
            return float2(0.5f);
        }

        const float planeDistance =
            dot(light.p0.xyz - position, lightNormal) / planeDenominator;
        if (planeDistance <= 0.0f)
        {
            return float2(0.5f);
        }

        const float3 onPlane = position + reflectionDirection * planeDistance - light.p0.xyz;
        const float uu = dot(edgeU, edgeU);
        const float uv = dot(edgeU, edgeV);
        const float vv = dot(edgeV, edgeV);
        const float determinant = uu * vv - uv * uv;
        if (determinant <= EPS * EPS)
        {
            return float2(0.5f);
        }

        const float du = dot(onPlane, edgeU);
        const float dv = dot(onPlane, edgeV);
        return saturate(float2((du * vv - dv * uv) / determinant,
                               (dv * uu - du * uv) / determinant));
    }

    // The part of an area light a receiver sees past its housing, as a rectangle of the light's uv;
    // false when none of it is. A recessed emitter (a troffer, a downlight) sits at the bottom of a
    // box whose walls hide it from grazing directions. Scene::ApplyLightHousings measures each
    // wall's height in front of the emitter and packs them as halves into p1.w (u = 0 and u = 1
    // edges) and p3.w (v = 0 and v = 1). A receiver beyond an edge sees the emitter only over that
    // edge's wall: from height h in front of the emitter, past a wall of height d, the visible part
    // starts where the line over the wall's top lands, at a factor h / (h - d) of the receiver's
    // offset from the edge. The walls are separable because they stand on the rectangle's edges.
    // Renderers that trace the scene see the housing itself and must not use this.
    // The part of the emitter its louvres leave visible from `position`, over the whole emitter
    // (Scene::MeasureLightHousing): p0.w packs, as 10-bit fractions, the part hidden straight in
    // front and its growth with the tangent of the view along u and along v, up to the steepest view
    // measured. The view is taken from the emitter's centre. Like the walls, only for renderers that
    // do not trace the housing.
    public float GetAreaLightGrilleTransmission(LightObject light, float3 position)
    {
        const uint packed = asuint(light.p0.w);
        if (light.lightType != LightTypeArea || packed == 0u || (packed >> 30u) != 0u)
        {
            return 1.0f;
        }
        const float front = float(packed & 1023u) * (1.0f / 1023.0f);
        const float2 slope = float2(float((packed >> 10u) & 1023u), float((packed >> 20u) & 1023u)) * (1.0f / 1023.0f);
        const float3 edgeU = light.p1.xyz - light.p0.xyz;
        const float3 edgeV = light.p3.xyz - light.p0.xyz;
        const float3 offset = position - (light.p0.xyz + 0.5f * (edgeU + edgeV));
        const float height = dot(offset, normalize(light.normal_area.xyz));
        if (height <= EPS)
        {
            return 1.0f;
        }
        // tan 50 degrees, the steepest view the measurement takes.
        const float kGrilleMaxTangent = 1.19175f;
        const float2 tangent =
            min(abs(float2(dot(offset, normalize(edgeU)), dot(offset, normalize(edgeV)))) / height, kGrilleMaxTangent);
        return saturate(1.0f - front - dot(slope, tangent));
    }

    public bool GetAreaLightVisibleUV(uint lightIndex, float3 position, out float2 uvMin, out float2 uvMax)
    {
        return GetAreaLightVisibleUV(Bindless.GetGpuscene().Lights[lightIndex], position, uvMin, uvMax);
    }

    public bool GetAreaLightVisibleUV(LightObject light, float3 position, out float2 uvMin, out float2 uvMax)
    {
        uvMin = float2(0.0f);
        uvMax = float2(1.0f);
        const uint packedU = asuint(light.p1.w);
        const uint packedV = asuint(light.p3.w);
        if (light.lightType != LightTypeArea || (packedU | packedV) == 0u)
        {
            return true;
        }
        const float4 walls = float4(f16tof32(packedU & 0xFFFFu), f16tof32(packedU >> 16u),
                                    f16tof32(packedV & 0xFFFFu), f16tof32(packedV >> 16u));
        const float3 edgeU = light.p1.xyz - light.p0.xyz;
        const float3 edgeV = light.p3.xyz - light.p0.xyz;
        const float3 offset = position - light.p0.xyz;
        const float height = dot(offset, normalize(light.normal_area.xyz));
        const float uu = dot(edgeU, edgeU);
        const float uv = dot(edgeU, edgeV);
        const float vv = dot(edgeV, edgeV);
        const float determinant = uu * vv - uv * uv;
        if (determinant <= EPS * EPS)
        {
            return true;
        }
        const float du = dot(offset, edgeU);
        const float dv = dot(offset, edgeV);
        const float2 projected = float2((du * vv - dv * uv) / determinant, (dv * uu - du * uv) / determinant);
        [unroll]
        for (uint axis = 0u; axis < 2u; ++axis)
        {
            const float low = walls[axis * 2u];
            const float high = walls[axis * 2u + 1u];
            const float p = projected[axis];
            if (p < 0.0f && low > 0.0f)
            {
                if (height <= low)
                {
                    return false;
                }
                uvMin[axis] = p * (1.0f - height / (height - low));
            }
            if (p > 1.0f && high > 0.0f)
            {
                if (height <= high)
                {
                    return false;
                }
                uvMax[axis] = p + (1.0f - p) * height / (height - high);
            }
        }
        return all(uvMin < uvMax);
    }

    // BSDF-independent evaluation of one finite light, for forward renderers that shade every
    // light deterministically instead of importance-sampling one of them. Returns the incident
    // direction and L_e * dOmega arriving at the shading point, so the caller applies its own
    // BRDF and receiver cosine. This is the same radiometry EvaluateLightDirectSample integrates
    // with the discrete selection PDF divided out, so summing it over all lights matches what the
    // path tracer converges to.
    public bool EvaluateLightIncident(uint lightIndex, float2 uv, float3 position,
                                      out float3 wi, out float3 incidentWeight,
                                      out float3 lightPosition)
    {
        wi = float3(0, 0, 1);
        incidentWeight = float3(0, 0, 0);
        lightPosition = float3(0, 0, 0);

        GPUScene gpuScene = Bindless.GetGpuscene();
        LightObject light = gpuScene.Lights[lightIndex];
        const float sampleMeasure = Common.GetLightSampleMeasure(light);
        if (sampleMeasure <= 0.0f)
        {
            return false;
        }
        Material lightMaterial = gpuScene.GetMaterial(light.lightMatIdx);
        if (lightMaterial.MaterialModel != MaterialDiffuseLight)
        {
            return false;
        }

        lightPosition = SampleLightPosition(light, CanonicalizeLightUV(light, uv));
        const float3 toLight = lightPosition - position;
        const float distanceSquared = dot(toLight, toLight);
        if (distanceSquared <= EPS * EPS)
        {
            return false;
        }
        wi = toLight * rsqrt(distanceSquared);

        float solidAngle;
        if (light.lightType == LightTypePoint)
        {
            // DiffuseLight RGB is radiant intensity for a point record, so the inverse-square
            // term alone converts it to irradiance per unit projected area.
            solidAngle = 1.0f / distanceSquared;
        }
        else
        {
            const float lightCosine = max(dot(normalize(light.normal_area.xyz), -wi), 0.0f);
            if (lightCosine <= 0.0f)
            {
                return false;
            }
            // A single centre sample stands in for the whole emitter. Clamping to the hemisphere
            // keeps a receiver that sits almost on a large quad from producing an unbounded
            // highlight, which a deterministic forward pass has no filtering to hide.
            solidAngle = min(sampleMeasure * lightCosine / distanceSquared, M_TWO_PI);
        }
        incidentWeight = lightMaterial.Diffuse.rgb * solidAngle;
        return any(incidentWeight > float3(0, 0, 0));
    }

    // The visible marker of an analytic point light is not an occluder of that light.
    // Shorten only the visibility segment; illumination still uses the analytic center.
    public float3 GetLightVisibilityTarget(uint lightIndex, float3 rayOrigin,
                                           float3 lightPosition)
    {
        LightObject light = Bindless.GetGpuscene().Lights[lightIndex];
        if (light.lightType != LightTypePoint || light.p0.w <= 0.0f)
        {
            return lightPosition;
        }
        const float3 segment = lightPosition - rayOrigin;
        const float distance = length(segment);
        if (distance <= EPS)
        {
            return lightPosition;
        }
        return lightPosition - segment * (min(light.p0.w, distance * 0.5f) / distance);
    }

    // The rectangle of area light `lightIndex` as seen from `position`, clipped to the hemisphere
    // above `normal`: the radiance it emits, the solid angle it covers there, and its vector
    // irradiance - the integral of the incident direction over it, from Lambert's edge formula.
    // dot(vectorIrradiance, normal) is the exact projected solid angle (an unshadowed Lambertian
    // receiver gets radiance times that, over pi), and the vector points along the cosine-weighted
    // mean incident direction. False for a point light, a non-emissive record, or a receiver that
    // sees only the back of the emitter or none of it above its horizon.
    public bool IntegrateAreaLight(uint lightIndex, float3 position, float3 normal,
                                   out float3 radiance, out float solidAngle,
                                   out float3 vectorIrradiance)
    {
        float2 uvMin;
        float2 uvMax;
        return IntegrateAreaLight(lightIndex, position, normal, radiance, solidAngle, vectorIrradiance,
                                  uvMin, uvMax);
    }

    // The same, also returning the part of the light that was integrated
    // (GetAreaLightVisibleUV), for a caller that places other samples on it.
    public bool IntegrateAreaLight(uint lightIndex, float3 position, float3 normal,
                                   out float3 radiance, out float solidAngle,
                                   out float3 vectorIrradiance, out float2 uvMin, out float2 uvMax)
    {
        radiance = float3(0.0f);
        solidAngle = 0.0f;
        vectorIrradiance = float3(0.0f);
        uvMin = float2(0.0f);
        uvMax = float2(1.0f);

        GPUScene gpuScene = Bindless.GetGpuscene();
        LightObject light = gpuScene.Lights[lightIndex];
        if (light.lightType != LightTypeArea)
        {
            return false;
        }
        Material lightMaterial = gpuScene.GetMaterial(light.lightMatIdx);
        if (lightMaterial.MaterialModel != MaterialDiffuseLight)
        {
            return false;
        }
        // Emitters are one-sided.
        if (dot(position - light.p0.xyz, light.normal_area.xyz) <= 0.0f)
        {
            return false;
        }

        // Only the part of the emitter the receiver sees past its housing and through its louvres.
        if (!GetAreaLightVisibleUV(light, position, uvMin, uvMax))
        {
            return false;
        }
        const float grille = GetAreaLightGrilleTransmission(light, position);
        if (grille <= 0.0f)
        {
            return false;
        }
        const float3 edgeU = light.p1.xyz - light.p0.xyz;
        const float3 edgeV = light.p3.xyz - light.p0.xyz;
        const float3 origin = light.p0.xyz + edgeU * uvMin.x + edgeV * uvMin.y - position;
        const float3 spanU = edgeU * (uvMax.x - uvMin.x);
        const float3 spanV = edgeV * (uvMax.y - uvMin.y);
        float3 corners[4];
        corners[0] = origin;
        corners[1] = origin + spanU;
        corners[2] = origin + spanU + spanV;
        corners[3] = origin + spanV;

        // Sutherland-Hodgman against the receiver's tangent plane: a quad loses at most one corner
        // and gains two, so the clipped polygon has at most five, and it stays convex.
        float3 polygon[5];
        uint count = 0u;
        for (uint i = 0u; i < 4u; ++i)
        {
            const float3 a = corners[i];
            const float3 b = corners[(i + 1u) & 3u];
            const float heightA = dot(a, normal);
            const float heightB = dot(b, normal);
            if (heightA >= 0.0f && count < 5u)
            {
                polygon[count++] = a;
            }
            if ((heightA >= 0.0f) != (heightB >= 0.0f) && count < 5u)
            {
                polygon[count++] = lerp(a, b, heightA / (heightA - heightB));
            }
        }
        if (count < 3u)
        {
            return false;
        }

        float3 edgeSum = float3(0.0f);
        const float3 first = normalize(polygon[0]);
        float3 previous = first;
        for (uint i = 1u; i <= count; ++i)
        {
            const float3 current = i < count ? normalize(polygon[i]) : first;
            const float3 normalTimesSine = cross(previous, current);
            const float sine = length(normalTimesSine);
            const float angle = atan2(sine, dot(previous, current));
            edgeSum += normalTimesSine * (sine > 1e-7f ? angle / sine : 1.0f);
            // Solid angle as a fan of spherical triangles (Van Oosterom and Strackee).
            if (i >= 2u && i < count)
            {
                const float3 middle = normalize(polygon[i - 1u]);
                const float triple = abs(dot(first, cross(middle, current)));
                const float denominator =
                    1.0f + dot(first, middle) + dot(first, current) + dot(middle, current);
                solidAngle += 2.0f * atan2(triple, denominator);
            }
            previous = current;
        }

        // The winding decides the sign; the vector irradiance points towards the emitter.
        vectorIrradiance = 0.5f * edgeSum;
        if (dot(vectorIrradiance, polygon[0] + polygon[1] + polygon[2]) < 0.0f)
        {
            vectorIrradiance = -vectorIrradiance;
        }
        radiance = lightMaterial.Diffuse.rgb * grille;
        return solidAngle > 1e-7f && any(radiance > float3(0.0f));
    }

    // Unit normal of an area light's emitting face, the plane it is mounted in. False for a point
    // light, which has neither.
    // Direct light reflected by a Lambertian surface at `position` per unit albedo (irradiance /
    // pi): the sun, and one finite light drawn from the light grid, each shadowed by `tracer`. The
    // probe bake evaluates it at every ray hit, and a path ending on the probes at its terminal
    // vertex (FPathTracingRenderer.ApplyTerminalRadiance), so both see the same direct light.
    public float3 LambertDirectRadiance(IRayTracer tracer, float3 position, float3 normal,
                                        float lightSelector, float2 lightUv)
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
                    if (!tracer.TraceAreaLightSegment(position, origin, target, EPS, lightIndex))
                    {
                        irradiance += incident * (NoL / lightPdf);
                    }
                }
            }
        }
        return irradiance * M_1_PI;
    }

    // Does a light use `materialIndex` as its emitter? Renderers that light registered emitters
    // analytically must not count their radiance a second time where a ray or a probe sees them.
    // Matched by material, not by point on the quad: a voxel hit lands on the emitter voxel's face,
    // not on the emitter's own plane.
    public bool IsRegisteredEmitterMaterial(float3 position, uint materialIndex)
    {
        GPUScene scene = Bindless.GetGpuscene();
        if (scene.Camera[0].LightCount == 0u || scene.SoftMeshShader.Lights == 0)
        {
            return false;
        }
        const FLightCell cell = GetLightCell(position);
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
        const FLightCell everyLight = GetGlobalLightCell();
        for (uint lightIndex = 0u; lightIndex < everyLight.Count; ++lightIndex)
        {
            if (scene.Lights[lightIndex].lightMatIdx == materialIndex)
            {
                return true;
            }
        }
        return false;
    }

    // Radius of the disc a light sample stands for, seen as a soft shadow's source: `areaFraction`
    // of an area light's rectangle (a quarter while four quadrature points rotate over it), or a
    // point light's proxy sphere.
    public float GetLightSampleRadius(uint lightIndex, float areaFraction)
    {
        LightObject light = Bindless.GetGpuscene().Lights[lightIndex];
        if (light.lightType != LightTypeArea)
        {
            return max(light.p0.w, 0.0f);
        }
        return sqrt(max(light.normal_area.w, 0.0f) * areaFraction * M_1_PI);
    }

    public bool GetAreaLightNormal(uint lightIndex, out float3 normal)
    {
        LightObject light = Bindless.GetGpuscene().Lights[lightIndex];
        normal = normalize(light.normal_area.xyz);
        return light.lightType == LightTypeArea;
    }

    // BSDF-aware finite/delta-light sample. Diffuse stays albedo-demodulated while
    // specular is complete radiance; lightPdf is the discrete light-selection probability.
    // Entry point for callers that just selected this light and therefore already hold its
    // selection probability. Re-deriving it would mean a second light-grid lookup per sample, and
    // SelectLightAt returns exactly what GetLightSelectionPdf reports for the same position and
    // light, so passing it through is the same number by construction rather than a second opinion.
    public bool EvaluateLightDirectSampleWithPdf(uint lightIndex, float lightPdf, float2 uv,
                                                 FBSDFContext context, out FDirectLighting direct,
                                                 out float3 lightPosition)
    {
        direct = FDirectLighting();
        lightPosition = float3(0, 0, 0);
        GPUScene gpuScene = Bindless.GetGpuscene();
        LightObject light = gpuScene.Lights[lightIndex];
        const float sampleMeasure = Common.GetLightSampleMeasure(light);
        if (sampleMeasure <= 0.0f || lightPdf <= 0.0f)
        {
            return false;
        }
        Material lightMaterial = gpuScene.GetMaterial(light.lightMatIdx);
        if (lightMaterial.MaterialModel != MaterialDiffuseLight)
        {
            return false;
        }

        lightPosition = SampleLightPosition(light, uv);
        const float3 toLight = lightPosition - context.Position;
        const float distanceSquared = dot(toLight, toLight);
        if (distanceSquared <= EPS * EPS)
        {
            return false;
        }
        const float3 wi = toLight * rsqrt(distanceSquared);
        const float cosL = dot(context.Normal, wi);
        const float surfaceCosine = max(cosL, 0.0f);
        // Subsurface wrap lets a Mixture take diffuse light a little past its terminator.
        if (cosL <= BSDFWrapLimit(context.Subsurface))
        {
            return false;
        }

        FBSDFEval bsdf = EvaluateSurfaceBSDF(context, wi);
        // Light geometry and pdf without the surface cosine: diffuse takes the wrapped
        // cosine, specular the true one.
        float lightGeometry;
        float specularMis = 1.0f;
        if (light.lightType == LightTypePoint)
        {
            // DiffuseLight RGB is radiant intensity for a point record. A point is a
            // delta-direction proposal, so a finite-density BSDF proposal cannot overlap it.
            lightGeometry = 1.0f / (distanceSquared * lightPdf);
        }
        else
        {
            const float lightCosine =
                max(dot(normalize(light.normal_area.xyz), -wi), 0.0f);
            if (lightCosine <= 0.0f)
            {
                return false;
            }
            const float lightPdfOmega =
                (lightPdf / sampleMeasure) * distanceSquared / lightCosine;
            specularMis = MIS(
                lightPdfOmega, EvaluateGlossyProposalPdf(context, wi));
            lightGeometry = lightCosine * sampleMeasure / (distanceSquared * lightPdf);
        }
        const float3 diffuseWeight = surfaceCosine > 0.0f ? bsdf.DiffuseDemodulated
                                                          : BSDFWrapDiffuseWeight(context);
        direct.DiffuseDemodulated = lightMaterial.Diffuse.rgb * diffuseWeight *
                                     BSDFWrappedDiffuseCosine(cosL, context.Subsurface) * lightGeometry;
        // Exact/near-delta reflection is handled by a direction sample in the renderer.
        if (context.PerceptualRoughness > BSDF_DELTA_ROUGHNESS)
        {
            direct.SpecularRadiance = lightMaterial.Diffuse.rgb * bsdf.Specular *
                                      (surfaceCosine * lightGeometry) * specularMis;
        }
        direct.SpecularRadiance += lightMaterial.Diffuse.rgb * lightGeometry *
            BSDFSheen(cosL, dot(context.Normal, context.Wo), context.Sheen, context.BaseColor);
        return any(direct.DiffuseDemodulated > float3(0, 0, 0)) ||
               any(direct.SpecularRadiance > float3(0, 0, 0));
    }

    // Entry point for callers holding only a light index - a stored ReSTIR reservoir, or a BSDF ray
    // that landed on an emitter. Resolves the selection probability at the shading point itself.
    public bool EvaluateLightDirectSample(uint lightIndex, float2 uv, FBSDFContext context,
                                          out FDirectLighting direct,
                                          out float3 lightPosition)
    {
        return EvaluateLightDirectSampleWithPdf(
            lightIndex, Common.GetLightSelectionPdf(lightIndex, context.Position), uv, context,
            direct, lightPosition);
    }

    // ReSTIR target/shading payload: BSDF-aware diffuse only, excluding the full
    // source PDF (discrete light probability divided by finite sample measure).
    public bool EvaluateLightDiffuseSampleWithPdf(uint lightIndex, float lightPdf, float2 uv,
                                                  FBSDFContext context, out float3 f,
                                                  out float3 lightPosition)
    {
        f = float3(0, 0, 0);
        FDirectLighting direct;
        if (!EvaluateLightDirectSampleWithPdf(lightIndex, lightPdf, uv, context, direct,
                                              lightPosition))
        {
            return false;
        }
        LightObject light = Bindless.GetGpuscene().Lights[lightIndex];
        const float sampleMeasure = Common.GetLightSampleMeasure(light);
        if (sampleMeasure <= 0.0f)
        {
            return false;
        }
        // Cancels the pdf the evaluator divided out, so the target function stays a pure
        // property of the surface and the light - identical whichever pixel's cell produced the
        // sample, which is what makes a reservoir safe to reuse across pixels.
        f = direct.DiffuseDemodulated * (lightPdf / sampleMeasure);
        return any(f > float3(0, 0, 0));
    }

    public bool EvaluateLightDiffuseSample(uint lightIndex, float2 uv, FBSDFContext context,
                                           out float3 f, out float3 lightPosition)
    {
        return EvaluateLightDiffuseSampleWithPdf(
            lightIndex, Common.GetLightSelectionPdf(lightIndex, context.Position), uv, context, f,
            lightPosition);
    }

    // The sun is modeled as a finite disk of angular radius 0.25 degrees. Sun sampling is
    // uniform over that cone, so a single cosine threshold, solid angle and sample pdf are
    // shared by every sun NEE / analytic-disk / MIS site below.
    public float SunCosAngularRadius() { return cos(0.25f / 180.0f * M_PI); }
    public float SunSolidAngle() { return M_TWO_PI * max(1.0f - SunCosAngularRadius(), 1e-7f); }
    public float SunSamplePdf() { return 1.0f / SunSolidAngle(); }

    public float3 SampleSunDirection(inout uint4 randomSeed, float3 sunDirection)
    {
        return AlignWithNormal(RandomInCone(randomSeed, SunCosAngularRadius()),
                               normalize(sunDirection));
    }

    public void AccumulateSunBSDF(FBSDFContext context, float3 wi, float visibility,
                                  float3 sunColor, inout FDirectLighting direct)
    {
        if (visibility <= 0.0f)
        {
            return;
        }
        FBSDFEval bsdf = EvaluateSurfaceBSDF(context, wi);
        const float cosL = dot(context.Normal, wi);
        const float NoL = max(cosL, 0.0f);
        const float3 diffuseWeight = NoL > 0.0f || context.Subsurface <= 0.0f
            ? bsdf.DiffuseDemodulated
            : BSDFWrapDiffuseWeight(context);
        direct.DiffuseDemodulated += sunColor * diffuseWeight *
                                     BSDFWrappedDiffuseCosine(cosL, context.Subsurface) * visibility;
        if (context.PerceptualRoughness > BSDF_DELTA_ROUGHNESS)
        {
            const float specularMis = MIS(
                SunSamplePdf(), EvaluateGlossyProposalPdf(context, wi));
            direct.SpecularRadiance += sunColor * bsdf.Specular * NoL * visibility * specularMis;
        }
        direct.SpecularRadiance += sunColor * visibility *
            BSDFSheen(cosL, dot(context.Normal, context.Wo), context.Sheen, context.BaseColor);
    }

    public float3 EvaluateAnalyticSunDisk(float3 rayDirection)
    {
        UniformBufferObject camera = Bindless.GetGpuscene().Camera[0];
        if (!camera.HasSun)
        {
            return float3(0, 0, 0);
        }
        if (dot(normalize(rayDirection), normalize(camera.SunDirection.xyz)) <
            SunCosAngularRadius())
        {
            return float3(0, 0, 0);
        }
        return camera.SunColor.rgb / SunSolidAngle();
    }
}

// FHardwareDirectIlluminator and FSoftwareTracingDirectIlluminator are type aliases of the
// generic FTracingDirectIlluminator, defined after the CSM helpers below (which the software
// sun-shadow policy depends on).

namespace Common
{
    // 基于 view-space 距离选 cascade（CascadeSplits 为正向距离）
    public uint SelectSunCascade(float viewDist, float4 splits)
    {
        if (viewDist < splits.x) return 0;
        if (viewDist < splits.y) return 1;
        if (viewDist < splits.z) return 2;
        return 3;
    }

    // CSM disk kernel 的随机旋转角：world position 白噪声 hash + 每帧 golden-ratio 去相关
    // （与 SceneSampling.ScreenSpaceHash 相同的时域序列）。逐点独立、逐帧变化，是时域
    // upscaler 把旋转 kernel 平均回均匀圆盘所需要的那种"快"噪声。
    float SunShadowJitterRotation(float3 worldPos, uint frame)
    {
        uint seed = (asuint(worldPos.x) * 0x9E3779B9u) ^ (asuint(worldPos.y) * 0x85EBCA6Bu) ^
                    (asuint(worldPos.z) * 0xC2B2AE35u);
        seed ^= seed >> 16u;
        seed *= 0x7FEB352Du;
        seed ^= seed >> 15u;
        seed *= 0x846CA68Bu;
        seed ^= seed >> 16u;
        return frac(float(seed & 0x00FFFFFFu) / 16777216.0f + float(frame) * 0.6180339887f);
    }

    // Least filter radius of the CSM disk kernel in world units, at least one texel of the selected
    // cascade. A fixed texel radius would blur 4x wider in world space each cascade out and, on the
    // old 8cm cascade-0 texels, wider than a character's arm.
    static const float SUN_SHADOW_FILTER_WORLD_RADIUS = 0.03f;
    static const float SUN_SHADOW_FILTER_MIN_TEXELS = 1.0f;
    // The penumbra grows with the distance from the occluder (PCSS): its radius is that distance
    // times the tangent of the sun's angular radius, the same 0.25 degree disc the path tracer
    // samples. The blocker search looks as far as an occluder this many metres away could shadow,
    // and no penumbra is wider than SUN_SHADOW_FILTER_MAX_TEXELS of the cascade.
    static const float SUN_SHADOW_SEARCH_OCCLUDER_DISTANCE = 30.0f;
    static const float SUN_SHADOW_FILTER_MAX_TEXELS = 8.0f;
    // Receiver offsets, in texels of the selected cascade: the normal offset grows as the surface
    // turns away from the sun, the depth bias covers the filter footprint on a sloped receiver.
    static const float SUN_SHADOW_NORMAL_OFFSET_TEXELS = 1.0f;
    static const float SUN_SHADOW_DEPTH_BIAS_TEXELS = 0.5f;
    static const float SUN_SHADOW_MAX_SLOPE = 4.0f;

    // 8-tap Vogel disk，对 4 个 CSM cascade 都通用。normal offset、depth bias 与 filter 半径
    // 都以所选 cascade 的 texel 世界尺寸表示，因此在世界空间里各 cascade 一致，不随 cascade
    // 的覆盖范围和深度范围放大。
    // 返回 [0,1]，1 = 完全无遮蔽，0 = 完全阴影。
    // 有时域累积（时域超分的 PrimaryRayJitter，或静止相机的渐进累积）时 disk kernel 逐帧随机
    // 旋转：单帧是有颗粒感的随机采样，多帧把旋转 kernel 平均成均匀圆盘，得到比固定 3x3 PCF
    // 更软、无带状伪影的半影；无时域累积时旋转角固定为 0，退化为确定性 disk PCF。
    // 半影宽度按 PCSS 随遮挡距离变化：先在最宽半影范围内找遮挡物，取平均深度求距离。
    public float SampleSunShadowCSM(float3 worldPos, float3 normal, float viewDist)
    {
        UniformBufferObject Camera = Bindless.GetGpuscene().Camera[0];
        uint c = Common.SelectSunCascade(viewDist, Camera.CascadeSplits);

        const float texelWorld = max(Camera.CascadeTexelWorldSize[c], 1e-5f);
        const float depthRange = max(Camera.CascadeDepthRange[c], 1e-3f);

        const float3 N = normalize(normal);
        const float NoL = saturate(dot(N, Camera.SunDirection.xyz));
        const float sinTheta = sqrt(saturate(1.0f - NoL * NoL));
        const float tanTheta = min(sinTheta / max(NoL, 1e-3f), SUN_SHADOW_MAX_SLOPE);

        const float sunTan = tan(0.25f / 180.0f * M_PI);
        const float searchTexels = clamp(
            max(SUN_SHADOW_FILTER_WORLD_RADIUS, SUN_SHADOW_SEARCH_OCCLUDER_DISTANCE * sunTan) / texelWorld,
            SUN_SHADOW_FILTER_MIN_TEXELS, SUN_SHADOW_FILTER_MAX_TEXELS);

        // Normal offset moves the lookup off the receiver's own depth texels; its size follows the
        // texel so cascade 0 keeps contact shadows instead of inheriting a far cascade's offset.
        const float3 offsetPos = worldPos + N * (SUN_SHADOW_NORMAL_OFFSET_TEXELS * texelWorld * sinTheta);

        float4 lightPos = mul(Camera.SunCascadeViewProjection[c], float4(offsetPos, 1.0));
        float3 projCoords = lightPos.xyz / lightPos.w;
        float2 uv = projCoords.xy * 0.5 + 0.5;

        // 出 cascade 视椎视为无遮挡
        if (any(uv < float2(0.0)) || any(uv > float2(1.0)))
            return 1.0f;
        if (projCoords.z < 0.0f || projCoords.z > 1.0f)
            return 1.0f;

        Sampler2D shadowMap = Bindless.GetShadowMap(int(c));
        uint2 texSize;
        shadowMap.GetDimensions(texSize.x, texSize.y);
        float2 texelSize = 1.0f / float2(texSize);

        const float rotation = Camera.PrimaryRayJitter || Camera.ProgressiveRender
            ? Common.SunShadowJitterRotation(worldPos, Camera.TotalFrames)
            : 0.0f;

        // Blocker search over the widest penumbra this cascade allows. World-space bias converted
        // into the cascade's [0,1] depth: half a texel plus the depth the receiver plane drops
        // across the radius.
        const float searchBias =
            texelWorld * (SUN_SHADOW_DEPTH_BIAS_TEXELS + searchTexels * tanTheta * 0.5f) / depthRange;
        float blockerDepth = 0.0f;
        float blockerCount = 0.0f;
        [unroll]
        for (uint tap = 0u; tap < 8u; ++tap)
        {
            const float radius = sqrt((float(tap) + 0.5f) * 0.125f);
            const float theta = float(tap) * 2.39996323f + (rotation + 0.5f) * M_TWO_PI;
            const float2 offset = (searchTexels * radius) * texelSize * float2(cos(theta), sin(theta));
            const float closestDepth = shadowMap.SampleLevel(uv + offset, 0).r;
            if (projCoords.z - searchBias > closestDepth)
            {
                blockerDepth += closestDepth;
                blockerCount += 1.0f;
            }
        }
        // No blocker among the search taps is not proof of none: eight taps over an eight-texel
        // disc can step over a thin occluder. Filter at the least radius then, as before PCSS.
        const float occluderDistance =
            blockerCount > 0.0f ? (projCoords.z - blockerDepth / blockerCount) * depthRange : 0.0f;
        const float filterTexels = clamp(
            max(SUN_SHADOW_FILTER_WORLD_RADIUS, occluderDistance * sunTan) / texelWorld,
            SUN_SHADOW_FILTER_MIN_TEXELS, searchTexels);
        const float bias =
            texelWorld * (SUN_SHADOW_DEPTH_BIAS_TEXELS + filterTexels * tanTheta * 0.5f) / depthRange;

        float shadow = 0.0f;
        [unroll]
        for (uint tap = 0u; tap < 8u; ++tap)
        {
            // Vogel disk：golden-angle 螺旋均匀覆盖圆盘，旋转副本在时域平均下收敛到
            // 整个均匀圆盘。
            const float radius = sqrt((float(tap) + 0.5f) * 0.125f);
            const float theta = float(tap) * 2.39996323f + rotation * M_TWO_PI;
            float2 offset = (filterTexels * radius) * texelSize * float2(cos(theta), sin(theta));
            float closestDepth = shadowMap.SampleLevel(uv + offset, 0).r;
            shadow += (projCoords.z - bias) > closestDepth ? 0.0f : 1.0f;
        }
        return shadow * 0.125f;
    }

    // Primary-surface diffuse transmission only. Ordinary Lambertian materials have zero
    // Reserved2; the BSDF, secondary rays and cached indirect lighting never consume it.
    public float FoliageDirectWeight(Material material, float3 normal, float3 lightDirection)
    {
        if (material.MaterialModel != MaterialLambertian || material.Reserved2 <= 0.0f)
            return 0.0f;
        return saturate(material.Reserved2) * exp(-8.0f * max(material.Reserved3, 0.0f)) *
               max(-dot(normal, lightDirection), 0.0f);
    }

    public float3 FoliageShadowOrigin(float3 position, float3 normal, float3 lightDirection,
                                     float thickness)
    {
        // Cross the local closed stalk, not the whole clump. Keep the offset bounded so
        // surrounding terrain/buildings still occlude transmission in the existing shadow path.
        const float travel = min(2.0f * max(thickness, 0.0f) /
                                 max(-dot(normal, lightDirection), 0.25f), 0.35f);
        return position + lightDirection * travel;
    }
}

public struct FShadowMapDirectIlluminator : IDirectIlluminator
{
    public void DirectIlluminate(inout uint4 RandomSeed, FBSDFContext context,
                                 inout FDirectLighting directLighting)
    {
        UniformBufferObject Camera = Bindless.GetGpuscene().Camera[0];
        const float3 lightVector = Camera.SunDirection.xyz;
        const float3 d = BSDFWrappedDiffuseCosine(dot(lightVector, context.Normal), context.Subsurface) * M_1_PI;

        float shadow = 0.0f;
        if (Camera.HasSun)
        {
            float viewDist = -mul(Camera.ModelView, float4(context.Position, 1.0f)).z;
            shadow = Common.SampleSunShadowCSM(BSDFShadowOrigin(context), context.Normal, viewDist);
        }
        // Preserve SoftwareModern's existing Lambert-only contract.
        directLighting.DiffuseDemodulated = Camera.SunColor.rgb * d * shadow;
    }

    public void DirectIlluminatePrimary(inout uint4 RandomSeed, int2 pixel, FBSDFContext context,
                                        inout FDirectLighting directLighting)
    {
        DirectIlluminate(RandomSeed, context, directLighting);
    }
}

// Sun-shadow policy: the only thing that differs between the hardware and software-tracing
// direct illuminators. Hardware casts a ray-query occlusion ray along the sampled sun
// direction; software tracing samples the CSM cascades. Everything else (light NEE, ReSTIR
// gather) is shared by FTracingDirectIlluminator below.
public interface ISunShadowPolicy
{
    // Sun visibility in [0,1] at the shading point for the sampled sun direction.
    float SunShadow(FBSDFContext context, float3 sunSampleDirection);
}

public struct FRayOcclusionSunShadow : ISunShadowPolicy
{
    FHardwareRayTracer tracer;
    public float SunShadow(FBSDFContext context, float3 sunSampleDirection)
    {
        return tracer.TraceOcclusion(BSDFShadowOrigin(context), sunSampleDirection) ? 0.0f : 1.0f;
    }
}

public struct FCsmSunShadow : ISunShadowPolicy
{
    public float SunShadow(FBSDFContext context, float3 sunSampleDirection)
    {
        UniformBufferObject camera = Bindless.GetGpuscene().Camera[0];
        const float viewDistance = -mul(camera.ModelView, float4(context.Position, 1.0f)).z;
        return Common.SampleSunShadowCSM(BSDFShadowOrigin(context), context.Normal, viewDistance);
    }
}

// BSDF-aware direct lighting shared by the hardware path tracer and software tracing. The
// visibility tracer (TTracer) and the sun-shadow policy (TSun) are the only degrees of
// freedom; sun NEE, finite/delta-light NEE and primary-surface ReSTIR gather are common.
// SoftwareTracing keeps the CSM sun while adding finite/delta-light NEE through finite
// voxel-DDA visibility. ReSTIR replaces only the primary Lambertian/Mixture diffuse light
// term; per-bounce DirectIlluminate keeps the classic single-sample estimator so SHARC
// accounting is unchanged.
public struct FTracingDirectIlluminator<TTracer : IRayTracer, TSun : ISunShadowPolicy>
    : IDirectIlluminator
{
    // SoftwareModern keeps AmbientCube as its indirect tracer. Its near-delta glossy ray cannot
    // therefore land on a registered area emitter, so that renderer opts into the analytic
    // emitter fallback below. Other renderers keep this disabled to preserve their existing
    // glossy/MIS policy.
    public bool EnableAnalyticDeltaLightReflection;
    public bool EnableFoliageDirect;
    public uint FoliageMaterialId;
    // Set on the primary view when ReSTIR is active (see DirectIlluminatePrimary).
    public bool RestirPrimary;
    // Primary-hit state for the ReSTIR temporal gates, set by the entry shader after
    // PrimaryHit. Must come from renderer state: reading the freshly written G-buffer back
    // inside the same invocation is not coherent.
    public uint PrimaryInstanceId;
    public float2 PrimaryMotionPixels;

    // Explicit __init: a bare local declaration does not reliably apply field initializers,
    // and an uninitialized RestirPrimary sent the SharcUpdate pass into the ReSTIR path with
    // a null parameter table (GPU page fault / device lost on some GPUs).
    public __init()
    {
        EnableAnalyticDeltaLightReflection = false;
        EnableFoliageDirect = false;
        FoliageMaterialId = 0;
        RestirPrimary = false;
        PrimaryInstanceId = 0;
        PrimaryMotionPixels = float2(0, 0);
    }

    TTracer tracer;
    TSun sunShadow;

    void SunIlluminate(inout uint4 randomSeed, FBSDFContext context,
                       inout FDirectLighting directLighting)
    {
        UniformBufferObject camera = Bindless.GetGpuscene().Camera[0];
        float3 lightVector = normalize(camera.SunDirection.xyz);
        float shadow = 0.0f;
        if (camera.HasSun)
        {
            lightVector = Common.SampleSunDirection(randomSeed, lightVector);
            shadow = sunShadow.SunShadow(context, lightVector);
        }
        Common.AccumulateSunBSDF(context, lightVector, shadow, camera.SunColor.rgb,
                                 directLighting);
    }

    void LightIlluminate(inout uint4 randomSeed, FBSDFContext context, bool includeDiffuse,
                         inout FDirectLighting directLighting)
    {
        GPUScene gpuScene = Bindless.GetGpuscene();
        UniformBufferObject camera = gpuScene.Camera[0];
        if (camera.LightCount == 0 || gpuScene.SoftMeshShader.Lights == 0)
        {
            return;
        }

        uint lightIndex;
        float lightPdf;
        if (!Common.SelectLightAt(context.Position, RandomFloat(randomSeed), lightIndex, lightPdf))
        {
            return;
        }
        LightObject light = gpuScene.Lights[lightIndex];
        if (Common.GetLightSampleMeasure(light) <= 0.0f)
        {
            return;
        }

        const float2 uv = Common.CanonicalizeLightUV(light, RandomFloat2(randomSeed));
        FDirectLighting sampleDirect;
        float3 lightPosition;
        if (!Common.EvaluateLightDirectSampleWithPdf(lightIndex, lightPdf, uv, context,
                                                      sampleDirect, lightPosition))
        {
            return;
        }

        const float3 shadowOrigin = tracer.GetAreaLightShadowOrigin(
            BSDFShadowOrigin(context), context.Normal, lightPosition, EPS2);
        const float3 visibilityTarget =
            Common.GetLightVisibilityTarget(lightIndex, shadowOrigin, lightPosition);
        if (!tracer.TraceAreaLightSegment(context.Position, shadowOrigin, visibilityTarget, EPS, lightIndex))
        {
            if (includeDiffuse)
            {
                directLighting.DiffuseDemodulated += sampleDirect.DiffuseDemodulated;
            }
            directLighting.SpecularRadiance += sampleDirect.SpecularRadiance;
        }
    }

    // Use a private RNG copy so the extra light sample cannot change secondary-ray sampling.
    void FoliageIlluminate(uint4 randomSeed, FBSDFContext context,
                           inout FDirectLighting directLighting)
    {
        if (!EnableFoliageDirect) return;
        GPUScene scene = Bindless.GetGpuscene();
        const Material material = scene.GetMaterial(FoliageMaterialId);
        if (material.MaterialModel != MaterialLambertian || material.Reserved2 <= 0.0f) return;
        const UniformBufferObject camera = scene.Camera[0];
        if (camera.HasSun)
        {
            const float3 L = normalize(camera.SunDirection.xyz);
            const float weight = Common.FoliageDirectWeight(material, context.Normal, L);
            if (weight > 0.0f)
            {
                const float3 origin = Common.FoliageShadowOrigin(
                    context.Position, context.Normal, L, material.Reserved3);
                FBSDFContext shadowContext = context;
                shadowContext.Position = origin;
                shadowContext.Normal = -context.Normal;
                shadowContext.TerminatorOffset = 0.0f;
                const float visibility = sunShadow.SunShadow(shadowContext, L);
                directLighting.DiffuseDemodulated += camera.SunColor.rgb * (weight * visibility * M_1_PI);
            }
        }

        if (camera.LightCount == 0 || scene.SoftMeshShader.Lights == 0) return;
        uint lightIndex;
        float lightPdf;
        if (!Common.SelectLightAt(context.Position, RandomFloat(randomSeed), lightIndex, lightPdf)) return;
        const float2 uv = Common.CanonicalizeLightUV(scene.Lights[lightIndex], RandomFloat2(randomSeed));
        float3 L;
        float3 incident;
        float3 lightPosition;
        if (!Common.EvaluateLightIncident(lightIndex, uv, context.Position, L, incident, lightPosition)) return;
        const float weight = Common.FoliageDirectWeight(material, context.Normal, L);
        if (weight <= 0.0f) return;
        const float3 origin = Common.FoliageShadowOrigin(
            context.Position, context.Normal, L, material.Reserved3);
        const float3 shadowOrigin = tracer.GetAreaLightShadowOrigin(origin, -context.Normal, lightPosition, EPS2);
        const float3 target = Common.GetLightVisibilityTarget(lightIndex, shadowOrigin, lightPosition);
        if (!tracer.TraceAreaLightSegment(context.Position, shadowOrigin, target, EPS, lightIndex))
            directLighting.DiffuseDemodulated += incident * (weight * M_1_PI / lightPdf);
    }

    void AnalyticDeltaLightIlluminate(FBSDFContext context,
                                      inout FDirectLighting directLighting)
    {
        if (!EnableAnalyticDeltaLightReflection ||
            context.PerceptualRoughness > BSDF_DELTA_ROUGHNESS)
        {
            return;
        }

        GPUScene gpuScene = Bindless.GetGpuscene();
        UniformBufferObject camera = gpuScene.Camera[0];
        if (camera.LightCount == 0 || gpuScene.SoftMeshShader.Lights == 0)
        {
            return;
        }

        const float3 reflectionDirection = normalize(reflect(-context.Wo, context.Normal));
        const float3 fresnel = BSDFFresnelConductorF82(
            max(dot(context.Normal, context.Wo), 0.0f), BSDFMaterialF0(context),
            context.Metalness, context.PerceptualRoughness);
        Common.FLightCell lightCell = Common.GetGlobalLightCell();
        for (uint lightSlot = 0u; lightSlot < lightCell.Count; ++lightSlot)
        {
            const uint lightIndex = lightCell.GetLightIndex(lightSlot);
            LightObject light = gpuScene.Lights[lightIndex];
            if (light.lightType != LightTypeArea)
            {
                continue;
            }

            const float2 uv = Common.GetAreaLightSpecularUV(
                lightIndex, context.Position, reflectionDirection);
            float3 lightDirection;
            float3 incidentWeight;
            float3 lightPosition;
            if (!Common.EvaluateLightIncident(lightIndex, uv, context.Position,
                                              lightDirection, incidentWeight, lightPosition))
            {
                continue;
            }

            // GetAreaLightSpecularUV clamps a miss to the nearest edge. Reject that edge point
            // unless it is still effectively on the ideal reflection ray.
            if (dot(reflectionDirection, lightDirection) < 0.999f)
            {
                continue;
            }

            const float3 shadowOrigin = tracer.GetAreaLightShadowOrigin(
                BSDFShadowOrigin(context), context.Normal, lightPosition, EPS2);
            if (tracer.TraceAreaLightSegment(context.Position, shadowOrigin, lightPosition, EPS, lightIndex))
            {
                continue;
            }

            const Material lightMaterial = gpuScene.GetMaterial(light.lightMatIdx);
            directLighting.SpecularRadiance += fresnel * lightMaterial.Diffuse.rgb;
        }
    }

    public void DirectIlluminate(inout uint4 randomSeed, FBSDFContext context,
                                 inout FDirectLighting directLighting)
    {
        SunIlluminate(randomSeed, context, directLighting);
        LightIlluminate(randomSeed, context, true, directLighting);
        AnalyticDeltaLightIlluminate(context, directLighting);
    }

    public void DirectIlluminatePrimary(inout uint4 randomSeed, int2 pixel, FBSDFContext context,
                                        inout FDirectLighting directLighting)
    {
        SunIlluminate(randomSeed, context, directLighting);
        // ReSTIR owns only material-aware diffuse. View-dependent specular stays in the
        // primary tracing pass and never enters the reservoir/cache.
        if (RestirPrimary && (context.MaterialModel == MaterialLambertian ||
                              context.MaterialModel == MaterialMixture))
        {
            // A non-delta Mixture still needs the light-sampled specular proposal paired with
            // EvaluateGlossyDirect; ReSTIR replaces only its diffuse light sampling.
            if (context.MaterialModel == MaterialMixture &&
                context.PerceptualRoughness > BSDF_DELTA_ROUGHNESS)
            {
                LightIlluminate(randomSeed, context, false, directLighting);
            }
            // Gather only: the light contribution is produced by the ReSTIR spatial / shade
            // pass (Core.RestirSpatialShade.comp.slang) and added to the diffuse channel there,
            // after this dispatch completes.
            RestirPrimaryGather(randomSeed, pixel, context,
                                PrimaryInstanceId, PrimaryMotionPixels, tracer);
        }
        else
        {
            LightIlluminate(randomSeed, context, true, directLighting);
        }
        AnalyticDeltaLightIlluminate(context, directLighting);
        FoliageIlluminate(randomSeed, context, directLighting);
    }
}

// Hardware path tracer: ray-query sun occlusion + ray-query light visibility.
public typealias FHardwareDirectIlluminator =
    FTracingDirectIlluminator<FHardwareRayTracer, FRayOcclusionSunShadow>;

// Software tracing: CSM sun + finite voxel-DDA light visibility.
public typealias FSoftwareTracingDirectIlluminator =
    FTracingDirectIlluminator<FSoftwareRayTracer, FCsmSunShadow>;
