#include "Modules/ScadLoader/FScadLoader.h"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Data/Material.hpp"
#include "Engine/Assets/Loaders/FProcModel.hpp"
#include "Modules/ScadLoader/FScadEvaluator.h"
#include "Modules/ScadLoader/FScadShared.h"
#include "Modules/ScadLoader/FScadTerrain.h"
#include "Engine/Assets/Loaders/LoaderRegistry.hpp"
#include "Engine/Assets/Loaders/LoaderUtils.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/noise.hpp>
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtx/quaternion.hpp>

#include <fmt/format.h>
#include <spdlog/spdlog.h>
#include <xxhash.h>

namespace Assets
{
    namespace
    {
        // Loader defaults for baked vertex occlusion (gk_ao overrides per subtree).
        constexpr float kScadDefaultOcclusion = 1.0f;
        constexpr float kScadDefaultGround = 0.35f;

        Material ScadMaterialFromColor(const glm::vec4& color, const Scad::ScadMaterialProperties& properties)
        {
            const glm::vec3 rgb(color.r, color.g, color.b);
            if (properties.biomeBlend > 0.f)
            {
                // Negative fractional profiles, between mountain snow (-1) and sheen (>=0).
                // Opaque terrain uses its unused transmission IOR for the blend width.
                auto material = Material::Mixture(rgb, properties.roughness);
                material.Reserved3 = properties.mountainSnow ? -0.75f : -0.5f;
                material.RefractionIndex2 = properties.biomeBlend;
                if (properties.style.ior > 0.f) material.RefractionIndex = properties.style.ior;
                if (properties.texture)
                {
                    const auto maps = ProceduralTexture::AcquireMaps(*properties.texture);
                    material.DiffuseTextureId = maps.albedo;
                    material.NormalTextureId = maps.normal;
                    material.MRATextureId = maps.mra;
                    material.NormalTextureScale = properties.texture->scale;
                }
                return material;
            }
            if (properties.mountainSnow)
            {
                return Material::MountainSnow(rgb);
            }
            const float alpha = color.a;
            const float roughness = std::clamp(
                alpha < 0.99f && !properties.explicitParameters ? 0.0f : properties.roughness, 0.0f, 1.0f);
            const float metalness = std::clamp(properties.metalness, 0.0f, 1.0f);
            if (alpha < 0.99f && properties.style.emission <= 0.0f)
            {
                Material material = Material::Dielectric(1.45f, roughness);
                material.Diffuse = glm::vec4(rgb, alpha);
                return material;
            }
            // A print brings its relief (normal map) to every model, and its
            // roughness/metalness factors (MRA) to the specular ones.
            const FProceduralTextureIds maps =
                properties.texture ? ProceduralTexture::AcquireMaps(*properties.texture)
                                   : FProceduralTextureIds{};
            // Nonmetal paint uses the unused metal channel for the decal distance field.
            // Keep the sign tag separate from mountain snow (-1) and sheen (>= 0).
            if (properties.decalRepeat > 0.0f && maps.albedo >= 0 && maps.mra >= 0 &&
                metalness == 0.0f && properties.style.IsDefault())
            {
                Material paint = Material::Mixture(rgb, roughness, maps.albedo);
                // Ordinary decal repeats are clamped to 1..256. Match SceneSampling.slang.
                paint.Reserved3 = -1.0f - properties.decalRepeat - (properties.blendRoad ? 1024.f : properties.roadSnow ? 512.f : 0.f);
                paint.MRATextureId = maps.mra;
                paint.NormalTextureId = maps.normal;
                return paint;
            }
            Material material = Material::Surface(rgb, roughness, metalness, properties.style, maps.albedo);
            if (material.MaterialModel != Material::Enum::DiffuseLight)
            {
                material.NormalTextureId = maps.normal;
                if (material.MaterialModel != Material::Enum::Lambertian)
                {
                    material.MRATextureId = maps.mra;
                }
            }
            return material;
        }

        uint32_t QuantizeMaterialColor(const glm::vec4& color)
        {
            auto q = [](float v) -> uint32_t
            {
                return static_cast<uint32_t>(std::clamp(std::lround(v * 255.0f), 0l, 255l));
            };
            return q(color.r) | (q(color.g) << 8u) | (q(color.b) << 16u) | (q(color.a) << 24u);
        }

        std::string SanitizeScadMaterialName(const std::string& sourceName)
        {
            std::string clean;
            clean.reserve(sourceName.size());
            for (char ch : sourceName)
            {
                const auto uch = static_cast<unsigned char>(ch);
                if (std::isalnum(uch) || ch == '_' || ch == '-' || ch == '.')
                {
                    clean.push_back(ch);
                }
                else if (std::isspace(uch))
                {
                    clean.push_back('_');
                }
            }
            return clean;
        }

        std::string ScadMaterialName(const glm::vec4& color, const std::string& sourceName)
        {
            std::string clean = SanitizeScadMaterialName(sourceName);
            if (!clean.empty())
            {
                return clean;
            }

            return fmt::format("scad_rgba_{:08x}", QuantizeMaterialColor(color));
        }

        struct ScadMeshFingerprint
        {
            uint64_t vertexHash = 0;
            uint64_t indexHash = 0;
            uint64_t vertexCount = 0;
            uint64_t indexCount = 0;
            uint32_t sectionCount = 0;

            bool operator==(const ScadMeshFingerprint&) const = default;
        };

        struct ScadMeshFingerprintHash
        {
            size_t operator()(const ScadMeshFingerprint& key) const
            {
                uint64_t hash = key.vertexHash;
                hash ^= key.indexHash + 0x9e3779b97f4a7c15ULL + (hash << 6U) + (hash >> 2U);
                hash ^= key.vertexCount + 0x9e3779b97f4a7c15ULL + (hash << 6U) + (hash >> 2U);
                hash ^= key.indexCount + 0x9e3779b97f4a7c15ULL + (hash << 6U) + (hash >> 2U);
                hash ^= key.sectionCount + 0x9e3779b97f4a7c15ULL + (hash << 6U) + (hash >> 2U);
                return static_cast<size_t>(hash);
            }
        };

        ScadMeshFingerprint FingerprintScadMesh(
            const std::vector<Vertex>& vertices,
            const std::vector<uint32_t>& indices,
            uint32_t sectionCount)
        {
            ScadMeshFingerprint fingerprint;
            fingerprint.vertexHash =
                vertices.empty() ? 0 : XXH64(vertices.data(), vertices.size() * sizeof(Vertex), 0);
            fingerprint.indexHash =
                indices.empty() ? 0 : XXH64(indices.data(), indices.size() * sizeof(uint32_t), 0);
            fingerprint.vertexCount = vertices.size();
            fingerprint.indexCount = indices.size();
            fingerprint.sectionCount = sectionCount;
            return fingerprint;
        }

        bool ScadMeshEquals(
            const Model& model,
            const std::vector<Vertex>& vertices,
            const std::vector<uint32_t>& indices,
            uint32_t sectionCount)
        {
            return model.SectionCount() == sectionCount &&
                   model.CPUVertices().size() == vertices.size() &&
                   model.CPUIndices().size() == indices.size() &&
                   std::equal(model.CPUVertices().begin(), model.CPUVertices().end(), vertices.begin()) &&
                   model.CPUIndices() == indices;
        }

