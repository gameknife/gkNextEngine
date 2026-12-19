#pragma once
// FScadEvaluator.Detail.h — private implementation header shared by the
// FScadEvaluator*.cpp translation units (statement evaluation stays inline
// here; geometry/argument methods live in FScadEvaluator.Geometry.cpp and
// expression/builtin methods in FScadEvaluator.Expr.cpp).
// Not part of the ScadLoader module interface.

#include "Modules/ScadLoader/FScadEvaluator.h"

#include "Modules/ScadLoader/FScadCsg.h"
#include "Modules/ScadLoader/FScadGeometry.h"
#include "Modules/ScadLoader/FScadShared.h"
#include "Modules/ScadLoader/FScadTerrain.h"
#include "Modules/ScadLoader/FScadTess.h"
#include "Modules/ScadLoader/FScadTexturePrints.h"
#include "Modules/ScadLoader/FScadText.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <thread>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtc/matrix_transform.hpp>

#include <spdlog/spdlog.h>

namespace Assets::Scad
{
    namespace EvalDetail
    {
        // A piece of colored geometry, accumulated as a triangle soup in SCAD
        // (Z-up) world space. The loader converts these to engine Y-up vertices.
        struct ColoredSoup
        {
            glm::dvec4 color = glm::dvec4(0.78, 0.78, 0.78, 1.0);
            ScadMaterialProperties material;
            bool hasColor = false;
            bool faceted = false; // terrain: keep flat shading in the loader
            bool terrainWater = false; // terrain water surface (dedicated node)
            bool terrainDecal = false; // draped terrain overlay, e.g. road ribbons (dedicated node)
            std::string materialName;
            std::string groupName;
            uint64_t groupInstanceId = 0;
            ScadShading shading; // gk_crease / gk_puff_normals
            TriSoup soup;
            // Authored per-corner normals parallel to soup (empty = computed by
            // the loader). Only sculpt primitives author them; CSG results drop them.
            TriSoup normals;
            std::vector<uint32_t> terrainFaces; // Source heightfield facet per triangle.
            std::vector<glm::vec4> roadUvs;
        };
        using GeomList = std::vector<ColoredSoup>;

        inline uint32_t QuantizeColor(const glm::vec4& c)
        {
            auto q = [](float v) -> uint32_t
            {
                const float clamped = std::min(1.0f, std::max(0.0f, v));
                return static_cast<uint32_t>(clamped * 255.0f + 0.5f);
            };
            return (q(c.r) << 24) | (q(c.g) << 16) | (q(c.b) << 8) | q(c.a);
        }

        inline uint64_t QuantizeMaterial(const glm::vec4& c, const ScadMaterialProperties& material)
        {
            auto q = [](float v) -> uint64_t
            {
                const float clamped = std::min(1.0f, std::max(0.0f, v));
                return static_cast<uint64_t>(clamped * 65535.0f + 0.5f);
            };
            const float effectiveRoughness =
                c.a < 0.99f && !material.explicitParameters ? 0.0f : material.roughness;
            const uint64_t key = MixSurfaceIntoKey((static_cast<uint64_t>(QuantizeColor(c)) << 32u) |
                                                   (q(effectiveRoughness) << 16u) |
                                                   q(material.metalness), material);
            return MixProjectionIntoKey(key, material);
        }

        inline void AppendMove(GeomList& dst, GeomList&& src)
        {
            dst.insert(dst.end(), std::make_move_iterator(src.begin()), std::make_move_iterator(src.end()));
        }

        // Variable scope chain (dynamic scoping; pragmatic for the MVP).
        class Context
        {
        public:
            void Push() { frames_.emplace_back(); }
            void Pop() { frames_.pop_back(); }
            void Set(const std::string& name, const Value& v)
            {
                if (frames_.empty())
                    frames_.emplace_back();
                frames_.back()[name] = v;
            }
            const std::unordered_map<std::string, Value>& TopFrame() const
            {
                static const std::unordered_map<std::string, Value> kEmpty;
                return frames_.empty() ? kEmpty : frames_.back();
            }
            size_t Depth() const { return frames_.size(); }
            void PushOuterReadWatch(size_t localFrameIndex) const
            {
                outerReadWatchers_.emplace_back(localFrameIndex, false);
            }
            bool PopOuterReadWatch() const
            {
                const bool tainted = !outerReadWatchers_.empty() && outerReadWatchers_.back().second;
                if (!outerReadWatchers_.empty())
                {
                    outerReadWatchers_.pop_back();
                }
                return tainted;
            }
            const Value* Get(const std::string& name) const
            {
                for (size_t idx = frames_.size(); idx-- > 0;)
                {
                    auto found = frames_[idx].find(name);
                    if (found != frames_[idx].end())
                    {
                        if (idx > 0 && !outerReadWatchers_.empty() &&
                            name != "$fn" && name != "$fa" && name != "$fs" && name != "$t" && name != "$gk_detail")
                        {
                            for (auto& watcher : outerReadWatchers_)
                            {
                                if (idx < watcher.first)
                                {
                                    watcher.second = true;
                                }
                            }
                        }
                        return &found->second;
                    }
                }
                return nullptr;
            }
            double GetNumber(const std::string& name, double fallback) const
            {
                const Value* v = Get(name);
                return v ? v->AsNumber(fallback) : fallback;
            }

        private:
            std::vector<std::unordered_map<std::string, Value>> frames_;
            mutable std::vector<std::pair<size_t, bool>> outerReadWatchers_;
        };

        class Evaluator
        {
        public:
            Evaluator(const std::unordered_map<std::string, StmtPtr>& modules,
                      const std::unordered_map<std::string, StmtPtr>& functions, const ScadLoadOptions& options,
                      EvalResult& result) :
                modules_(modules), functions_(functions), options_(options), flatResult_(&result)
            {
            }

            Evaluator(const std::unordered_map<std::string, StmtPtr>& modules,
                      const std::unordered_map<std::string, StmtPtr>& functions, const ScadLoadOptions& options,
                      SceneEvalResult& result) :
                modules_(modules), functions_(functions), options_(options), sceneResult_(&result)
            {
            }

            void RunFlat(const Scope& topLevel)
            {
                InitGlobals();

                DefinitionFrameGuard definitionFrame(*this);
                RegisterLocalDefinitions(topLevel);

                GeomList geom;
                for (const StmtPtr& s : topLevel)
                {
                    if (!s)
                        continue;
                    if (s->kind == StmtKind::Assign)
                    {
                        ctx_.Set(s->name, EvalExpr(s->value));
                        ++globalEpoch_;
                    }
                    else if (s->kind == StmtKind::Instance)
                    {
                        topLevelFallbackLabel_ = s->name;
                        topLevelFallbackInstanceId_ = nextGroupInstanceId_++;
                        AppendMove(geom, EvalInstance(*s, glm::dmat4(1.0), glm::dvec4(0.78, 0.78, 0.78, 1.0), false));
                        topLevelFallbackLabel_.clear();
                        topLevelFallbackInstanceId_ = 0;
                    }
                }
                EmitFlat(geom);
                ctx_.Pop();
            }

            void RunScene(const Scope& topLevel)
            {
                InitGlobals();

                DefinitionFrameGuard definitionFrame(*this);
                RegisterLocalDefinitions(topLevel);

                // A generated area is a run of independent top-level calls —
                // one per 1 km part — and evaluating a dense part costs
                // seconds, so a 5x5 is minutes of one core. When the tail of
                // the file is nothing but instances they can be evaluated
                // concurrently; see ParallelTopLevelStart for what "can" means.
                const size_t parallelFrom = ParallelTopLevelStart(topLevel);

                for (size_t i = 0; i < topLevel.size() && i < parallelFrom; ++i)
                {
                    const StmtPtr& s = topLevel[i];
                    if (!s)
                        continue;
                    if (s->kind == StmtKind::Assign)
                    {
                        ctx_.Set(s->name, EvalExpr(s->value));
                        ++globalEpoch_;
                    }
                    else if (s->kind == StmtKind::Instance)
                    {
                        RunTopLevelInstance(*s);
                    }
                }
                if (parallelFrom < topLevel.size())
                {
                    RunTopLevelInstancesParallel(topLevel, parallelFrom);
                }

                // Snapshot the final top-level bindings (the global frame) so
                // data-only variables (anim_*, palettes, ...) survive evaluation.
                if (sceneResult_)
                {
                    for (const auto& entry : ctx_.TopFrame())
                    {
                        sceneResult_->topLevelVariables[entry.first] = entry.second;
                    }
                }

                FinalizeScene();
                ctx_.Pop();
            }

