#include "Modules/NextValidation/NextValidationModule.hpp"

#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Options.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Config/CVarSystem.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Interface/AgentControl.hpp"
#include "Engine/Runtime/Profiling/TracyIntegration.hpp"
#include "Engine/Utilities/FileHelper.hpp"
#include "Modules/NextValidation/AgentControlServer.hpp"
#include "Modules/NextValidation/SyntheticInput.hpp"
#include "Modules/NextValidation/WatchOverlay.hpp"

#include <nlohmann/json.hpp>

namespace
{
    class FAgentControlService final : public Runtime::Agent::IAgentControlService
    {
    public:
        explicit FAgentControlService(NextEngine& engine) : engine_(engine)
        {
            const auto& options = engine_.GetOptions();
            std::string error;
            if (!server_.Start(options.AgentControl, options.AgentControlToken, error))
            {
                SPDLOG_ERROR("[AgentControl] failed to start: {}", error);
                engine_.RequestExit(3);
            }
            else
            {
                SPDLOG_INFO("[AgentControl] listening on {}", options.AgentControl);
            }
            if (options.AgentWatch)
            {
                watch_ = std::make_shared<Modules::NextValidation::FWatchState>();
                watch_->caption = "Starting...";
#if GK_VALIDATION_WATCH_OVERLAY
                engine_.RegisterUiLayerFactory([state = watch_](NextEngine&)
                {
                    return Modules::NextValidation::CreateWatchOverlayLayer(state);
                });
#endif
                SPDLOG_INFO("[AgentControl] watch mode: real keyboard and mouse input is ignored");
            }
        }

        bool IsRunning() const override { return server_.IsRunning(); }

        bool ShouldDropEvent(const SDL_Event& event) const override
        {
            using namespace Runtime::Input::Synthetic;
            return watch_ && IsUserInputEvent(event) && !ClaimSyntheticEvent(event);
        }

        void Pump() override
        {
            server_.Pump([this](const std::string& method, const nlohmann::json& params)
            {
                return HandleCommand(method, params);
            });
        }

        void Stop() override { server_.Stop(); }

    private:
        using FPoint = Runtime::Input::Synthetic::FPoint;

        static FPoint ReadPoint(const nlohmann::json& value)
        {
            if (!value.is_array() || value.size() < 2)
            {
                throw std::runtime_error("point must be [x,y]");
            }
            return {value[0].get<float>(), value[1].get<float>()};
        }

        // Watch overlay bookkeeping; no-ops outside watch mode.
        void WatchPointer(FPoint at)
        {
            if (watch_)
            {
                watch_->hasPointer = true;
                watch_->pointerX = at.x;
                watch_->pointerY = at.y;
            }
        }

        void WatchRipple(FPoint at, bool secondary)
        {
            if (watch_)
            {
                watch_->ripples.push_back({at.x, at.y, Modules::NextValidation::WatchNow(), secondary});
            }
        }

        void WatchKey(std::string label)
        {
            if (watch_)
            {
                watch_->keyLabel = std::move(label);
                watch_->keyTime = Modules::NextValidation::WatchNow();
            }
        }

        static std::string KeyLabel(const std::string& code, const std::vector<std::string>& mods, const std::string& action)
        {
            std::string label;
            for (const std::string& mod : mods)
            {
                label += mod + "+";
            }
            label += code;
            if (action == "down") label += "  (hold)";
            else if (action == "up") label += "  (release)";
            return label;
        }

        nlohmann::json Annotate(const nlohmann::json& params)
        {
            if (!watch_)
            {
                return {{"ok", true}, {"watch", false}};
            }
            if (params.contains("caption")) watch_->caption = params.value("caption", "");
            if (params.contains("detail")) watch_->detail = params.value("detail", "");
            if (params.contains("hidden")) watch_->hidden = params.value("hidden", false);
            if (params.contains("status"))
            {
                watch_->status = params.value("status", "running");
                watch_->statusTime = Modules::NextValidation::WatchNow();
            }
            return {{"ok", true}, {"watch", true}};
        }