        struct RawBucketFingerprint
        {
            uint64_t hash1 = 0;
            uint64_t hash2 = 0;
            size_t totalVerts = 0;
            uint32_t bucketCount = 0;

            bool operator==(const RawBucketFingerprint& other) const = default;
        };

        struct RawBucketFingerprintHash
        {
            size_t operator()(const RawBucketFingerprint& fp) const noexcept
            {
                return static_cast<size_t>(fp.hash1 ^ (fp.hash2 * 0x9E3779B97F4A7C15ULL));
            }
        };

        struct SharedBucketCacheKey
        {
            const std::vector<Scad::SceneMeshBucket>* owner = nullptr;
            uint8_t kind = 0;
            size_t startBucket = 0;

            bool operator==(const SharedBucketCacheKey& other) const = default;
        };

        struct SharedBucketCacheKeyHash
        {
            size_t operator()(const SharedBucketCacheKey& k) const noexcept
            {
                const size_t h1 = std::hash<const void*>{}(k.owner);
                const size_t h2 = std::hash<size_t>{}((k.startBucket << 4u) | k.kind);
                return h1 ^ (h2 * 0x9E3779B97F4A7C15ULL);
            }
        };

        struct SharedBucketCacheEntry
        {
            uint32_t modelIdx = 0;
            std::array<uint32_t, 16> materials{};
        };

        struct ScadBuildCache
        {
            std::vector<FProceduralTextureRef>* materialTextures = nullptr;
            std::unordered_map<uint64_t, uint32_t> materialByProperties;
            std::unordered_map<ScadMeshFingerprint, std::vector<uint32_t>, ScadMeshFingerprintHash> modelByMesh;
            std::unordered_map<RawBucketFingerprint, uint32_t, RawBucketFingerprintHash> modelByRawBuckets;
            std::unordered_map<SharedBucketCacheKey, SharedBucketCacheEntry, SharedBucketCacheKeyHash> modelBySharedBuckets;
            // Scene-eval instanceId -> engine node + accumulated engine-space
            // world transform (for the TerrainComponent hookup).
            std::unordered_map<uint64_t, std::pair<std::shared_ptr<Node>, glm::dmat4>> nodeByInstanceId;
        };

        bool BucketEligibleForRawCache(const Scad::SceneMeshBucket& bucket)
        {
            return bucket.material.biomeBlend <= 0.0f &&
                   bucket.roadUvs.empty() &&
                   bucket.terrainFaces.empty() &&
                   !bucket.material.cylindricalProjection &&
                   !bucket.material.roadSnow;
        }

        RawBucketFingerprint FingerprintRawBuckets(const std::vector<const Scad::SceneMeshBucket*>& buckets,
                                                   double scale, float smoothAngleDegrees)
        {
            RawBucketFingerprint fp{};
            fp.bucketCount = static_cast<uint32_t>(buckets.size());
            XXH64_state_t* s1 = XXH64_createState();
            XXH64_state_t* s2 = XXH64_createState();
            if (!s1 || !s2)
            {
                if (s1) XXH64_freeState(s1);
                if (s2) XXH64_freeState(s2);
                return fp;
            }
            XXH64_reset(s1, 0x9E3779B97F4A7C15ULL);
            XXH64_reset(s2, 0xBF58476D1CE4E5B9ULL);
            auto feed = [&](const void* data, size_t bytes)
            {
                XXH64_update(s1, data, bytes);
                XXH64_update(s2, data, bytes);
            };
            feed(&scale, sizeof(scale));
            feed(&smoothAngleDegrees, sizeof(smoothAngleDegrees));
            const size_t count = buckets.size();
            feed(&count, sizeof(count));
            for (const Scad::SceneMeshBucket* b : buckets)
            {
                const size_t triVerts = b->tris.size();
                fp.totalVerts += triVerts;
                feed(&triVerts, sizeof(triVerts));
                if (!b->tris.empty())
                {
                    feed(b->tris.data(), b->tris.size() * sizeof(glm::dvec3));
                }
                const size_t normCount = b->normals.size();
                feed(&normCount, sizeof(normCount));
                if (!b->normals.empty())
                {
                    feed(b->normals.data(), b->normals.size() * sizeof(glm::dvec3));
                }
                const size_t spanCount = b->normalSpans.size();
                feed(&spanCount, sizeof(spanCount));
                for (const Scad::ScadNormalSpan& sp : b->normalSpans)
                {
                    feed(&sp.firstTri, sizeof(sp.firstTri));
                    feed(&sp.triCount, sizeof(sp.triCount));
                    feed(&sp.shading, sizeof(sp.shading));
                }
                const uint32_t flags =
                    (b->faceted ? 1u : 0u) |
                    (b->terrainDecal ? 2u : 0u) |
                    (b->terrainWater ? 4u : 0u) |
                    (b->material.texture != nullptr ? 8u : 0u) |
                    (b->materialName == "terrain_moraine" ? 16u : 0u) |
                    (b->materialName == "terrain_snow_crust" ? 32u : 0u);
                feed(&flags, sizeof(flags));
                const float texScale = b->material.texture ? b->material.texture->scale : 0.0f;
                feed(&texScale, sizeof(texScale));
            }
            fp.hash1 = XXH64_digest(s1);
            fp.hash2 = XXH64_digest(s2);
            XXH64_freeState(s1);
            XXH64_freeState(s2);
            return fp;
        }

        uint32_t GetOrCreateScadMaterial(
            const glm::vec4& color,
            const Scad::ScadMaterialProperties& properties,
            const std::string& sourceName,
            std::vector<FMaterial>& materials,
            ScadBuildCache& cache)
        {
            const float effectiveRoughness =
                color.a < 0.99f && !properties.explicitParameters ? 0.0f : properties.roughness;
            const uint64_t colorKey = Scad::MixSurfaceIntoKey(
                (static_cast<uint64_t>(QuantizeMaterialColor(color)) << 32u) |
                (static_cast<uint64_t>(std::clamp(effectiveRoughness, 0.0f, 1.0f) * 65535.0f + 0.5f) << 16u) |
                static_cast<uint64_t>(std::clamp(properties.metalness, 0.0f, 1.0f) * 65535.0f + 0.5f),
                properties);
            auto found = cache.materialByProperties.find(colorKey);
            if (found != cache.materialByProperties.end())
            {
                return found->second;
            }

            const uint32_t materialIdx = static_cast<uint32_t>(materials.size());
            materials.push_back({ScadMaterialFromColor(color, properties), ScadMaterialName(color, sourceName)});
            if (cache.materialTextures)
            {
                cache.materialTextures->resize(materials.size());
                cache.materialTextures->back() = properties.texture;
            }
            cache.materialByProperties[colorKey] = materialIdx;
            return materialIdx;
        }