            // Evaluates one top-level instance into its own result, with a
            // copy of the caller's globals. Used only by the parallel path;
            // everything it touches is either its own state or immutable.
            void RunIsolatedTopLevel(const Stmt& instance,
                                     const std::unordered_map<std::string, Value>& globals,
                                     const Scope& topLevel,
                                     uint64_t idBase)
            {
                InitGlobals();
                for (const auto& entry : globals)
                {
                    ctx_.Set(entry.first, entry.second);
                }
                // Disjoint id ranges. Node ids have to stay unique across the
                // whole scene (the loader keys terrain payloads on them), and
                // value identities key a per-evaluator memo whose entries would
                // otherwise be shadowed by an identity minted in the parent.
                nextGroupInstanceId_ = idBase;
                nextValueIdentity_ = idBase;

                DefinitionFrameGuard definitionFrame(*this);
                RegisterLocalDefinitions(topLevel);
                RunTopLevelInstance(instance);
                FinalizeScene();
                ctx_.Pop();
            }

        private:
            void RunTopLevelInstance(const Stmt& instance)
            {
                topLevelFallbackLabel_ = instance.name;
                topLevelFallbackInstanceId_ = nextGroupInstanceId_++;
                currentTopLevelFallbackRoot_ = nullptr;
                EmitSceneGeometry(EvalInstance(instance, glm::dmat4(1.0), glm::dvec4(0.78, 0.78, 0.78, 1.0), false));
                currentTopLevelFallbackRoot_ = nullptr;
                topLevelFallbackLabel_.clear();
                topLevelFallbackInstanceId_ = 0;
            }

            // Index of the first top-level instance of a tail made up entirely
            // of instances, or topLevel.size() for "do not parallelise".
            //
            // The whole tail, not any run of instances: an instance evaluated
            // out of band produces its scene roots in its own result, and
            // interleaving those with roots the sequential path appended would
            // mean tracking an ordering key through both. A generated scene
            // puts every assignment first and every call last, which is the
            // case worth having.
            size_t ParallelTopLevelStart(const Scope& topLevel) const
            {
                const size_t none = topLevel.size();
                if (!options_.parallelTopLevel || !IsSceneMode())
                {
                    return none;
                }
                if (std::thread::hardware_concurrency() < 2)
                {
                    return none;
                }
                size_t first = none;
                size_t count = 0;
                for (size_t i = 0; i < topLevel.size(); ++i)
                {
                    const StmtPtr& s = topLevel[i];
                    if (!s)
                    {
                        continue;
                    }
                    if (s->kind != StmtKind::Instance)
                    {
                        // A statement of any other kind after an instance ends
                        // the tail, and with it the opportunity.
                        if (first != none)
                        {
                            return none;
                        }
                        continue;
                    }
                    if (first == none)
                    {
                        first = i;
                    }
                    ++count;
                }
                // Below this the thread handshake costs more than it saves, and
                // every ordinary scene stays on the path it has always taken.
                return count >= kMinParallelTopLevel ? first : none;
            }

            void RunTopLevelInstancesParallel(const Scope& topLevel, size_t from)
            {
                const size_t count = topLevel.size() - from;
                std::vector<SceneEvalResult> partials(count);
                // The globals frame is the shared input: the TERR literals, the
                // palettes, $fn. Copied per worker rather than shared, because a
                // worker's context is free to shadow them.
                const std::unordered_map<std::string, Value> globals = ctx_.TopFrame();

                std::atomic<size_t> cursor{0};
                const unsigned hardware = std::max(1u, std::thread::hardware_concurrency());
                const unsigned workers =
                    static_cast<unsigned>(std::min<size_t>(hardware, count));
                const auto run = [&]()
                {
                    for (;;)
                    {
                        const size_t k = cursor.fetch_add(1);
                        if (k >= count)
                        {
                            break;
                        }
                        const StmtPtr& s = topLevel[from + k];
                        if (!s)
                        {
                            continue;
                        }
                        Evaluator sub(modules_, functions_, options_, partials[k]);
                        sub.RunIsolatedTopLevel(*s, globals, topLevel, kParallelIdStride * (k + 1));
                    }
                };
                std::vector<std::thread> pool;
                pool.reserve(workers > 0 ? workers - 1 : 0);
                for (unsigned t = 1; t < workers; ++t)
                {
                    pool.emplace_back(run);
                }
                run();
                for (std::thread& worker : pool)
                {
                    worker.join();
                }

                // Merged in statement order, so the scene is identical whatever
                // order the workers finished in.
                for (SceneEvalResult& partial : partials)
                {
                    for (SceneNode& root : partial.roots)
                    {
                        parallelRoots_.push_back(std::move(root));
                    }
                    for (SceneTerrain& terrain : partial.terrains)
                    {
                        sceneResult_->terrains.push_back(std::move(terrain));
                    }
                    sceneResult_->warningCount += partial.warningCount;
                    sceneResult_->triangleCount += partial.triangleCount;
                    // Each worker warns once per kind on its own, so the same text can
                    // arrive from several of them.
                    for (std::string& warning : partial.warnings)
                    {
                        std::vector<std::string>& merged = sceneResult_->warnings;
                        if (merged.size() < SceneEvalResult::kMaxRecordedWarnings &&
                            std::find(merged.begin(), merged.end(), warning) == merged.end())
                        {
                            merged.push_back(std::move(warning));
                        }
                    }
                }
            }

            // One worker's id range. Wide enough that no single top-level call
            // can run into the next worker's numbers.
            static constexpr uint64_t kParallelIdStride = 1ull << 40;
            static constexpr size_t kMinParallelTopLevel = 4;

            const std::unordered_map<std::string, StmtPtr>& modules_;
            const std::unordered_map<std::string, StmtPtr>& functions_;
            const ScadLoadOptions& options_;
            EvalResult* flatResult_ = nullptr;
            SceneEvalResult* sceneResult_ = nullptr;
            Context ctx_;
            int depth_ = 0;
            std::unordered_map<std::string, int> warnOnce_;
            std::vector<const Scope*> childrenStack_; // caller children for children()
            std::vector<std::unordered_map<std::string, StmtPtr>> localModules_;
            std::vector<std::unordered_map<std::string, StmtPtr>> localFunctions_;
            struct GroupFrame
            {
                std::string name;
                uint64_t instanceId = 0;
            };
            std::vector<GroupFrame> moduleCallStack_;
            std::vector<std::string> materialNameStack_;
            std::vector<ScadMaterialProperties> materialPropertiesStack_;
            std::vector<float> creaseStack_; // gk_crease() thresholds, innermost last
            std::vector<glm::vec2> aoStack_;  // gk_ao() (strength, ground), innermost last
            std::string topLevelFallbackLabel_;
            uint64_t topLevelFallbackInstanceId_ = 0;
            uint64_t nextGroupInstanceId_ = 1;
            // Finished subtrees handed back by the parallel top-level workers.
            std::vector<SceneNode> parallelRoots_;
            uint64_t nextValueIdentity_ = 1;
            int suppressSceneNodes_ = 0;

            struct SceneNodeBuild
            {
                uint32_t terrainFaceCount = 0;
                std::string name;
                uint64_t instanceId = 0;
                glm::dmat4 localTransform = glm::dmat4(1.0);
                int sourceLine = 0;
                size_t sourceOffset = 0;
                std::vector<std::pair<std::string, Value>> parameters;
                glm::dvec4 callColor = glm::dvec4(0.78, 0.78, 0.78, 1.0);
                bool hasCallColor = false;
                std::map<uint64_t, SceneMeshBucket> meshes;
                std::shared_ptr<const std::vector<SceneMeshBucket>> sharedMeshes;
                std::vector<std::unique_ptr<SceneNodeBuild>> children;
            };
            struct CachedModuleMeshes
            {
                std::shared_ptr<const std::vector<SceneMeshBucket>> meshes;
                size_t triangleCount = 0;
            };
            std::unordered_map<std::string, CachedModuleMeshes> moduleMeshCache_;
            uint64_t globalEpoch_ = 0;

            bool HasInnerLocalDefinitions() const
            {
                for (size_t i = 1; i < localModules_.size(); ++i)
                {
                    if (!localModules_[i].empty())
                    {
                        return true;
                    }
                }
                for (size_t i = 1; i < localFunctions_.size(); ++i)
                {
                    if (!localFunctions_[i].empty())
                    {
                        return true;
                    }
                }
                return false;
            }