        nlohmann::json HandleCommand(const std::string& method, const nlohmann::json& params)
        {
            using namespace Runtime::Input::Synthetic;
            SDL_Window* window = engine_.GetWindow().Handle();
            const SDL_WindowID windowId = window != nullptr ? SDL_GetWindowID(window) : 0;
            const FPoint current{
                static_cast<float>(engine_.GetMousePos().x),
                static_cast<float>(engine_.GetMousePos().y)};

            if (method != "query" && method != "annotate" && method != "handshake")
            {
                // Script actions as Tracy messages: a capture of an agent run can be cut into its phases.
                GkProfiling::Message(fmt::format("agent {} {}", method, params.dump()));
            }
            if (method == "handshake")
            {
                return {{"protocolVersion", 1},
                        {"capabilities", {"input", "query", "cvar", "exec", "screenshot", "quit", "annotate"}},
                        {"watch", watch_ != nullptr}};
            }
            if (method == "annotate")
            {
                return Annotate(params);
            }
            if (method == "query")
            {
                const auto value = Query(params.value("query", ""));
                if (!value) throw std::runtime_error("query not found");
                return std::visit([](const auto& item) { return nlohmann::json(item); }, *value);
            }
            if (method == "key")
            {
                const std::string code = params.value("code", "");
                const auto key = ResolveKeyCode(code);
                if (key == SDLK_UNKNOWN) throw std::runtime_error("unknown key");
                const auto scan = ResolveScanCode(key, code);
                const auto modNames = params.value("mods", std::vector<std::string>{});
                const auto modifiers = ResolveModifiers(modNames);
                const std::string action = params.value("action", "press");
                if (action == "down") PushKey(windowId, key, scan, modifiers, true);
                else if (action == "up") PushKey(windowId, key, scan, modifiers, false);
                else PushKeyPress(windowId, key, scan, modifiers);
                WatchKey(KeyLabel(code, modNames, action));
                return {{"ok", true}};
            }
            if (method == "text")
            {
                const std::string value = params.value("value", "");
                PushText(windowId, value);
                WatchKey("\"" + (value.size() > 24 ? value.substr(0, 24) + "..." : value) + "\"");
                return {{"ok", true}};
            }
            if (method == "mouse-move")
            {
                const FPoint to = ReadPoint(params.at("to"));
                if (params.value("relative", false))
                {
                    engine_.InjectRelativeMouse(to.x, to.y);
                    if (watch_) watch_->lookTime = Modules::NextValidation::WatchNow();
                }
                else
                {
                    PushMouseMove(window, current, to);
                    WatchPointer(to);
                }
                return {{"ok", true}};
            }
            if (method == "mouse-button" || method == "click")
            {
                const FPoint at = params.contains("at") ? ReadPoint(params["at"]) : current;
                if (params.contains("at")) PushMouseMove(window, current, at);
                const auto button = ResolveMouseButton(params.value("button", "left"));
                const auto clicks = static_cast<Uint8>(std::max(1, params.value("count", 1)));
                const std::string action = method == "click" ? "press" : params.value("action", "press");
                if (action != "up") PushMouseButton(windowId, at, button, true, clicks);
                if (action != "down") PushMouseButton(windowId, at, button, false, clicks);
                WatchPointer(at);
                if (action != "up") WatchRipple(at, button != SDL_BUTTON_LEFT);
                return {{"ok", true}};
            }
            if (method == "drag")
            {
                const FPoint from = ReadPoint(params.at("from"));
                const FPoint to = ReadPoint(params.at("to"));
                const auto button = ResolveMouseButton(params.value("button", "left"));
                PushMouseMove(window, current, from);
                PushMouseButton(windowId, from, button, true);
                PushMouseMove(window, from, to);
                PushMouseButton(windowId, to, button, false);
                WatchRipple(from, button != SDL_BUTTON_LEFT);
                WatchPointer(to);
                return {{"ok", true}};
            }
            if (method == "scroll")
            {
                const float scrollY = params.value("y", 0.0f);
                PushMouseWheel(windowId, current, params.value("x", 0.0f), scrollY);
                WatchKey(scrollY >= 0.0f ? "scroll up" : "scroll down");
                return {{"ok", true}};
            }
            if (method == "cvar")
            {
                const std::string name = params.value("name", "");
                if (params.contains("set"))
                {
                    std::string error;
                    const std::string value = params["set"].is_string()
                        ? params["set"].get<std::string>()
                        : params["set"].dump();
                    if (!engine_.GetCVarSystem().SetValueFromString(
                            name, value, NextCVar::ECVarSetBy::Console, &error))
                    {
                        throw std::runtime_error(error);
                    }
                    return {{"value", value}};
                }
                bool found = false;
                const auto value = engine_.GetCVarSystem().GetValueString(name, &found);
                if (!found) throw std::runtime_error("cvar not found");
                return {{"value", value}};
            }
            if (method == "exec")
            {
                const auto result = engine_.GetCVarSystem().ExecuteCommand(params.value("line", ""));
                if (!result.success) throw std::runtime_error(result.message);
                return {{"message", result.message}, {"output", result.output}};
            }
            if (method == "screenshot")
            {
                const std::string path = Utilities::FileHelper::GetWritableFilePath(
                    params.value("out", "screenshots/agent_validation").c_str());
                Utilities::FileHelper::EnsureDirectoryExists(
                    std::filesystem::path(path).parent_path().string());
                for (const char* extension : {".jpg", ".avif"})
                {
                    std::error_code errorCode;
                    std::filesystem::remove(path + extension, errorCode);
                    if (errorCode)
                    {
                        throw std::runtime_error(
                            "failed to remove existing screenshot " + path + extension + ": " +
                            errorCode.message());
                    }
                }
                const bool exitAfterCapture = params.value("quitAfterCapture", false);
                SPDLOG_INFO("[AgentControl] screenshot requested; exitAfterCapture={}", exitAfterCapture);
                engine_.RequestScreenShot({
                    .filename = path,
                    .accumulateFrames = params.value("accumulateFrames", 0u),
                    .sync = true,
                    .includeUi = params.value("ui", false),
                    .exitAfterCapture = exitAfterCapture,
                });
                return {{"path", path + ".jpg"}};
            }
            if (method == "quit")
            {
                const int exitCode = params.value("exitCode", 0);
                SPDLOG_INFO("[AgentControl] exit requested with code {}", exitCode);
                engine_.RequestExit(exitCode);
                return {{"ok", true}};
            }
            throw std::runtime_error("unknown agent control method: " + method);
        }