        void ProjectPolarSurface(const Scad::SceneMeshBucket& bucket, std::span<const glm::vec3> positions,
                              std::span<const glm::vec3> normals, std::span<glm::vec2> uvs,
                              std::span<glm::vec4> tangents)
        {
            // SCAD is Z-up. Align U with the horizontal wind in NextWandering.Snowfall.vert.slang.
            const glm::vec2 wind = glm::normalize(glm::vec2(7.4f, -2.2f));
            const glm::vec2 across(-wind.y, wind.x);
            const float inverseScale = 1.0f / bucket.material.texture->scale;
            const bool road = bucket.roadUvs.size() == uvs.size();
            const bool gravel = bucket.materialName == "terrain_moraine";
            for (size_t i = 0; i < uvs.size(); ++i)
            {
                if (road)
                {
                    uvs[i] = glm::vec2(bucket.roadUvs[i]) * inverseScale;
                    continue;
                }
                const glm::vec2 xy(bucket.tris[i]);
                const glm::vec2 windSpace(glm::dot(xy, wind), glm::dot(xy, across));
                // Continuous offsets on different scales break the stencil across the basin.
                const glm::vec2 warp(glm::perlin(windSpace / 38.0f),
                                     glm::perlin(windSpace / 27.0f + glm::vec2(17.3f, 41.7f)));
                uvs[i] = windSpace * inverseScale + warp * (gravel ? 0.98f : 0.75f);
            }

            for (size_t i = 0; i + 2 < uvs.size(); i += 3)
            {
                // Subtract whole repeats per triangle to preserve the fractional UVs when packed to half floats.
                const glm::vec2 origin = glm::floor(uvs[i]);
                const glm::vec2 uv1 = uvs[i + 1] - uvs[i];
                const glm::vec2 uv2 = uvs[i + 2] - uvs[i];
                const glm::vec3 edge1 = positions[i + 1] - positions[i];
                const glm::vec3 edge2 = positions[i + 2] - positions[i];
                const float det = uv1.x * uv2.y - uv1.y * uv2.x;
                const glm::vec3 normal = normals[i];
                glm::vec3 tangent(wind.x, 0.0f, -wind.y);
                float handedness = 1.0f;
                if (std::abs(det) > 1e-6f)
                {
                    tangent = (uv2.y * edge1 - uv1.y * edge2) / det;
                    const glm::vec3 bitangent = (uv1.x * edge2 - uv2.x * edge1) / det;
                    handedness = glm::dot(glm::cross(normal, tangent), bitangent) < 0.0f ? -1.0f : 1.0f;
                }
                tangent -= normal * glm::dot(normal, tangent);
                if (glm::dot(tangent, tangent) < 1e-12f)
                {
                    tangent = glm::cross(normal, std::abs(normal.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0));
                }
                tangent = glm::normalize(tangent);
                for (size_t j = i; j < i + 3; ++j)
                {
                    // GPUVertex stores half positions. Evaluate the road print at the actual
                    // rasterized XZ so metre-scale clipping triangles cannot kink the stripe.
                    if (road && bucket.material.decalRepeat > 0.0f)
                    {
                        const glm::vec2 a(edge1.x, edge1.z), b(edge2.x, edge2.z);
                        const float area = a.x * b.y - a.y * b.x;
                        if (std::abs(area) > 1e-6f)
                        {
                            const glm::vec2 p(positions[j].x, positions[j].z);
                            const glm::vec2 delta = glm::unpackHalf2x16(glm::packHalf2x16(p)) - p;
                            uvs[j] += (uv1 * (delta.x * b.y - delta.y * b.x) +
                                       uv2 * (a.x * delta.y - a.y * delta.x)) / area;
                        }
                    }
                    uvs[j] -= origin;
                    tangents[j] = glm::vec4(tangent, handedness);
                }
            }
        }

        // The two UV lanes carry secondary node slots and interpolated weights.
        // Leave a guard band at both ends so fp16 packing cannot change the slot.
        void EncodeBiomeWeights(std::vector<Vertex>& vertices, const std::array<int, 16>& layers)
        {
            using Counts = std::array<uint16_t, 16>;
            struct PositionHash
            {
                size_t operator()(const glm::vec3& p) const
                {
                    return std::hash<float>{}(p.x) ^ (std::hash<float>{}(p.y) << 1) ^ (std::hash<float>{}(p.z) << 2);
                }
            };
            std::unordered_map<glm::vec3, Counts, PositionHash> votes;
            for (const Vertex& vertex : vertices)
            {
                const int layer = layers[vertex.MaterialIndex];
                if (layer >= 0) ++votes[vertex.Position][layer];
            }
            for (size_t i = 0; i < vertices.size(); i += 3)
            {
                const int primary = layers[vertices[i].MaterialIndex];
                if (primary < 0) continue;
                Counts total{};
                const Counts* corners[3];
                for (int j = 0; j < 3; ++j)
                {
                    corners[j] = &votes.at(vertices[i + j].Position);
                    for (int k = 0; k < 16; ++k) total[k] += (*corners[j])[k];
                }
                total[primary] = 0;
                const auto strongest = [&]()
                {
                    const auto it = std::max_element(total.begin(), total.end());
                    const int slot = *it ? static_cast<int>(it - total.begin()) : primary;
                    *it = 0;
                    return slot;
                };
                const int a = strongest();
                const int b = strongest();
                for (int j = 0; j < 3; ++j)
                {
                    const auto& vote = *corners[j];
                    const float wa = a == primary ? 0.f : vote[a];
                    const float wb = b == primary ? 0.f : vote[b];
                    const float scale = 0.75f / (vote[primary] + wa + wb);
                    vertices[i + j].MaterialIndex = primary;
                    vertices[i + j].TexCoord = glm::vec2(a, b) + 0.125f + glm::vec2(wa, wb) * scale;
                }
            }
        }

        // Each clipped road triangle lies on exactly one terrain facet. Reuse
        // its packed material slots and interpolate the same votes at the road
        // corners. The draped node remains separate and never gains collision.
        struct FRoadBed
        {
            std::vector<const Vertex*> Faces;
            std::array<uint32_t, 16> Materials{};
            size_t Slots = 0;
        };

        void ProjectRoadBed(const Vertex* face, uint32_t offset, float cap, Vertex& vertex)
        {
            const glm::vec3 a = face[1].Position - face[0].Position;
            const glm::vec3 b = face[2].Position - face[0].Position;
            const glm::vec3 p = vertex.Position - face[0].Position;
            const glm::vec3 n = glm::cross(a, b);
            const float area = std::max(1.e-20f, glm::dot(n, n));
            const float u = glm::dot(glm::cross(p, b), n) / area;
            const float v = glm::dot(glm::cross(a, p), n) / area;
            const auto uv = face[0].TexCoord * (1.f - u - v) + face[1].TexCoord * u + face[2].TexCoord * v;
            vertex.Normal = glm::normalize(face[0].Normal * (1.f - u - v) + face[1].Normal * u + face[2].Normal * v);
            // Local tangent is available because the road samples its relief
            // in world space. Keep the original metric UV for lane markings.
            vertex.Tangent = glm::vec4(offset + face[0].MaterialIndex + 0.125f + cap * 0.75f,
                                       uv.x + offset, uv.y + offset, vertex.Tangent.w);
        }