            static bool AppendValueToKey(const Value& v, std::string& out, int depth = 0)
            {
                if (depth > 2)
                {
                    return false;
                }
                auto appendBytes = [&out](const void* data, size_t size)
                {
                    out.append(static_cast<const char*>(data), size);
                };
                const uint8_t tag = static_cast<uint8_t>(v.type);
                appendBytes(&tag, sizeof(tag));
                switch (v.type)
                {
                case Value::Type::Undef:
                    return true;
                case Value::Type::Number:
                {
                    // Normalize -0.0 to +0.0 so numerically equal parameters share keys.
                    const double n = (v.num == 0.0) ? 0.0 : v.num;
                    appendBytes(&n, sizeof(n));
                    return true;
                }
                case Value::Type::Bool:
                {
                    const uint8_t b = v.boolean ? 1u : 0u;
                    appendBytes(&b, sizeof(b));
                    return true;
                }
                case Value::Type::Str:
                {
                    if (v.str.size() > 128)
                    {
                        return false;
                    }
                    const uint32_t len = static_cast<uint32_t>(v.str.size());
                    appendBytes(&len, sizeof(len));
                    out.append(v.str);
                    return true;
                }
                case Value::Type::Vec:
                {
                    if (v.Elements().size() > 16)
                    {
                        return false;
                    }
                    const uint32_t len = static_cast<uint32_t>(v.Elements().size());
                    appendBytes(&len, sizeof(len));
                    for (const Value& elem : v.Elements())
                    {
                        if (!AppendValueToKey(elem, out, depth + 1))
                        {
                            return false;
                        }
                    }
                    return true;
                }
                case Value::Type::Range:
                {
                    appendBytes(&v.rangeBegin, sizeof(v.rangeBegin));
                    appendBytes(&v.rangeStep, sizeof(v.rangeStep));
                    appendBytes(&v.rangeEnd, sizeof(v.rangeEnd));
                    return true;
                }
                }
                return false;
            }

            bool BuildModuleCacheKey(const Stmt& def, const std::vector<std::pair<std::string, Value>>& params,
                                     const glm::dvec4& color, bool hasColor, std::string& outKey) const
            {
                outKey.clear();
                outKey.reserve(128);
                auto appendBytes = [&outKey](const void* data, size_t size)
                {
                    outKey.append(static_cast<const char*>(data), size);
                };
                const uintptr_t defAddr = reinterpret_cast<uintptr_t>(&def);
                appendBytes(&defAddr, sizeof(defAddr));
                appendBytes(&globalEpoch_, sizeof(globalEpoch_));

                const double fn = ctx_.GetNumber("$fn", 0.0);
                const double fa = ctx_.GetNumber("$fa", 12.0);
                const double fs = ctx_.GetNumber("$fs", 2.0);
                const double tv = ctx_.GetNumber("$t", 0.0);
                const double gkDetail = ctx_.GetNumber("$gk_detail", 1.0);
                appendBytes(&fn, sizeof(fn));
                appendBytes(&fa, sizeof(fa));
                appendBytes(&fs, sizeof(fs));
                appendBytes(&tv, sizeof(tv));
                appendBytes(&gkDetail, sizeof(gkDetail));

                const uint8_t hc = hasColor ? 1u : 0u;
                appendBytes(&hc, sizeof(hc));
                if (hasColor)
                {
                    appendBytes(&color, sizeof(color));
                }

                const uint32_t paramCount = static_cast<uint32_t>(params.size());
                appendBytes(&paramCount, sizeof(paramCount));
                for (const auto& [name, val] : params)
                {
                    const uint32_t nameLen = static_cast<uint32_t>(name.size());
                    appendBytes(&nameLen, sizeof(nameLen));
                    outKey.append(name);
                    if (!AppendValueToKey(val, outKey))
                    {
                        return false;
                    }
                }
                return true;
            }
            std::vector<std::unique_ptr<SceneNodeBuild>> sceneRoots_;
            std::vector<SceneNodeBuild*> sceneOwnerStack_;
            SceneNodeBuild* currentTopLevelFallbackRoot_ = nullptr;

            struct DefinitionFrameGuard
            {
                explicit DefinitionFrameGuard(Evaluator& owner) : owner_(owner)
                {
                    owner_.localModules_.emplace_back();
                    owner_.localFunctions_.emplace_back();
                }
                DefinitionFrameGuard(const DefinitionFrameGuard&) = delete;
                DefinitionFrameGuard& operator=(const DefinitionFrameGuard&) = delete;

                ~DefinitionFrameGuard()
                {
                    owner_.localFunctions_.pop_back();
                    owner_.localModules_.pop_back();
                }

                Evaluator& owner_;
            };

            struct SuppressSceneNodeGuard
            {
                explicit SuppressSceneNodeGuard(Evaluator& owner) : owner_(owner) { ++owner_.suppressSceneNodes_; }

                ~SuppressSceneNodeGuard() { --owner_.suppressSceneNodes_; }

                Evaluator& owner_;
            };

            void Warn(const std::string& key, const std::string& msg)
            {
                if (flatResult_)
                    ++flatResult_->warningCount;
                if (sceneResult_)
                    ++sceneResult_->warningCount;
                int& count = warnOnce_[key];
                if (count < 3)
                {
                    SPDLOG_WARN("SCAD: {}", msg);
                    ++count;
                    if (sceneResult_ && sceneResult_->warnings.size() < SceneEvalResult::kMaxRecordedWarnings)
                    {
                        sceneResult_->warnings.push_back(msg);
                    }
                }
            }

            void InitGlobals()
            {
                ctx_.Push(); // global frame
                ctx_.Set("$fn", Value::MakeNumber(0.0));
                ctx_.Set("$fa", Value::MakeNumber(12.0));
                ctx_.Set("$fs", Value::MakeNumber(2.0));
                ctx_.Set("$t", Value::MakeNumber(0.0));
                // Detail scale for the sculpt primitives (gk_round_box arc
                // segments, gk_sweep sides/steps). A baker targeting a weak
                // device sets it lower, e.g. $gk_detail = 0.5.
                ctx_.Set("$gk_detail", Value::MakeNumber(1.0));
                ctx_.Set("PI", Value::MakeNumber(kPi));
            }

            void AddTriangleCount(size_t triangleCount)
            {
                if (flatResult_)
                    flatResult_->triangleCount += triangleCount;
                if (sceneResult_)
                    sceneResult_->triangleCount += triangleCount;
            }

            void EmitFlat(const GeomList& geom)
            {
                if (!flatResult_)
                    return;
                for (const ColoredSoup& cs : geom)
                {
                    const glm::vec4 c = cs.hasColor ? glm::vec4(cs.color) : glm::vec4(0.78f, 0.78f, 0.78f, 1.0f);
                    const std::string groupName = cs.groupName.empty() ? std::string("part") : cs.groupName;
                    const uint64_t groupInstanceId =
                        cs.groupInstanceId == 0 ? nextGroupInstanceId_++ : cs.groupInstanceId;
                    const BucketKey key{groupName, groupInstanceId, QuantizeMaterial(c, cs.material)};
                    ColorBucket& bucket = flatResult_->buckets[key];
                    bucket.color = c;
                    bucket.material = cs.material;
                    bucket.groupName = groupName;
                    bucket.faceted = bucket.faceted || cs.faceted;
                    AppendNormalSpan(bucket.normalSpans, bucket.tris.size() / 3, cs.soup.size() / 3, cs.shading);
                    AppendAuthoredNormals(bucket.normals, bucket.tris.size(), cs.soup.size(), cs.normals);
                    bucket.tris.insert(bucket.tris.end(), cs.soup.begin(), cs.soup.end());
                    AddTriangleCount(cs.soup.size() / 3);
                }
            }

            bool IsSceneMode() const { return sceneResult_ != nullptr; }

            bool ShouldCreateSceneNodeForModule() const { return IsSceneMode() && suppressSceneNodes_ == 0; }

            SceneNodeBuild* CurrentSceneOwner() const
            {
                return sceneOwnerStack_.empty() ? nullptr : sceneOwnerStack_.back();
            }

            SceneNodeBuild* CreateSceneNode(const Stmt& definition, const Stmt& call, const glm::dmat4& localTransform,
                                            const glm::dvec4& color, bool hasColor)
            {
                auto node = std::make_unique<SceneNodeBuild>();
                node->name = definition.name.empty() ? "part" : definition.name;
                node->instanceId = nextGroupInstanceId_++;
                node->localTransform = localTransform;
                node->sourceLine = call.line;
                node->sourceOffset = call.sourceOffset;
                node->callColor = color;
                node->hasCallColor = hasColor;
                node->parameters.reserve(definition.params.size());
                for (const Param& parameter : definition.params)
                {
                    if (const Value* value = ctx_.Get(parameter.name))
                    {
                        node->parameters.emplace_back(parameter.name, *value);
                    }
                }

                SceneNodeBuild* raw = node.get();
                SceneNodeBuild* parent = CurrentSceneOwner();
                if (parent)
                {
                    parent->children.push_back(std::move(node));
                }
                else
                {
                    sceneRoots_.push_back(std::move(node));
                }
                return raw;
            }

