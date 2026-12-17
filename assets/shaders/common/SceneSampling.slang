implementing PathTracing;

#include "PreProcessor.slang"
import Shader.VisibilityBuffer;
import Shader.SurfaceBuffer;

// Scene-space sampling helpers shared across the renderer: object-id encoding, page
// index, motion vectors, spherical-harmonic / IBL evaluation, G-buffer fetch and the
// screen-space trace fallback. Split out of the former Shading.slang grab-bag.

namespace Common
{
    public uint EncodeObjectId(uint instanceId, bool selected, bool hovered, bool locked, bool danger)
    {
        uint objectId = OBJECT_ID_FLAG_VALID | (instanceId & OBJECT_ID_INSTANCE_MASK);
        if (selected)
        {
            objectId |= OBJECT_ID_FLAG_SELECTED;
        }
        if (hovered)
        {
            objectId |= OBJECT_ID_FLAG_HOVERED;
        }
        if (locked)
        {
            objectId |= OBJECT_ID_FLAG_LOCKED;
        }
        if (danger)
        {
            objectId |= OBJECT_ID_FLAG_DANGER;
        }
        return objectId;
    }

    // Shading-strategy flags for the Primary Surface (Shader/SurfaceBuffer.slang). Material
    // *identity* stays in the resolved material id; these say how the pixel has to be shaded, which
    // is what a scheduler buckets on. Kept next to the other G-buffer encoders so every writer of
    // RT_BSDF_DATA derives them the same way.
    public uint MakeSurfaceFlags(in Material material)
    {
        uint flags = 0u;
        if (material.MaterialModel == MaterialDiffuseLight)
        {
            flags |= Surface.kFlagEmissive;
        }
        if (material.MaterialModel == MaterialMetallic)
        {
            flags |= Surface.kFlagMetallic;
        }
        if (material.MaterialModel == MaterialDielectric)
        {
            flags |= Surface.kFlagDielectric;
        }
        if (material.MRATextureId >= 0)
        {
            flags |= Surface.kFlagHasMra;
        }
        if (material.NormalTextureId >= 0)
        {
            flags |= Surface.kFlagHasNormalMap;
        }
        return flags;
    }

    float3 CalculateRayAABBEntry(float3 rayOrigin, float3 rayDir, float3 boxMin, float3 boxMax)
    {
        float3 t1 = (boxMin - rayOrigin) / rayDir;
        float3 t2 = (boxMax - rayOrigin) / rayDir;
        
        float3 tMin = min(t1, t2);
        float3 tMax = max(t1, t2);
        
        float tNear = max(max(tMin.x, tMin.y), tMin.z);
        float tFar = min(min(tMax.x, tMax.y), tMax.z);
        
        if (all(rayOrigin >= boxMin) && all(rayOrigin <= boxMax))
            return rayOrigin;
        
        if (tNear > tFar || tFar < 0.0)
            return rayOrigin;
        
        float tEntry = max(tNear, 0.0);
        return rayOrigin + rayDir * tEntry;
    }

    // Pure function: previous-minus-current unjittered position in half-NDC units (callers scale
    // by the render size to get render-pixel motion). History validity lives in RT_HISTORY_AGE,
    // which Core.SurfaceBuild derives from this vector and the previous frame's object ids.
    public float2 CalculateMotionVector(in UniformBufferObject Camera, NodeProxy node, Vertex v)
    {
        float4 currFrameHPos = mul(Camera.ViewProjectionUnJit, float4(v.Position, 1));
        float2 currfpos = currFrameHPos.xy / currFrameHPos.w * 0.5;
        float4 prevFrameHPos = mul(mul(Camera.PrevViewProjectionUnJit, node.combinedPrevTS), float4(v.Position, 1));
        float2 prevfpos = prevFrameHPos.xy / prevFrameHPos.w * 0.5;
        return prevfpos - currfpos;
    }

    // Samples-per-pixel multiplier for a freshly disoccluded pixel: its upscaler history is gone,
    // so for the first Camera.TemporalFrames frames of history age (RT_HISTORY_AGE) it takes
    // Camera.LowHistorySampleScale times the samples. TemporalFrames 0 disables the boost.
    public int DisocclusionSampleMultiplier(uint historyAge)
    {
        let Camera = Bindless.GetGpuscene().Camera[0];
        return historyAge < Camera.TemporalFrames
            ? int(clamp(Camera.LowHistorySampleScale, 1u, 16u))
            : 1;
    }

    public float2 CalculateSkyMotionVector(in UniformBufferObject Camera, float3 worldRayDirection)
    {
        // Sky radiance is infinitely far away: camera translation must not contribute to
        // its motion, while camera rotation (and projection changes) still must reproject it.
        float4 currFrameHPos = mul(Camera.ViewProjectionUnJit, float4(worldRayDirection, 0));
        float4 prevFrameHPos = mul(Camera.PrevViewProjectionUnJit, float4(worldRayDirection, 0));
        float2 currfpos = currFrameHPos.xy / currFrameHPos.w * 0.5;
        float2 prevfpos = prevFrameHPos.xy / prevFrameHPos.w * 0.5;
        return prevfpos - currfpos;
    }

    float3 mikkTSpace(float3 vNt, float3 normal, float4 tangent)
    {
        vNt = vNt * 2.0 - 1.0;
        float3 vB = tangent.w * cross(normal, tangent.xyz);
        normal = normalize(vNt.x * tangent.xyz + vNt.y * vB + vNt.z * normal);
        return normal;
    }

    // Smooth value noise in [-1, 1] for the macro albedo variation.
    float MacroHash(float2 cell)
    {
        return frac(sin(dot(cell, float2(127.1f, 311.7f))) * 43758.5453f);
    }