        bool AttachSceneMeshesToNode(
            const std::string& baseName,
            const std::vector<const Scad::SceneMeshBucket*>& meshBuckets,
            size_t startBucket,
            size_t maxBucketCount,
            double scale,
            float smoothAngleDegrees,
            bool rayCastVisible,
            std::shared_ptr<Node> node,
            std::vector<Model>& models,
            std::vector<FMaterial>& materials,
            ScadBuildCache& cache,
            const FRoadBed* bed = nullptr,
            const std::vector<Scad::SceneMeshBucket>* sharedOwner = nullptr,
            uint8_t sharedKind = 0)
        {
            const size_t endBucket = std::min(meshBuckets.size(), startBucket + maxBucketCount);
            if (startBucket >= endBucket)
            {
                return false;
            }

            const auto bedOffset = static_cast<uint32_t>(endBucket - startBucket);
            const bool hasBed = bed && !bed->Faces.empty() && bedOffset + bed->Slots <= 16;

            // O(1) fast path for evaluator-cached shared prototypes: skips both hashing and material lookup.
            if (sharedOwner != nullptr && !hasBed)
            {
                const SharedBucketCacheKey sharedKey{sharedOwner, sharedKind, startBucket};
                if (auto found = cache.modelBySharedBuckets.find(sharedKey);
                    found != cache.modelBySharedBuckets.end() && found->second.modelIdx < models.size())
                {
                    auto renderComp = std::make_shared<Runtime::RenderComponent>();
                    renderComp->SetModelId(found->second.modelIdx);
                    renderComp->SetVisible(true);
                    renderComp->SetRayCastVisible(rayCastVisible);
                    renderComp->SetMaterials(found->second.materials);
                    node->AddComponent(renderComp);
                    return true;
                }
            }

            std::vector<Vertex> vertices;
            std::vector<uint32_t> indices;
            std::array<uint32_t, 16> nodeMaterials = {0};
            if (hasBed) std::copy_n(bed->Materials.begin(), bed->Slots, nodeMaterials.begin() + bedOffset);

            // Fast prototype instancing cache: skip normal smoothing, UV projection and vertex AO
            // when an identical raw bucket sequence has already been assembled into a Model.
            bool rawCacheEligible = !hasBed;
            std::vector<const Scad::SceneMeshBucket*> nonEmptyBuckets;
            nonEmptyBuckets.reserve(endBucket - startBucket);
            for (size_t bucketIndex = startBucket; bucketIndex < endBucket; ++bucketIndex)
            {
                const Scad::SceneMeshBucket& bucket = *meshBuckets[bucketIndex];
                if (bucket.tris.size() / 3 == 0)
                {
                    continue;
                }
                nonEmptyBuckets.push_back(&bucket);
                if (rawCacheEligible && !BucketEligibleForRawCache(bucket))
                {
                    rawCacheEligible = false;
                }
            }
            if (nonEmptyBuckets.empty())
            {
                return false;
            }
            RawBucketFingerprint rawCacheKey{};
            if (rawCacheEligible)
            {
                rawCacheKey = FingerprintRawBuckets(nonEmptyBuckets, scale, smoothAngleDegrees);
                auto rawFound = cache.modelByRawBuckets.find(rawCacheKey);
                if (rawFound != cache.modelByRawBuckets.end() && rawFound->second < models.size())
                {
                    uint32_t slot = 0;
                    for (const Scad::SceneMeshBucket* b : nonEmptyBuckets)
                    {
                        nodeMaterials[slot++] = GetOrCreateScadMaterial(
                            b->color, b->material, b->materialName, materials, cache);
                    }
                    if (sharedOwner != nullptr)
                    {
                        cache.modelBySharedBuckets.emplace(
                            SharedBucketCacheKey{sharedOwner, sharedKind, startBucket},
                            SharedBucketCacheEntry{rawFound->second, nodeMaterials});
                    }
                    auto renderComp = std::make_shared<Runtime::RenderComponent>();
                    renderComp->SetModelId(rawFound->second);
                    renderComp->SetVisible(true);
                    renderComp->SetRayCastVisible(rayCastVisible);
                    renderComp->SetMaterials(nodeMaterials);
                    node->AddComponent(renderComp);
                    return true;
                }
            }
            std::array<int, 16> layers;
            layers.fill(-1);
            int snowSlot = -1;
            uint32_t sectionIndex = 0;

            for (size_t bucketIndex = startBucket; bucketIndex < endBucket; ++bucketIndex)
            {
                const Scad::SceneMeshBucket& bucket = *meshBuckets[bucketIndex];
                const size_t triCount = bucket.tris.size() / 3;
                if (triCount == 0)
                {
                    continue;
                }

                std::vector<glm::vec3> localPos(triCount * 3);
                for (size_t i = 0; i < localPos.size(); ++i)
                {
                    localPos[i] = Scad::ScadToWorldPos(bucket.tris[i], scale);
                }
                // Terrain buckets stay faceted: smoothing would wash the low-poly
                // facets on gentle slopes into a soft gradient.
                const float bucketSmoothAngle = bucket.faceted ? 0.0f : smoothAngleDegrees;
                const std::vector<glm::vec3> normals =
                    Scad::ScadComputeShadedNormals(localPos, bucketSmoothAngle, bucket.normalSpans, bucket.normals, scale);
                // gk_texture(): UVs come from the node-local SCAD positions (Z up), so
                // the print keeps its size and stays on the object as it moves.
                std::vector<glm::vec2> uvs(localPos.size(), glm::vec2(0.0f));
                std::vector<glm::vec4> tangents(localPos.size(), glm::vec4(1, 0, 0, 1));
                const bool blendLand = bucket.material.biomeBlend > 0.f;
                if (blendLand)
                {
                    if (bucket.material.mountainSnow && snowSlot < 0) snowSlot = static_cast<int>(sectionIndex);
                    layers[sectionIndex] = bucket.material.mountainSnow ? snowSlot : static_cast<int>(sectionIndex);
                }
                else if (bucket.material.texture)
                {
                    if (bucket.faceted && (bucket.materialName == "terrain_snow_crust" ||
                                           bucket.materialName == "terrain_moraine" || !bucket.roadUvs.empty()))
                    {
                        ProjectPolarSurface(bucket, localPos, normals, uvs, tangents);
                    }
                    else
                    {
                        Scad::ScadProjectTexture(bucket.material, bucket.tris, normals, uvs, tangents);
                    }
                }
                // Vertex shading payload (Vertex.hpp): baked occlusion on solid geometry,
                // and world-space macro variation wherever a print would otherwise repeat.
                // Terrain keeps its flat facets and overlays stay untouched.
                const bool bakeOcclusion = !bucket.faceted && !bucket.terrainDecal && !bucket.terrainWater;
                const bool macroVariation = bucket.material.texture != nullptr && !bucket.terrainWater;
                if (!blendLand && (bakeOcclusion || macroVariation))
                {
                    const std::vector<float> occlusion =
                        bakeOcclusion ? Scad::ScadComputeVertexOcclusion(localPos, normals, bucket.normalSpans,
                                                                         kScadDefaultOcclusion, kScadDefaultGround, scale)
                                      : std::vector<float>(localPos.size(), 1.0f);
                    for (size_t i = 0; i < tangents.size(); ++i)
                    {
                        float shade = occlusion[i];
                        if (hasBed && bucket.material.roadSnow)
                        {
                            // Draped ribbons have no baked AO. Reuse its five interpolated bits
                            // for signed lateral position, leaving the metric paint UV intact.
                            const float across = bucket.roadUvs[i].z * 0.5f + 0.5f;
                            shade = 1.0f - across * kVertexMaxOcclusion;
                        }
                        if (bucket.materialName == "terrain_moraine")
                        {
                            // Embed the long-wave dark fines in the vertex shading channel so
                            // they survive even when the individual pebbles reach the last mip.
                            const glm::vec2 p(bucket.tris[i]);
                            const float fines = glm::perlin(p / 23.0f) + 0.44f * glm::perlin(p / 8.5f);
                            shade *= 1.0f - 0.34f * glm::smoothstep(-0.45f, 0.48f, fines);
                        }
                        tangents[i].w = EncodeTangentW(tangents[i].w, shade, macroVariation);
                    }
                }

                const uint32_t vertexOffset = static_cast<uint32_t>(vertices.size());
                vertices.reserve(vertices.size() + localPos.size());
                indices.reserve(indices.size() + localPos.size());
                for (uint32_t i = 0; i < static_cast<uint32_t>(localPos.size()); ++i)
                {
                    vertices.push_back(Vertex{localPos[i], normals[i], tangents[i], uvs[i], sectionIndex});
                    indices.push_back(vertexOffset + i);
                }

                auto material = bucket.material;
                if (hasBed && material.roadSnow && bucket.terrainFaces.size() == triCount &&
                    std::all_of(bucket.terrainFaces.begin(), bucket.terrainFaces.end(),
                        [&](uint32_t id) { return id < bed->Faces.size() && bed->Faces[id]; }))
                {
                    material.blendRoad = true;
                    for (size_t i = 0; i < localPos.size(); ++i)
                        ProjectRoadBed(bed->Faces[bucket.terrainFaces[i / 3]], bedOffset, bucket.roadUvs[i].w,
                                       vertices[vertexOffset + i]);
                }
                nodeMaterials[sectionIndex] = GetOrCreateScadMaterial(
                    bucket.color, material, bucket.materialName, materials, cache);
                ++sectionIndex;
            }

            if (vertices.empty() || sectionIndex == 0)
            {
                return false;
            }

            const bool blendTerrain = std::any_of(layers.begin(), layers.end(), [](int slot) { return slot >= 0; });
            if (blendTerrain) EncodeBiomeWeights(vertices, layers);
            const ScadMeshFingerprint fingerprint = FingerprintScadMesh(vertices, indices, sectionIndex);
            uint32_t modelIdx = 0;
            bool foundCachedModel = false;
            auto cachedModels = cache.modelByMesh.find(fingerprint);
            if (cachedModels != cache.modelByMesh.end())
            {
                for (uint32_t candidate : cachedModels->second)
                {
                    if (candidate < models.size() &&
                        ScadMeshEquals(models[candidate], vertices, indices, sectionIndex))
                    {
                        modelIdx = candidate;
                        foundCachedModel = true;
                        break;
                    }
                }
            }
            if (!foundCachedModel)
            {
                Model model = FProcModel::CreateFromBuffers(
                    fmt::format("{}__mesh_{}_{}", baseName, startBucket, endBucket - 1),
                    std::move(vertices),
                    std::move(indices),
                    false);
                model.SetSectionCount(sectionIndex);
                // Position-only LOD welding would interpolate unrelated slot IDs
                // across new triangles. Keep the authored heightfield topology.
                if (blendTerrain || hasBed) model.SetGenerateLods(false);

                modelIdx = static_cast<uint32_t>(models.size());
                models.push_back(std::move(model));
                cache.modelByMesh[fingerprint].push_back(modelIdx);
            }
            if (rawCacheEligible)
            {
                cache.modelByRawBuckets[rawCacheKey] = modelIdx;
                if (sharedOwner != nullptr)
                {
                    cache.modelBySharedBuckets.emplace(
                        SharedBucketCacheKey{sharedOwner, sharedKind, startBucket},
                        SharedBucketCacheEntry{modelIdx, nodeMaterials});
                }
            }

            auto renderComp = std::make_shared<Runtime::RenderComponent>();
            renderComp->SetModelId(modelIdx);
            renderComp->SetVisible(true);
            renderComp->SetRayCastVisible(rayCastVisible);
            renderComp->SetMaterials(nodeMaterials);
            node->AddComponent(renderComp);
            return true;
        }