            SceneNodeBuild* EnsureSceneFallbackRoot()
            {
                if (currentTopLevelFallbackRoot_)
                {
                    return currentTopLevelFallbackRoot_;
                }

                auto node = std::make_unique<SceneNodeBuild>();
                node->name = topLevelFallbackLabel_.empty() ? "part" : topLevelFallbackLabel_;
                node->instanceId =
                    topLevelFallbackInstanceId_ != 0 ? topLevelFallbackInstanceId_ : nextGroupInstanceId_++;
                node->localTransform = glm::dmat4(1.0);
                currentTopLevelFallbackRoot_ = node.get();
                sceneRoots_.push_back(std::move(node));
                return currentTopLevelFallbackRoot_;
            }

            void EmitSceneGeometry(const GeomList& geom)
            {
                if (!IsSceneMode() || geom.empty())
                {
                    return;
                }

                SceneNodeBuild* owner = CurrentSceneOwner();
                if (!owner)
                {
                    owner = EnsureSceneFallbackRoot();
                }

                for (const ColoredSoup& cs : geom)
                {
                    const glm::vec4 c = cs.hasColor ? glm::vec4(cs.color) : glm::vec4(0.78f, 0.78f, 0.78f, 1.0f);
                    // Overlays never share a bucket with solid geometry of the
                    // same material: they go to a node without collision.
                    const uint64_t key = QuantizeMaterial(c, cs.material) ^ (cs.terrainDecal ? 0x6DECA1D0C0FFEE01ULL : 0ULL);
                    SceneMeshBucket& bucket = owner->meshes[key];
                    bucket.color = c;
                    bucket.material = cs.material;
                    if (bucket.materialName.empty() && !cs.materialName.empty())
                    {
                        bucket.materialName = cs.materialName;
                    }
                    bucket.faceted = bucket.faceted || cs.faceted;
                    bucket.terrainWater = bucket.terrainWater || cs.terrainWater;
                    bucket.terrainDecal = bucket.terrainDecal || cs.terrainDecal;
                    bucket.terrainFaces.insert(bucket.terrainFaces.end(), cs.terrainFaces.begin(), cs.terrainFaces.end());
                    bucket.roadUvs.insert(bucket.roadUvs.end(), cs.roadUvs.begin(), cs.roadUvs.end());
                    AppendNormalSpan(bucket.normalSpans, bucket.tris.size() / 3, cs.soup.size() / 3, cs.shading);
                    AppendAuthoredNormals(bucket.normals, bucket.tris.size(), cs.soup.size(), cs.normals);
                    bucket.tris.insert(bucket.tris.end(), cs.soup.begin(), cs.soup.end());
                    AddTriangleCount(cs.soup.size() / 3);
                }
            }

            SceneNode FinalizeSceneNode(SceneNodeBuild& build) const
            {
                SceneNode node;
                node.name = std::move(build.name);
                node.instanceId = build.instanceId;
                node.localTransform = build.localTransform;
                node.sourceLine = build.sourceLine;
                node.sourceOffset = build.sourceOffset;
                node.parameters = std::move(build.parameters);
                node.callColor = build.callColor;
                node.hasCallColor = build.hasCallColor;
                if (build.sharedMeshes)
                {
                    node.meshes = SharedMeshBucketList(std::move(build.sharedMeshes));
                }
                else
                {
                    node.meshes.reserve(build.meshes.size());
                    for (auto& entry : build.meshes)
                    {
                        node.meshes.push_back(std::move(entry.second));
                    }
                    build.meshes.clear();
                }
                node.children.reserve(build.children.size());
                for (auto& child : build.children)
                {
                    node.children.push_back(FinalizeSceneNode(*child));
                    child.reset();
                }
                build.children.clear();
                return node;
            }

            void FinalizeScene()
            {
                if (!sceneResult_)
                {
                    return;
                }

                sceneResult_->roots.clear();
                sceneResult_->roots.reserve(sceneRoots_.size() + parallelRoots_.size());
                for (auto& root : sceneRoots_)
                {
                    sceneResult_->roots.push_back(FinalizeSceneNode(*root));
                    root.reset();
                }
                sceneRoots_.clear();
                // Workers finalise their own subtrees; they are appended in
                // statement order (see RunTopLevelInstancesParallel).
                for (SceneNode& root : parallelRoots_)
                {
                    sceneResult_->roots.push_back(std::move(root));
                }
                parallelRoots_.clear();
            }

            std::string CurrentGroupLabel() const
            {
                if (!moduleCallStack_.empty())
                {
                    return moduleCallStack_.back().name;
                }
                if (!topLevelFallbackLabel_.empty())
                {
                    return topLevelFallbackLabel_;
                }
                return "part";
            }

            uint64_t CurrentGroupInstanceId() const
            {
                if (!moduleCallStack_.empty())
                {
                    return moduleCallStack_.back().instanceId;
                }
                if (topLevelFallbackInstanceId_ != 0)
                {
                    return topLevelFallbackInstanceId_;
                }
                return 0;
            }