        std::optional<Runtime::Agent::FAgentQueryValue> Query(const std::string& query) const
        {
            if (query == "engine.windowWidth" || query == "engine.windowHeight")
            {
                // Window coordinates, the space synthetic mouse events use. On a scaled Windows
                // display this is larger than the requested logical size (1280x720 at 125% is
                // 1600x900), so gnb resolves "norm" points against this, not the script viewport.
                int width = 0;
                int height = 0;
                if (SDL_Window* window = engine_.GetWindow().Handle())
                {
                    SDL_GetWindowSize(window, &width, &height);
                }
                return static_cast<int64_t>(query == "engine.windowWidth" ? width : height);
            }
            if (query == "engine.totalFrames") return static_cast<int64_t>(engine_.GetTotalFrames());
            if (query == "engine.frameRate") return static_cast<double>(engine_.GetFrameRate());
            if (query == "engine.time") return engine_.GetTime();
            if (query == "scene.ready")
            {
                if (!engine_.GetSceneLoadError().empty())
                {
                    throw std::runtime_error(engine_.GetSceneLoadError());
                }
                return engine_.IsSceneReady();
            }
            if (query == "engine.status")
            {
                switch (engine_.GetEngineStatus())
                {
                case NextRenderer::EApplicationStatus::Starting: return std::string("Starting");
                case NextRenderer::EApplicationStatus::Running: return std::string("Running");
                case NextRenderer::EApplicationStatus::Loading: return std::string("Loading");
                default: return std::string("AsyncPreparing");
                }
            }
            const auto& renderer = engine_.GetRenderer();
            const auto& scene = engine_.GetScene();
            if (query == "engine.rendererType") return static_cast<int64_t>(renderer.CurrentLogicRendererType());
            if (query == "engine.checkerboardActive") return renderer.IsCheckerboardRenderingActive();
            if (query == "engine.sparseCheckerboardActive") return renderer.IsSparseCheckerboardLightingActive();
            if (query == "engine.motionBlur.active") return renderer.WasMotionBlurApplied();
            if (query == "engine.motionBlur.gpuMs")
            {
                const auto timing = renderer.GetMotionBlurGpuTiming();
                return timing.valid ? timing.milliseconds : -1.0;
            }
            if (query == "scene.nodeCount") return static_cast<int64_t>(scene.Nodes().size());
            if (query == "scene.renderProxyCount") return static_cast<int64_t>(scene.GetIndirectDrawBatchCount());
            if (query == "scene.maxVisibleProxyIndex")
                return static_cast<int64_t>(scene.GetGpuDrivenStat().MaxVisibleProxyIndex);
            // Triangles the GPU-driven cull actually submitted last frame. This is what makes a LOD
            // change measurable on a machine whose frame rate is bound by something else entirely.
            if (query == "scene.drawnTriangleCount")
                return static_cast<int64_t>(scene.GetGpuDrivenStat().TriangleCount);
            if (query == "scene.drawnProxyCount")
                return static_cast<int64_t>(scene.GetGpuDrivenStat().ProcessedCount);
            // What the drawn proxies would have cost at LOD0; compare against drawnTriangleCount
            // to get what discrete LOD removed.
            if (query == "scene.lod0TriangleCount")
                return static_cast<int64_t>(scene.GetGpuDrivenStat().Lod0TriangleCount);
            // Occlusion-culled counts. Separate from the totals above because they come from the
            // previous frame's depth and can oscillate on their own, independently of anything the
            // frustum test does.
            if (query == "scene.culledTriangleCount")
                return static_cast<int64_t>(scene.GetGpuDrivenStat().CulledTriangleCount);
            if (query == "scene.culledProxyCount")
                return static_cast<int64_t>(scene.GetGpuDrivenStat().CulledCount);
            // Rasterised sun shadow geometry, summed over cascades. Since the cull pass selects a
            // LOD only after the cascade frustum test, TriangleCount covers exactly what is drawn.
            if (query == "scene.shadowVisibleTriangleCount")
            {
                int64_t total = 0;
                for (const auto& cascade : scene.GetShadowGpuDrivenStats())
                {
                    total += static_cast<int64_t>(cascade.TriangleCount);
                }
                return total;
            }
            // Triangles per drawn proxy, which is the LOD level the cull pass picked (80/40/20/10
            // for a scene of faceted asteroids) independent of where the camera is. Computed here
            // rather than by dividing two separate queries: the stats are refreshed every frame, so
            // two queries can land on different frames and their ratio is meaningless.
            if (query == "scene.drawnTrianglesPerProxy")
            {
                const auto& stat = scene.GetGpuDrivenStat();
                return stat.ProcessedCount > 0
                    ? static_cast<double>(stat.TriangleCount) / static_cast<double>(stat.ProcessedCount)
                    : 0.0;
            }
            if (query == "scene.sunElevation") return static_cast<double>(scene.GetEnvSettings().SunElevation);
            if (query == "scene.atmosphereEnabled") return scene.GetEnvSettings().AtmosphereEnabled;
            if (query == "scene.aerialPerspectiveEnabled") return scene.GetEnvSettings().AerialPerspectiveEnabled;
            if (query == "scene.heightFogEnabled") return scene.GetEnvSettings().HeightFogEnabled;
            if (query == "scene.selectedId") return static_cast<int64_t>(scene.GetSelectedId());
            if (query == "scene.selectedCount") return static_cast<int64_t>(scene.GetSelectedIds().size());
            if (query.rfind("ambient.", 0) == 0)
            {
                // Ambient GI pipeline state, for scripts that drive the camera and assert the bake
                // keeps up (see docs/plans/ambientcube-clipmap-plan.md, phase 3).
                const auto& acceleration = scene.GetCPUAccelerationStructure();
                if (query == "ambient.cameraCovered")
                {
                    Assets::CPU::FAmbientGridConfig grid;
                    if (!acceleration.TryGetAmbientGridConfig(grid)) return false;

                    const glm::vec3 eye = glm::vec3(glm::inverse(engine_.GetActiveRenderCamera().ModelView)[3]);
                    // The trilinear gather needs one more cell on the upper edge.
                    const glm::vec3 lastProbe(Assets::CUBE_SIZE_XY - 2, Assets::CUBE_SIZE_Z - 2, Assets::CUBE_SIZE_XY - 2);
                    for (uint32_t cascade = 0; cascade < grid.layout.cascadeCount; ++cascade)
                    {
                        const glm::vec3 cell = (eye - grid.layout.origins[cascade]) / grid.layout.units[cascade];
                        if (glm::all(glm::greaterThanEqual(cell, glm::vec3(0.0f))) &&
                            glm::all(glm::lessThanEqual(cell, lastProbe))) return true;
                    }
                    return false;
                }
                const Assets::CPU::FAmbientBakeQueueStats bake = acceleration.GetAmbientBakeQueueStats();
                const Assets::CPU::FAmbientScrollStats scroll = acceleration.GetAmbientScrollStats();
                if (query == "ambient.allocatedBricks") return static_cast<int64_t>(bake.allocatedBricks);
                if (query == "ambient.pendingBricks") return static_cast<int64_t>(bake.pendingBricks);
                if (query == "ambient.unpublishedBricks") return static_cast<int64_t>(bake.unpublishedBricks);
                if (query == "ambient.scrollCount") return static_cast<int64_t>(scroll.scrollCount);
                if (query == "ambient.lastScrollMs") return scroll.lastScrollMilliseconds;
                if (query == "ambient.voxelJobActive") return scroll.voxelJobActive;
                if (query == "ambient.dirtyRevoxelCount") return static_cast<int64_t>(scroll.dirtyRevoxelCount);
                if (query == "ambient.brickCacheEntries") return static_cast<int64_t>(scroll.brickCache.entries);
                if (query == "ambient.brickCacheHits") return static_cast<int64_t>(scroll.brickCache.hits);
                if (query == "ambient.lastScrollRestoredBricks")
                    return static_cast<int64_t>(scroll.lastScrollRestoredBricks);

                // Bake speed and cache churn (the NextWandering dev panel shows the same numbers).
                const Assets::CPU::FAmbientPipelineStats pipeline = acceleration.GetAmbientPipelineStats();
                const Vulkan::FAmbientBakeGpuStats gpu = engine_.GetRenderer().GetAmbientBakeGpuStats();
                if (query == "ambient.fullBakeActive") return pipeline.fullBake.active;
                if (query == "ambient.fullBakeVoxelMs") return pipeline.fullBake.voxelMilliseconds;
                if (query == "ambient.fullBakePublishMs") return pipeline.fullBake.publishMilliseconds;
                if (query == "ambient.fullBakeConvergeMs") return pipeline.fullBake.convergeMilliseconds;
                if (query == "ambient.diskCache") return std::string(Assets::CPU::ToString(pipeline.fullBake.diskCache));
                if (query == "ambient.lastVoxelJobMs") return pipeline.lastJob.totalMilliseconds;
                if (query == "ambient.lastScrollPublishMs") return pipeline.churn.lastScrollPublishMilliseconds;
                if (query == "ambient.lastScrollConvergeMs") return pipeline.churn.lastScrollConvergeMilliseconds;
                if (query == "ambient.lastScrollEnteredBricks")
                    return static_cast<int64_t>(pipeline.churn.lastScrollEnteredBricks);
                if (query == "ambient.lastScrollCapturedBricks")
                    return static_cast<int64_t>(pipeline.churn.lastScrollCapturedBricks);
                if (query == "ambient.lastScrollCachedWithoutSlot")
                    return static_cast<int64_t>(pipeline.churn.lastScrollCachedWithoutSlot);
                if (query == "ambient.poolResets") return static_cast<int64_t>(pipeline.churn.poolResets);
                if (query == "ambient.slotsCleared") return static_cast<int64_t>(pipeline.churn.slotsCleared);
                if (query == "ambient.requeuedBricks") return static_cast<int64_t>(pipeline.churn.requeuedBricks);
                if (query == "ambient.overflowBricks")
                {
                    int64_t overflow = 0;
                    for (const auto& cascade : pipeline.cascades) overflow += cascade.overflowBricks;
                    return overflow;
                }
                if (query == "ambient.gpuBakeMs") return gpu.lastBakeMilliseconds;
                if (query == "ambient.groupsPerFrame") return static_cast<int64_t>(gpu.groupsPerFrame);
            }
            if (query.rfind("cvar.", 0) == 0)
            {
                bool found = false;
                auto value = engine_.GetCVarSystem().GetValueString(query.substr(5), &found);
                return found ? std::optional<Runtime::Agent::FAgentQueryValue>(std::move(value)) : std::nullopt;
            }
            if (query.rfind("game.", 0) == 0) return engine_.GetAgentQueries().Query(query.substr(5));
            return std::nullopt;
        }

        NextEngine& engine_;
        Runtime::Agent::FAgentControlServer server_;
        // Present only under --agent-watch; shared with the overlay layer.
        std::shared_ptr<Modules::NextValidation::FWatchState> watch_;
    };
}

namespace Modules::NextValidation
{
    void Install(NextEngine& engine)
    {
        if (!engine.GetOptions().AgentControl.empty())
        {
            engine.SetAgentControlService(std::make_unique<FAgentControlService>(engine));
        }
    }
}