        void BuildScadSceneNodeRecursive(
            Scad::SceneNode& sceneNode,
            const std::shared_ptr<Node>& parent,
            const glm::dmat4& parentWorld,
            double scale,
            float smoothAngleDegrees,
            bool collisionEnabled,
            std::vector<std::shared_ptr<Node>>& nodes,
            std::vector<Model>& models,
            std::vector<FMaterial>& materials,
            ScadBuildCache& cache)
        {
            collisionEnabled = collisionEnabled && !Scad::ScadNodeDisablesCollision(sceneNode);
            glm::vec3 localTranslation(0.0f);
            glm::quat localRotation(1.0f, 0.0f, 0.0f, 0.0f);
            glm::vec3 localScale(1.0f);
            Scad::ScadLocalToEngineTRS(sceneNode.localTransform, scale, localTranslation, localRotation, localScale);

            // The engine id is the node's index in the output, like every other node this loader
            // makes. The evaluator's instanceId is 64-bit and, on the parallel top-level path, each
            // statement's ids start at (k + 1) << 40: truncating it collided the nodes of different
            // statements, and every id-keyed lookup (GetNodeByInstanceId, picking, the C# node
            // bindings) could then land on the wrong node.
            auto node = Node::CreateNode(
                sceneNode.name,
                localTranslation,
                localRotation,
                localScale,
                static_cast<uint32_t>(nodes.size()));
            if (!parent && sceneNode.sourceLine > 0)
            {
                node->SetTag(Scad::ScadPlacementTag(sceneNode.sourceOffset));
            }
            node->SetMetadata(Scad::SerializeScadNodeMetadata(sceneNode));
            if (parent)
            {
                node->SetParent(parent);
            }
            nodes.push_back(node);

            const glm::dmat4 nodeWorld = parentWorld *
                (glm::translate(glm::dmat4(1.0), glm::dvec3(localTranslation)) *
                 glm::toMat4(glm::dquat(localRotation)) *
                 glm::scale(glm::dmat4(1.0), glm::dvec3(localScale)));
            cache.nodeByInstanceId[sceneNode.instanceId] = {node, nodeWorld};

            if (!sceneNode.meshes.empty())
            {
                const std::vector<Scad::SceneMeshBucket>* sharedOwner = sceneNode.meshes.SharedKey();
                // Terrain water surfaces get their own child node: translucent,
                // and invisible to raycasts so NavGrid/picking hit the river bed
                // (or a bridge deck) instead of the water plane.
                // Draped overlays (terrain road ribbons) likewise: they float a
                // few centimetres over the ground mesh, so they must neither
                // collide nor answer ground raycasts.
                // Window glass (gk_material(..., shadow = false)) likewise: it is
                // drawn and collided with, but casts no shadow and stays out of the
                // ray-traced scene and the GI bake, so daylight reaches the room.
                std::vector<const Scad::SceneMeshBucket*> solidBuckets;
                std::vector<const Scad::SceneMeshBucket*> waterBuckets;
                std::vector<const Scad::SceneMeshBucket*> decalBuckets;
                std::vector<const Scad::SceneMeshBucket*> glassBuckets;
                solidBuckets.reserve(sceneNode.meshes.size());
                for (const Scad::SceneMeshBucket& bucket : sceneNode.meshes)
                {
                    (bucket.terrainWater ? waterBuckets
                     : bucket.terrainDecal ? decalBuckets
                     : !bucket.material.castShadows ? glassBuckets
                                                    : solidBuckets)
                        .push_back(&bucket);
                }

                constexpr size_t kMaxMaterialsPerNode = 16;
                if (solidBuckets.size() <= kMaxMaterialsPerNode)
                {
                    AttachSceneMeshesToNode(
                        sceneNode.name,
                        solidBuckets,
                        0,
                        kMaxMaterialsPerNode,
                        scale,
                        smoothAngleDegrees,
                        collisionEnabled,
                        node,
                        models,
                        materials,
                        cache,
                        nullptr,
                        sharedOwner,
                        0);
                }
                else
                {
                    for (size_t start = 0; start < solidBuckets.size(); start += kMaxMaterialsPerNode)
                    {
                        auto chunkNode = Node::CreateNode(
                            fmt::format("{}__render", sceneNode.name),
                            glm::vec3(0.0f),
                            glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                            glm::vec3(1.0f),
                            static_cast<uint32_t>(nodes.size()));
                        chunkNode->SetParent(node);
                        nodes.push_back(chunkNode);
                        AttachSceneMeshesToNode(
                            sceneNode.name,
                            solidBuckets,
                            start,
                            kMaxMaterialsPerNode,
                            scale,
                            smoothAngleDegrees,
                            collisionEnabled,
                            chunkNode,
                            models,
                            materials,
                            cache,
                            nullptr,
                            sharedOwner,
                            0);
                    }
                }

                if (!decalBuckets.empty())
                {
                    FRoadBed bed;
                    if (solidBuckets.size() + decalBuckets.size() <= kMaxMaterialsPerNode &&
                        std::any_of(decalBuckets.begin(), decalBuckets.end(),
                            [](const Scad::SceneMeshBucket* bucket) { return !bucket->terrainFaces.empty(); }))
                    {
                        const auto* render = node->GetComponent<Runtime::RenderComponent>();
                        if (render)
                        {
                            const auto& land = models.at(render->GetModelId()).CPUVertices();
                            bed.Materials = render->GetMaterials();
                            bed.Slots = solidBuckets.size();
                            size_t first = 0;
                            for (const Scad::SceneMeshBucket* bucket : solidBuckets)
                            {
                                for (size_t i = 0; i < bucket->terrainFaces.size(); ++i)
                                {
                                    const size_t id = bucket->terrainFaces[i];
                                    if (id >= bed.Faces.size()) bed.Faces.resize(id + 1);
                                    bed.Faces[id] = &land.at(first + i * 3);
                                }
                                first += bucket->tris.size();
                            }
                        }
                    }
                    auto decalNode = Node::CreateNode(
                        fmt::format("{}__decals", sceneNode.name),
                        glm::vec3(0.0f),
                        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                        glm::vec3(1.0f),
                        static_cast<uint32_t>(nodes.size()));
                    decalNode->SetParent(node);
                    nodes.push_back(decalNode);
                    AttachSceneMeshesToNode(
                        fmt::format("{}__decals", sceneNode.name),
                        decalBuckets,
                        0,
                        kMaxMaterialsPerNode,
                        scale,
                        smoothAngleDegrees,
                        false,
                        decalNode,
                        models,
                        materials,
                        cache,
                        &bed,
                        sharedOwner,
                        1);
                }

                for (size_t start = 0; start < glassBuckets.size(); start += kMaxMaterialsPerNode)
                {
                    auto glassNode = Node::CreateNode(
                        fmt::format("{}__glass", sceneNode.name),
                        glm::vec3(0.0f),
                        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                        glm::vec3(1.0f),
                        static_cast<uint32_t>(nodes.size()));
                    glassNode->SetParent(node);
                    nodes.push_back(glassNode);
                    if (AttachSceneMeshesToNode(
                            fmt::format("{}__glass", sceneNode.name),
                            glassBuckets,
                            start,
                            kMaxMaterialsPerNode,
                            scale,
                            smoothAngleDegrees,
                            collisionEnabled,
                            glassNode,
                            models,
                            materials,
                            cache,
                            nullptr,
                            sharedOwner,
                            2))
                    {
                        if (auto render = glassNode->GetComponent<Runtime::RenderComponent>())
                        {
                            render->SetCastShadows(false);
                            render->SetRayTraceVisible(false);
                            render->SetReceiveGI(false);
                        }
                    }
                }

                if (!waterBuckets.empty())
                {
                    auto waterNode = Node::CreateNode(
                        fmt::format("{}__water", sceneNode.name),
                        glm::vec3(0.0f),
                        glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                        glm::vec3(1.0f),
                        static_cast<uint32_t>(nodes.size()));
                    waterNode->SetParent(node);
                    nodes.push_back(waterNode);
                    AttachSceneMeshesToNode(
                        fmt::format("{}__water", sceneNode.name),
                        waterBuckets,
                        0,
                        kMaxMaterialsPerNode,
                        scale,
                        smoothAngleDegrees,
                        false,
                        waterNode,
                        models,
                        materials,
                        cache,
                        nullptr,
                        sharedOwner,
                        3);
                }

                // Release raw evaluator triangles as each node is assembled so they do not
                // stay resident alongside the newly constructed Assets::Model array.
                sceneNode.meshes.Reset();
            }

            for (Scad::SceneNode& child : sceneNode.children)
            {
                BuildScadSceneNodeRecursive(child, node, nodeWorld, scale, smoothAngleDegrees, collisionEnabled, nodes, models,
                                            materials, cache);
            }
        }