    float MacroNoise(float2 p)
    {
        const float2 i = floor(p);
        const float2 f = frac(p);
        const float2 u = f * f * (3.0f - 2.0f * f);
        const float a = MacroHash(i);
        const float b = MacroHash(i + float2(1, 0));
        const float c = MacroHash(i + float2(0, 1));
        const float d = MacroHash(i + float2(1, 1));
        return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y) * 2.0f - 1.0f;
    }

    // Baked vertex shading (Vertex.hpp payload), applied to the primary albedo:
    //  - occlusion: soft cavity / wall-foot darkening, a little cooler as it deepens so it
    //    reads as shade rather than dirt;
    //  - macro variation: two world-space octaves (~13 m and ~37 m) of +-6% value and +-3%
    //    warm/cool, which breaks the 2-3 m repeat of a print over a long wall or road.
    public float3 ApplyVertexShading(in Vertex vertex, float3 albedo)
    {
        if (vertex.Occlusion > 0.0f)
        {
            const float depth = saturate(vertex.Occlusion / VERTEX_MAX_OCCLUSION);
            albedo *= (1.0f - vertex.Occlusion) * lerp(float3(1.0f), float3(0.93f, 0.97f, 1.05f), depth);
        }
        if ((vertex.ShadingFlags & 1u) != 0u)
        {
            const float2 p = vertex.Position.xz;
            const float value = 0.6f * MacroNoise(p / 13.0f) + 0.4f * MacroNoise(p / 37.0f + 17.3f);
            const float warmth = MacroNoise(p / 23.0f + 41.7f);
            albedo *= (1.0f + 0.06f * value) * float3(1.0f + 0.03f * warmth, 1.0f, 1.0f - 0.03f * warmth);
        }
        return saturate(albedo);
    }

    uint FindGroundMarkTile(uint4* table, uint layer, int2 tile)
    {
        uint hash = (uint(tile.x) * 0x8da6b343u) ^ (uint(tile.y) * 0xd8163841u) ^ (layer * 0xcb1ab31fu);
        hash ^= hash >> 16u;
        uint slot = hash & (GROUND_MARK_TABLE_SIZE - 1u);
        for (;;)
        {
            const uint4 entry = table[slot];
            if (entry.w == 0u || (all(entry.xy == uint2(tile)) && entry.z == layer))
            {
                return entry.w;
            }
            slot = (slot + 1u) & (GROUND_MARK_TABLE_SIZE - 1u);
        }
    }

    // One byte per texel: kind in bits 6-7 (snow, mud, wet, scuff), strength in bits 0-5.
    // Mirrors FGroundMarkAtlas::Stamp. Returns the strength in the kind's channel.
    float4 LoadGroundMark(uint* pixels, uint tile, int2 p)
    {
        if (tile == 0u)
        {
            return float4(0.0f);
        }
        const uint index = (tile - 1u) * GROUND_MARK_TILE_PIXELS * GROUND_MARK_TILE_PIXELS +
            uint(p.y) * GROUND_MARK_TILE_PIXELS + uint(p.x);
        const uint value = (pixels[index >> 2u] >> ((index & 3u) * 8u)) & 255u;
        const float strength = float(value & 63u) / 63.0f;
        const uint kind = value >> 6u;
        return float4(kind == 0u, kind == 1u, kind == 2u, kind == 3u) * strength;
    }

    public float4 SampleGroundMark(uint64_t atlas, uint layer, float2 position)
    {
        if (atlas == 0 || layer == 0u)
        {
            return float4(0.0f);
        }
        const float2 grid = position * GROUND_MARK_TEXELS_PER_METER - 0.5f;
        const int2 basePixel = int2(floor(grid));
        const int tileSize = int(GROUND_MARK_TILE_PIXELS);
        const int2 tile = int2(floor(float2(basePixel) / float(tileSize)));
        const int2 local = basePixel - tile * tileSize;
        uint4* table = (uint4*)atlas;
        uint* pixels = (uint*)(atlas + uint64_t(GROUND_MARK_TABLE_SIZE * 16u));
        const uint page = FindGroundMarkTile(table, layer, tile);
        const bool crossesX = local.x == tileSize - 1;
        const bool crossesZ = local.y == tileSize - 1;
        const uint pageX = crossesX ? FindGroundMarkTile(table, layer, tile + int2(1, 0)) : page;
        const uint pageZ = crossesZ ? FindGroundMarkTile(table, layer, tile + int2(0, 1)) : page;
        const uint pageXZ = crossesX && crossesZ ? FindGroundMarkTile(table, layer, tile + int2(1)) :
            crossesX ? pageX : pageZ;
        const int x1 = crossesX ? 0 : local.x + 1;
        const int z1 = crossesZ ? 0 : local.y + 1;
        const float2 f = frac(grid);
        return lerp(lerp(LoadGroundMark(pixels, page, local), LoadGroundMark(pixels, pageX, int2(x1, local.y)), f.x),
                    lerp(LoadGroundMark(pixels, pageZ, int2(local.x, z1)), LoadGroundMark(pixels, pageXZ, int2(x1, z1)), f.x), f.y);
    }

    // SCAD paint uses a nonmetal Mixture. -1 is reserved for mountain snow.
    bool HasPaintDecal(Material m)
    {
        return m.MaterialModel == MaterialMixture && m.Reserved3 < -1.0f;
    }

    // Polar paint profiles reserve one range for snowfall and one for draped ground blending.
    static const float snowRoadOffset = 512.0f;
    bool HasRoadSnow(Material m)
    {
        return HasPaintDecal(m) && m.Reserved3 < -snowRoadOffset;
    }

    public bool HasRoadBed(Material m)
    {
        return HasPaintDecal(m) && m.Reserved3 < -2.0f * snowRoadOffset;
    }

    float2 DetailUV(Material m, float2 uv)
    {
        const float repeat = -1.0f - m.Reserved3 - (HasRoadBed(m) ? 2.0f * snowRoadOffset : HasRoadSnow(m) ? snowRoadOffset : 0.0f);
        return HasPaintDecal(m) ? uv * repeat : uv;
    }

    public struct FSurfaceSample
    {
        public float4 Albedo;
        public float Roughness;
        public float Metalness;
        public float PaintCoverage;
    };

    public bool HasBiomeBlend(Material m)
    {
        return m.MaterialModel == MaterialMixture && m.Reserved3 > -1.0f && m.Reserved3 < 0.0f;
    }

    // The UV lanes of blended land carry slots + weights. Project every layer
    // in the same frame, including when a secondary ray samples just the base.
    float2 BiomeUV(Material m, Vertex v)
    {
        return v.Position.xz / max(m.NormalTextureScale, 0.01f);
    }

    // Keep color, roughness and relief on the same chipped contour.
    public FSurfaceSample SampleSurfaceMaterial(Material m, Vertex vertex)
    {
        const float2 uv = HasBiomeBlend(m) ? BiomeUV(m, vertex) : vertex.TexCoord;
        float4 base = float4(1.0f);
        if (m.DiffuseTextureId >= 0)
            base = Bindless.GetSampleTexture(m.DiffuseTextureId).SampleLevel(uv, 0);
        float4 mra = float4(1.0f);
        if (m.MRATextureId >= 0)
            mra = Bindless.GetSampleTexture(m.MRATextureId).SampleLevel(uv, 0);

        FSurfaceSample result;
        result.Albedo = m.Diffuse * base;
        result.Roughness = m.Fuzziness * mra.g;
        result.Metalness = m.Metalness * mra.b;
        result.PaintCoverage = 0.0f;
        if (!HasPaintDecal(m) || m.DiffuseTextureId < 0 || m.MRATextureId < 0) return result;

        // The distance field stores 0.5 on the contour, increasing by 3 per metre outside.
        const float distance = (mra.b - 0.5f) / 3.0f;
        const float3 grain = Bindless.GetSampleTexture(m.DiffuseTextureId).SampleLevel(DetailUV(m, uv), 0).rgb;
        // Limit subpixel grain and soften the contour by the projected pixel width.
        let camera = Bindless.GetGpuscene().Camera;
        const float3 toEye = mul(camera[0].ModelViewInverse, float4(0, 0, 0, 1)).xyz - vertex.Position;
        const float range = max(length(toEye), 0.001f);
        const float facing = max(abs(dot(vertex.Normal, toEye / range)), 0.2f);
        const float pixelsPerRadian = 0.5f * camera[0].ViewportRect.w * abs(camera[0].ProjectionUnJit[1][1]);
        const float footprint = range / max(pixelsPerRadian * facing, 1.0f);
        const float aa = clamp(0.5f * footprint, 0.002f, 0.065f);
        const float fine = 1.0f - smoothstep(0.012f, 0.080f, footprint);
        const float contrast = (base.g - grain.g) / max(base.g + grain.g, 0.001f);
        const float chip = saturate(0.5f + contrast * 2.0f);
        const float edge = distance + (chip - 0.40f) * (0.025f + 0.055f * fine);
        const float paint = (1.0f - smoothstep(-aa, aa, edge)) * (1.0f - smoothstep(0.86f, 1.0f, chip) * fine);
        const float3 substrate = lerp(base.rgb, grain, 0.30f + 0.45f * fine);
        result.Albedo.rgb = lerp(substrate, m.Diffuse.rgb * (0.94f - 0.36f * chip), paint);
        // The binder fills pores. Wear gradually breaks up its specular highlight.
        result.PaintCoverage = paint;
        result.Roughness = lerp(m.Fuzziness, mra.g, paint);
        if (HasRoadSnow(m))
        {
            // Wind deposits snow across the pavement, independent of road width,
            // ribbon boundaries and the phase of the repeating paint texture.
            const float2 p = vertex.Position.xz;
            const float2 wind = float2(dot(p, float2(0.96f, 0.28f)), dot(p, float2(-0.28f, 0.96f)));
            const float warp = MountainSnowNoise(p / 2.4f).x;
            const float broad = MountainSnowNoise(wind / float2(9.0f, 4.6f)).x;
            const float streak = MountainSnowNoise(wind / float2(3.7f, 0.93f) + warp * 0.68f).x;
            const float flecks = MountainSnowNoise(p / 0.37f).x * (1.0f - smoothstep(0.08f, 0.32f, footprint));
            const float drift = 0.44f * broad + 0.36f * streak + 0.20f * flecks + contrast * fine * 0.25f;
            const float snow = smoothstep(0.09f, 0.48f, drift) * 0.86f;
            const float3 powder = float3(0.59f, 0.64f, 0.69f) * (1.0f + 0.13f * streak + 0.09f * flecks);
            result.Albedo.rgb = lerp(result.Albedo.rgb, powder, snow);
            result.Roughness = lerp(result.Roughness, 0.79f, snow);
            result.PaintCoverage *= 1.0f - snow;
        }
        result.Metalness = 0.0f;
        return result;
    }

    FMountainSnowSample SampleBiomeLayer(Material m, Vertex v, float3 rayDir)
    {
        if (HasMountainSnow(m)) return SampleMountainSnow(v, rayDir);
        const FSurfaceSample sample = SampleSurfaceMaterial(m, v);
        FMountainSnowSample layer;
        layer.Albedo = sample.Albedo.rgb;
        layer.Roughness = sample.Roughness;
        layer.Normal = v.Normal;
        if (m.NormalTextureId >= 0)
        {
            const float2 xy = Bindless.GetSampleTexture(m.NormalTextureId).SampleLevel(BiomeUV(m, v), 0).xy * 2.0f - 1.0f;
            const float detail = saturate(abs(dot(v.Normal, rayDir)) * 5.0f);
            const float3 perturb = float3(xy.x, 0, xy.y);
            layer.Normal = normalize(v.Normal + (perturb - v.Normal * dot(perturb, v.Normal)) * detail);
        }
        return layer;
    }

    // Compute shaders and ray hits have no screen derivatives. Estimate the
    // longest footprint on the surface so fine islands disappear before aliasing.
    float EdgeFootprint(Vertex v, float3 rayDir)
    {
        let camera = Bindless.GetGpuscene().Camera[0];
        const float3 eye = mul(camera.ModelViewInverse, float4(0, 0, 0, 1)).xyz;
        const float pixels = 0.5f * camera.ViewportRect.w * abs(camera.ProjectionUnJit[1][1]);
        return length(v.Position - eye) / max(1.0f, pixels * max(0.12f, abs(dot(v.Normal, rayDir))));
    }

    // Rotate successive octaves to break up the lattice. Keep more energy in
    // the fine scales than the broad mountain noise so chips detach from the rim.
    float EdgeFragments(float2 p, float footprint)
    {
        float2 uv = p / 0.32f;
        float span = footprint / 0.32f;
        float sum = 0.0f;
        float amplitude = 0.52f;
        for (int i = 0; i < 4 && span < 0.6f; ++i)
        {
            sum += amplitude * (1.0f - smoothstep(0.16f, 0.6f, span)) * MountainSnowNoise(uv).x;
            uv = mul(float2x2(1.72f, -1.29f, 1.29f, 1.72f), uv) + float2(9.3f, 15.7f);
            span *= 2.15f;
            amplitude *= 0.74f;
        }
        return sum;
    }

    FMountainSnowSample SampleBiomes(Material primary, Vertex v, NodeProxy node, float3 rayDir)
    {
        const float2 extra = saturate((frac(v.TexCoord) - 0.125f) / 0.75f);
        if (extra.x + extra.y < 0.001f) return SampleBiomeLayer(primary, v, rayDir);

        // Sharpen the interpolated votes into a band. Perturb each layer by
        // its own world-space field so exchanging primary and neighbour gives
        // the same contour on both sides of a shared edge.
        float3 weight = float3(saturate(1.0f - extra.x - extra.y), extra);
        const int3 slots = int3(v.MaterialIndex, FetchMaterialId(node, uint(v.TexCoord.x)),
                                FetchMaterialId(node, uint(v.TexCoord.y)));
        const float2 p = v.Position.xz;
        const float width = primary.RefractionIndex2;
        const float footprint = EdgeFootprint(v, rayDir);
        const float detail = 1.0f - smoothstep(0.015f, 0.17f, footprint);
        const float rim = 1.0f - smoothstep(0.61f, 0.83f, max(weight.x, max(weight.y, weight.z)));
        [unroll] for (int i = 0; i < 3; ++i)
        {
            if (weight[i] > 0.0f)
            {
                // Material indices are scene-local and can change after a reload.
                Material layer = primary;
                if (i != 0) layer = Bindless.GetGpuscene().GetMaterial(slots[i]);
                const float seed = HasMountainSnow(layer) ? 1.0f : dot(layer.Diffuse.rgb, float3(7, 13, 23));
                const float2 q = p + float2(17.1f, 31.7f) * seed;
                float drift = 0.19f * MacroNoise(q / 3.5f) + 0.13f * MacroNoise(q / 0.83f);
                if (rim > 0.0f && detail > 0.0f)
                    drift += 0.61f * rim * EdgeFragments(q, footprint);
                weight[i] *= max(0.05f, 1.0f + drift * min(1.0f, width * 2.5f));
            }
        }
        const float peak = max(weight.x, max(weight.y, weight.z));
        weight *= smoothstep(peak - width * lerp(0.65f, 0.19f, detail), peak, weight);
        weight /= max(0.0001f, weight.x + weight.y + weight.z);
        FMountainSnowSample result = FMountainSnowSample();
        [loop] for (int j = 0; j < 3; ++j)
        {
            if (weight[j] > 0.0001f)
            {
                Material m = primary;
                if (j != 0) m = Bindless.GetGpuscene().GetMaterial(slots[j]);
                const FMountainSnowSample layer = SampleBiomeLayer(m, v, rayDir);
                result.Albedo += layer.Albedo * weight[j];
                result.Normal += layer.Normal * weight[j];
                result.Roughness += layer.Roughness * weight[j];
            }
        }
        result.Normal = normalize(result.Normal);
        return result;
    }

    public bool FetchGBuffer(inout Vertex inVertex, in Material inMaterial, in NodeProxy proxy, float3 rayDir, out float4 outAlbedo, out float4 outNormal)
    {
        FSurfaceSample sampled = FSurfaceSample();
        float roughness;
        const bool blendLand = HasBiomeBlend(inMaterial);
        if (blendLand)
        {
            const FMountainSnowSample surface = SampleBiomes(inMaterial, inVertex, proxy, rayDir);
            outAlbedo = float4(surface.Albedo, 1.0f);
            roughness = surface.Roughness;
            inVertex.Normal = surface.Normal;
        }
        else
        {
            sampled = SampleSurfaceMaterial(inMaterial, inVertex);
            outAlbedo = sampled.Albedo;
            if (inMaterial.MaterialModel != MaterialDiffuseLight)
            {
                Vertex shadingVertex = inVertex;
                if (HasRoadBed(inMaterial)) shadingVertex.Occlusion = 0.0f;
                outAlbedo.rgb = ApplyVertexShading(shadingVertex, outAlbedo.rgb);
            }
            roughness = sampled.Roughness;
            if (HasMountainSnow(inMaterial))
            {
                const FMountainSnowSample surface = SampleMountainSnow(inVertex, rayDir);
                outAlbedo.rgb = surface.Albedo;
                roughness = surface.Roughness;
                inVertex.Normal = surface.Normal;
            }
        }
        if (HasRoadBed(inMaterial))
        {
            const float3 bed = inVertex.LocalTangent.xyz;
            const float cap = saturate((frac(bed.x) - 0.125f) / 0.75f);
            const float across = abs(2.0f * inVertex.Occlusion / VERTEX_MAX_OCCLUSION - 1.0f);
            const float radius = length(float2(across * sqrt(saturate(1.0f - cap * cap)), cap));
            if (radius > 0.57f)
            {
                Vertex ground = inVertex;
                ground.MaterialIndex = FetchMaterialId(proxy, uint(bed.x));
                ground.TexCoord = bed.yz;
                const Material base = Bindless.GetGpuscene().GetMaterial(ground.MaterialIndex);
                const FMountainSnowSample land = SampleBiomes(base, ground, proxy, rayDir);
                const float2 p = ground.Position.xz;
                const float edge = smoothstep(0.57f, 0.95f, radius);
                const float footprint = EdgeFootprint(ground, rayDir);
                const float spread = lerp(0.095f, 0.46f, smoothstep(0.015f, 0.17f, footprint));
                float drift = 0.23f * MountainSnowNoise(p / 1.85f).x + 0.14f * MountainSnowNoise(p / 0.42f).x;
                if (edge < 1.0f) drift += 0.56f * EdgeFragments(p, footprint);
                const float t = smoothstep(0.5f - spread, 0.5f + spread, edge + drift * 4.0f * edge * (1.0f - edge));
                outAlbedo.rgb = lerp(outAlbedo.rgb, land.Albedo, t);
                roughness = lerp(roughness, land.Roughness, t);
                inVertex.Normal = normalize(lerp(inVertex.Normal, land.Normal, t));
                sampled.PaintCoverage = lerp(sampled.PaintCoverage, 1.0f, t);
            }
        }
        const uint groundLayer = (proxy.reserved2 >> NODE_PROXY_GROUND_MARK_LAYER_SHIFT) & NODE_PROXY_GROUND_MARK_LAYER_MASK;
        const uint64_t markAtlas = Bindless.GetGpuscene().Camera[0].GroundMarkAtlas;
        bool marked = false;
        float snowPolish = 0.0f;
        if (groundLayer != 0u && markAtlas != 0 && inVertex.Normal.y > 0.35f)
        {
            // x snow (compressed, cold shadowed), y mud (dark wet soil), z wet (damp tyre lanes on
            // a hard surface), w scuff (dry ground turned over).
            const float4 mark = SampleGroundMark(markAtlas, groundLayer, inVertex.Position.xz);
            marked = any(mark > 0.0f);
            const float3 substrate = outAlbedo.rgb;
            outAlbedo.rgb *= 1.0f - mark.x * float3(0.42f, 0.35f, 0.28f) - mark.y * float3(0.38f, 0.43f, 0.48f) -
                mark.z * float3(0.40f, 0.39f, 0.37f) - mark.w * float3(0.20f, 0.23f, 0.26f);
            // Only the compressed center polishes. The feathered edges blend into loose snow.
            snowPolish = smoothstep(0.10f, 0.64f, mark.x);
            const float polishedSnowRoughness = 0.06f;
            roughness *= 1.0f - mark.y * 0.66f - mark.z * 0.55f;
            roughness = lerp(roughness, min(roughness, polishedSnowRoughness), snowPolish);
            roughness = lerp(roughness, 1.0f, mark.w * 0.35f);

            // Mud on a pale substrate: a tyre has torn through a thin crust.
            // Keep fragments of snow in the tread and let the shoulder feather
            // into the original surface. Dark mud beds retain their wet finish.
            if (mark.y > 0.0f)
            {
                const float crust = smoothstep(0.24f, 0.54f, min(substrate.r, min(substrate.g, substrate.b)));
                const float2 p = inVertex.Position.xz;
                const float clump = MacroNoise(p * 3.1f);
                const float grit = MacroNoise(p * 13.0f + 5.4f);
                const float churn = mark.y + clump * 0.35f + grit * 0.28f;
                const float exposed = crust * smoothstep(0.33f, 0.94f, churn) * saturate(mark.y * 2.0f);
                const float3 soil = lerp(float3(0.38f, 0.248f, 0.145f), float3(0.148f, 0.081f, 0.038f),
                                         saturate(churn - 0.32f));
                outAlbedo.rgb = lerp(outAlbedo.rgb, soil * (1.0f + grit * 0.32f), exposed);
                roughness = lerp(roughness, 0.79f - 0.21f * exposed + 0.07f * grit, crust * saturate(mark.y * 3.0f));
            }
        }

        // Normal map handling
        if (!blendLand && inMaterial.NormalTextureId >= 0)
        {
            // normal mapping use interpolated normal
            float3 vNt = Bindless.GetSampleTexture(inMaterial.NormalTextureId).SampleLevel(DetailUV(inMaterial, inVertex.TexCoord), 0).rgb;
            // Normal maps are sampled without mips: toward grazing view the
            // texels under one pixel average away, so fade the perturbation
            // there instead of letting it alias into moire and dark speckle.
            // On a floor the view angle tracks distance, which is where it bites.
            const float3 toEye = -rayDir;
            const float facing = abs(dot(inVertex.Normal.rgb, toEye));
            const float detail = saturate(facing * 5.0f) * (1.0f - 0.90f * snowPolish)
                               * lerp(1.0f, 0.35f, sampled.PaintCoverage);
            vNt.xy = (vNt.xy * 2.0f - 1.0f) * detail * 0.5f + 0.5f;
            // here we need local space normal and tangent
            float3 mapped;
            if (HasRoadBed(inMaterial))
            {
                const float2 xy = (vNt.xy * 2.0f - 1.0f) * (1.0f - sampled.PaintCoverage);
                mapped = normalize(inVertex.Normal + float3(xy.x, 0, xy.y));
            }
            else
            {
                mapped = normalize(TransformAffineNormal(
                    proxy.worldTS, mikkTSpace(vNt, inVertex.LocalNormal, inVertex.LocalTangent)));
            }
            // A relief normal must still face the eye, or the sample shades black.
            const float side = dot(inVertex.Normal.rgb, toEye) >= 0.0f ? 1.0f : -1.0f;
            const float lean = dot(mapped, toEye) * side;
            if (lean < 0.05f)
            {
                mapped = normalize(mapped + toEye * side * (0.05f - lean));
            }
            outNormal.rgb = mapped;
            outNormal.a = roughness;
            inVertex.Normal.rgb = outNormal.rgb; // Update vertex normal for further calculations
        }
        else
        {
            outNormal = float4(inVertex.Normal.rgb, roughness);
        }
        return marked;
    }

    float3 EvaluateSHWithBandWeights(
        float SHCoefficients[3][9],
        float3 direction,
        float rotate,
        float3 bandWeights)
    {
        // Apply rotation around Y-axis (0 to 2 maps to 0 to 360 degrees)
        float angle = rotate * 3.14159265358979323846f;
        float cosAngle = cos(angle);
        float sinAngle = sin(angle);

        float3 rotatedDirection = float3(
            direction.x * cosAngle + direction.z * sinAngle,
            direction.y,
            -direction.x * sinAngle + direction.z * cosAngle);

        // SH basis function evaluation
        static const float SH_C0 = 0.282095f;
        static const float SH_C1 = 0.488603f;
        static const float SH_C2 = 1.092548f;
        static const float SH_C3 = 0.315392f;
        static const float SH_C4 = 0.546274f;

        float basis[9];
        basis[0] = SH_C0;
        basis[1] = -SH_C1 * rotatedDirection.y;
        basis[2] = SH_C1 * rotatedDirection.z;
        basis[3] = -SH_C1 * rotatedDirection.x;
        basis[4] = SH_C2 * rotatedDirection.x * rotatedDirection.y;
        basis[5] = -SH_C2 * rotatedDirection.y * rotatedDirection.z;
        basis[6] = SH_C3 * (3.f * rotatedDirection.y * rotatedDirection.y - 1.0f);
        basis[7] = -SH_C2 * rotatedDirection.x * rotatedDirection.z;
        basis[8] = SH_C4 * (rotatedDirection.x * rotatedDirection.x - rotatedDirection.z * rotatedDirection.z);

        float3 color = float3(0.0, 0.0, 0.0);
        for (int i = 0; i < 9; ++i)
        {
            float bandWeight = i == 0 ? bandWeights.x : (i <= 3 ? bandWeights.y : bandWeights.z);
            color.r += SHCoefficients[0][i] * basis[i] * bandWeight;
            color.g += SHCoefficients[1][i] * basis[i] * bandWeight;
            color.b += SHCoefficients[2][i] * basis[i] * bandWeight;
        }

        return color;
    };

    public float3 EvaluateSH(float SHCoefficients[3][9], float3 direction, float rotate)
    {
        return EvaluateSHWithBandWeights(SHCoefficients, direction, rotate, float3(1.0f));
    }

    public float3 EvaluateDiffuseSH(float SHCoefficients[3][9], float3 normal, float rotate)
    {
        // Lambert cosine convolution divided by pi, yielding reflected radiance
        // for a unit-albedo diffuse surface.
        return EvaluateSHWithBandWeights(SHCoefficients, normal, rotate, float3(1.0f, 2.0f / 3.0f, 0.25f));
    }

    public float4 SampleIBLRough(uint skyIdx, float3 direction, float rotate)
    {
        float3 rayColor = EvaluateSH(Bindless.GetGpuscene().HDRSHs[skyIdx].coefficients, direction, rotate);
        return float4(rayColor * 1.0f, 1.0);
    };

    public float4 SampleIBLDiffuse(uint skyIdx, float3 normal, float rotate)
    {
        float3 irradiance = EvaluateDiffuseSH(
            Bindless.GetGpuscene().HDRSHs[skyIdx].coefficients, normalize(normal), rotate);
        return float4(max(irradiance, float3(0.0f)), 1.0f);
    }

    // Highest mip of a prefiltered HDR environment. Mip m holds GGX roughness m / HDR_PREFILTER_MAX_LOD
    // (kHdrPrefilterMipLevels - 1 in TextureCodecsModule.cpp); the two must stay equal.
    public static const float HDR_PREFILTER_MAX_LOD = 7.0f;

    public float4 SampleIBL(uint skyIdx, float3 direction, float rotate, float roughness)
    {
        float3 d = normalize(direction);
        float2 t = float2((atan2(d.x, d.z) + M_PI * rotate) * M_1_OVER_TWO_PI, acos(d.y) * M_1_PI);
        return min(float4(10, 10, 10, 1),
                   Bindless.GetSampleTexture(skyIdx).SampleLevel(t, saturate(roughness) * HDR_PREFILTER_MAX_LOD));
    };

    // Screen-space trace against the Primary Surface: each step reads the resolved surface instead
    // of running a full get_material_data (three vertex fetches, a barycentric solve and attribute
    // interpolation) per step. Only the software tracing renderer marches here, and it always has a
    // surface.
    public bool TraceInScreenSpace(float3 position, float3 rayDir, float maxDistance,
                                   float depthTolerance, out float3 outPosition,
                                   out float3 outNormal, out uint outMaterialIdx)
    {
        UniformBufferObject Camera = Bindless.GetGpuscene().Camera[0];
        const uint viewBase = Bindless.GetGpuscene().CustomData0;

        const int maxSteps = 5;
        const float stepSize = maxDistance / float(maxSteps);
        const float3 rayStart = position + rayDir * 0.1;

        outPosition = float3(0, 0, 0);
        outNormal = float3(0, 0, 1);
        outMaterialIdx = 0;

        const int2 size = int2(Surface.Dimensions(viewBase));

        for (int i = 0; i < maxSteps; i++)
        {
            const float3 currentPos = rayStart + rayDir * (i * stepSize);
            float4 currentPosProj = mul(Camera.ViewProjection, float4(currentPos, 1.0));
            currentPosProj.xyz /= currentPosProj.w;
            const float2 currentUV = currentPosProj.xy * 0.5 + 0.5;
            if (any(currentUV < float2(0.0)) || any(currentUV > float2(1.0)))
                continue;

            const int2 sampleCoord = clamp(int2(currentUV * float2(size)), int2(0), size - 1);
            const Surface.FSurfaceGeometry sample = Surface.LoadGeometry(viewBase, sampleCoord);
            if (!Surface.IsValid(sample.Depth))
                continue;

            const float3 samplePosition = Surface.ReconstructPosition(
                Camera.ProjectionInverse, Camera.ModelViewInverse, sampleCoord, uint2(size),
                sample.Depth);
            const float viewSpaceCurrentDepth = mul(Camera.ModelView, float4(currentPos, 1.0)).z;
            const float viewSpaceSampleDepth = mul(Camera.ModelView, float4(samplePosition, 1.0)).z;

            if (viewSpaceCurrentDepth < viewSpaceSampleDepth &&
                viewSpaceCurrentDepth > viewSpaceSampleDepth - depthTolerance)
            {
                outPosition = samplePosition;
                outNormal = normalize(sample.Normal);
                outMaterialIdx = Surface.LoadMaterialId(viewBase, sampleCoord);
                return true;
            }
        }
        return false;
    }

    // Interleaved-gradient spatial hash, decorrelated per frame by the golden ratio so a temporal
    // resolve sees a genuinely new offset every frame. Core.GTAO deliberately drifts far slower
    // because it has a spatial filter to lean on; a dithered binary shadow has none, so its
    // sequence has to move fast enough for TAA to average it back out.
    float ScreenSpaceHash(uint2 pixel, uint frame)
    {
        const float seed = dot(float2(pixel), float2(0.06711056f, 0.00583715f));
        return frac(52.9829189f * frac(seed) + float(frame) * 0.6180339887f);
    }

    // World position and camera-facing plane of the occluder at a pixel, read from the Primary
    // Surface: a march step costs two texture reads instead of fetching three vertices, re-skinning
    // them, transforming them and intersecting the triangle plane.
    //
    // The plane it reports is the *shading* plane, not the exact geometric triangle plane: normal
    // maps and smooth vertex normals perturb it. For an occlusion approximation that is the right
    // trade (see the accuracy caveats on ScreenSpaceShadowVisibility); a caller that genuinely
    // needs the exact triangle plane has to intersect the visibility buffer itself.
    bool LoadOccluderPlane(int2 pixel, int2 size, out float3 worldPosition,
                           out float3 worldNormal)
    {
        worldPosition = float3(0, 0, 0);
        worldNormal = float3(0, 0, 1);
        UniformBufferObject Camera = Bindless.GetGpuscene().Camera[0];
        const Surface.FSurfaceGeometry geometry =
            Surface.LoadGeometry(Bindless.GetGpuscene().CustomData0, pixel);
        if (!Surface.IsValid(geometry.Depth))
        {
            return false;
        }
        const float normalLengthSquared = dot(geometry.Normal, geometry.Normal);
        if (normalLengthSquared < 1e-8f)
        {
            return false;
        }

        worldPosition = Surface.ReconstructPosition(
            Camera.ProjectionInverse, Camera.ModelViewInverse, pixel, uint2(size), geometry.Depth);
        // Orient toward the camera for the same reason the visibility plane does: callers reason
        // about what lies in front of or behind the face the camera can see.
        const float3 eye = mul(Camera.ModelViewInverse, float4(0, 0, 0, 1)).xyz;
        const float3 normal = geometry.Normal * rsqrt(normalLengthSquared);
        worldNormal = dot(normal, worldPosition - eye) > 0.0f ? -normal : normal;
        return true;
    }

    // Coarse contact shadow between a shading point and a finite light, marched against the
    // visibility buffer. The visibility buffer only holds what the camera can see, so every
    // uncertain path here fails *open*: a missed occluder is a light leak that reads as soft
    // lighting, while a false occluder is a black blotch that reads as a bug.
    //
    // Known limits, inherent to screen-space data: occluders outside the frame or hidden behind
    // nearer geometry cast nothing, and the fixed step count cannot resolve an occluder thinner
    // than the local step. Callers must treat this as an approximation, never as a shadow test.
    public float ScreenSpaceShadowVisibility(float3 position, float3 normal, float3 lightPosition,
                                             float maxTraceDistance, uint2 screenPixel,
                                             bool temporalDither)
    {
        UniformBufferObject Camera = Bindless.GetGpuscene().Camera[0];
        const float3 toLight = lightPosition - position;
        const float lightDistance = length(toLight);
        if (lightDistance <= EPS || maxTraceDistance <= EPS)
        {
            return 1.0f;
        }
        const float3 wi = toLight / lightDistance;

        // The emitter's own geometry is in the visibility buffer. Marching all the way to it makes
        // every light shadow the very surfaces it illuminates, so stop short of the emitter.
        const float traceLength = min(maxTraceDistance, lightDistance) * 0.95f;
        if (traceLength <= EPS)
        {
            return 1.0f;
        }

        const float receiverViewZ = mul(Camera.ModelView, float4(position, 1.0f)).z;
        // Biases scale with view depth so they stay a roughly constant number of pixels instead of
        // a constant world distance, which is what actually governs reconstruction error here.
        const float depthScale = max(abs(receiverViewZ), 1.0f);
        const float planeBias = 0.004f * depthScale;
        const float3 rayOrigin = position + normal * planeBias;
        const float3 rayEnd = rayOrigin + wi * traceLength;

        const float4 clipStart = mul(Camera.ViewProjection, float4(rayOrigin, 1.0f));
        const float4 clipEnd = mul(Camera.ViewProjection, float4(rayEnd, 1.0f));
        // A shading point behind the near plane has no screen-space neighbourhood to march.
        const float minClipW = 0.05f;
        if (clipStart.w <= minClipW)
        {
            return 1.0f;
        }
        // A light toward the camera pushes the far end behind the near plane; clip the segment
        // there rather than dropping the shadow, since w is affine along the world-space segment.
        float endFraction = 1.0f;
        if (clipEnd.w < minClipW)
        {
            endFraction = saturate((minClipW - clipStart.w) / (clipEnd.w - clipStart.w));
        }
        if (endFraction <= 0.01f)
        {
            return 1.0f;
        }

        const int2 size = int2(Visibility.Dimensions(gpuScene.CustomData0));
        const float dither = ScreenSpaceHash(screenPixel, temporalDither ? Camera.TotalFrames : 0u);

        // Short projected segments do not benefit from twelve visibility lookups. Scale the march
        // budget in screen space so distant/small lights use 4 steps, medium segments 8, and only
        // long rays pay the original 12-step cost.
        const float4 clippedEnd = lerp(clipStart, clipEnd, endFraction);
        const float2 startPixel = (clipStart.xy / clipStart.w) * (0.5f * float2(size));
        const float2 endPixel = (clippedEnd.xy / clippedEnd.w) * (0.5f * float2(size));
        const float projectedLength = length(endPixel - startPixel);
        const uint maximumSteps = clamp(Camera.LightObjectShadowSteps, 4u, 12u);
        const uint stepCount = projectedLength <= 24.0f
            ? min(4u, maximumSteps)
            : (projectedLength <= 96.0f ? min(8u, maximumSteps) : maximumSteps);
        for (uint i = 0u; i < stepCount; ++i)
        {
            // Quadratic spacing concentrates the budget near the receiver, where contact shadows
            // carry the contact cue and where a missed step is most visible.
            const float s = (float(i) + dither) / float(stepCount);
            const float fraction = endFraction * s * s;

            const float4 clip = lerp(clipStart, clipEnd, fraction);
            if (clip.w < minClipW)
            {
                break;
            }
            const float2 uv = (clip.xy / clip.w) * 0.5f + 0.5f;
            if (any(uv < float2(0.0f)) || any(uv >= float2(1.0f)))
            {
                // The ray left the frame; nothing further along it is knowable.
                break;
            }

            float3 occluderPosition;
            float3 occluderNormal;
            const int2 sampleCoord = clamp(int2(uv * float2(size)), int2(0), size - 1);
            if (!LoadOccluderPlane(sampleCoord, size, occluderPosition, occluderNormal))
            {
                continue;
            }

            // Every point of a shadow ray leaving a lit surface lies above that surface's tangent
            // plane, so anything at or below the plane cannot occlude it. Skipping those is exact,
            // not a bias hack, and it is what keeps a flat surface from shadowing itself: under
            // grazing light the ray rides its own plane, where any depth comparison there is pure
            // reconstruction noise and dithers into a stipple pattern.
            if (dot(occluderPosition - position, normal) <= planeBias)
            {
                continue;
            }

            // Measure against the occluder's own plane rather than comparing view depths at the
            // sampled texel. Both describe the same geometry, but a texel of a surface seen
            // near edge-on spans a large depth range, so a depth comparison there is dominated by
            // texel slope - which is what banded the wall/ceiling junction. The plane distance
            // has no such error. The thickness bound remains a guess: the visibility buffer
            // records a front face, never the depth of the solid behind it.
            const float3 rayPosition = lerp(rayOrigin, rayEnd, fraction);
            const float behindSurface = -dot(occluderNormal, rayPosition - occluderPosition);
            const float thickness = max(0.2f, depthScale * 0.03f);
            if (behindSurface > planeBias && behindSurface < thickness)
            {
                // Fade a hit found near the frame border: the occluder is about to scroll out of
                // the visibility buffer, and a hard cutoff there pops as the camera turns.
                const float2 borderDistance = min(uv, 1.0f - uv);
                return 1.0f - saturate(min(borderDistance.x, borderDistance.y) / 0.08f);
            }
        }
        return 1.0f;
    }
}
