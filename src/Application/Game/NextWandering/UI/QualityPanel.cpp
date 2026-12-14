#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/QualityPanel.hpp"

#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Engine/Rendering/RenderView.hpp"
#include "Engine/Rendering/RendererChoices.hpp"
#include "Engine/Rendering/Upscaler/UpscalerTypes.hpp"
#include "Engine/Runtime/Config/CVarSystem.hpp"
#include "Engine/Runtime/Engine.hpp"

#include <array>
#include <vector>

namespace NextWandering
{
    namespace
    {
        using Rendering::Upscaler::EUpscalerType;

        // Reference pixels at 1080p. The panel takes the empty middle of the left edge, between the
        // tracked contract (top left) and the vehicle panel (bottom left); the right edge is the
        // mirror's, the notifications' and the winch panel's.
        constexpr float kWidth = 440.0f;
        constexpr float kMargin = 28.0f;
        constexpr float kTopFraction = 0.255f;
        constexpr float kRowsTop = 142.0f;
        constexpr float kFooter = 36.0f;
        constexpr float kRowHeight = 27.0f;
        constexpr float kRowGap = 2.0f;
        constexpr float kGroupGap = 10.0f;
        // Labels and readouts: dimmer than values, brighter than disabled rows.
        constexpr ImU32 kLabel = IM_COL32(192, 207, 220, 255);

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
            bool GroupStart = false;
            // Shown when the current value is not one of the options (set from the console, or a
            // choice the device cannot run, such as DLSS-RR without Streamline).
            const char* Unlisted = "其他";
        };