        // Attaches a TerrainComponent for each gk_terrain payload: the exact
        // triangulated grid the render mesh was built from, plus the combined
        // terrain-local -> engine-world transform.
        void AttachTerrainComponents(
            const std::vector<Scad::SceneTerrain>& terrains,
            double scale,
            ScadBuildCache& cache)
        {
            if (terrains.empty())
            {
                return;
            }

            // SCAD (Z-up) -> engine (Y-up): world = (x, z, -y) * scale.
            glm::dmat4 scadToEngine(0.0);
            scadToEngine[0] = glm::dvec4(scale, 0.0, 0.0, 0.0);
            scadToEngine[1] = glm::dvec4(0.0, 0.0, -scale, 0.0);
            scadToEngine[2] = glm::dvec4(0.0, scale, 0.0, 0.0);
            scadToEngine[3] = glm::dvec4(0.0, 0.0, 0.0, 1.0);

            for (const Scad::SceneTerrain& terrain : terrains)
            {
                if (!terrain.data)
                {
                    continue;
                }
                auto found = cache.nodeByInstanceId.find(terrain.ownerInstanceId);
                if (found == cache.nodeByInstanceId.end())
                {
                    SPDLOG_WARN("SCAD: terrain payload owner node {} not found; skipping TerrainComponent",
                                terrain.ownerInstanceId);
                    continue;
                }
                const std::shared_ptr<Node>& node = found->second.first;
                const glm::dmat4& nodeWorld = found->second.second;

                const Scad::FTerrainData& src = *terrain.data;
                auto grid = std::make_shared<Runtime::TerrainComponent::FGridData>();
                grid->cellsX = src.spec.cells.x;
                grid->cellsY = src.spec.cells.y;
                grid->sizeX = src.spec.size.x;
                grid->sizeY = src.spec.size.y;
                grid->seed = src.spec.seed;
                grid->verts = src.verts;
                grid->diagFlip = src.cellDiagFlip;
                grid->biome = src.cellBiome;
                grid->flags = src.cellFlags;
                grid->waterLevel = src.cellWater;
                grid->palette = src.spec.palette;
                grid->localToWorld = nodeWorld * scadToEngine * terrain.xform;
                grid->worldToLocal = glm::inverse(grid->localToWorld);

                auto component = std::make_shared<Runtime::TerrainComponent>();
                component->SetGridData(std::move(grid));
                node->AddComponent(component);
            }
        }
    } // namespace