            // --------------------------------------------------------------
            // Tree walk -> colored geometry
            // --------------------------------------------------------------
            GeomList EvalScope(const Scope& scope, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
            {
                DefinitionFrameGuard definitionFrame(*this);
                RegisterLocalDefinitions(scope);

                GeomList out;
                for (const StmtPtr& s : scope)
                {
                    if (!s)
                        continue;
                    if (s->kind == StmtKind::Assign)
                    {
                        ctx_.Set(s->name, EvalExpr(s->value));
                        if (ctx_.Depth() <= 1)
                        {
                            ++globalEpoch_;
                        }
                    }
                    else if (s->kind == StmtKind::Instance)
                    {
                        AppendMove(out, EvalInstance(*s, xform, color, hasColor));
                    }
                }
                return out;
            }

            void RegisterLocalDefinitions(const Scope& scope)
            {
                for (const StmtPtr& s : scope)
                {
                    if (!s)
                        continue;
                    if (s->kind == StmtKind::ModuleDef)
                    {
                        localModules_.back()[s->name] = s;
                    }
                    else if (s->kind == StmtKind::FunctionDef)
                    {
                        localFunctions_.back()[s->name] = s;
                    }
                }
            }

            StmtPtr FindModule(const std::string& name) const
            {
                for (auto it = localModules_.rbegin(); it != localModules_.rend(); ++it)
                {
                    auto found = it->find(name);
                    if (found != it->end())
                        return found->second;
                }

                auto found = modules_.find(name);
                return found != modules_.end() ? found->second : nullptr;
            }

            StmtPtr FindFunction(const std::string& name) const
            {
                for (auto it = localFunctions_.rbegin(); it != localFunctions_.rend(); ++it)
                {
                    auto found = it->find(name);
                    if (found != it->end())
                        return found->second;
                }

                auto found = functions_.find(name);
                return found != functions_.end() ? found->second : nullptr;
            }

            // Special variables passed as call arguments (`cylinder(r = 1, $fn = 8)`,
            // `my_kit_part($fn = 12)`, `translate(v, $fn = 6) ...`) apply to that call
            // and everything it instantiates, as in OpenSCAD: they are evaluated in the
            // caller's scope and bound in a frame of their own around the call, so the
            // primitive reads them through ctx_ and a user module's body and children
            // see them by dynamic scope. Constructs whose named arguments are variable
            // bindings or diagnostics keep their own handling.
            static bool BindsCallSpecialVariables(const Stmt& inst)
            {
                const std::string& name = inst.name;
                if (name == "for" || name == "intersection_for" || name == "let" || name == "echo" ||
                    name == "assert")
                    return false;
                for (const CallArg& a : inst.args)
                {
                    if (!a.name.empty() && a.name[0] == '$')
                        return true;
                }
                return false;
            }

            struct ContextFrameGuard
            {
                explicit ContextFrameGuard(Context& ctx) : context(ctx) { context.Push(); }
                ~ContextFrameGuard() { context.Pop(); }
                ContextFrameGuard(const ContextFrameGuard&) = delete;
                ContextFrameGuard& operator=(const ContextFrameGuard&) = delete;
                Context& context;
            };

            GeomList EvalInstance(const Stmt& inst, const glm::dmat4& xform, glm::dvec4 color, bool hasColor)
            {
                if (inst.modifiers.find('*') != std::string::npos)
                {
                    return {}; // disabled subtree
                }
                std::optional<ContextFrameGuard> specialFrame;
                BindCallSpecialVariables(inst, specialFrame);
                return EvalInstanceCall(inst, xform, color, hasColor);
            }

            // Opens the call's special-variable frame in `frame` when it has any;
            // the frame closes when `frame` goes out of scope.
            void BindCallSpecialVariables(const Stmt& inst, std::optional<ContextFrameGuard>& frame)
            {
                if (!BindsCallSpecialVariables(inst))
                    return;
                std::vector<std::pair<const std::string*, Value>> special;
                for (const CallArg& a : inst.args)
                {
                    if (!a.name.empty() && a.name[0] == '$')
                        special.emplace_back(&a.name, EvalExpr(a.value));
                }
                frame.emplace(ctx_);
                for (const auto& [name, value] : special)
                {
                    ctx_.Set(*name, value);
                }
            }

            GeomList EvalInstanceCall(const Stmt& inst, const glm::dmat4& xform, glm::dvec4 color, bool hasColor)
            {
                const std::string& name = inst.name;

                if (name == "translate")
                {
                    glm::dvec3 t(0.0);
                    Arg(inst, "v", 0).AsVec3(t);
                    return EvalScope(inst.children, xform * glm::translate(glm::dmat4(1.0), t), color, hasColor);
                }
                if (name == "scale")
                {
                    glm::dvec3 s(1.0);
                    const Value v = Arg(inst, "v", 0);
                    if (v.IsNumber())
                        s = glm::dvec3(v.num);
                    else
                        v.AsVec3(s);
                    return EvalScope(inst.children, xform * glm::scale(glm::dmat4(1.0), s), color, hasColor);
                }
                if (name == "rotate")
                {
                    return EvalScope(inst.children, xform * BuildRotate(inst), color, hasColor);
                }
                if (name == "mirror")
                {
                    glm::dvec3 nrm(1.0, 0.0, 0.0);
                    Arg(inst, "v", 0).AsVec3(nrm);
                    return EvalScope(inst.children, xform * BuildMirror(nrm), color, hasColor);
                }
                if (name == "multmatrix")
                {
                    return EvalScope(inst.children, xform * BuildMultmatrix(inst), color, hasColor);
                }
                if (name == "color")
                {
                    glm::dvec4 c = color;
                    if (ResolveColor(inst, c))
                    {
                        materialNameStack_.push_back(ResolveColorName(inst));
                        GeomList result = EvalScope(inst.children, xform, c, true);
                        materialNameStack_.pop_back();
                        return result;
                    }
                    return EvalScope(inst.children, xform, color, hasColor);
                }
                if (name == "gk_material")
                {
                    glm::dvec4 c = color;
                    if (ResolveMaterialColor(inst, c))
                    {
                        ScadMaterialProperties material;
                        material.explicitParameters = true;
                        material.roughness = static_cast<float>(std::clamp(
                            Arg(inst, "roughness", 1).AsNumber(1.0), 0.0, 1.0));
                        material.metalness = static_cast<float>(std::clamp(
                            Arg(inst, "metalness", 2).AsNumber(0.0), 0.0, 1.0));
                        // Named only: surface character on top of roughness/metalness
                        // (Material::Surface). Absent = the historical mapping.
                        const Value ior = Arg(inst, "ior", -1);
                        if (ior.IsNumber())
                        {
                            material.style.ior = static_cast<float>(std::clamp(ior.num, 1.0, 2.0));
                        }
                        material.style.subsurface =
                            static_cast<float>(std::clamp(Arg(inst, "subsurface", -1).AsNumber(0.0), 0.0, 1.0));
                        material.style.sheen =
                            static_cast<float>(std::clamp(Arg(inst, "sheen", -1).AsNumber(0.0), 0.0, 1.0));
                        const Value emission = Arg(inst, "emission", -1);
                        if (emission.IsNumber() && emission.num > 0.0)
                        {
                            // Match glTF KHR_materials_emissive_strength (* 50) so authoring values
                            // of 1..50 read naturally against the engine's sky/sun HDR scale.
                            constexpr double kScadEmissionRadianceScale = 50.0;
                            material.style.emission = static_cast<float>(emission.num * kScadEmissionRadianceScale);
                        }
                        const Value shadow = Arg(inst, "shadow", -1);
                        material.castShadows = shadow.type == Value::Type::Undef || shadow.IsTruthy();
                        // A surface change keeps an enclosing gk_texture() print.
                        if (!materialPropertiesStack_.empty())
                        {
                            material.texture = materialPropertiesStack_.back().texture;
                            material.decalRepeat = materialPropertiesStack_.back().decalRepeat;
                            material.cylindricalProjection = materialPropertiesStack_.back().cylindricalProjection;
                        }
                        materialNameStack_.push_back(ResolveColorName(inst));
                        materialPropertiesStack_.push_back(material);
                        GeomList result = EvalScope(inst.children, xform, c, true);
                        materialPropertiesStack_.pop_back();
                        materialNameStack_.pop_back();
                        return result;
                    }
                    return EvalScope(inst.children, xform, color, hasColor);
                }
                if (name == "gk_foliage")
                {
                    // gk_foliage(c, transmission = 0.65, thickness = 0.10) { ... }: a
                    // matte leaf surface that also lets the sun through from behind
                    // (Material::Foliage, the runtime grass path), for crowns, shrubs
                    // and hedges. Keeps an enclosing gk_texture() print.
                    glm::dvec4 c = color;
                    if (!ResolveMaterialColor(inst, c))
                    {
                        return EvalScope(inst.children, xform, color, hasColor);
                    }
                    ScadMaterialProperties material;
                    material.explicitParameters = true;
                    if (!materialPropertiesStack_.empty())
                    {
                        material.texture = materialPropertiesStack_.back().texture;
                        material.cylindricalProjection = materialPropertiesStack_.back().cylindricalProjection;
                    }
                    material.style.foliageTransmission = static_cast<float>(
                        std::clamp(Arg(inst, "transmission", 1).AsNumber(0.65), 0.01, 1.0));
                    material.style.foliageThickness = static_cast<float>(
                        std::clamp(Arg(inst, "thickness", 2).AsNumber(0.10), 0.0, 0.3));
                    materialNameStack_.push_back(ResolveColorName(inst));
                    materialPropertiesStack_.push_back(material);
                    GeomList result = EvalScope(inst.children, xform, c, true);
                    materialPropertiesStack_.pop_back();
                    materialNameStack_.pop_back();
                    return result;
                }
                if (name == "gk_texture")
                {
                    // A procedural print (ProceduralTexture.hpp) on the children: the
                    // loader projects UVs in object space and the material samples
                    // the bake; final albedo = enclosing color x print. The print also
                    // carries its relief (normal map, x relief; 0 = flat) and its
                    // roughness/metalness factors, which multiply gk_material()'s.
                    // A name is a print from the SCAD library (tex_<name>() in
                    // gk_texgraph.scad); a list is a graph written inline. Either
                    // way the print is a texture graph, compiled once.
                    const Value patternValue = Arg(inst, "pattern", 0);
                    std::shared_ptr<const FTextureGraph> graph;
                    std::string graphError;
                    if (patternValue.IsVec())
                    {
                        graph = FTextureGraph::Compile(ToTexExpr(patternValue), graphError);
                    }
                    else if (patternValue.type == Value::Type::Str)
                    {
                        graph = ResolveTexturePrint(patternValue.str, graphError);
                    }
                    else
                    {
                        graphError = "expects a print name or a texture graph (tx_surface(...))";
                    }
                    if (!graph)
                    {
                        Warn("gk_texture", "gk_texture(): " + graphError);
                        return EvalScope(inst.children, xform, color, hasColor);
                    }
                    auto texture = std::make_shared<FProceduralTexture>();
                    texture->pattern = patternValue.type == Value::Type::Str ? patternValue.str : std::string("graph");
                    texture->graph = std::move(graph);
                    const Value paletteValue = Arg(inst, "palette", 1);
                    if (paletteValue.IsVec())
                    {
                        for (const Value& entry : paletteValue.Elements())
                        {
                            glm::dvec3 rgb(0.0);
                            if (entry.AsVec3(rgb))
                            {
                                texture->palette.push_back(glm::vec3(rgb));
                            }
                        }
                    }
                    texture->scale = static_cast<float>(std::clamp(Arg(inst, "scale", 2).AsNumber(0.5), 0.005, 1000.0));
                    texture->seed = static_cast<uint32_t>(std::max(0.0, Arg(inst, "seed", 3).AsNumber(0.0)));
                    texture->relief = static_cast<float>(std::clamp(Arg(inst, "relief", 4).AsNumber(1.0), 0.0, 3.0));
                    ScadMaterialProperties material =
                        materialPropertiesStack_.empty() ? ScadMaterialProperties{} : materialPropertiesStack_.back();
                    material.texture = std::move(texture);
                    const double repeat = Arg(inst, "decal_repeat", -1).AsNumber(0.0);
                    material.decalRepeat = std::isfinite(repeat) && repeat > 0.0
                        ? static_cast<float>(std::clamp(repeat, 1.0, 256.0)) : 0.0f;
                    material.cylindricalProjection.reset();
                    const double radius = Arg(inst, "cylinder_radius", 5).AsNumber(0.0);
                    if (radius > 0.0 && std::isfinite(radius))
                    {
                        const double determinant = glm::determinant(glm::dmat3(xform));
                        if (determinant != 0.0 && std::isfinite(determinant))
                        {
                            material.cylindricalProjection = std::make_shared<FCylindricalTextureProjection>(
                                FCylindricalTextureProjection{glm::inverse(xform), radius,
                                                              Arg(inst, "polar_caps", 6).IsTruthy()});
                        }
                    }
                    materialPropertiesStack_.push_back(material);
                    GeomList result = EvalScope(inst.children, xform, color, hasColor);
                    materialPropertiesStack_.pop_back();
                    return result;
                }
                if (name == "gk_crease")
                {
                    // gk_crease(angle) { ... }: vertex-normal smoothing threshold
                    // for everything generated below, including nested module
                    // nodes. 0 = hard facets; larger = softer (a $fn = 8 limb has
                    // 45 deg between sides, so it needs > 45 to read round).
                    const double angle = std::clamp(Arg(inst, "angle", 0).AsNumber(35.0), 0.0, 180.0);
                    creaseStack_.push_back(static_cast<float>(angle));
                    GeomList result = EvalScope(inst.children, xform, color, hasColor);
                    creaseStack_.pop_back();
                    return result;
                }
                if (name == "gk_ao")
                {
                    // gk_ao(strength = 1, ground = 0.35) { ... }: baked vertex occlusion
                    // for everything below (ScadComputeVertexOcclusion). strength scales
                    // the cavity darkening, ground the wall-foot darkening; 0 turns one off.
                    const double strength = std::clamp(Arg(inst, "strength", 0).AsNumber(1.0), 0.0, 2.0);
                    const double ground = std::clamp(Arg(inst, "ground", 1).AsNumber(0.35), 0.0, 1.0);
                    aoStack_.push_back(glm::vec2(static_cast<float>(strength), static_cast<float>(ground)));
                    GeomList result = EvalScope(inst.children, xform, color, hasColor);
                    aoStack_.pop_back();
                    return result;
                }
                if (name == "gk_puff_normals")
                {
                    return EvalPuffNormals(inst, xform, color, hasColor);
                }
                if (name == "gk_round_box" || name == "gk_sweep")
                {
                    return EvalSculpt(inst, xform, color, hasColor);
                }
                if (name == "union" || name == "group" || name == "render")
                {
                    return EvalScope(inst.children, xform, color, hasColor);
                }
                if (name == "gk_flatten")
                {
                    // Declares "everything below me is one piece of geometry, not
                    // scene structure". A rule library that expands a data table
                    // into thousands of small module calls (kit_road turning a
                    // street network into per-segment slabs) would otherwise emit
                    // one scene Node per call: measured at 7683 nodes for a 1km
                    // city tile, which cost 1.2 s of physics shape cooking alone
                    // because every node becomes its own Model and collider.
                    SuppressSceneNodeGuard suppressGuard(*this);
                    return EvalScope(inst.children, xform, color, hasColor);
                }
                if (name == "minkowski")
                {
                    Warn("minkowski", "minkowski() approximated as union (no backend)");
                    return EvalScope(inst.children, xform, color, hasColor);
                }
                if (name == "difference")
                {
                    return EvalDifference(inst, xform, color, hasColor);
                }
                if (name == "intersection")
                {
                    return EvalIntersection(inst, xform, color, hasColor);
                }
                if (name == "hull")
                {
                    return EvalHull(inst, xform, color, hasColor);
                }
                if (name == "for" || name == "intersection_for")
                {
                    return EvalFor(inst, xform, color, hasColor);
                }
                if (name == "if")
                {
                    const Value cond = inst.args.empty() ? Value() : EvalExpr(inst.args[0].value);
                    return cond.IsTruthy() ? EvalScope(inst.children, xform, color, hasColor)
                                           : EvalScope(inst.elseChildren, xform, color, hasColor);
                }
                if (name == "let")
                {
                    ctx_.Push();
                    for (const CallArg& a : inst.args)
                    {
                        if (!a.name.empty())
                            ctx_.Set(a.name, EvalExpr(a.value));
                    }
                    GeomList g = EvalScope(inst.children, xform, color, hasColor);
                    ctx_.Pop();
                    return g;
                }
                if (name == "echo")
                {
                    std::string msg;
                    for (size_t i = 0; i < inst.args.size(); ++i)
                    {
                        if (i)
                            msg += ", ";
                        if (!inst.args[i].name.empty())
                            msg += inst.args[i].name + " = ";
                        msg += ValueToString(EvalExpr(inst.args[i].value));
                    }
                    SPDLOG_INFO("SCAD: ECHO: {}", msg);
                    return EvalScope(inst.children, xform, color, hasColor);
                }
                if (name == "assert")
                {
                    if (!inst.args.empty() && !EvalExpr(inst.args[0].value).IsTruthy())
                    {
                        Warn("assert", "assert() failed");
                    }
                    return EvalScope(inst.children, xform, color, hasColor);
                }
                if (name == "resize")
                {
                    Warn("resize", "resize() is treated as a no-op (children rendered unscaled)");
                    return EvalScope(inst.children, xform, color, hasColor);
                }
                if (name == "children")
                {
                    return EvalChildren(inst, xform, color, hasColor);
                }

                if (name == "cube" || name == "sphere" || name == "cylinder" || name == "polyhedron")
                {
                    return EvalPrimitive(inst, xform, color, hasColor);
                }
                if (name == "gk_box_batch")
                {
                    return EvalBoxBatch(inst, xform, color, hasColor);
                }
                if (name == "gk_terrain")
                {
                    return EvalTerrain(inst, xform, color, hasColor);
                }
                if (name == "linear_extrude")
                {
                    return EvalLinearExtrude(inst, xform, color, hasColor);
                }
                if (name == "rotate_extrude")
                {
                    return EvalRotateExtrude(inst, xform, color, hasColor);
                }
                if (name == "polygon" || name == "circle" || name == "square" || name == "text")
                {
                    Warn("2d", name + "() used outside linear_extrude is ignored");
                    return {};
                }

                StmtPtr found = FindModule(name);
                if (found)
                {
                    return CallUserModule(*found, inst, xform, color, hasColor);
                }

                Warn("unknown", "unknown module '" + name + "' (rendering its children verbatim)");
                return EvalScope(inst.children, xform, color, hasColor);
            }

            GeomList EvalDifference(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
            {
                SuppressSceneNodeGuard suppressGuard(*this);
                DefinitionFrameGuard definitionFrame(*this);
                RegisterLocalDefinitions(inst.children);

                std::vector<TriSoup> positives;
                std::vector<TriSoup> negatives;
                glm::dvec4 posColor = color;
                bool posHas = hasColor;
                ScadMaterialProperties posMaterial;
                std::string posMaterialName;
                ScadShading posShading;
                std::string posGroupName = CurrentGroupLabel();
                uint64_t posGroupInstanceId = CurrentGroupInstanceId();
                bool gotColor = false;
                int instIdx = 0;
                for (const StmtPtr& s : inst.children)
                {
                    if (!s)
                        continue;
                    if (s->kind == StmtKind::Assign)
                    {
                        ctx_.Set(s->name, EvalExpr(s->value));
                        continue;
                    }
                    if (s->kind != StmtKind::Instance)
                        continue;
                    GeomList g = EvalInstance(*s, xform, color, hasColor);
                    if (instIdx == 0)
                    {
                        for (ColoredSoup& cs : g)
                        {
                            if (!gotColor)
                            {
                                posColor = cs.color;
                                posHas = cs.hasColor;
                                posMaterial = cs.material;
                                posMaterialName = cs.materialName;
                                posShading = cs.shading;
                                posGroupName = cs.groupName.empty() ? posGroupName : cs.groupName;
                                posGroupInstanceId = cs.groupInstanceId == 0 ? posGroupInstanceId : cs.groupInstanceId;
                                gotColor = true;
                            }
                            positives.push_back(std::move(cs.soup));
                        }
                    }
                    else
                    {
                        for (ColoredSoup& cs : g)
                            negatives.push_back(std::move(cs.soup));
                    }
                    ++instIdx;
                }
                if (positives.empty())
                    return {};

                // Union the positive parts into one solid, then subtract.
                bool unionOk = false;
                TriSoup positiveSolid =
                    (positives.size() == 1) ? std::move(positives[0]) : ScadCsg::Union(positives, unionOk);

                bool ok = false;
                TriSoup r = ScadCsg::Difference(positiveSolid, negatives, ok);
                if (!ok && !ScadCsg::BackendAvailable())
                {
                    Warn("difference", "difference() approximated: only the first child is kept (no boolean backend)");
                }
                GeomList out;
                ColoredSoup result;
                result.color = posColor;
                result.hasColor = posHas;
                result.material = posMaterial;
                result.materialName = posMaterialName;
                result.shading = posShading;
                result.groupName = posGroupName;
                result.groupInstanceId = posGroupInstanceId;
                result.soup = std::move(r);
                out.push_back(std::move(result));
                return out;
            }

            GeomList EvalIntersection(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
            {
                SuppressSceneNodeGuard suppressGuard(*this);
                DefinitionFrameGuard definitionFrame(*this);
                RegisterLocalDefinitions(inst.children);

                std::vector<TriSoup> operands;
                glm::dvec4 firstColor = color;
                bool firstHas = hasColor;
                ScadMaterialProperties firstMaterial;
                std::string firstMaterialName;
                ScadShading firstShading;
                std::string firstGroupName = CurrentGroupLabel();
                uint64_t firstGroupInstanceId = CurrentGroupInstanceId();
                bool gotColor = false;
                for (const StmtPtr& s : inst.children)
                {
                    if (!s)
                        continue;
                    if (s->kind == StmtKind::Assign)
                    {
                        ctx_.Set(s->name, EvalExpr(s->value));
                        continue;
                    }
                    if (s->kind != StmtKind::Instance)
                        continue;
                    GeomList g = EvalInstance(*s, xform, color, hasColor);
                    std::vector<TriSoup> parts;
                    for (ColoredSoup& cs : g)
                    {
                        if (!gotColor)
                        {
                            firstColor = cs.color;
                            firstHas = cs.hasColor;
                            firstMaterial = cs.material;
                            firstMaterialName = cs.materialName;
                            firstShading = cs.shading;
                            firstGroupName = cs.groupName.empty() ? firstGroupName : cs.groupName;
                            firstGroupInstanceId = cs.groupInstanceId == 0 ? firstGroupInstanceId : cs.groupInstanceId;
                            gotColor = true;
                        }
                        parts.push_back(std::move(cs.soup));
                    }
                    if (parts.empty())
                        continue;
                    bool uok = false;
                    operands.push_back(parts.size() == 1 ? std::move(parts[0]) : ScadCsg::Union(parts, uok));
                }

                bool ok = false;
                TriSoup r = ScadCsg::Intersection(operands, ok);
                if (!ok && !ScadCsg::BackendAvailable())
                {
                    Warn("intersection", "intersection() approximated: only the first child is kept");
                }
                GeomList out;
                ColoredSoup result;
                result.color = firstColor;
                result.hasColor = firstHas;
                result.material = firstMaterial;
                result.materialName = firstMaterialName;
                result.shading = firstShading;
                result.groupName = firstGroupName;
                result.groupInstanceId = firstGroupInstanceId;
                result.soup = std::move(r);
                out.push_back(std::move(result));
                return out;
            }

            GeomList EvalHull(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
            {
                SuppressSceneNodeGuard suppressGuard(*this);
                GeomList children = EvalScope(inst.children, xform, color, hasColor);
                std::vector<TriSoup> parts;
                glm::dvec4 firstColor = color;
                bool firstHas = hasColor;
                ScadMaterialProperties firstMaterial;
                std::string firstMaterialName;
                ScadShading firstShading;
                std::string firstGroupName = CurrentGroupLabel();
                uint64_t firstGroupInstanceId = CurrentGroupInstanceId();
                bool gotColor = false;
                for (ColoredSoup& cs : children)
                {
                    if (!gotColor)
                    {
                        firstColor = cs.color;
                        firstHas = cs.hasColor;
                        firstMaterial = cs.material;
                        firstMaterialName = cs.materialName;
                        firstShading = cs.shading;
                        firstGroupName = cs.groupName.empty() ? firstGroupName : cs.groupName;
                        firstGroupInstanceId = cs.groupInstanceId == 0 ? firstGroupInstanceId : cs.groupInstanceId;
                        gotColor = true;
                    }
                    parts.push_back(std::move(cs.soup));
                }

                bool ok = false;
                TriSoup r = ScadCsg::Hull(parts, ok);
                if (!ok && !ScadCsg::BackendAvailable())
                {
                    Warn("hull", "hull() approximated as union (no backend)");
                }
                GeomList out;
                ColoredSoup result;
                result.color = firstColor;
                result.hasColor = firstHas;
                result.material = firstMaterial;
                result.materialName = firstMaterialName;
                result.shading = firstShading;
                result.groupName = firstGroupName;
                result.groupInstanceId = firstGroupInstanceId;
                result.soup = std::move(r);
                out.push_back(std::move(result));
                return out;
            }

            GeomList EvalFor(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
            {
                GeomList out;

                std::function<void(size_t)> evalBinding = [&](size_t argIndex)
                {
                    while (argIndex < inst.args.size() && inst.args[argIndex].name.empty())
                    {
                        ++argIndex;
                    }
                    if (argIndex >= inst.args.size())
                    {
                        AppendMove(out, EvalScope(inst.children, xform, color, hasColor));
                        return;
                    }

                    const CallArg& binding = inst.args[argIndex];
                    std::vector<Value> values;
                    BindingValues(EvalExpr(binding.value), values);
                    if (values.empty())
                        return;

                    for (const Value& value : values)
                    {
                        ctx_.Push();
                        ctx_.Set(binding.name, value);
                        evalBinding(argIndex + 1);
                        ctx_.Pop();
                    }
                };

                evalBinding(0);
                return out;
            }

            static void EnumerateRange(const Value& r, std::vector<Value>& out)
            {
                double step = r.rangeStep;
                if (step == 0.0)
                    step = 1.0;
                const double begin = r.rangeBegin;
                const double end = r.rangeEnd;
                const double eps = 1e-9;
                size_t guard = 0;
                if (step > 0.0)
                {
                    for (double v = begin; v <= end + eps && guard < 1000000; v += step, ++guard)
                    {
                        out.push_back(Value::MakeNumber(v));
                    }
                }
                else
                {
                    for (double v = begin; v >= end - eps && guard < 1000000; v += step, ++guard)
                    {
                        out.push_back(Value::MakeNumber(v));
                    }
                }
            }

            GeomList CallUserModule(const Stmt& def, const Stmt& call, const glm::dmat4& xform, const glm::dvec4& color,
                                    bool hasColor)
            {
                if (depth_ >= options_.maxRecursionDepth)
                {
                    Warn("depth", "max recursion depth reached at module '" + def.name + "'");
                    return {};
                }
                ++depth_;
                ctx_.Push();
                const bool createSceneNode = ShouldCreateSceneNodeForModule();
                const uint64_t instanceId = nextGroupInstanceId_++;
                moduleCallStack_.push_back(GroupFrame{def.name, instanceId});
                BindParams(def.params, call.args);
                ctx_.Set("$children", Value::MakeNumber(static_cast<double>(CountInstanceChildren(call.children))));
                childrenStack_.push_back(&call.children);

                GeomList g;
                if (createSceneNode)
                {
                    SceneNodeBuild* node = CreateSceneNode(def, call, xform, color, hasColor);
                    const bool rebaseProjection = !materialPropertiesStack_.empty() &&
                                                  materialPropertiesStack_.back().cylindricalProjection;

                    std::string cacheKey;
                    const bool canCache =
                        call.children.empty() && !rebaseProjection &&
                        materialPropertiesStack_.empty() && materialNameStack_.empty() &&
                        creaseStack_.empty() && aoStack_.empty() &&
                        !HasInnerLocalDefinitions() &&
                        BuildModuleCacheKey(def, node->parameters, color, hasColor, cacheKey);

                    if (canCache)
                    {
                        if (auto found = moduleMeshCache_.find(cacheKey); found != moduleMeshCache_.end())
                        {
                            node->sharedMeshes = found->second.meshes;
                            AddTriangleCount(found->second.triangleCount);
                            childrenStack_.pop_back();
                            moduleCallStack_.pop_back();
                            ctx_.Pop();
                            --depth_;
                            return g;
                        }
                    }

                    const size_t terrainsBefore = sceneResult_ ? sceneResult_->terrains.size() : 0;
                    const int warningsBefore = sceneResult_ ? sceneResult_->warningCount : 0;
                    const size_t trisBefore = sceneResult_ ? sceneResult_->triangleCount : 0;
                    if (canCache)
                    {
                        ctx_.PushOuterReadWatch(ctx_.Depth() - 1);
                    }

                    sceneOwnerStack_.push_back(node);
                    // Scene modules evaluate their geometry in a fresh local frame.
                    if (rebaseProjection)
                    {
                        ScadMaterialProperties material = materialPropertiesStack_.back();
                        RebaseTextureProjection(material, xform);
                        materialPropertiesStack_.push_back(std::move(material));
                    }
                    g = EvalScope(def.body, glm::dmat4(1.0), color, hasColor);
                    if (rebaseProjection)
                    {
                        materialPropertiesStack_.pop_back();
                    }
                    EmitSceneGeometry(g);
                    sceneOwnerStack_.pop_back();
                    g.clear();

                    const bool outerLocalRead = canCache ? ctx_.PopOuterReadWatch() : true;
                    if (canCache && !outerLocalRead && node->children.empty() && !node->meshes.empty())
                    {
                        const size_t terrainsAfter = sceneResult_ ? sceneResult_->terrains.size() : 0;
                        const int warningsAfter = sceneResult_ ? sceneResult_->warningCount : 0;
                        const size_t trisAfter = sceneResult_ ? sceneResult_->triangleCount : 0;
                        if (terrainsAfter == terrainsBefore && warningsAfter == warningsBefore)
                        {
                            auto shared = std::make_shared<std::vector<SceneMeshBucket>>();
                            shared->reserve(node->meshes.size());
                            for (auto& entry : node->meshes)
                            {
                                shared->push_back(std::move(entry.second));
                            }
                            node->meshes.clear();
                            node->sharedMeshes = shared;
                            moduleMeshCache_.emplace(
                                std::move(cacheKey),
                                CachedModuleMeshes{std::move(shared), trisAfter >= trisBefore ? (trisAfter - trisBefore) : 0});
                        }
                    }
                }
                else
                {
                    g = EvalScope(def.body, xform, color, hasColor);
                }

                childrenStack_.pop_back();
                moduleCallStack_.pop_back();
                ctx_.Pop();
                --depth_;
                return g;
            }

            static int CountInstanceChildren(const Scope& scope)
            {
                int count = 0;
                for (const StmtPtr& s : scope)
                {
                    if (s && s->kind == StmtKind::Instance)
                        ++count;
                }
                return count;
            }

            // Evaluates the caller children for children() / children(i), temporarily
            // popping the current level so nested children() resolves to the outer scope.
            GeomList EvalChildren(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor)
            {
                if (childrenStack_.empty())
                    return {};
                const Scope* level = childrenStack_.back();
                childrenStack_.pop_back();

                GeomList result;
                if (inst.args.empty())
                {
                    result = EvalScope(*level, xform, color, hasColor);
                }
                else
                {
                    const int want = static_cast<int>(EvalExpr(inst.args[0].value).AsNumber(0.0));
                    int idx = 0;
                    for (const StmtPtr& s : *level)
                    {
                        if (!s || s->kind != StmtKind::Instance)
                            continue;
                        if (idx == want)
                        {
                            AppendMove(result, EvalInstance(*s, xform, color, hasColor));
                            break;
                        }
                        ++idx;
                    }
                }

                childrenStack_.push_back(level);
                return result;
            }

            void BindParams(const std::vector<Param>& params, const std::vector<CallArg>& args)
            {
                std::vector<Value> positional;
                std::unordered_map<std::string, Value> named;
                for (const CallArg& a : args)
                {
                    if (a.name.empty())
                        positional.push_back(EvalExpr(a.value));
                    else
                        named[a.name] = EvalExpr(a.value);
                }
                // An undeclared special variable (`f(x, $fn = 8)`) still reaches the
                // callee by dynamic scope; bound first so parameter defaults see it.
                for (const auto& [name, value] : named)
                {
                    if (name[0] == '$')
                        ctx_.Set(name, value);
                }

                size_t posIdx = 0;
                for (const Param& p : params)
                {
                    auto n = named.find(p.name);
                    if (n != named.end())
                    {
                        ctx_.Set(p.name, n->second);
                    }
                    else if (posIdx < positional.size())
                    {
                        ctx_.Set(p.name, positional[posIdx++]);
                    }
                    else if (p.defaultValue)
                    {
                        ctx_.Set(p.name, EvalExpr(p.defaultValue));
                    }
                    else
                    {
                        ctx_.Set(p.name, Value());
                    }
                }
            }

            // --------------------------------------------------------------
            // Primitive geometry
            // --------------------------------------------------------------
            // objNormals (optional, parallel to objSpace) are authored normals,
            // carried through xform by its inverse transpose.
            GeomList MakeGeom(TriSoup&& objSpace, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor,
                              const TriSoup* objNormals = nullptr);

            GeomList MakeTransformedGeom(TriSoup soup, const glm::dvec4& color, bool hasColor, TriSoup normals = {});
            GeomList EvalPrimitive(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor);
            GeomList EvalBoxBatch(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor);

            // gk_round_box / gk_sweep: native sculpt primitives (FScadGeometry).
            GeomList EvalSculpt(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor);

            // gk_puff_normals(strength, upBias) { ... }
            GeomList EvalPuffNormals(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color,
                                     bool hasColor);

            // --------------------------------------------------------------
            // gk_terrain (native low-poly heightfield; FScadTerrain backend)
            // --------------------------------------------------------------
            GeomList EvalTerrain(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color, bool hasColor);

            // Decodes + builds (or returns the cached) terrain for a TERR value.
            // Returns nullptr after warning on malformed specs.
            std::shared_ptr<const FTerrainData> TerrainFromValue(const Value& value, const char* where);

            std::unordered_map<std::string, std::shared_ptr<const FTerrainData>> terrainCache_;
            std::unordered_map<uint64_t, std::shared_ptr<const FTerrainData>> terrainIdentityCache_;

            GeomList EvalLinearExtrude(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color,
                                       bool hasColor);

            // --------------------------------------------------------------
            // 2D sub-evaluation (for linear_extrude / rotate_extrude children)
            // --------------------------------------------------------------
            static glm::dmat3 Translate2D(double tx, double ty);
            static glm::dmat3 Scale2D(double sx, double sy);
            static glm::dmat3 Rot2D(double rad);
            static glm::dvec2 Apply2D(const glm::dmat3& m, const glm::dvec2& p);

            // Collects closed 2D outlines (after nested 2D transforms) from a scope.
            void Collect2D(const Scope& children, const glm::dmat3& m, std::vector<std::vector<glm::dvec2>>& out);

            GeomList EvalRotateExtrude(const Stmt& inst, const glm::dmat4& xform, const glm::dvec4& color,
                                       bool hasColor);

            // --------------------------------------------------------------
            // Argument / transform helpers
            // --------------------------------------------------------------
            Value Arg(const Stmt& inst, const char* name, int posIndex);

            double ResolveRadius(const Stmt& inst, const char* rName, const char* dName, double fallback);

            glm::dmat4 BuildRotate(const Stmt& inst);

            glm::dmat4 BuildMirror(const glm::dvec3& nrm);

            glm::dmat4 BuildMultmatrix(const Stmt& inst);

            bool ResolveColor(const Stmt& inst, glm::dvec4& out);

            // gk_material() keeps roughness/metalness positional arguments
            // separate from color's legacy positional alpha argument.
            bool ResolveMaterialColor(const Stmt& inst, glm::dvec4& out);

            const ExprPtr& ColorArgExpr(const Stmt& inst) const;

            std::string MaterialNameFromExpr(const ExprPtr& expr) const;

            std::string ResolveColorName(const Stmt& inst) const;

            static glm::dvec4 NamedColor(const std::string& nameIn);

            // --------------------------------------------------------------
            // Expression evaluation
            // --------------------------------------------------------------
            Value EvalExpr(const ExprPtr& e);

            Value MakeVector(std::vector<Value>&& values);

            static void BindingValues(const Value& v, std::vector<Value>& out);

            // Appends one vector-literal element (plain expr or comprehension generator).
            void AppendElement(const ExprPtr& e, std::vector<Value>& out);

            Value EvalUnary(const ExprPtr& e);

            Value EvalBinary(const ExprPtr& e);

            Value ScaleVec(const Value& v, double s);
            // Element-wise +/-; nested vectors (matrices, [pos, euler] frames) recurse.
            Value AddVec(const Value& a, const Value& b, double sign);
            Value NegateVec(const Value& v);

            static std::string NumToStr(double v);

            static std::string ValueToString(const Value& v);

            static bool ValuesEqual(const Value& a, const Value& b);

            Value EvalCall(const ExprPtr& e);

            Value EvalBuiltinFunction(const std::string& name, const std::vector<Value>& a);
        };
    } // namespace EvalDetail
} // namespace Assets::Scad