        // A preset moves the path tracer's cost knobs together. All of them trace one path per
        // pixel: Ray Reconstruction denoises it. "高" is the game's default (ConfigureCVars).
        struct FPreset
        {
            const char* Label;
            uint32_t LowHistoryScale;
            uint32_t Bounces;
            float SharcUpdateRatio;
            uint32_t UpscaleMode;
        };
        constexpr std::array<FPreset, 4> kPresets{{
            {"流畅", 1, 4, 0.10f, 2},
            {"均衡", 2, 6, 0.15f, 2},
            {"高", 2, 8, 0.25f, 1},
            {"极致", 4, 8, 0.25f, 0},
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

        bool Matches(const FPreset& p, const Runtime::Config::UserSettings& s)
        {
            return s.NumberOfSamples == 1 && s.LowHistorySampleScale == p.LowHistoryScale &&
                   s.NumberOfBounces == p.Bounces && Same(s.SharcUpdateSampleRatio, p.SharcUpdateRatio) &&
                   s.SuperResolution == p.UpscaleMode;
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
        void Chevron(ImDrawList* dl, ImVec2 c, bool right, ImU32 colour)
        {
            using Ui::Px;
            const float s = Px(4.0f) * (right ? 1.0f : -1.0f);
            dl->AddTriangleFilled(ImVec2(c.x - s, c.y - Px(5.0f)), ImVec2(c.x + s, c.y), ImVec2(c.x - s, c.y + Px(5.0f)),
                                  colour);
        }
    }

    void FQualityPanel::SetOpen(NextEngine& engine, bool open)
    {
        if (open_ == open) return;
        open_ = open;
        hovered_ = false;
        if (!open && dirty_)
        {
            // A no-op under agent validation, which runs without user files.
            if (!engine.GetCVarSystem().SaveUserFiles()) SPDLOG_WARN("[NextWandering] could not save graphics settings");
            dirty_ = false;
        }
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

    void FQualityPanel::Draw(NextEngine& engine)
    {
        hovered_ = false;
        if (!open_) return;
        using namespace Ui;
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        BeginFrame(vp);
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        auto& settings = engine.GetUserSettings();
        auto& renderer = engine.GetRenderer();

        const bool pathTracing = settings.RendererType == Vulkan::ERT_PathTracing;
        const bool lightTracing = settings.RendererType == Vulkan::ERT_PathTracingLite;
        const bool upscaling = settings.UpscalerType != static_cast<int32_t>(EUpscalerType::None);

        // ---- Rows, read from the live settings every frame --------------------------------
        std::vector<FRow> rows;
        const auto onOff = std::vector<FOption>{{0.0, "关"}, {1.0, "开"}};
        {
            FRow row{"渲染器", "r.rendererType", {}, static_cast<double>(settings.RendererType)};
            for (const auto type : {Vulkan::ERT_PathTracing, Vulkan::ERT_PathTracingLite})
            {
                if (Rendering::IsRendererChoiceAvailable(type, renderer.RendererChoiceCapabilities()))
                    row.Options.push_back({static_cast<double>(type), type == Vulkan::ERT_PathTracing ? "路径追踪" : "轻量路径追踪"});
            }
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
                        {{0, "画质"}, {1, "均衡"}, {2, "性能"}, {3, "超性能"}, {4, "原生"}},
                        static_cast<double>(settings.SuperResolution), upscaling, false, "自动"});
        rows.push_back({"每像素采样", "r.samples", {{1, "1 spp"}, {2, "2 spp"}, {4, "4 spp"}},
                        static_cast<double>(settings.NumberOfSamples), pathTracing || lightTracing, true});
        rows.push_back({"新区域补采", "r.lowHistorySampleScale", {{1, "关"}, {2, "2 倍"}, {4, "4 倍"}},
                        static_cast<double>(settings.LowHistorySampleScale), pathTracing || lightTracing});
        rows.push_back({"光线反弹", "r.bounces", {{4, "4"}, {6, "6"}, {8, "8"}},
                        static_cast<double>(settings.NumberOfBounces), pathTracing || lightTracing});
        rows.push_back({"辐射缓存更新", "r.sharc.updateSampleRatio",
                        {{0.10, "10%"}, {0.15, "15%"}, {0.25, "25%"}, {0.50, "50%"}},
                        static_cast<double>(settings.SharcUpdateSampleRatio), pathTracing});
        rows.push_back({"局部光重采样", "r.restir.enable", onOff, settings.RestirEnable ? 1.0 : 0.0, pathTracing});
        rows.push_back({"体积光阴影", "r.atmosphere.volumetricShadow", onOff,
                        settings.AtmosphereVolumetricShadow ? 1.0 : 0.0, true, true});
        rows.push_back({"景深", "r.dof.enable", onOff, settings.DepthOfFieldEnable ? 1.0 : 0.0});
        rows.push_back({"运动模糊", "r.motionBlur", onOff, settings.MotionBlurEnable ? 1.0 : 0.0});
        rows.push_back({"泛光", "r.bloom", onOff, settings.BloomEnable ? 1.0 : 0.0});

        // ---- Frame -------------------------------------------------------------------------
        const float rowsHeight = static_cast<float>(rows.size()) * Px(kRowHeight + kRowGap) + 2.0f * Px(kGroupGap);
        const float x0 = vp->Pos.x + Px(kMargin);
        const float x1 = x0 + Px(kWidth);
        const float top = vp->Pos.y + vp->Size.y * kTopFraction;
        const float rowsTop = top + Px(kRowsTop);
        const float bottom = rowsTop + rowsHeight + Px(kFooter);
        const ImVec2 panelMin(x0, top), panelMax(x1, bottom);
        hovered_ = ImGui::IsMouseHoveringRect(panelMin, panelMax, false);
        Plate(dl, panelMin, panelMax, 1.0f, FPlateStyle{.AccentBar = Col::Amber});
        const float left = x0 + Px(26.0f);
        const float right = x1 - Px(22.0f);

        // ---- Header: frame time, GPU time and the resolution actually traced ---------------
        const float frameMs = frameMs_;
        const VkExtent2D extent = renderer.PrimaryView().RenderExtent();
        Caption(dl, {left, top + Px(18.0f)}, Col::Amber, "GRAPHICS   /   F5", 1.0f);
        Text(dl, EFont::Heading, {left, top + Px(36.0f)}, Col::Text, "画质", 1.0f);
        const std::string fps = frameMs > 0.0f ? fmt::format("{:.0f} FPS", 1000.0f / frameMs) : std::string("-- FPS");
        Text(dl, EFont::Heading, {right - Measure(EFont::Heading, fps).x, top + Px(36.0f)}, Col::Text, fps, 1.0f);
        Caption(dl, {left, top + Px(74.0f)}, kLabel,
                fmt::format("{} x {}   /   {}", extent.width, extent.height,
                            renderer.ActiveUpscalerType() == EUpscalerType::None ? "NATIVE" : UpscalerName(renderer.ActiveUpscalerType())),
                1.0f);
        const std::string timing = gpuMs_ > 0.0f ? fmt::format("FRAME {:.1f}   GPU {:.1f} MS", frameMs, gpuMs_)
                                                 : fmt::format("FRAME {:.1f} MS", frameMs);
        Caption(dl, {right - CaptionWidth(timing), top + Px(74.0f)}, kLabel, timing, 1.0f);
        dl->AddLine(ImVec2(left, top + Px(97.0f)), ImVec2(right, top + Px(97.0f)), Col::Hairline, Px(1.0f));

        const bool leftClick = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        const bool rightClick = ImGui::IsMouseClicked(ImGuiMouseButton_Right);

        // ---- Presets -----------------------------------------------------------------------
        const FPreset* chosenPreset = nullptr;
        {
            const float gap = Px(6.0f);
            const float count = static_cast<float>(kPresets.size());
            const float segment = (right - left - gap * (count - 1.0f)) / count;
            const float y = top + Px(105.0f);
            for (size_t i = 0; i < kPresets.size(); ++i)
            {
                const FPreset& preset = kPresets[i];
                const ImVec2 a(left + static_cast<float>(i) * (segment + gap), y), b(a.x + segment, y + Px(30.0f));
                const bool active = Matches(preset, settings);
                const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
                if (hover && leftClick) chosenPreset = &preset;
                dl->AddRectFilled(a, b, active ? Col::Amber : hover ? Col::PlateRaised : IM_COL32(120, 150, 180, 22), Px(3.0f));
                const ImVec2 size = Measure(EFont::Bold, preset.Label);
                Text(dl, EFont::Bold, {a.x + (segment - size.x) * 0.5f, a.y + (Px(30.0f) - size.y) * 0.5f},
                     active ? Col::Ink : hover ? Col::Amber : Col::Text, preset.Label, 1.0f);
            }
        }

        // ---- Rows --------------------------------------------------------------------------
        int stepRow = -1;
        int step = 0;
        float y = rowsTop;
        const float bodyHeight = Measure(EFont::Body, "国").y;
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const FRow& row = rows[i];
            if (row.GroupStart) y += Px(kGroupGap);
            const ImVec2 a(left - Px(8.0f), y), b(right + Px(6.0f), y + Px(kRowHeight));
            const bool hover = row.Enabled && row.Options.size() > 1 && ImGui::IsMouseHoveringRect(a, b, false);
            if (hover && (leftClick || rightClick))
            {
                stepRow = static_cast<int>(i);
                step = leftClick ? 1 : -1;
            }
            dl->AddRectFilled(a, b, hover ? Col::PlateRaised : IM_COL32(120, 150, 180, 12), Px(3.0f));
            const float textY = y + (Px(kRowHeight) - bodyHeight) * 0.5f;
            const float alpha = row.Enabled ? 1.0f : 0.45f;
            Text(dl, EFont::Body, {left + Px(4.0f), textY}, row.Enabled ? kLabel : Col::TextDim, row.Label, alpha);

            const int index = IndexOf(row);
            const char* value = index >= 0 ? row.Options[static_cast<size_t>(index)].Label : row.Unlisted;
            const float valueWidth = Measure(EFont::Body, value).x;
            const float valueRight = right - Px(16.0f);
            Text(dl, EFont::Body, {valueRight - valueWidth, textY}, hover ? Col::Amber : Col::Text, value, alpha);
            const ImU32 chevron = Alpha(hover ? Col::Amber : Col::TextDim, alpha);
            const float midY = y + Px(kRowHeight) * 0.5f;
            Chevron(dl, {valueRight - valueWidth - Px(14.0f), midY}, false, chevron);
            Chevron(dl, {valueRight + Px(10.0f), midY}, true, chevron);
            y += Px(kRowHeight + kRowGap);
        }
        Text(dl, EFont::Body, {left, bottom - Px(30.0f)}, Col::TextDim, "左键下一档   右键上一档   F5 收起", 1.0f);

        // ---- Apply (after drawing, so the frame shows one consistent state) ----------------
        if (chosenPreset)
        {
            Set(engine, "r.samples", 1);
            Set(engine, "r.lowHistorySampleScale", chosenPreset->LowHistoryScale);
            Set(engine, "r.bounces", chosenPreset->Bounces);
            Set(engine, "r.sharc.updateSampleRatio", chosenPreset->SharcUpdateRatio);
            Set(engine, "r.upscaler.qualityMode", chosenPreset->UpscaleMode);
        }
        if (stepRow < 0) return;
        const FRow& row = rows[static_cast<size_t>(stepRow)];
        const int count = static_cast<int>(row.Options.size());
        const int index = IndexOf(row);
        const int next = index < 0 ? (step > 0 ? 0 : count - 1) : (index + step + count) % count;
        const double value = row.Options[static_cast<size_t>(next)].Value;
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
            return;
        }
        if (cvar == "r.upscaler.type") rayReconstructionDisplaced_ = false;
        Set(engine, row.CVar, value);
    }
}