    namespace
    {
        // ------------------------------------------------------------------
        // Camera markers: gk_camera() / gk_camera_key() are zero-geometry
        // virtual points (see assets/scad/lib/gk_camera.scad). Marker local
        // space: front = +Y, up = +Z (SCAD Z-up); after the Z-up -> Y-up bake
        // this matches the engine camera convention (front = -Z, up = +Y), so
        // fixed and path cameras both reuse the glTF camera runtime path
        // (EnvironmentSetting.cameras + Scene::HasCameraAnimation override).
        // ------------------------------------------------------------------

        const Scad::Value* FindScadParam(const Scad::SceneNode& node, const char* name)
        {
            for (const auto& [key, value] : node.parameters)
            {
                if (key == name)
                {
                    return &value;
                }
            }
            return nullptr;
        }

        std::string ScadParamString(const Scad::SceneNode& node, const char* name, const std::string& fallback)
        {
            const Scad::Value* value = FindScadParam(node, name);
            return (value && value->type == Scad::Value::Type::Str && !value->str.empty()) ? value->str : fallback;
        }

        float ScadParamNumber(const Scad::SceneNode& node, const char* name, float fallback)
        {
            const Scad::Value* value = FindScadParam(node, name);
            return (value && value->IsNumber()) ? static_cast<float>(value->num) : fallback;
        }

        void DecomposeWorldTR(const glm::dmat4& world, glm::vec3& outTranslation, glm::quat& outRotation)
        {
            glm::dvec3 scaleD(1.0);
            glm::dvec3 translationD(0.0);
            glm::dvec3 skew(0.0);
            glm::dvec4 perspective(0.0);
            glm::dquat rotationD(1.0, 0.0, 0.0, 0.0);
            if (glm::decompose(world, scaleD, rotationD, translationD, skew, perspective))
            {
                outTranslation = glm::vec3(translationD);
                outRotation = glm::normalize(glm::quat(rotationD));
            }
            else
            {
                outTranslation = glm::vec3(0.0f);
                outRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            }
        }

        glm::mat4 CameraModelViewFromWorld(const glm::dmat4& world)
        {
            glm::vec3 eye(0.0f);
            glm::quat rotation(1.0f, 0.0f, 0.0f, 0.0f);
            DecomposeWorldTR(world, eye, rotation);
            return glm::lookAtRH(eye, eye + rotation * glm::vec3(0.0f, 0.0f, -1.0f),
                                 rotation * glm::vec3(0.0f, 1.0f, 0.0f));
        }

        void CollectScadCameraMarkersRecursive(
            const Scad::SceneNode& sceneNode,
            std::vector<const Scad::SceneNode*>& outFixed,
            std::vector<const Scad::SceneNode*>& outKeys)
        {
            if (sceneNode.name == "gk_camera")
            {
                outFixed.push_back(&sceneNode);
            }
            else if (sceneNode.name == "gk_camera_key")
            {
                outKeys.push_back(&sceneNode);
            }
            for (const Scad::SceneNode& child : sceneNode.children)
            {
                CollectScadCameraMarkersRecursive(child, outFixed, outKeys);
            }
        }

        void BuildScadCameras(
            const std::vector<Scad::SceneNode>& roots,
            ScadBuildCache& cache,
            std::vector<std::shared_ptr<Node>>& nodes,
            EnvironmentSetting& cameraInit,
            std::vector<AnimationTrack>& tracks)
        {
            std::vector<const Scad::SceneNode*> fixedMarkers;
            std::vector<const Scad::SceneNode*> keyMarkers;
            for (const Scad::SceneNode& root : roots)
            {
                CollectScadCameraMarkersRecursive(root, fixedMarkers, keyMarkers);
            }
            if (fixedMarkers.empty() && keyMarkers.empty())
            {
                return;
            }

            std::unordered_set<std::string> usedNodeNames;
            for (const auto& node : nodes)
            {
                usedNodeNames.insert(node->GetName());
            }
            const auto uniqueName = [&usedNodeNames](const std::string& base)
            {
                std::string name = base;
                for (int suffix = 1; usedNodeNames.count(name) != 0; ++suffix)
                {
                    name = fmt::format("{}_{}", base, suffix);
                }
                usedNodeNames.insert(name);
                return name;
            };
            const auto findEntry = [&cache](const Scad::SceneNode& marker)
                -> const std::pair<std::shared_ptr<Node>, glm::dmat4>*
            {
                const auto found = cache.nodeByInstanceId.find(marker.instanceId);
                return found == cache.nodeByInstanceId.end() ? nullptr : &found->second;
            };
            const auto fillCameraParams = [](Camera& camera, const Scad::SceneNode& marker)
            {
                camera.FieldOfView = ScadParamNumber(marker, "fov", 55.0f);
                camera.Aperture = ScadParamNumber(marker, "aperture", 0.0f);
                camera.FocalDistance = ScadParamNumber(marker, "focal", 10.0f);
                if (camera.FocalDistance <= 0.0f)
                {
                    camera.FocalDistance = 10.0f;
                }
            };

            // ---- Fixed cameras: one cameras[] entry per gk_camera marker ----
            for (const Scad::SceneNode* marker : fixedMarkers)
            {
                const auto* entry = findEntry(*marker);
                if (!entry)
                {
                    continue;
                }
                const std::string cameraName = ScadParamString(*marker, "name", "cam");
                const std::string nodeName = uniqueName(fmt::format("cam_{}", cameraName));
                entry->first->SetName(nodeName);

                Camera camera{};
                camera.name = cameraName;
                camera.NodeName_ = nodeName;
                camera.ModelView = CameraModelViewFromWorld(entry->second);
                fillCameraParams(camera, *marker);
                cameraInit.cameras.push_back(std::move(camera));
            }

            // ---- Path cameras: group gk_camera_key markers by path, sort by t ----
            std::map<std::string, std::vector<const Scad::SceneNode*>> keysByPath;
            for (const Scad::SceneNode* marker : keyMarkers)
            {
                keysByPath[ScadParamString(*marker, "path", "fly")].push_back(marker);
            }
            for (auto& [pathName, keys] : keysByPath)
            {
                std::sort(keys.begin(), keys.end(),
                          [](const Scad::SceneNode* a, const Scad::SceneNode* b)
                          { return ScadParamNumber(*a, "t", 0.0f) < ScadParamNumber(*b, "t", 0.0f); });
                if (keys.size() < 2)
                {
                    SPDLOG_WARN("SCAD: camera path '{}' has < 2 keys; skipping animation", pathName);
                    continue;
                }

                const std::string nodeName = uniqueName(fmt::format("campath_{}", pathName));
                AnimationTrack track;
                track.AnimationName = pathName;
                track.NodeName_ = nodeName;

                glm::vec3 firstTranslation(0.0f);
                glm::quat firstRotation(1.0f, 0.0f, 0.0f, 0.0f);
                glm::dmat4 firstWorld(1.0);
                for (size_t keyIndex = 0; keyIndex < keys.size(); ++keyIndex)
                {
                    const Scad::SceneNode& marker = *keys[keyIndex];
                    const auto* entry = findEntry(marker);
                    if (!entry)
                    {
                        continue;
                    }
                    // The path node sits at scene root, so keys are baked to world TRS.
                    glm::vec3 translation(0.0f);
                    glm::quat rotation(1.0f, 0.0f, 0.0f, 0.0f);
                    DecomposeWorldTR(entry->second, translation, rotation);
                    const float time = std::max(0.0f, ScadParamNumber(marker, "t", 0.0f));
                    track.TranslationChannel.Keys.push_back({time, translation});
                    track.RotationChannel.Keys.push_back({time, rotation});
                    track.Duration_ = std::max(track.Duration_, time);
                    if (track.TranslationChannel.Keys.size() == 1)
                    {
                        firstTranslation = translation;
                        firstRotation = rotation;
                        firstWorld = entry->second;
                    }
                    // Rename the key marker node for outliner readability and
                    // stamp resolved parameters so custom spline rails can read
                    // per-key timing, FOV, focus and easing from metadata.
                    const float fov = ScadParamNumber(marker, "fov", 55.0f);
                    const float aperture = ScadParamNumber(marker, "aperture", 0.0f);
                    const float focal = ScadParamNumber(marker, "focal", 0.0f);
                    std::string ease = ScadParamString(marker, "ease", "linear");
                    if (ease.find_first_of(";=") != std::string::npos)
                    {
                        ease = "linear";
                    }
                    std::string safePath = pathName;
                    if (safePath.find_first_of(";=") != std::string::npos)
                    {
                        safePath = "fly";
                    }
                    entry->first->SetName(uniqueName(fmt::format("camkey_{}_{}", pathName, keyIndex)));
                    entry->first->SetMetadata(fmt::format("path={};t={:g};fov={:g};aperture={:g};focal={:g};ease={}",
                                                          safePath, time, fov, aperture, focal, ease));
                }
                if (track.Duration_ <= 0.0f)
                {
                    SPDLOG_WARN("SCAD: camera path '{}' has zero duration; skipping animation", pathName);
                    continue;
                }

                auto pathNode = Node::CreateNode(nodeName, firstTranslation, firstRotation, glm::vec3(1.0f),
                                                 static_cast<uint32_t>(nodes.size()));
                nodes.push_back(pathNode);
                tracks.push_back(std::move(track));

                Camera camera{};
                camera.name = pathName;
                camera.NodeName_ = nodeName;
                camera.ModelView = CameraModelViewFromWorld(firstWorld);
                fillCameraParams(camera, *keys.front());
                cameraInit.cameras.push_back(std::move(camera));
            }

            SPDLOG_INFO("SCAD: {} fixed camera(s), {} camera path(s) collected", fixedMarkers.size(),
                        keysByPath.size());
        }
    } // namespace

