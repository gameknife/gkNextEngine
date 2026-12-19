#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/QualityPanel.hpp"

#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Engine/Rendering/RenderView.hpp"
#include "Engine/Rendering/RendererChoices.hpp"
#include "Engine/Rendering/Upscaler/UpscalerTypes.hpp"
#include "Engine/Runtime/Config/CVarSystem.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Vulkan/SwapChain.hpp"

#include <array>
#include <algorithm>
#include <vector>

namespace NextWandering
{
    namespace
    {
        using Rendering::Upscaler::EUpscalerType;

        struct FOption
        {
            double Value;
            const char* Label;
        };

        struct FRow
        {
            const char* Label;
            const char* CVar;
            std::vector<FOption> Options;
            double Current = 0.0;
            bool Enabled = true;
            bool Slider = false;
            // Shown when the current value is not one of the options (set from the console, or a
            // choice the device cannot run, such as DLSS-RR without Streamline).
            const char* Unlisted = "其他";
        };

        // A preset tunes the costs of the active renderer. Hardware path tracers keep one path
        // per pixel, while software renderers tune geometry LOD and volumetric shadows.
        struct FPreset
        {
            const char* Label;
            uint32_t LowHistoryScale;
            uint32_t Bounces;
            float SharcUpdateRatio;
            uint32_t UpscaleMode;
            float LodThreshold;
            bool VolumetricShadow;
            bool LowCostEffects;
        };
        constexpr std::array<FPreset, 4> kPresets{{
            {"流畅", 1, 4, 0.10f, 2, 128.0f, false, true},
            {"均衡", 2, 6, 0.15f, 2, 96.0f, true, false},
            {"高", 2, 8, 0.25f, 1, 64.0f, true, false},
            {"极致", 4, 8, 0.25f, 0, 32.0f, true, false},
        }};

        bool Same(double a, double b)
        {
            return std::abs(a - b) < 1.0e-3;
        }

        int IndexOf(const FRow& row)
        {
            for (size_t i = 0; i < row.Options.size(); ++i)
            {
                if (Same(row.Options[i].Value, row.Current)) return static_cast<int>(i);
            }
            return -1;
        }

        bool Matches(const FPreset& p, const Runtime::Config::UserSettings& s, bool pathTracing,
                     bool lightTracing, bool upscaling)
        {
            const bool matchingQuality = pathTracing || lightTracing
                ? s.NumberOfSamples == 1 && s.LowHistorySampleScale == p.LowHistoryScale &&
                  s.NumberOfBounces == p.Bounces && (!pathTracing || Same(s.SharcUpdateSampleRatio, p.SharcUpdateRatio))
                : Same(s.LodBaseThreshold, p.LodThreshold) && s.AtmosphereVolumetricShadow == p.VolumetricShadow;
            return matchingQuality && (!upscaling || s.SuperResolution == p.UpscaleMode) &&
                s.NativeTAAULowQuality == p.LowCostEffects && s.BloomLowQuality == p.LowCostEffects &&
                s.SunShadowLowQuality == p.LowCostEffects && s.AtmosphereLowQuality == p.LowCostEffects &&
                s.DepthOfFieldLowQuality == p.LowCostEffects;
        }

        const char* UpscalerName(EUpscalerType type)
        {
            switch (type)
            {
            case EUpscalerType::DLSSRayReconstruction: return "DLSS-RR";
            case EUpscalerType::DLSS: return "DLSS";
            case EUpscalerType::FidelityFXFSR: return "FSR";
            case EUpscalerType::SnapdragonGSR2: return "SGSR2";
            case EUpscalerType::NativeTAAU: return "TAAU";
            default: return "关闭";
            }
        }

        // A small filled chevron, pointing left or right, centred on `c`.
        void Chevron(ImDrawList* dl, ImVec2 c, float u, bool right, ImU32 colour)
        {
            const float s = 5.0f * u * (right ? 1.0f : -1.0f);
            dl->AddTriangleFilled(ImVec2(c.x - s, c.y - 6.0f * u), ImVec2(c.x + s, c.y), ImVec2(c.x - s, c.y + 6.0f * u),
                                  colour);
        }
    }

    void FQualityPanel::SelectPage(EPage page)
    {
        page_ = page;
        selectedRow_ = move_ = step_ = 0;
        confirm_ = draggingWhite_ = false;
    }