    bool FScadLoader::LoadScadScene(
        const std::string& filename,
        EnvironmentSetting& cameraInit,
        std::vector<std::shared_ptr<Node>>& nodes,
        std::vector<Model>& models,
        std::vector<FMaterial>& materials,
        std::vector<LightObject>& /*lights*/,
        std::vector<AnimationTrack>& tracks,
        std::vector<Skeleton>& /*skeletons*/,
        const ScadLoadOptions& options,
        std::vector<FProceduralTextureRef>* materialTextures)
    {
        const auto loadStarted = std::chrono::steady_clock::now();
        const size_t nodesBefore = nodes.size();
        // Published on success and on failure: a host editing this file while it runs reads it
        // back to tell the author what the build found.
        FSceneSourceReport report;

        // ---- Resolve the use/include closure ----
        Scad::ScadProgram program;
        std::string programErr;
        if (!Scad::LoadScadProgram(filename, program, programErr, &report.dependencies))
        {
            SPDLOG_ERROR("SCAD: {}", programErr);
            report.error = programErr;
            FLoaderRegistry::Get().PublishLoadReport(filename, std::move(report));
            return false;
        }

        // ---- Evaluate ----
        const auto evalStarted = std::chrono::steady_clock::now();
        Scad::SceneEvalResult result;
        std::string evalErr;
        Scad::ScadEvaluator::EvaluateScene(program.mainTopLevel, program.modules, program.functions, options, result, evalErr);
        // AST and top-level variable snapshots are not needed for scene assembly; release
        // them before allocating Models so their memory does not overlap peak build usage.
        program = {};
        result.topLevelVariables.clear();
        const auto buildStarted = std::chrono::steady_clock::now();

        if (result.roots.empty())
        {
            SPDLOG_WARN("SCAD: no geometry produced from {}", filename);
        }

        const double scale = static_cast<double>(options.scadToWorldScale > 0.0f ? options.scadToWorldScale : 1.0f);

        // ---- Recreate the SCAD user-module hierarchy ----
        ScadBuildCache buildCache;
        buildCache.materialTextures = materialTextures;
        size_t rootCount = 0;
        for (Scad::SceneNode& root : result.roots)
        {
            BuildScadSceneNodeRecursive(root, nullptr, glm::dmat4(1.0), scale, options.smoothAngleDegrees, true, nodes, models,
                                        materials, buildCache);
            ++rootCount;
        }

        // ---- Terrain payloads -> TerrainComponent (height/water/biome queries) ----
        AttachTerrainComponents(result.terrains, scale, buildCache);

        // ---- Camera markers -> cameras[] + path animation tracks ----
        BuildScadCameras(result.roots, buildCache, nodes, cameraInit, tracks);

        // Free remaining scene-eval metadata trees before camera/bounds finalization.
        std::vector<Scad::SceneNode>().swap(result.roots);
        std::vector<Scad::SceneTerrain>().swap(result.terrains);

        // ---- Camera + environment ----
        cameraInit.HasSky = true;
        cameraInit.HasSun = true;
        cameraInit.SunRotation = 0.35f;
        cameraInit.SunIntensity = 500.0f;
        cameraInit.SkyIntensity = 80.0f;

        Camera defaultCam = AutoFocusCamera(cameraInit, nodes, models, true);
        if (cameraInit.cameras.empty())
        {
            cameraInit.cameras.push_back(defaultCam);
        }
        else
        {
            // gk_camera markers are built from the marker alone. Extend their
            // far plane against the loaded bounds so large generated areas are
            // not clipped before the runtime global far-plane policy is applied.
            glm::vec3 boundsMin(0.0f);
            glm::vec3 boundsMax(0.0f);
            if (SceneWorldBounds(nodes, models, boundsMin, boundsMax))
            {
                for (Camera& camera : cameraInit.cameras)
                {
                    ExtendCameraFarPlane(camera, boundsMin, boundsMax);
                }
            }
        }

        const auto finished = std::chrono::steady_clock::now();
        const auto milliseconds = [](auto duration) { return std::chrono::duration<double, std::milli>(duration).count(); };
        SPDLOG_INFO("SCAD: loaded {} -> {} root nodes, {} total nodes, {} triangles ({} warnings; "
                    "parse {:.2f}ms, evaluate {:.2f}ms, assemble {:.2f}ms)",
                    filename, rootCount, nodes.size(), result.triangleCount, result.warningCount,
                    milliseconds(evalStarted - loadStarted), milliseconds(buildStarted - evalStarted),
                    milliseconds(finished - buildStarted));

        report.ok = true;
        report.warnings = std::move(result.warnings);
        report.warningCount = result.warningCount;
        report.nodeCount = nodes.size() - nodesBefore;
        report.triangleCount = result.triangleCount;
        report.milliseconds = milliseconds(finished - loadStarted);
        FLoaderRegistry::Get().PublishLoadReport(filename, std::move(report));
        return true;
    }
} // namespace Assets