    void FQualityPanel::SetOpen(NextEngine& engine, bool open)
    {
        if (open_ == open) return;
        open_ = open;
        SelectPage(EPage::General);
        if (!open && dirty_)
        {
            // A no-op under agent validation, which runs without user files.
            if (!engine.GetCVarSystem().SaveUserFiles()) SPDLOG_WARN("[NextWandering] could not save graphics settings");
            dirty_ = false;
        }
    }

    void FQualityPanel::OnKey(SDL_Keycode key)
    {
        if (key == SDLK_TAB || key == SDLK_PAGEDOWN || key == SDLK_PAGEUP)
        {
            constexpr int count = static_cast<int>(EPage::Count);
            const int direction = key == SDLK_PAGEUP ? -1 : 1;
            SelectPage(static_cast<EPage>((static_cast<int>(page_) + direction + count) % count));
            return;
        }
        if (key == SDLK_UP) move_ = -1;
        if (key == SDLK_DOWN) move_ = 1;
        if (key == SDLK_LEFT) step_ = -1;
        if (key == SDLK_RIGHT) step_ = 1;
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER) confirm_ = true;
    }

    void FQualityPanel::Sample(NextEngine& engine)
    {
        const double dt = engine.GetDeltaSeconds();
        if (dt <= 0.0) return;
        const float k = static_cast<float>(1.0 - std::exp(-dt / 0.5));
        const auto blend = [k](float& average, float sample) { average = average <= 0.0f ? sample : average + (sample - average) * k; };
        blend(frameMs_, static_cast<float>(dt * 1000.0));
        const auto gpu = engine.GetRenderer().GetGpuFrameTiming();
        if (gpu.valid) blend(gpuMs_, static_cast<float>(gpu.milliseconds));
    }

    bool FQualityPanel::Set(NextEngine& engine, const char* cvar, double value)
    {
        const double rounded = std::round(value);
        const std::string text = Same(value, rounded) ? fmt::format("{}", static_cast<int64_t>(rounded))
                                                      : fmt::format("{:g}", value);
        const auto result = engine.GetCVarSystem().ExecuteCommand(fmt::format("{} {}", cvar, text));
        if (!result.success)
        {
            SPDLOG_WARN("[NextWandering] graphics setting {} {} failed: {}", cvar, text, result.message);
            return false;
        }
        dirty_ = true;
        return true;
    }

    bool FQualityPanel::Draw(NextEngine& engine, const char* backLabel)
    {
        if (!open_) return false;
        using namespace Ui;
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        BeginFrame(vp);
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        auto& settings = engine.GetUserSettings();
        auto& renderer = engine.GetRenderer();

        const auto rendererType = renderer.CurrentLogicRendererType();
        const bool pathTracing = rendererType == Vulkan::ERT_PathTracing;
        const bool lightTracing = rendererType == Vulkan::ERT_PathTracingLite;
        const bool hardwareTracing = pathTracing || lightTracing;
        const auto& contract = Vulkan::GetRendererContract(rendererType);
        const bool softwareGeometry = !hardwareTracing && Vulkan::HasAny(contract.prepasses, Vulkan::EViewPrepass::Visibility);
        const bool upscaling = renderer.ActiveUpscalerType() != EUpscalerType::None;

        // Keep the controls close to the left edge and expose the rest of the live scene.
        const float u = std::min(vp->Size.x / 1920.0f, vp->Size.y / 1080.0f) * interfaceMagnification;
        const float fontScale = u / Scale();
        const float rowFontScale = 1.22f * fontScale;
        const float left = vp->Pos.x + 48.0f * u;
        const float right = left + 420.0f * u;
        const float top = vp->Pos.y + 90.0f * u;
        const float bottom = vp->Pos.y + vp->Size.y;
        Scrim(dl, {vp->Pos.x - 200.0f * u, vp->Pos.y - 200.0f * u},
              {right + 100.0f * u, bottom + 200.0f * u}, 90.0f * u, 0.88f);

        // Header, including the actual render extent and timing of the live preview.
        const float frameMs = frameMs_;
        const VkExtent2D extent = renderer.PrimaryView().RenderExtent();
        Tracked(dl, EFont::Bold, {left, top}, Col::Snow, "画质设置", 1.0f, 0.08f, 46.0f * u / Size(EFont::Bold), true);
        const std::string fps = frameMs > 0.0f ? fmt::format("{:.0f} FPS", 1000.0f / frameMs) : std::string("-- FPS");
        Text(dl, EFont::Heading, {right - Measure(EFont::Heading, fps, fontScale).x, top + 12.0f * u}, Col::Brand, fps, 1.0f, false, fontScale);
        const std::string resolution = fmt::format("{} × {}   /   {}", extent.width, extent.height,
            renderer.ActiveUpscalerType() == EUpscalerType::None ? "NATIVE" : UpscalerName(renderer.ActiveUpscalerType()));
        Text(dl, EFont::Body, {left, top + 68.0f * u}, Col::Secondary, resolution, 1.0f, false, fontScale);
        const std::string timing = gpuMs_ > 0.0f ? fmt::format("FRAME {:.1f}   GPU {:.1f} ms", frameMs, gpuMs_)
                                                 : fmt::format("FRAME {:.1f} ms", frameMs);
        Text(dl, EFont::Body, {right - Measure(EFont::Body, timing, fontScale).x, top + 68.0f * u}, Col::Secondary, timing, 1.0f, false, fontScale);
        dl->AddLine({left, top + 100.0f * u}, {right, top + 100.0f * u}, Col::Hairline, u);

        const bool leftClick = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        const bool rightClick = ImGui::IsMouseClicked(ImGuiMouseButton_Right);
        const bool mouseMoved = ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f;
        constexpr std::array<const char*, static_cast<size_t>(EPage::Count)> tabs{"常用", "光照细节", "镜头效果", "HDR"};
        const float tabWidth = (right - left) / tabs.size();
        for (size_t i = 0; i < tabs.size(); ++i)
        {
            const auto page = static_cast<EPage>(i);
            const float x = left + static_cast<float>(i) * tabWidth;
            const ImVec2 a(x, top + 112.f * u), b(x + tabWidth, top + 162.f * u);
            const bool hover = !draggingWhite_ && ImGui::IsMouseHoveringRect(a, b, false);
            if (hover)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (leftClick) SelectPage(page);
            }
            const bool current = page == page_;
            const auto size = Measure(EFont::Bold, tabs[i], fontScale);
            if (current || hover) dl->AddRectFilled(a, b, Col::PlateRaised);
            if (current) dl->AddRectFilled({a.x, b.y - 3.f * u}, b, Col::Brand);
            Text(dl, EFont::Bold, {x + (tabWidth - size.x) * 0.5f, (a.y + b.y - size.y) * 0.5f},
                 current ? Col::Brand : hover ? Col::Snow : Col::Secondary, tabs[i], 1.f, false, fontScale);
        }

        // ---- Rows, read from the live settings every frame --------------------------------
        std::vector<FRow> rows;
        const auto onOff = std::vector<FOption>{{0.0, "关"}, {1.0, "开"}};
        if (page_ == EPage::General)
        {
            {
                FRow row{"渲染器", "r.rendererType", {}, static_cast<double>(rendererType)};
                constexpr std::pair<Vulkan::ERendererType, const char*> choices[] = {
                    {Vulkan::ERT_PathTracing, "路径追踪"},
                    {Vulkan::ERT_PathTracingLite, "轻量路径追踪"},
                    {Vulkan::ERT_SoftwareTracing, "软件追踪"},
                    {Vulkan::ERT_SoftwareModern, "SoftModern"},
                    {Vulkan::ERT_SoftwareModernNoAmbient, "光栅化"},
                };
                for (const auto& [type, name] : choices)
                {
                    if (Rendering::IsRendererChoiceAvailable(type, renderer.RendererChoiceCapabilities()))
                        row.Options.push_back({static_cast<double>(type), name});
                }
                if (rendererType == Vulkan::ERT_Compatibility) row.Unlisted = "兼容模式";
                rows.push_back(std::move(row));
            }
            {
                FRow row{"超分辨率", "r.upscaler.type", {}, static_cast<double>(settings.UpscalerType)};
                for (const auto type : {EUpscalerType::DLSSRayReconstruction, EUpscalerType::DLSS, EUpscalerType::FidelityFXFSR,
                                        EUpscalerType::SnapdragonGSR2, EUpscalerType::NativeTAAU, EUpscalerType::None})
                {
                    const auto& info = Rendering::Upscaler::GetUpscalerTypeInfo(static_cast<uint32_t>(type));
                    const bool available = type == EUpscalerType::None ||
                                           (renderer.SupportsUpscaler(type) && (!info.requiresRayReconstruction || pathTracing));
                    if (available) row.Options.push_back({static_cast<double>(type), UpscalerName(type)});
                }
                row.Unlisted = UpscalerName(static_cast<EUpscalerType>(settings.UpscalerType));
                rows.push_back(std::move(row));
            }
            rows.push_back({"渲染分辨率", "r.upscaler.qualityMode",
                            {{0, "画质"}, {1, "均衡"}, {2, "性能"}, {3, "超性能"}, {4, "原生"}, {5, "自动"}},
                            static_cast<double>(settings.SuperResolution), upscaling, false, "自动"});
            {
                FRow row{hardwareTracing ? "路径追踪预设" : "画质预设", nullptr, {}, -1.0,
                         hardwareTracing || softwareGeometry, false, "自定义"};
                for (size_t i = 0; i < kPresets.size(); ++i)
                {
                    const auto& preset = kPresets[i];
                    row.Options.push_back({static_cast<double>(i), preset.Label});
                    if (Matches(preset, settings, pathTracing, lightTracing, upscaling)) row.Current = static_cast<double>(i);
                }
                rows.push_back(std::move(row));
            }
        }
        else if (page_ == EPage::Lighting)
        {
            if (hardwareTracing)
            {
                rows.push_back({"每像素采样", "r.samples", {{1, "1 spp"}, {2, "2 spp"}, {4, "4 spp"}},
                                static_cast<double>(settings.NumberOfSamples)});
                rows.push_back({"新区域补采", "r.lowHistorySampleScale", {{1, "关"}, {2, "2 倍"}, {4, "4 倍"}},
                                static_cast<double>(settings.LowHistorySampleScale)});
                rows.push_back({"光线反弹", "r.bounces", {{4, "4"}, {6, "6"}, {8, "8"}},
                                static_cast<double>(settings.NumberOfBounces)});
                rows.push_back({"辐射缓存更新", "r.sharc.updateSampleRatio",
                                {{0.10, "10%"}, {0.15, "15%"}, {0.25, "25%"}, {0.50, "50%"}},
                                static_cast<double>(settings.SharcUpdateSampleRatio), pathTracing});
                rows.push_back({"局部光重采样", "r.restir.enable", onOff, settings.RestirEnable ? 1.0 : 0.0, pathTracing});
            }
            else if (softwareGeometry)
            {
                rows.push_back({"几何细节", "r.lod.baseThreshold", {{128, "低"}, {96, "中"}, {64, "高"}, {32, "极致"}},
                                settings.LodBaseThreshold});
                rows.push_back({"太阳阴影距离", "r.shadow.distance", {{200, "200 米"}, {400, "400 米"}, {800, "800 米"}},
                                settings.SunShadowDistance});
                if (Vulkan::HasAny(contract.sceneResources, Vulkan::ESceneResource::Ambient))
                {
                    rows.push_back({"间接光更新目标", "r.ambientCube.bakeTargetFps",
                                    {{30, "30 FPS"}, {60, "60 FPS"}, {120, "120 FPS"}},
                                    static_cast<double>(settings.AmbientCubeBakeTargetFps)});
                }
                // Both raster renderers apply GTAO to their indirect diffuse; the tracers do not.
                const bool usesGtao = rendererType == Vulkan::ERT_SoftwareModern ||
                                      rendererType == Vulkan::ERT_SoftwareModernNoAmbient;
                if (usesGtao && settings.GTAOEnable)
                {
                    rows.push_back({"环境遮蔽质量", "r.gtao.quality", {{0, "低"}, {1, "中"}, {2, "高"}, {3, "极致"}},
                                    static_cast<double>(settings.GTAOQuality)});
                }
            }
            rows.push_back({"体积光阴影", "r.atmosphere.volumetricShadow", onOff,
                            settings.AtmosphereVolumetricShadow ? 1.0 : 0.0});
        }
        else if (page_ == EPage::Lens)
        {
            rows.push_back({"景深", "r.dof.enable", onOff, settings.DepthOfFieldEnable ? 1.0 : 0.0});
            const bool motionBlurSupported = Vulkan::HasAll(
                contract.outputs, Vulkan::ERenderOutput::Depth | Vulkan::ERenderOutput::Motion);
            rows.push_back({"运动模糊", "r.motionBlur", onOff, settings.MotionBlurEnable ? 1.0 : 0.0, motionBlurSupported});
            rows.push_back({"泛光", "r.bloom", onOff, settings.BloomEnable ? 1.0 : 0.0});
            rows.push_back({"镜头微尘", "r.post.lensDirt",
                            {{0.0, "关"}, {0.25, "轻"}, {0.45, "标准"}, {0.80, "强"}},
                            settings.PostLensDirt, settings.BloomEnable});
            rows.push_back({"画面锐化", "r.post.sharpen",
                            {{0.0, "关"}, {0.20, "轻"}, {0.35, "标准"}, {0.60, "锐利"}},
                            settings.PostSharpen});
            rows.push_back({"胶片颗粒", "r.post.filmGrain",
                            {{0.0, "关"}, {0.016, "轻"}, {0.028, "标准"}, {0.052, "强"}},
                            settings.PostFilmGrain});
        }
        else if (page_ == EPage::Hdr)
        {
            const auto& swapChain = renderer.SwapChain();
            const bool hdrAvailable = swapChain.SupportsHDR() && !engine.GetOptions().ForceSDR;
            rows.push_back({"HDR 输出", "r.hdrOutput", onOff, hdrAvailable ? (settings.HdrOutput ? 1.0 : 0.0) : -1.0,
                            hdrAvailable, false, engine.GetOptions().ForceSDR ? "强制 SDR" : "不可用"});
            const float white = settings.HdrPaperWhiteNit > 0.f ? settings.HdrPaperWhiteNit : settings.PaperWhiteNit;
            rows.push_back({"纸白亮度", "r.hdr.paperWhiteNit", {}, white, hdrAvailable && swapChain.IsHDR(), true});
        }

        const auto canAdjust = [](const FRow& row) {
            return row.Enabled && (row.Slider || row.Options.size() > 1 || (!row.Options.empty() && IndexOf(row) < 0));
        };
        const int rowCount = static_cast<int>(rows.size());
        selectedRow_ = std::clamp(selectedRow_, 0, rowCount - 1);
        if (move_ != 0)
        {
            for (int i = 0; i < rowCount; ++i)
            {
                selectedRow_ = (selectedRow_ + move_ + rowCount) % rowCount;
                if (canAdjust(rows[static_cast<size_t>(selectedRow_)])) break;
            }
            move_ = 0;
        }

        const bool confirm = std::exchange(confirm_, false);
        int step = std::exchange(step_, 0);
        if (confirm) step = 1;
        int stepRow = step != 0 && canAdjust(rows[static_cast<size_t>(selectedRow_)]) ? selectedRow_ : -1;
        float y = top + 180.f * u;
        constexpr float rowHeight = 54.f;
        const float bodyHeight = Measure(EFont::Body, "国", rowFontScale).y;
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const FRow& row = rows[i];
            if (row.Slider)
            {
                const float x0 = left + 8.f * u, x1 = right - 8.f * u;
                const float trackY = y + 76.f * u;
                const bool hover = row.Enabled && ImGui::IsMouseHoveringRect(
                    {left, y}, {right, trackY + 20.f * u}, false);
                if (hover && (mouseMoved || leftClick || rightClick)) selectedRow_ = static_cast<int>(i);
                if (hover && leftClick && ImGui::GetMousePos().y >= trackY - 22.f * u) draggingWhite_ = true;
                if (!row.Enabled) draggingWhite_ = false;
                if (hover || draggingWhite_) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                const bool active = row.Enabled && selectedRow_ == static_cast<int>(i);
                const bool keyboard = stepRow == static_cast<int>(i);
                if (keyboard) stepRow = -1;
                constexpr float minNit = 100.f, maxNit = 600.f, defaultNit = 203.f;
                const auto trackX = [&](float nit) { return x0 + (x1 - x0) * std::clamp((nit - minNit) / (maxNit - minNit), 0.f, 1.f); };
                float nit = static_cast<float>(row.Current);
                if (draggingWhite_)
                {
                    // Motion and button-up can arrive in one frame. Commit the release position too.
                    nit = std::round(minNit + (maxNit - minNit) * std::clamp((ImGui::GetMousePos().x - x0) / (x1 - x0), 0.f, 1.f));
                    draggingWhite_ = ImGui::IsMouseDown(ImGuiMouseButton_Left);
                }
                else if ((hover && rightClick) || (keyboard && confirm)) nit = defaultNit;
                else if (keyboard) nit = std::clamp(nit + step * 10.f, minNit, maxNit);
                if (!Same(nit, row.Current)) Set(engine, row.CVar, nit);

                const ImU32 tint = !row.Enabled ? Col::TextDim : active ? Col::Brand : Col::Snow;
                const auto value = fmt::format("{:.0f} nit", nit);
                Text(dl, EFont::Body, {left, y + 16.f * u}, row.Enabled ? Col::Text : Col::TextDim, row.Label, 1.f, false, rowFontScale);
                Text(dl, EFont::Bold, {right - Measure(EFont::Bold, value, fontScale).x, y + 16.f * u}, tint, value, 1.f, false, fontScale);
                dl->AddLine({x0, trackY}, {x1, trackY}, Col::Hairline, 5.f * u);
                dl->AddLine({x0, trackY}, {trackX(nit), trackY}, row.Enabled ? Col::Brand : Col::TextDim, 5.f * u);
                const float mark = trackX(defaultNit);
                dl->AddLine({mark, trackY - 9.f * u}, {mark, trackY + 9.f * u}, Col::Secondary, 2.f * u);
                dl->AddCircleFilled({trackX(nit), trackY}, 9.f * u, tint);
                Text(dl, EFont::Body, {left, trackY + 18.f * u}, Col::Secondary, "100", 1.f, false, fontScale);
                Text(dl, EFont::Body, {right - Measure(EFont::Body, "600", fontScale).x, trackY + 18.f * u}, Col::Secondary, "600", 1.f, false, fontScale);
                const char* hint = row.Enabled ? (GamepadHints ? "A 恢复默认亮度 203 nit" : "拖动调节 · 右键或回车恢复 203 nit")
                                              : engine.GetOptions().ForceSDR ? "当前已强制使用 SDR"
                                              : !renderer.SwapChain().SupportsHDR() ? "当前显示设备未提供 HDR 输出"
                                              : "开启 HDR 后可调节纸白亮度";
                Text(dl, EFont::Body, {left, trackY + 64.f * u}, Col::Secondary, hint, 1.f, false, fontScale);
                if (row.Enabled)
                    Text(dl, EFont::Body, {left, trackY + 98.f * u}, Col::Secondary, "雪地过亮时调低，画面偏暗时调高。", 1.f, false, fontScale);
                y = trackY + 110.f * u;
                continue;
            }
            const ImVec2 a(left - 16.0f * u, y), b(right + 8.0f * u, y + rowHeight * u);
            const bool hover = !draggingWhite_ && canAdjust(row) && ImGui::IsMouseHoveringRect(a, b, false);
            const float previousX = right - 202.0f * u;
            if (hover && (mouseMoved || leftClick || rightClick)) selectedRow_ = static_cast<int>(i);
            if (hover && (leftClick || rightClick))
            {
                stepRow = static_cast<int>(i);
                const bool previous = std::abs(ImGui::GetMousePos().x - previousX) < 22.0f * u;
                step = rightClick || previous ? -1 : 1;
            }
            const bool active = canAdjust(row) && selectedRow_ == static_cast<int>(i);
            if (active)
            {
                dl->AddRectFilled(a, b, IM_COL32(120, 150, 180, 36));
                dl->AddRectFilled(a, {a.x + 3.0f * u, b.y}, Col::Brand);
            }
            dl->AddLine({left, b.y}, {right, b.y}, Col::Hairline, u);
            const float textY = y + (rowHeight * u - bodyHeight) * 0.5f;
            const float alpha = row.Enabled ? 1.0f : 0.65f;
            Text(dl, EFont::Body, {left, textY}, row.Enabled ? Col::Text : Col::TextDim, row.Label, alpha, false, rowFontScale);

            const int index = IndexOf(row);
            const char* value = index >= 0 ? row.Options[static_cast<size_t>(index)].Label : row.Unlisted;
            const float valueWidth = Measure(EFont::Body, value, rowFontScale).x;
            const float nextX = right - 10.0f * u;
            Text(dl, EFont::Body, {(previousX + nextX - valueWidth) * 0.5f, textY}, active ? Col::Brand : Col::Text, value, alpha, false, rowFontScale);
            if (canAdjust(row))
            {
                const ImU32 chevron = active ? Col::Brand : Col::Secondary;
                const float midY = y + rowHeight * u * 0.5f;
                Chevron(dl, {previousX, midY}, u, false, chevron);
                Chevron(dl, {nextX, midY}, u, true, chevron);
            }
            if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            y += (rowHeight + 2.0f) * u;
        }
        y = std::max(y, top + 536.f * u);
        dl->AddLine({left, y}, {right, y}, Col::Hairline, u);
        Text(dl, EFont::Body, {left, y + 16.0f * u}, Col::Secondary, GamepadHints ? "LB / RB 切换分类 · 十字键选择和调整" : "Tab 切换分类 · 上下选择 · 左右调整", 1.0f, false, fontScale);
        const ImVec2 back(left, y + 56.f * u);
        const bool backHover = ImGui::IsMouseHoveringRect({back.x - 16.0f * u, back.y}, {right, back.y + 52.0f * u}, false);
        MenuRow(dl, back, u, backLabel, backHover, 1.0f, {}, Col::Secondary, 26.0f);
        KeyHint(dl, {right - KeyHintWidth("Esc", "返回"), back.y + 10.0f * u}, "Esc", "返回", 1.0f, Col::Secondary);
        if (backHover)
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (leftClick) return true;
        }

        // Apply after drawing, so the next frame uses the new setting throughout.
        if (stepRow < 0) return false;
        const FRow& row = rows[static_cast<size_t>(stepRow)];
        const int count = static_cast<int>(row.Options.size());
        const int index = IndexOf(row);
        const int next = index < 0 ? (step > 0 ? 0 : count - 1) : (index + step + count) % count;
        const double value = row.Options[static_cast<size_t>(next)].Value;
        if (!row.CVar)
        {
            const auto& preset = kPresets[static_cast<size_t>(value)];
            if (hardwareTracing)
            {
                Set(engine, "r.samples", 1);
                Set(engine, "r.lowHistorySampleScale", preset.LowHistoryScale);
                Set(engine, "r.bounces", preset.Bounces);
                if (pathTracing) Set(engine, "r.sharc.updateSampleRatio", preset.SharcUpdateRatio);
            }
            else
            {
                Set(engine, "r.lod.baseThreshold", preset.LodThreshold);
                Set(engine, "r.atmosphere.volumetricShadow", preset.VolumetricShadow);
            }
            if (upscaling && settings.SuperResolution != preset.UpscaleMode)
                Set(engine, "r.upscaler.qualityMode", preset.UpscaleMode);
            Set(engine, "r.taau.lowQuality", preset.LowCostEffects);
            Set(engine, "r.bloom.lowQuality", preset.LowCostEffects);
            Set(engine, "r.dof.lowQuality", preset.LowCostEffects);
            Set(engine, "r.shadow.lowQuality", preset.LowCostEffects);
            Set(engine, "r.atmosphere.lowQuality", preset.LowCostEffects);
            return false;
        }
        const std::string_view cvar = row.CVar;
        if (cvar == "r.rendererType")
        {
            const auto rayReconstruction = static_cast<int32_t>(EUpscalerType::DLSSRayReconstruction);
            if (!Same(value, Vulkan::ERT_PathTracing) && settings.UpscalerType == rayReconstruction)
            {
                // Swap Ray Reconstruction out before the renderer that cannot feed it comes in.
                const EUpscalerType fallback = renderer.SupportsUpscaler(EUpscalerType::DLSS)         ? EUpscalerType::DLSS
                                               : renderer.SupportsUpscaler(EUpscalerType::NativeTAAU) ? EUpscalerType::NativeTAAU
                                                                                                      : EUpscalerType::None;
                rayReconstructionDisplaced_ = Set(engine, "r.upscaler.type", static_cast<double>(fallback));
            }
            Set(engine, row.CVar, value);
            if (Same(value, Vulkan::ERT_PathTracing) && rayReconstructionDisplaced_ &&
                renderer.SupportsUpscaler(EUpscalerType::DLSSRayReconstruction))
            {
                Set(engine, "r.upscaler.type", rayReconstruction);
            }
            if (Same(value, Vulkan::ERT_PathTracing)) rayReconstructionDisplaced_ = false;
            return false;
        }
        if (cvar == "r.upscaler.type") rayReconstructionDisplaced_ = false;
        Set(engine, row.CVar, value);
        return false;
    }
}
