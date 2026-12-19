#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/DevPerfPanel.hpp"

#include "Application/Game/NextWandering/UI/Kit/UiTheme.hpp"
#include "Engine/Assets/Acceleration/CPUAccelerationStructure.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Assets/GPU/Texture.hpp"
#include "Engine/Rendering/Upscaler/UpscalerTypes.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Platform/ProcessMemory.hpp"
#include "Engine/Runtime/Subsystems/NextAudio.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Engine/Utilities/Format.hpp"
#include "Engine/Utilities/Math.hpp"
#include "Engine/Vulkan/Device.hpp"
#include "Engine/Vulkan/SwapChain.hpp"

#include <ThirdParty/fontawesome/IconsFontAwesome6.h>
#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <imgui.h>
#include <nlohmann/json.hpp>

namespace NextWandering
{
    namespace
    {
        using Utilities::FormatBytes;

        ImVec4 ToImVec4(ImU32 col, float alphaScale = 1.0f)
        {
            ImVec4 v = ImGui::ColorConvertU32ToFloat4(col);
            v.w *= alphaScale;
            return v;
        }

        ImU32 WithAlpha(ImU32 col, float alpha)
        {
            const ImU32 a = static_cast<ImU32>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
            return (col & 0x00FFFFFFu) | (a << 24u);
        }

        std::string FormatSignedBytes(int64_t deltaBytes)
        {
            if (deltaBytes == 0)
            {
                return "0 B";
            }
            const char sign = deltaBytes > 0 ? '+' : '-';
            const uint64_t mag = static_cast<uint64_t>(deltaBytes > 0 ? deltaBytes : -deltaBytes);
            return fmt::format("{}{}", sign, FormatBytes(mag));
        }

        std::string FormatCompactBytes(uint64_t bytes)
        {
            constexpr double kKb = 1024.0;
            constexpr double kMb = kKb * 1024.0;
            constexpr double kGb = kMb * 1024.0;
            const double val = static_cast<double>(bytes);
            if (val >= kGb)
            {
                return fmt::format("{:.2f}G", val / kGb);
            }
            if (val >= kMb)
            {
                return fmt::format("{:.0f}M", val / kMb);
            }
            if (val >= kKb)
            {
                return fmt::format("{:.0f}K", val / kKb);
            }
            return fmt::format("{}B", bytes);
        }

        const char* UpscalerShortName(Rendering::Upscaler::EUpscalerType type)
        {
            switch (type)
            {
            case Rendering::Upscaler::EUpscalerType::DLSSRayReconstruction: return "DLSS-RR";
            case Rendering::Upscaler::EUpscalerType::DLSS: return "DLSS";
            case Rendering::Upscaler::EUpscalerType::FidelityFXFSR: return "FSR";
            case Rendering::Upscaler::EUpscalerType::SnapdragonGSR2: return "SGSR2";
            case Rendering::Upscaler::EUpscalerType::NativeTAAU: return "TAAU";
            default: return "Native";
            }
        }

        ImU32 CategoryColor(size_t index)
        {
            static constexpr std::array<ImU32, 11> kColors{{
                IM_COL32(98, 196, 255, 255),   // CPU BVH
                IM_COL32(138, 148, 255, 255),  // CPU GI Voxel
                IM_COL32(255, 168, 56, 255),   // Physics Jolt
                IM_COL32(118, 214, 144, 255),  // Terrain Grid
                IM_COL32(242, 116, 134, 255),  // Scene Model CPU
                IM_COL32(76, 214, 196, 255),   // Scene Graph / Proxies
                IM_COL32(240, 212, 88, 255),   // Texture CPU Cache
                IM_COL32(204, 132, 245, 255),  // Audio Cache
                IM_COL32(255, 118, 64, 255),   // Vulkan Host/Shared
                IM_COL32(158, 184, 210, 255),  // Game State
                IM_COL32(112, 124, 138, 255),  // Unaccounted / Driver
            }};
            return kColors[index % kColors.size()];
        }

        enum class EVramBucket : uint8_t
        {
            ImagesAndTargets = 0,
            GeometryBuffers,
            RayTracingAs,
            AmbientGi,
            OtherBuffers,
            Count
        };

        EVramBucket ClassifyVramAllocation(const std::string& name, const std::string& type)
        {
            if (type.rfind("IMAGE", 0) == 0)
            {
                return EVramBucket::ImagesAndTargets;
            }
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower.find("blas") != std::string::npos || lower.find("tlas") != std::string::npos ||
                lower.find("ray") != std::string::npos || lower.find("accel") != std::string::npos)
            {
                return EVramBucket::RayTracingAs;
            }
            if (lower.find("ambient") != std::string::npos || lower.find("voxel") != std::string::npos ||
                lower.find("sharc") != std::string::npos || lower.find("probe") != std::string::npos)
            {
                return EVramBucket::AmbientGi;
            }
            if (lower.find("vert") != std::string::npos || lower.find("ind") != std::string::npos ||
                lower.find("reorder") != std::string::npos || lower.find("prim") != std::string::npos ||
                lower.find("mesh") != std::string::npos || lower.find("skin") != std::string::npos ||
                lower.find("node") != std::string::npos || lower.find("offset") != std::string::npos ||
                lower.find("shadow") != std::string::npos)
            {
                return EVramBucket::GeometryBuffers;
            }
            if (lower.find("tex") != std::string::npos || lower.find("image") != std::string::npos ||
                lower.find("depth") != std::string::npos || lower.find("gbuffer") != std::string::npos)
            {
                return EVramBucket::ImagesAndTargets;
            }
            return EVramBucket::OtherBuffers;
        }

        void DrawSparklineChart(const char* label,
                                const float* values,
                                int count,
                                int cursor,
                                int capacity,
                                float height,
                                ImU32 lineColor,
                                float referenceValue,
                                const char* referenceText,
                                const std::string& valueRightText,
                                const float* secondaryValues = nullptr,
                                ImU32 secondaryColor = 0)
        {
            const float availW = ImGui::GetContentRegionAvail().x;
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const float headerH = ImGui::GetTextLineHeight() + 3.0f;
            const ImVec2 chartMin(pos.x, pos.y + headerH);
            const ImVec2 chartMax(pos.x + availW, chartMin.y + height);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // Header row
            dl->AddText(pos, Ui::Col::Secondary, label);
            const ImVec2 valSize = ImGui::CalcTextSize(valueRightText.c_str());
            dl->AddText(ImVec2(chartMax.x - valSize.x, pos.y), lineColor, valueRightText.c_str());

            // Chart background
            dl->AddRectFilled(chartMin, chartMax, IM_COL32(8, 11, 15, 210), 4.0f);
            dl->AddRect(chartMin, chartMax, Ui::Col::Hairline, 4.0f);

            if (count >= 2)
            {
                float maxVal = referenceValue > 0.0f ? referenceValue * 1.25f : 1.0f;
                float minVal = 0.0f;
                const int startIdx = (count < capacity) ? 0 : cursor;
                for (int i = 0; i < count; ++i)
                {
                    const int idx = (startIdx + i) % capacity;
                    maxVal = std::max(maxVal, values[idx]);
                    if (secondaryValues != nullptr)
                    {
                        maxVal = std::max(maxVal, secondaryValues[idx]);
                    }
                }
                if (referenceValue <= 0.0f)
                {
                    // Auto-range memory charts tightly around [min*0.92, max*1.06] so gradual leaks stand out.
                    float lo = values[startIdx];
                    for (int i = 0; i < count; ++i)
                    {
                        const int idx = (startIdx + i) % capacity;
                        lo = std::min(lo, values[idx]);
                        if (secondaryValues != nullptr)
                        {
                            lo = std::min(lo, secondaryValues[idx]);
                        }
                    }
                    minVal = std::max(0.0f, lo * 0.92f);
                    maxVal = std::max(minVal + 16.0f, maxVal * 1.06f);
                }
                else
                {
                    maxVal *= 1.12f;
                }

                const float span = std::max(1.0e-3f, maxVal - minVal);
                const auto mapY = [&](float v) -> float
                {
                    const float t = std::clamp((v - minVal) / span, 0.0f, 1.0f);
                    return chartMax.y - 3.0f - t * (height - 6.0f);
                };

                if (referenceValue <= 0.0f)
                {
                    const std::string maxLbl = fmt::format("{:.0f}M", maxVal);
                    const std::string minLbl = fmt::format("{:.0f}M", minVal);
                    const float smallSize = ImGui::GetFontSize() * 0.75f;
                    dl->AddText(ImGui::GetFont(), smallSize, ImVec2(chartMin.x + 4.0f, chartMin.y + 2.0f),
                                IM_COL32(160, 174, 190, 150), maxLbl.c_str());
                    dl->AddText(ImGui::GetFont(), smallSize, ImVec2(chartMin.x + 4.0f, chartMax.y - smallSize - 2.0f),
                                IM_COL32(160, 174, 190, 150), minLbl.c_str());
                }

                if (referenceValue > 0.0f && referenceValue >= minVal && referenceValue <= maxVal)
                {
                    const float refY = mapY(referenceValue);
                    dl->AddLine(ImVec2(chartMin.x + 2.0f, refY), ImVec2(chartMax.x - 2.0f, refY),
                                IM_COL32(255, 255, 255, 42), 1.0f);
                    if (referenceText != nullptr)
                    {
                        dl->AddText(ImVec2(chartMin.x + 5.0f, refY - ImGui::GetTextLineHeight() - 1.0f),
                                    IM_COL32(170, 182, 196, 150), referenceText);
                    }
                }

                const float stepX = (availW - 6.0f) / static_cast<float>(std::max(1, count - 1));

                auto drawSeries = [&](const float* series, ImU32 color, bool fillArea)
                {
                    for (int i = 1; i < count; ++i)
                    {
                        const int prevIdx = (startIdx + i - 1) % capacity;
                        const int currIdx = (startIdx + i) % capacity;
                        const float x0 = chartMin.x + 3.0f + static_cast<float>(i - 1) * stepX;
                        const float x1 = chartMin.x + 3.0f + static_cast<float>(i) * stepX;
                        const float y0 = mapY(series[prevIdx]);
                        const float y1 = mapY(series[currIdx]);
                        if (fillArea)
                        {
                            const ImVec2 quad[4] = {
                                ImVec2(x0, y0),
                                ImVec2(x1, y1),
                                ImVec2(x1, chartMax.y - 2.0f),
                                ImVec2(x0, chartMax.y - 2.0f),
                            };
                            dl->AddConvexPolyFilled(quad, 4, WithAlpha(color, 0.14f));
                        }
                        dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), color, 1.5f);
                    }
                };

                if (secondaryValues != nullptr && secondaryColor != 0)
                {
                    drawSeries(secondaryValues, secondaryColor, false);
                }
                drawSeries(values, lineColor, true);
            }

            ImGui::Dummy(ImVec2(availW, headerH + height));
        }

        void DrawMetricCard(const char* label,
                            const std::string& mainValue,
                            const std::string& subValue,
                            float width,
                            ImU32 accentColor,
                            ImU32 valueColor = Ui::Col::Text)
        {
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            constexpr float height = 56.0f;
            const ImVec2 size(width, height);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(18, 24, 32, 228), 5.0f);
            dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), Ui::Col::Hairline, 5.0f);
            dl->AddRectFilled(pos, ImVec2(pos.x + 3.0f, pos.y + size.y), WithAlpha(accentColor, 0.90f), 5.0f,
                              ImDrawFlags_RoundCornersLeft);

            const float padX = 10.0f;
            const float padY = 6.0f;
            const float lh = ImGui::GetTextLineHeight();
            dl->PushClipRect(pos, ImVec2(pos.x + size.x - 6.0f, pos.y + size.y), true);
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.82f, ImVec2(pos.x + padX, pos.y + padY),
                        Ui::Col::TextDim, label);
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.04f,
                        ImVec2(pos.x + padX, pos.y + padY + lh * 0.88f), valueColor, mainValue.c_str());
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.78f,
                        ImVec2(pos.x + padX, pos.y + padY + lh * 1.98f), Ui::Col::Secondary, subValue.c_str());
            dl->PopClipRect();

            ImGui::Dummy(size);
        }

        void DrawRightAligned(const std::string& text, ImU32 color = Ui::Col::Text)
        {
            const float avail = ImGui::GetContentRegionAvail().x;
            const float w = ImGui::CalcTextSize(text.c_str()).x;
            if (avail > w)
            {
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail - w);
            }
            ImGui::TextColored(ToImVec4(color), "%s", text.c_str());
        }

        void DrawSectionHeader(const char* icon, const char* title, const char* rightHint = nullptr)
        {
            ImGui::Spacing();
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const float avail = ImGui::GetContentRegionAvail().x;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddLine(ImVec2(pos.x, pos.y), ImVec2(pos.x + avail, pos.y), Ui::Col::Hairline, 1.0f);
            ImGui::Dummy(ImVec2(0.0f, 5.0f));

            ImGui::TextColored(ToImVec4(Ui::Col::Amber), "%s  %s", icon, title);
            if (rightHint != nullptr && rightHint[0] != '\0')
            {
                const float w = ImGui::CalcTextSize(rightHint).x;
                ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 12.0f, ImGui::GetWindowContentRegionMax().x - w));
                ImGui::TextColored(ToImVec4(Ui::Col::TextDim), "%s", rightHint);
            }
            ImGui::Dummy(ImVec2(0.0f, 3.0f));
        }

        // "--" for a milestone not reached yet; seconds past one.
        std::string FormatMs(double ms)
        {
            if (ms <= 0.0)
            {
                return "--";
            }
            if (ms >= 1000.0)
            {
                return fmt::format("{:.2f} s", ms / 1000.0);
            }
            return fmt::format("{:.0f} ms", ms);
        }

        std::string FormatPct(uint64_t done, uint64_t total)
        {
            return total > 0 ? fmt::format("{:.1f}%", 100.0 * static_cast<double>(done) / static_cast<double>(total))
                             : std::string("--");
        }

        const char* JobKindLabel(Assets::CPU::EAmbientVoxelJobKind kind)
        {
            switch (kind)
            {
            case Assets::CPU::EAmbientVoxelJobKind::FullBake: return "整图烘焙";
            case Assets::CPU::EAmbientVoxelJobKind::Scroll: return "窗口滚动";
            case Assets::CPU::EAmbientVoxelJobKind::GeometryChange: return "几何变化";
            default: return "无";
            }
        }

        const char* DiskCacheLabel(Assets::CPU::EAmbientDiskCacheResult result)
        {
            switch (result)
            {
            case Assets::CPU::EAmbientDiskCacheResult::Hit: return "命中";
            case Assets::CPU::EAmbientDiskCacheResult::Miss: return "未命中";
            case Assets::CPU::EAmbientDiskCacheResult::Mismatch: return "网格不符";
            default: return "未使用";
            }
        }

        // Label/value pairs laid out two per row.
        void DrawKeyValueGrid(const char* id, const std::vector<std::pair<std::string, std::string>>& rows)
        {
            ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6.0f, 2.0f));
            if (ImGui::BeginTable(id, 4, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV))
            {
                ImGui::TableSetupColumn("k0", ImGuiTableColumnFlags_WidthFixed, 112.0f);
                ImGui::TableSetupColumn("v0", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("k1", ImGuiTableColumnFlags_WidthFixed, 112.0f);
                ImGui::TableSetupColumn("v1", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                for (size_t i = 0; i < rows.size(); ++i)
                {
                    if (i % 2 == 0)
                    {
                        ImGui::TableNextRow();
                    }
                    ImGui::TableNextColumn();
                    ImGui::TextColored(ToImVec4(Ui::Col::TextDim), "%s", rows[i].first.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(rows[i].second.c_str());
                }
                ImGui::EndTable();
            }
            ImGui::PopStyleVar();
        }
    }

    struct FAmbientPanelState
    {
        // The current renderer bakes ambient cubes (SoftwareModern, SoftwareTracing, VoxelTracing,
        // PathTracingLite); PathTracing uses SHARC and NoAmbient has none.
        bool enabled = false;
        bool hasGrid = false;
        std::string rendererName;
        Assets::CPU::FProbeBakeProgress voxelProgress;
        Assets::CPU::FAmbientBakeQueueStats queue;
        Vulkan::FAmbientBakeGpuStats gpu;

        // Full detail only.
        Assets::CPU::FAmbientScrollStats scroll;
        Assets::CPU::FAmbientPipelineStats pipeline;
        Assets::CPU::FAmbientGridConfig grid;
        uint32_t poolBricksPerCascade = 0;
        uint32_t cascadeCapacity = 0;
        uint32_t publishPasses = 0;
        uint32_t brickCacheBudgetMB = 0;
        bool dynamicUpdate = false;
        bool diskCacheEnabled = false;
        uint64_t arenaCubeBytes = 0;
        uint64_t arenaVoxelBytes = 0;
        uint64_t arenaPongBytes = 0;
        uint64_t cpuGiBytes = 0;

        // 0.25 s samples: 40 s of history.
        static constexpr int kHistoryCount = 160;
        std::array<float, kHistoryCount> bakeMsHistory{};
        std::array<float, kHistoryCount> pendingHistory{};
        std::array<float, kHistoryCount> unpublishedHistory{};
        int historyCursor = 0;
        int historyFilled = 0;

        bool Baking() const { return queue.pendingBricks > 0u; }
        bool Voxelizing() const
        {
            return voxelProgress.stage == Assets::CPU::EProbeBakeStage::VoxelData ||
                   voxelProgress.stage == Assets::CPU::EProbeBakeStage::DistanceField;
        }
    };

    FDevPerfPanel::FDevPerfPanel()
        : ambient_(std::make_unique<FAmbientPanelState>())
    {
    }

    FDevPerfPanel::~FDevPerfPanel() = default;

    void FDevPerfPanel::SetExpanded(bool expanded)
    {
        if (expanded_ == expanded)
        {
            return;
        }
        expanded_ = expanded;
        if (expanded_)
        {
            // Force immediate full memory + VMA breakdown refresh on open.
            lastFullMemSampleTime_ = -10.0;
            lastAmbientSampleTime_ = -10.0;
            lastAmbientDetailTime_ = -10.0;
        }
    }

    void FDevPerfPanel::PinBaseline()
    {
        baseline_.active = true;
        baseline_.processPrivateBytes = snapshot_.processPrivateBytes;
        baseline_.processWorkingSetBytes = snapshot_.processWorkingSetBytes;
        baseline_.vramUsageBytes = snapshot_.vramUsageBytes;
        for (size_t i = 0; i < snapshot_.ramCategories.size(); ++i)
        {
            baseline_.categoryBytes[i] = snapshot_.ramCategories[i].bytes;
        }
    }

    void FDevPerfPanel::ClearBaseline()
    {
        baseline_ = {};
    }

    void FDevPerfPanel::SampleFrame(NextEngine& engine)
    {
        const NextEngine::FFrameTimingBreakdown timing = engine.GetFrameTimingBreakdown();
        const Vulkan::FGpuFrameTiming gpuTiming = engine.GetRenderer().GetGpuFrameTiming();

        const double dt = std::clamp(engine.GetDeltaSeconds(), 0.001, 0.25);
        const float alpha = static_cast<float>(1.0 - std::exp(-dt / 0.25));
        const auto blend = [alpha](float& dst, float src)
        {
            dst = (dst <= 0.0f) ? src : dst + (src - dst) * alpha;
        };

        const float rawFrameMs = timing.frameMs > 0.0f ? timing.frameMs : static_cast<float>(dt * 1000.0);
        const float instantFps = rawFrameMs > 0.01f ? (1000.0f / rawFrameMs) : engine.GetFrameRate();
        blend(snapshot_.fps, instantFps);
        blend(snapshot_.frameMs, rawFrameMs);
        blend(snapshot_.cpuTotalMs, timing.cpuTotalMs);
        blend(snapshot_.cpuGameMs, timing.gameTickMs);
        blend(snapshot_.cpuSceneMs, timing.sceneTickMs);
        blend(snapshot_.cpuPhysicsMs, timing.physicsMs);
        blend(snapshot_.cpuUiMs, timing.uiBuildMs);
        const float renderWithoutUi = std::max(0.0f, timing.drawFrameMs - timing.uiBuildMs);
        blend(snapshot_.cpuRenderMs, renderWithoutUi);

        snapshot_.gpuValid = gpuTiming.valid;
        const float gpuMs = gpuTiming.valid ? static_cast<float>(gpuTiming.milliseconds) : 0.0f;
        if (gpuTiming.valid)
        {
            blend(snapshot_.gpuMs, gpuMs);
        }

        cpuHistory_[timingHistoryCursor_] = timing.cpuTotalMs;
        gpuHistory_[timingHistoryCursor_] = gpuMs;
        timingHistoryCursor_ = (timingHistoryCursor_ + 1) % kTimingHistoryCount;
        timingHistoryFilled_ = std::min(timingHistoryFilled_ + 1, kTimingHistoryCount);

        float cpuPeak = 0.0f;
        float gpuPeak = 0.0f;
        for (int i = 0; i < timingHistoryFilled_; ++i)
        {
            cpuPeak = std::max(cpuPeak, cpuHistory_[i]);
            gpuPeak = std::max(gpuPeak, gpuHistory_[i]);
        }
        snapshot_.cpuPeakMs = cpuPeak;
        snapshot_.gpuPeakMs = gpuPeak;
    }

    void FDevPerfPanel::SampleMemory(NextEngine& engine, const FGameMemorySummary& gameStats, bool fullDetail)
    {
        const NextRenderer::FProcessMemoryStats procMem = NextRenderer::QueryProcessMemoryStats();
        snapshot_.processMemoryValid = procMem.valid;
        snapshot_.processWorkingSetBytes = procMem.workingSetBytes;
        snapshot_.processPeakWorkingSetBytes = procMem.peakWorkingSetBytes;
        snapshot_.processPrivateBytes = procMem.privateBytes;

        const Vulkan::Device& device = engine.GetRenderer().Device();
        const Vulkan::MemoryStatsSnapshot vramStats = device.CaptureMemoryStats();
        snapshot_.vramUsageBytes = vramStats.deviceLocalUsageBytes;
        snapshot_.vramBudgetBytes = vramStats.deviceLocalBudgetBytes;
        snapshot_.vramManagedAllocBytes = vramStats.deviceLocalAllocationBytes;
        snapshot_.vramManagedBlockBytes = vramStats.deviceLocalBlockBytes;

        uint64_t sharedUsage = 0;
        uint64_t sharedBlocks = 0;
        for (const Vulkan::MemoryHeapStats& heap : vramStats.heaps)
        {
            if (!heap.deviceLocal)
            {
                sharedUsage += heap.usageBytes;
                sharedBlocks += heap.blockBytes;
            }
        }
        snapshot_.vulkanSharedUsageBytes = sharedUsage;
        snapshot_.vulkanSharedBlockBytes = sharedBlocks;

        // Record RAM history at every memory sample (every ~0.5s) so gradual leaks show up even if collapsed.
        if (procMem.valid)
        {
            constexpr float kInvMb = 1.0f / (1024.0f * 1024.0f);
            ramPrivateMbHistory_[ramHistoryCursor_] = static_cast<float>(procMem.privateBytes) * kInvMb;
            ramWsMbHistory_[ramHistoryCursor_] = static_cast<float>(procMem.workingSetBytes) * kInvMb;
            ramHistoryCursor_ = (ramHistoryCursor_ + 1) % kRamHistoryCount;
            ramHistoryFilled_ = std::min(ramHistoryFilled_ + 1, kRamHistoryCount);
        }

        if (!fullDetail)
        {
            return;
        }

        // Scene & render workload
        Assets::Scene& scene = engine.GetScene();
        const auto& gpuDriven = scene.GetSmoothedGpuDrivenStat();
        snapshot_.totalDraws = gpuDriven.ProcessedCount;
        snapshot_.visibleDraws = gpuDriven.ProcessedCount > gpuDriven.CulledCount
            ? gpuDriven.ProcessedCount - gpuDriven.CulledCount
            : 0u;
        snapshot_.totalTris = gpuDriven.TriangleCount;
        snapshot_.visibleTris = gpuDriven.TriangleCount > gpuDriven.CulledTriangleCount
            ? gpuDriven.TriangleCount - gpuDriven.CulledTriangleCount
            : 0u;
        snapshot_.nodeCount = static_cast<uint32_t>(scene.Nodes().size());
        snapshot_.instanceCount = static_cast<uint32_t>(scene.GetNodeProxies().size());
        snapshot_.rendererName = Vulkan::GetRendererName(engine.GetRenderer().CurrentLogicRendererType());
        snapshot_.upscalerName = UpscalerShortName(engine.GetRenderer().ActiveUpscalerType());
        const VkExtent2D renderExtent = engine.GetRenderer().SwapChain().RenderExtent();
        const VkExtent2D outputExtent = engine.GetRenderer().SwapChain().OutputExtent();
        snapshot_.renderWidth = renderExtent.width;
        snapshot_.renderHeight = renderExtent.height;
        snapshot_.outputWidth = outputExtent.width;
        snapshot_.outputHeight = outputExtent.height;
        snapshot_.modeName = gameStats.modeName;
        snapshot_.takeId = gameStats.takeId;

        // Subsystem CPU memory breakdown
        const Assets::FSceneCpuMemoryStats sceneMem = scene.GetCpuMemoryStats();
        const Assets::CPU::FCPUMemoryStats bvhGiMem = scene.GetCPUAccelerationStructure().GetMemoryStats();

        Assets::FTexturePoolCpuMemoryStats texMem{};
        if (const Assets::GlobalTexturePool* pool = Assets::GlobalTexturePool::GetInstance())
        {
            texMem = pool->GetCpuMemoryStats();
            snapshot_.textureCount = pool->TotalTextures();
        }

        uint64_t physicsBytes = 0;
        FNextPhysicsBodyStats physStats{};
        if (const NextPhysics* physics = engine.GetPhysicsEngine())
        {
            physicsBytes = physics->GetAllocatedMemoryBytes();
            physStats = physics->GetBodyStats();
            snapshot_.physicsBodies = static_cast<uint32_t>(physStats.total);
        }

        uint64_t audioBytes = 0;
        uint32_t audioCount = 0;
        if (const NextAudio* audio = engine.GetAudio())
        {
            audioBytes = audio->GetCachedAudioMemoryBytes();
            audioCount = audio->GetLoadedSoundCount();
        }

        auto setCategory = [&](ERamCategory cat, const char* name, uint64_t bytes, std::string detail)
        {
            auto& entry = snapshot_.ramCategories[static_cast<size_t>(cat)];
            entry.id = cat;
            entry.name = name;
            entry.bytes = bytes;
            entry.detail = std::move(detail);
        };

        setCategory(ERamCategory::CpuBvh, "CPU BVH 加速结构", bvhGiMem.TotalBvhBytes(),
                    fmt::format("BLAS {} (点{} 树{}) · TLAS {} ({}实例)",
                                bvhGiMem.blasCount,
                                FormatCompactBytes(bvhGiMem.blasTrianglesBytes + bvhGiMem.blasExtInfoBytes),
                                FormatCompactBytes(bvhGiMem.blasNodesBytes),
                                FormatCompactBytes(bvhGiMem.tlasBytes),
                                bvhGiMem.tlasInstanceCount));

        setCategory(ERamCategory::CpuGiVoxel, "CPU GI 体素与探针", bvhGiMem.TotalGiBytes(),
                    fmt::format("{}级联 体素{} · Brick缓存 {} ({}块)",
                                bvhGiMem.cascadeCount,
                                FormatCompactBytes(bvhGiMem.voxelBytes + bvhGiMem.distanceSeedBytes),
                                FormatCompactBytes(bvhGiMem.brickCacheBytes),
                                bvhGiMem.cachedBrickCount));

        setCategory(ERamCategory::PhysicsJolt, "物理引擎 (Jolt)", physicsBytes,
                    fmt::format("Bodies {} (动{} / 静{}) · Shape {}",
                                physStats.total, physStats.dynamic, physStats.staticBodies,
                                sceneMem.cachedMeshShapeCount));

        setCategory(ERamCategory::TerrainGrid, "地形高度场网格", sceneMem.terrainGridBytes,
                    fmt::format("{} 块地形 (顶点/水深/生物群系)", sceneMem.terrainCount));

        setCategory(ERamCategory::SceneModelCpu, "场景 CPU 网格数据", sceneMem.modelCpuGeometryBytes,
                    fmt::format("{} / {} 模型保留 CPU 顶点索引",
                                sceneMem.retainedCpuModelCount, scene.Models().size()));

        setCategory(ERamCategory::SceneGraphProxies, "场景图与渲染代理",
                    sceneMem.sceneGraphBytes + sceneMem.nodeProxyBytes + sceneMem.groundMarkBytes,
                    fmt::format("{}节点 · 代理{} · 车辙{} ({}页)",
                                snapshot_.nodeCount,
                                FormatCompactBytes(sceneMem.nodeProxyBytes),
                                FormatCompactBytes(sceneMem.groundMarkBytes),
                                sceneMem.groundMarkTileCount));

        setCategory(ERamCategory::TextureCpuCache, "纹理 CPU 源缓存",
                    texMem.cpuSourceBytes + texMem.poolMetadataBytes,
                    fmt::format("{} 源缓存 / {} 已加载纹理",
                                texMem.cpuSourceCount, texMem.loadedTextureCount));

        setCategory(ERamCategory::AudioCache, "音频内存缓存", audioBytes,
                    fmt::format("{} 已加载音效/音乐", audioCount));

        // Use VMA non-device-local committed blocks (what sits in system RAM via Vulkan host-visible heaps)
        const uint64_t vkHostBytes = std::max(sharedBlocks, sharedUsage);
        setCategory(ERamCategory::VulkanHostShared, "Vulkan 主机/共享堆", vkHostBytes,
                    fmt::format("已用 {} / VMA块 {}", FormatCompactBytes(sharedUsage), FormatCompactBytes(sharedBlocks)));

        setCategory(ERamCategory::GameState, "NextWandering 游戏层", gameStats.estimatedBytes,
                    fmt::format("车辙笔划 {} · 脊线 {} · 语音项 {}",
                                gameStats.wheelTrackStrokes, gameStats.wheelTrackRidges, gameStats.voiceEntryCount));

        uint64_t tracked = 0;
        for (size_t i = 0; i < static_cast<size_t>(ERamCategory::Unaccounted); ++i)
        {
            tracked += snapshot_.ramCategories[i].bytes;
        }
        snapshot_.trackedRamBytes = tracked;

        const uint64_t processRef = usePrivateAsRamBase_
            ? (procMem.privateBytes > 0 ? procMem.privateBytes : procMem.workingSetBytes)
            : (procMem.workingSetBytes > 0 ? procMem.workingSetBytes : procMem.privateBytes);
        const uint64_t unaccounted = processRef > tracked ? (processRef - tracked) : 0;
        setCategory(ERamCategory::Unaccounted, "未归类 (驱动/运行库)", unaccounted,
                    "GPU驱动 / ImGui / SCAD临时 / 堆碎片");

        // Parse VMA JSON breakdown (throttled every 0.5s, only while expanded)
        snapshot_.vramCategories.clear();
        snapshot_.vramTopAllocs.clear();
        const std::string statsJsonText = device.BuildMemoryStatsJson();
        if (!statsJsonText.empty())
        {
            const nlohmann::json root = nlohmann::json::parse(statsJsonText, nullptr, false);
            if (!root.is_discarded() && root.is_object())
            {
                VkPhysicalDeviceMemoryProperties memProps{};
                vkGetPhysicalDeviceMemoryProperties(device.PhysicalDevice(), &memProps);

                std::array<uint64_t, static_cast<size_t>(EVramBucket::Count)> bucketBytes{};
                std::array<uint32_t, static_cast<size_t>(EVramBucket::Count)> bucketCounts{};
                std::vector<FVramTopAlloc> allAllocs;

                auto recordAlloc = [&](const nlohmann::json& allocJson, uint32_t heapIndex)
                {
                    if (!allocJson.is_object())
                    {
                        return;
                    }
                    const std::string type = allocJson.contains("Type") && allocJson["Type"].is_string()
                        ? allocJson["Type"].get<std::string>()
                        : std::string{};
                    if (type == "FREE")
                    {
                        return;
                    }
                    const uint64_t size = allocJson.contains("Size") && allocJson["Size"].is_number_unsigned()
                        ? allocJson["Size"].get<uint64_t>()
                        : 0u;
                    if (size == 0)
                    {
                        return;
                    }
                    const std::string name = allocJson.contains("Name") && allocJson["Name"].is_string()
                        ? allocJson["Name"].get<std::string>()
                        : std::string{};
                    const EVramBucket bucket = ClassifyVramAllocation(name, type);
                    bucketBytes[static_cast<size_t>(bucket)] += size;
                    ++bucketCounts[static_cast<size_t>(bucket)];
                    allAllocs.push_back({name.empty() ? "(unnamed)" : name, type.empty() ? "UNKNOWN" : type, size, heapIndex});
                };

                auto visitPoolObject = [&](const nlohmann::json& poolObj, uint32_t heapIndex)
                {
                    if (!poolObj.is_object())
                    {
                        return;
                    }
                    if (poolObj.contains("Blocks") && poolObj["Blocks"].is_object())
                    {
                        for (const auto& [k, blockJson] : poolObj["Blocks"].items())
                        {
                            (void)k;
                            if (blockJson.is_object() && blockJson.contains("Suballocations") &&
                                blockJson["Suballocations"].is_array())
                            {
                                for (const auto& alloc : blockJson["Suballocations"])
                                {
                                    recordAlloc(alloc, heapIndex);
                                }
                            }
                        }
                    }
                    if (poolObj.contains("DedicatedAllocations") && poolObj["DedicatedAllocations"].is_array())
                    {
                        for (const auto& alloc : poolObj["DedicatedAllocations"])
                        {
                            recordAlloc(alloc, heapIndex);
                        }
                    }
                };

                auto heapForTypeKey = [&](const std::string& typeKey, bool& outDeviceLocal) -> uint32_t
                {
                    outDeviceLocal = true;
                    if (typeKey.rfind("Type ", 0) != 0)
                    {
                        return 0;
                    }
                    const uint32_t typeIdx = static_cast<uint32_t>(std::atoi(typeKey.c_str() + 5));
                    if (typeIdx < memProps.memoryTypeCount)
                    {
                        const uint32_t heapIdx = memProps.memoryTypes[typeIdx].heapIndex;
                        if (heapIdx < memProps.memoryHeapCount)
                        {
                            outDeviceLocal = (memProps.memoryHeaps[heapIdx].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0;
                        }
                        return heapIdx;
                    }
                    return 0;
                };

                if (root.contains("DefaultPools") && root["DefaultPools"].is_object())
                {
                    for (const auto& [typeKey, typeObj] : root["DefaultPools"].items())
                    {
                        bool deviceLocal = true;
                        const uint32_t heapIdx = heapForTypeKey(typeKey, deviceLocal);
                        if (deviceLocal)
                        {
                            visitPoolObject(typeObj, heapIdx);
                        }
                    }
                }
                if (root.contains("CustomPools") && root["CustomPools"].is_object())
                {
                    for (const auto& [typeKey, poolArray] : root["CustomPools"].items())
                    {
                        bool deviceLocal = true;
                        const uint32_t heapIdx = heapForTypeKey(typeKey, deviceLocal);
                        if (deviceLocal && poolArray.is_array())
                        {
                            for (const auto& poolObj : poolArray)
                            {
                                visitPoolObject(poolObj, heapIdx);
                            }
                        }
                    }
                }

                static constexpr std::array<const char*, static_cast<size_t>(EVramBucket::Count)> kBucketNames{{
                    "贴图与渲染目标 (Images / RT)",
                    "几何与场景缓冲 (Geometry / Scene)",
                    "光追加速结构 (BLAS / TLAS)",
                    "环境 GI 缓冲 (Ambient Arena)",
                    "其他 / 未命名缓冲 (Other)",
                }};

                for (size_t i = 0; i < static_cast<size_t>(EVramBucket::Count); ++i)
                {
                    snapshot_.vramCategories.push_back({kBucketNames[i], bucketBytes[i], bucketCounts[i]});
                }
                std::sort(snapshot_.vramCategories.begin(), snapshot_.vramCategories.end(),
                          [](const FVramCategoryEntry& a, const FVramCategoryEntry& b) { return a.bytes > b.bytes; });

                std::sort(allAllocs.begin(), allAllocs.end(),
                          [](const FVramTopAlloc& a, const FVramTopAlloc& b) { return a.bytes > b.bytes; });
                if (allAllocs.size() > 8)
                {
                    allAllocs.resize(8);
                }
                snapshot_.vramTopAllocs = std::move(allAllocs);
            }
        }
    }

    void FDevPerfPanel::SampleAmbient(NextEngine& engine, bool fullDetail)
    {
        FAmbientPanelState& s = *ambient_;
        Vulkan::VulkanBaseRenderer& renderer = engine.GetRenderer();
        Assets::Scene& scene = engine.GetScene();
        const Assets::CPU::FCPUAccelerationStructure& acceleration = scene.GetCPUAccelerationStructure();

        s.rendererName = Vulkan::GetRendererName(renderer.CurrentLogicRendererType());
        s.gpu = renderer.GetAmbientBakeGpuStats();
        s.enabled = s.gpu.enabled;
        s.voxelProgress = acceleration.GetProbeBakeProgress();
        s.queue = acceleration.GetAmbientBakeQueueStats();
        s.hasGrid = acceleration.TryGetAmbientGridConfig(s.grid);

        // The timestamp keeps the last measured bake once the queue empties; an idle bake costs 0.
        const bool bakeRunning = s.enabled && (s.queue.pendingBricks > 0u || s.gpu.batchActive);
        s.bakeMsHistory[s.historyCursor] = bakeRunning ? static_cast<float>(s.gpu.lastBakeMilliseconds) : 0.0f;
        s.pendingHistory[s.historyCursor] = static_cast<float>(s.queue.pendingBricks);
        s.unpublishedHistory[s.historyCursor] = static_cast<float>(s.queue.unpublishedBricks);
        s.historyCursor = (s.historyCursor + 1) % FAmbientPanelState::kHistoryCount;
        s.historyFilled = std::min(s.historyFilled + 1, FAmbientPanelState::kHistoryCount);

        if (!fullDetail)
        {
            return;
        }

        const Runtime::Config::UserSettings& settings = engine.GetUserSettings();
        s.scroll = acceleration.GetAmbientScrollStats();
        s.pipeline = acceleration.GetAmbientPipelineStats();
        s.poolBricksPerCascade = scene.AmbientPoolBricksPerCascade();
        s.cascadeCapacity = scene.AmbientCubeCascadeCapacity();
        s.publishPasses = settings.AmbientCubePublishPasses;
        s.brickCacheBudgetMB = settings.AmbientCubeBrickCacheMB;
        s.dynamicUpdate = settings.AmbientCubeDynamicUpdate;
        s.diskCacheEnabled = settings.AmbientCubeDiskCache;
        if (s.cascadeCapacity > 0u)
        {
            // Arena layout: cube pool at 0, then dense voxels, then the one-cascade pong scratch.
            s.arenaCubeBytes = scene.AmbientVoxelsByteOffset();
            s.arenaVoxelBytes = scene.AmbientCubesPongByteOffset() - scene.AmbientVoxelsByteOffset();
            s.arenaPongBytes = scene.AmbientBrickTableByteOffset() - scene.AmbientCubesPongByteOffset();
        }
        else
        {
            s.arenaCubeBytes = s.arenaVoxelBytes = s.arenaPongBytes = 0;
        }
        s.cpuGiBytes = snapshot_.ramCategories[static_cast<size_t>(ERamCategory::CpuGiVoxel)].bytes;
    }

    std::string FDevPerfPanel::BuildAmbientReport() const
    {
        const FAmbientPanelState& s = *ambient_;
        std::string out = "\n## Ambient GI (AmbientCube / Voxel)\n";
        if (!s.enabled)
        {
            out += fmt::format("Renderer {} does not bake ambient cubes\n", s.rendererName);
            return out;
        }
        const auto& p = s.pipeline;
        const auto& fb = p.fullBake;
        out += fmt::format("Queue: allocated {} | pending {} | unpublished {} | passes {}/{} ({})\n",
                           s.queue.allocatedBricks, s.queue.pendingBricks, s.queue.unpublishedBricks,
                           s.queue.completedPasses, s.queue.totalPasses,
                           FormatPct(s.queue.completedPasses, s.queue.totalPasses));
        out += fmt::format("Full bake #{}: voxels {} | all published {} | converged {} | {} bricks | {} batches | "
                           "disk cache {} ({:016x}, restore {}){}\n",
                           p.churn.fullBakes, FormatMs(fb.voxelMilliseconds), FormatMs(fb.publishMilliseconds),
                           FormatMs(fb.convergeMilliseconds), fb.allocatedBricks, fb.bakeBatches,
                           Assets::CPU::ToString(fb.diskCache), fb.diskCacheKey, FormatMs(fb.diskRestoreMilliseconds),
                           fb.active ? " [in progress]" : "");
        out += fmt::format("GPU bake ({}): {:.2f} ms last | {} groups/frame (target {} fps) | {:.2f} us/group | "
                           "non-bake {:.2f} ms | pong full {} / partial {} (last {})\n",
                           s.gpu.hardware ? "hw" : "sw", s.gpu.lastBakeMilliseconds, s.gpu.groupsPerFrame,
                           s.gpu.targetFps, s.gpu.millisecondsPerGroup * 1000.0, s.gpu.nonBakeMilliseconds,
                           s.gpu.fullPongCopies, s.gpu.partialPongCopies, FormatBytes(s.gpu.lastPongCopyBytes));
        const auto& job = p.lastJob;
        out += fmt::format("Last voxel job ({}): {} bricks, {} tasks | voxelize {} | distance field {} | commit {} | "
                           "total {}\n",
                           Assets::CPU::ToString(job.kind), job.bricks, job.tasks, FormatMs(job.voxelizeMilliseconds),
                           FormatMs(job.distanceFieldMilliseconds), FormatMs(job.commitMilliseconds),
                           FormatMs(job.totalMilliseconds));
        const auto& c = p.churn;
        out += fmt::format("Scroll: {} jobs | last entered {} / captured {} / restored {} / cached-no-slot {} | "
                           "publish {}{} | converge {}{}\n",
                           s.scroll.scrollCount, c.lastScrollEnteredBricks, c.lastScrollCapturedBricks,
                           s.scroll.lastScrollRestoredBricks, c.lastScrollCachedWithoutSlot,
                           FormatMs(c.lastScrollPublishMilliseconds), c.scrollPublishPending ? " (pending)" : "",
                           FormatMs(c.lastScrollConvergeMilliseconds), c.scrollConvergePending ? " (pending)" : "");
        out += fmt::format("Brick cache: {} bricks ({} / budget {} MB) | hits {} | stores {} | evictions {}\n",
                           s.scroll.brickCache.entries, FormatBytes(s.scroll.brickCache.bytes), s.brickCacheBudgetMB,
                           s.scroll.brickCache.hits, s.scroll.brickCache.stores, s.scroll.brickCache.evictions);
        out += fmt::format("Churn: pool resets {} (GPU clears {}) | slots cleared {} (last {}) | requeued {} | "
                           "dirty boxes {} | revoxels {} | table gen {} | publish rev {}\n",
                           c.poolResets, s.gpu.poolClears, c.slotsCleared, c.lastCommitSlotsCleared,
                           c.requeuedBricks, c.dirtyBoxes, s.scroll.dirtyRevoxelCount, c.brickTableRebuilds,
                           c.publishRevision);
        out += fmt::format("Arena: cubes {} | voxels {} | pong {} | pool {}/{} bricks per cascade\n",
                           FormatBytes(s.arenaCubeBytes), FormatBytes(s.arenaVoxelBytes), FormatBytes(s.arenaPongBytes),
                           s.poolBricksPerCascade, static_cast<uint32_t>(Assets::GPU_SCENE_AMBIENT_BRICKS_PER_CASCADE));
        for (size_t i = 0; i < p.cascades.size(); ++i)
        {
            const auto& cs = p.cascades[i];
            out += fmt::format("- C{} {:.3f} m (shell {}): wanted {} | allocated {} | overflow {} | unpublished {} | "
                               "pending {} | {} | origin ({:.0f}, {:.0f}, {:.0f})\n",
                               i, cs.unit, cs.shellCells, cs.candidateBricks, cs.allocatedBricks, cs.overflowBricks,
                               cs.unpublishedBricks, cs.pendingBricks, FormatPct(cs.completedPasses, cs.totalPasses),
                               cs.origin.x, cs.origin.y, cs.origin.z);
        }
        return out;
    }

    std::string FDevPerfPanel::BuildClipboardReport() const
    {
        const FPerfSnapshot& s = snapshot_;
        std::string out;
        out += fmt::format("# NextWandering Dev Telemetry ({} / {} / {})\n",
                           s.takeId.empty() ? "menu" : s.takeId,
                           s.modeName.empty() ? "-" : s.modeName,
                           s.rendererName);
        out += fmt::format("FPS: {:.1f} | Frame: {:.2f} ms | CPU: {:.2f} ms (Peak {:.2f}) | GPU: {:.2f} ms (Peak {:.2f})\n",
                           s.fps, s.frameMs, s.cpuTotalMs, s.cpuPeakMs, s.gpuMs, s.gpuPeakMs);
        out += fmt::format("CPU Breakdown: Game {:.2f}ms | Scene {:.2f}ms | Physics {:.2f}ms | UI {:.2f}ms | Render {:.2f}ms\n",
                           s.cpuGameMs, s.cpuSceneMs, s.cpuPhysicsMs, s.cpuUiMs, s.cpuRenderMs);
        out += fmt::format("Resolution: {}x{} -> {}x{} ({}) | Draws: {}/{} | Tris: {}/{} | Nodes: {} | Inst: {} | Bodies: {}\n\n",
                           s.renderWidth, s.renderHeight, s.outputWidth, s.outputHeight, s.upscalerName,
                           s.visibleDraws, s.totalDraws, s.visibleTris, s.totalTris,
                           s.nodeCount, s.instanceCount, s.physicsBodies);

        out += fmt::format("## RAM (Private: {} | WorkingSet: {} | PeakWS: {} | Tracked: {})\n",
                           FormatBytes(s.processPrivateBytes), FormatBytes(s.processWorkingSetBytes),
                           FormatBytes(s.processPeakWorkingSetBytes), FormatBytes(s.trackedRamBytes));
        std::array<size_t, static_cast<size_t>(ERamCategory::Count)> order{};
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b)
        {
            return s.ramCategories[a].bytes > s.ramCategories[b].bytes;
        });
        for (size_t idx : order)
        {
            const auto& cat = s.ramCategories[idx];
            std::string deltaStr;
            if (baseline_.active)
            {
                const int64_t diff = static_cast<int64_t>(cat.bytes) - static_cast<int64_t>(baseline_.categoryBytes[idx]);
                deltaStr = fmt::format(" [Δ {}]", FormatSignedBytes(diff));
            }
            out += fmt::format("- {}: {}{} ({})\n", cat.name, FormatBytes(cat.bytes), deltaStr, cat.detail);
        }

        out += fmt::format("\n## VRAM (Used: {} / Budget: {} | VMA Alloc: {} / Blocks: {})\n",
                           FormatBytes(s.vramUsageBytes), FormatBytes(s.vramBudgetBytes),
                           FormatBytes(s.vramManagedAllocBytes), FormatBytes(s.vramManagedBlockBytes));
        for (const auto& vc : s.vramCategories)
        {
            out += fmt::format("- {}: {} ({} allocs)\n", vc.name, FormatBytes(vc.bytes), vc.count);
        }
        out += BuildAmbientReport();
        return out;
    }

    void FDevPerfPanel::Draw(NextEngine& engine, const FGameMemorySummary& gameStats)
    {
        barHovered_ = false;
        if (!visible_)
        {
            return;
        }

        const double now = ImGui::GetTime();
        if (!paused_)
        {
            SampleFrame(engine);
            if (expanded_)
            {
                if (now - lastFullMemSampleTime_ >= 0.5)
                {
                    SampleMemory(engine, gameStats, true);
                    lastFullMemSampleTime_ = now;
                    lastQuickMemSampleTime_ = now;
                }
            }
            else if (now - lastQuickMemSampleTime_ >= 0.35)
            {
                SampleMemory(engine, gameStats, false);
                lastQuickMemSampleTime_ = now;
            }
            // Ambient history keeps a fixed cadence so the curves read in seconds; the per-cascade walk
            // and the pipeline counters only matter while the drawer shows them.
            if (now - lastAmbientSampleTime_ >= 0.25)
            {
                const bool detail = expanded_ && now - lastAmbientDetailTime_ >= 0.5;
                SampleAmbient(engine, detail);
                lastAmbientSampleTime_ = now;
                if (detail)
                {
                    lastAmbientDetailTime_ = now;
                }
            }
        }

        DrawTopBar(snapshot_);
        if (expanded_)
        {
            DrawExpandedDrawer(snapshot_);
        }
    }

    void FDevPerfPanel::DrawTopBar(const FPerfSnapshot& snap)
    {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        if (vp == nullptr || vp->Size.x < 320.0f || vp->Size.y < 200.0f)
        {
            return;
        }

        const float fontScale = 0.84f;
        const float barHeight = 26.0f;
        const float marginRight = 12.0f;
        const float marginTop = 4.0f;

        const std::string fpsStr = fmt::format("{:.0f} FPS", snap.fps);
        const std::string cpuStr = fmt::format("CPU {:.1f}ms", snap.cpuTotalMs);
        const std::string gpuStr = snap.gpuValid ? fmt::format("GPU {:.1f}ms", snap.gpuMs) : "GPU --";
        const std::string vramStr = fmt::format("VRAM {}/{}",
                                                FormatCompactBytes(snap.vramUsageBytes),
                                                FormatCompactBytes(snap.vramBudgetBytes));
        const uint64_t displayRam = snap.processWorkingSetBytes > 0 ? snap.processWorkingSetBytes : snap.processPrivateBytes;
        std::string ramStr = fmt::format("RAM {} (提交{})",
                                         FormatCompactBytes(displayRam),
                                         FormatCompactBytes(snap.processPrivateBytes));
        std::string deltaStr;
        int64_t ramDelta = 0;
        if (baseline_.active)
        {
            const uint64_t baseRam = usePrivateAsRamBase_ ? baseline_.processPrivateBytes : baseline_.processWorkingSetBytes;
            const uint64_t currRam = usePrivateAsRamBase_ ? snap.processPrivateBytes : snap.processWorkingSetBytes;
            ramDelta = static_cast<int64_t>(currRam) - static_cast<int64_t>(baseRam);
            deltaStr = fmt::format(" {}", FormatSignedBytes(ramDelta));
        }

        // Ambient GI bake state, only for renderers that bake ambient cubes.
        const FAmbientPanelState& amb = *ambient_;
        std::string giStr;
        ImU32 giCol = Ui::Col::Secondary;
        if (amb.enabled)
        {
            if (amb.Voxelizing())
            {
                giStr = amb.voxelProgress.totalVoxelGroups > 0
                    ? fmt::format("GI 体素 {}/{}", amb.voxelProgress.completedVoxelGroups, amb.voxelProgress.totalVoxelGroups)
                    : std::string("GI 体素");
                giCol = Ui::Col::Nav;
            }
            else if (amb.Baking())
            {
                giStr = fmt::format("GI {}{}", FormatPct(amb.queue.completedPasses, amb.queue.totalPasses),
                                    amb.queue.unpublishedBricks > 0 ? fmt::format(" 未发布{}", amb.queue.unpublishedBricks)
                                                                    : std::string());
                giCol = amb.queue.unpublishedBricks > 0 ? Ui::Col::Amber : Ui::Col::Text;
            }
            else
            {
                giStr = "GI " ICON_FA_CHECK;
                giCol = Ui::Col::Ok;
            }
        }

        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize() * fontScale;
        const auto measure = [&](const std::string& s) -> float
        {
            return font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, s.c_str()).x;
        };

        const std::string devTag = expanded_ ? ICON_FA_CARET_DOWN " DEV" : ICON_FA_CARET_RIGHT " DEV";
        const float sepW = 16.0f;
        const float padX = 11.0f;
        float barWidth = padX * 2.0f + measure(devTag) + sepW + measure(fpsStr) + sepW + measure(cpuStr) + 10.0f +
                         measure(gpuStr) + sepW + measure(vramStr) + sepW + measure(ramStr);
        if (!deltaStr.empty())
        {
            barWidth += measure(deltaStr) + 4.0f;
        }
        if (!giStr.empty())
        {
            barWidth += sepW + measure(giStr);
        }
        barWidth = std::min(barWidth, vp->Size.x - 24.0f);

        const ImVec2 barPos(vp->Pos.x + vp->Size.x - marginRight - barWidth, vp->Pos.y + marginTop);
        topBarBottomY_ = barPos.y + barHeight;

        ImGui::SetNextWindowPos(barPos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(barWidth, barHeight), ImGuiCond_Always);
        ImGui::SetNextWindowViewport(vp->ID);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

        const ImGuiWindowFlags barFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoScrollbar;

        if (ImGui::Begin("##NextWanderingDevTopBar", nullptr, barFlags))
        {
            const ImVec2 p0 = ImGui::GetWindowPos();
            const ImVec2 p1(p0.x + barWidth, p0.y + barHeight);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            ImGui::InvisibleButton("##DevBarToggleBtn", ImVec2(barWidth, barHeight));
            const bool hovered = ImGui::IsItemHovered();
            barHovered_ = hovered;
            if (hovered)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
            {
                ToggleExpanded();
            }

            const ImU32 bgCol = expanded_ ? IM_COL32(22, 30, 40, 242)
                                          : (hovered ? IM_COL32(24, 33, 44, 236) : IM_COL32(13, 17, 23, 224));
            const ImU32 borderCol = expanded_ ? WithAlpha(Ui::Col::Amber, 0.85f)
                                              : (hovered ? WithAlpha(Ui::Col::Nav, 0.70f) : Ui::Col::Hairline);
            dl->AddRectFilled(p0, p1, bgCol, 5.0f);
            dl->AddRect(p0, p1, borderCol, 5.0f, 0, 1.0f);
            dl->AddRectFilled(p0, ImVec2(p0.x + 3.0f, p1.y),
                              expanded_ ? Ui::Col::Amber : Ui::Col::Nav, 5.0f, ImDrawFlags_RoundCornersLeft);

            const float textY = p0.y + (barHeight - fontSize) * 0.5f;
            float x = p0.x + padX;

            const auto drawSeg = [&](const std::string& text, ImU32 col)
            {
                dl->AddText(font, fontSize, ImVec2(x, textY), col, text.c_str());
                x += measure(text);
            };
            const auto drawSep = [&]()
            {
                const float sx = x + sepW * 0.5f;
                dl->AddLine(ImVec2(sx, p0.y + 6.0f), ImVec2(sx, p1.y - 6.0f), IM_COL32(255, 255, 255, 34), 1.0f);
                x += sepW;
            };

            const ImU32 fpsCol = snap.fps >= 50.0f ? Ui::Col::Ok : (snap.fps >= 28.0f ? Ui::Col::Amber : Ui::Col::Danger);
            const ImU32 cpuCol = snap.cpuTotalMs <= 12.0f ? Ui::Col::Nav : (snap.cpuTotalMs <= 20.0f ? Ui::Col::Amber : Ui::Col::Danger);
            const ImU32 gpuCol = !snap.gpuValid ? Ui::Col::TextDim
                                                : (snap.gpuMs <= 14.0f ? Ui::Col::Text : (snap.gpuMs <= 25.0f ? Ui::Col::Amber : Ui::Col::Danger));
            const float vramFrac = snap.vramBudgetBytes > 0
                ? static_cast<float>(static_cast<double>(snap.vramUsageBytes) / static_cast<double>(snap.vramBudgetBytes))
                : 0.0f;
            const ImU32 vramCol = vramFrac >= 0.85f ? Ui::Col::Danger : (vramFrac >= 0.70f ? Ui::Col::Amber : Ui::Col::Secondary);
            const ImU32 ramCol = displayRam >= (6ull * 1024ull * 1024ull * 1024ull) ? Ui::Col::Danger
                               : (displayRam >= (4ull * 1024ull * 1024ull * 1024ull) ? Ui::Col::Amber : Ui::Col::Text);

            drawSeg(devTag, expanded_ ? Ui::Col::Amber : Ui::Col::Secondary);
            drawSep();
            drawSeg(fpsStr, fpsCol);
            drawSep();
            drawSeg(cpuStr, cpuCol);
            x += 10.0f;
            drawSeg(gpuStr, gpuCol);
            drawSep();
            drawSeg(vramStr, vramCol);
            drawSep();
            drawSeg(ramStr, ramCol);
            if (!deltaStr.empty())
            {
                x += 2.0f;
                const ImU32 deltaCol = ramDelta > (8 * 1024 * 1024) ? Ui::Col::Danger
                                     : (ramDelta > 0 ? Ui::Col::Amber : Ui::Col::Ok);
                drawSeg(deltaStr, deltaCol);
            }
            if (!giStr.empty())
            {
                drawSep();
                drawSeg(giStr, giCol);
            }

            if (hovered && !expanded_)
            {
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));
                ImGui::BeginTooltip();
                ImGui::TextColored(ToImVec4(Ui::Col::Amber), "点击展开性能与内存详情 (快捷键 F5)");
                ImGui::Separator();
                ImGui::Text("私有内存 (Private): %s", FormatBytes(snap.processPrivateBytes).c_str());
                ImGui::Text("物理常驻 (WorkingSet): %s (Peak %s)",
                            FormatBytes(snap.processWorkingSetBytes).c_str(),
                            FormatBytes(snap.processPeakWorkingSetBytes).c_str());
                ImGui::Text("显存 (VRAM): %s / %s",
                            FormatBytes(snap.vramUsageBytes).c_str(),
                            FormatBytes(snap.vramBudgetBytes).c_str());
                ImGui::EndTooltip();
                ImGui::PopStyleVar();
            }
        }
        ImGui::End();

        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
    }

    void FDevPerfPanel::DrawAmbientSection()
    {
        const FAmbientPanelState& s = *ambient_;
        const auto& p = s.pipeline;
        const auto& fb = p.fullBake;
        const auto& churn = p.churn;

        std::string hint;
        if (!s.enabled)
        {
            hint = fmt::format("{} 不烘焙 Ambient Cube", s.rendererName);
        }
        else if (s.Voxelizing())
        {
            hint = fmt::format("{} · 体素化 {}/{}", JobKindLabel(p.runningJob), s.voxelProgress.completedVoxelGroups,
                               s.voxelProgress.totalVoxelGroups);
        }
        else if (s.Baking())
        {
            hint = fmt::format("烘焙中 {} · 未发布 {}", FormatPct(s.queue.completedPasses, s.queue.totalPasses),
                               s.queue.unpublishedBricks);
        }
        else if (s.voxelProgress.stage == Assets::CPU::EProbeBakeStage::CacheSave)
        {
            hint = "已收敛 · 写磁盘缓存";
        }
        else
        {
            hint = "已收敛";
        }
        DrawSectionHeader(ICON_FA_CUBES, "环境光 GI · Ambient Cube / Voxel", hint.c_str());
        if (!s.enabled)
        {
            ImGui::TextColored(ToImVec4(Ui::Col::TextDim),
                               "切到 SoftModern / 软件追踪 / 轻量路径追踪后显示烘焙与缓存指标（路径追踪用 SHARC）。");
            return;
        }

        const float availW = ImGui::GetContentRegionAvail().x;
        constexpr float cardGap = 8.0f;
        const float cardW = (availW - cardGap * 3.0f) / 4.0f;

        // Card 1: where the pipeline is.
        {
            std::string main = "已收敛";
            ImU32 col = Ui::Col::Ok;
            if (s.Voxelizing())
            {
                main = s.voxelProgress.stage == Assets::CPU::EProbeBakeStage::DistanceField ? "距离场" : "体素化";
                col = Ui::Col::Nav;
            }
            else if (s.Baking())
            {
                main = s.queue.unpublishedBricks > 0 ? "发布中" : "收敛中";
                col = s.queue.unpublishedBricks > 0 ? Ui::Col::Amber : Ui::Col::Text;
            }
            DrawMetricCard("烘焙状态", main,
                           fmt::format("遍数 {} ({}/{})", FormatPct(s.queue.completedPasses, s.queue.totalPasses),
                                       Utilities::metricFormatter(static_cast<double>(s.queue.completedPasses), ""),
                                       Utilities::metricFormatter(static_cast<double>(s.queue.totalPasses), "")),
                           cardW, col, col);
        }
        ImGui::SameLine(0.0f, cardGap);
        // Card 2: GPU cost of the bake.
        {
            const bool running = s.queue.pendingBricks > 0u || s.gpu.batchActive;
            DrawMetricCard(s.gpu.hardware ? "GPU Bake (HW)" : "GPU Bake (SW)",
                           running ? fmt::format("{:.2f} ms", s.gpu.lastBakeMilliseconds) : std::string("空闲"),
                           fmt::format("{} grp/帧 · {:.2f} us/grp", s.gpu.groupsPerFrame,
                                       s.gpu.millisecondsPerGroup * 1000.0),
                           cardW, Ui::Col::Amber, running ? Ui::Col::Amber : Ui::Col::TextDim);
        }
        ImGui::SameLine(0.0f, cardGap);
        // Card 3: the last full bake.
        {
            std::string main;
            if (fb.restoredFromDisk)
            {
                main = fmt::format("磁盘 {}", FormatMs(fb.diskRestoreMilliseconds));
            }
            else if (fb.convergeMilliseconds > 0.0)
            {
                main = FormatMs(fb.convergeMilliseconds);
            }
            else if (fb.active)
            {
                main = "进行中";
            }
            else
            {
                main = "--";
            }
            DrawMetricCard(fmt::format("整图烘焙 #{}", churn.fullBakes).c_str(), main,
                           fmt::format("体素 {} · 发布 {}", FormatMs(fb.voxelMilliseconds),
                                       FormatMs(fb.publishMilliseconds)),
                           cardW, Ui::Col::Nav, fb.restoredFromDisk ? Ui::Col::Ok : Ui::Col::Text);
        }
        ImGui::SameLine(0.0f, cardGap);
        // Card 4: allocation against the pool.
        {
            uint32_t overflow = 0;
            for (const auto& cascade : p.cascades)
            {
                overflow += cascade.overflowBricks;
            }
            const uint32_t poolTotal = s.poolBricksPerCascade * static_cast<uint32_t>(p.cascades.size());
            DrawMetricCard("Brick 分配", fmt::format("{} / {}", s.queue.allocatedBricks, poolTotal),
                           fmt::format("溢出 {} · 待烘 {}", overflow, s.queue.pendingBricks),
                           cardW, overflow > 0 ? Ui::Col::Danger : Ui::Col::Ok,
                           overflow > 0 ? Ui::Col::Amber : Ui::Col::Text);
        }

        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        if (ImGui::BeginTable("##AmbientCharts", 2, ImGuiTableFlags_SizingStretchSame))
        {
            ImGui::TableNextColumn();
            const float budgetMs = s.gpu.targetFps > 0 ? 1000.0f / static_cast<float>(s.gpu.targetFps) : 16.67f;
            DrawSparklineChart("GPU Bake 耗时 (近 40s)", s.bakeMsHistory.data(), s.historyFilled, s.historyCursor,
                               FAmbientPanelState::kHistoryCount, 40.0f, Ui::Col::Amber, budgetMs * 0.25f, "1/4 帧预算",
                               fmt::format("{:.2f} ms", s.Baking() ? s.gpu.lastBakeMilliseconds : 0.0));
            ImGui::TableNextColumn();
            // Brick counts: auto-ranged like the memory chart (reference 0), labels in bricks.
            DrawSparklineChart("待烘 / 未发布 Brick (橙=待烘, 红=未发布)", s.pendingHistory.data(), s.historyFilled,
                               s.historyCursor, FAmbientPanelState::kHistoryCount, 40.0f, Ui::Col::Nav,
                               static_cast<float>(std::max(1u, s.queue.allocatedBricks)), "已分配",
                               fmt::format("{} / {}", s.queue.pendingBricks, s.queue.unpublishedBricks),
                               s.unpublishedHistory.data(), WithAlpha(Ui::Col::Danger, 0.85f));
            ImGui::EndTable();
        }

        // Per cascade.
        if (!p.cascades.empty())
        {
            ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6.0f, 3.0f));
            if (ImGui::BeginTable("##AmbientCascades", 9,
                                  ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_BordersOuter |
                                  ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("级", ImGuiTableColumnFlags_WidthFixed, 26.0f);
                ImGui::TableSetupColumn("体素", ImGuiTableColumnFlags_WidthFixed, 56.0f);
                ImGui::TableSetupColumn("需求", ImGuiTableColumnFlags_WidthFixed, 44.0f);
                ImGui::TableSetupColumn("分配/池", ImGuiTableColumnFlags_WidthFixed, 76.0f);
                ImGui::TableSetupColumn("溢出", ImGuiTableColumnFlags_WidthFixed, 40.0f);
                ImGui::TableSetupColumn("未发布", ImGuiTableColumnFlags_WidthFixed, 48.0f);
                ImGui::TableSetupColumn("待烘", ImGuiTableColumnFlags_WidthFixed, 44.0f);
                ImGui::TableSetupColumn("收敛", ImGuiTableColumnFlags_WidthFixed, 50.0f);
                ImGui::TableSetupColumn("窗口原点", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableHeadersRow();
                for (size_t i = 0; i < p.cascades.size(); ++i)
                {
                    const auto& cs = p.cascades[i];
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("C%zu", i);
                    ImGui::TableSetColumnIndex(1);
                    DrawRightAligned(fmt::format("{:.2f} m", cs.unit), Ui::Col::Secondary);
                    ImGui::TableSetColumnIndex(2);
                    DrawRightAligned(fmt::format("{}", cs.candidateBricks));
                    ImGui::TableSetColumnIndex(3);
                    DrawRightAligned(fmt::format("{}/{}", cs.allocatedBricks, s.poolBricksPerCascade),
                                     cs.allocatedBricks >= s.poolBricksPerCascade ? Ui::Col::Amber : Ui::Col::Text);
                    ImGui::TableSetColumnIndex(4);
                    DrawRightAligned(fmt::format("{}", cs.overflowBricks),
                                     cs.overflowBricks > 0 ? Ui::Col::Danger : Ui::Col::TextDim);
                    ImGui::TableSetColumnIndex(5);
                    DrawRightAligned(fmt::format("{}", cs.unpublishedBricks),
                                     cs.unpublishedBricks > 0 ? Ui::Col::Amber : Ui::Col::TextDim);
                    ImGui::TableSetColumnIndex(6);
                    DrawRightAligned(fmt::format("{}", cs.pendingBricks),
                                     cs.pendingBricks > 0 ? Ui::Col::Text : Ui::Col::TextDim);
                    ImGui::TableSetColumnIndex(7);
                    DrawRightAligned(FormatPct(cs.completedPasses, cs.totalPasses),
                                     cs.pendingBricks == 0 ? Ui::Col::Ok : Ui::Col::Secondary);
                    ImGui::TableSetColumnIndex(8);
                    ImGui::TextColored(ToImVec4(Ui::Col::TextDim), "(%.0f, %.0f, %.0f)", cs.origin.x, cs.origin.y,
                                       cs.origin.z);
                }
                ImGui::EndTable();
            }
            ImGui::PopStyleVar();
        }

        // Pipeline: timings of the voxel jobs, the bake controller and the disk cache.
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
        ImGui::TextColored(ToImVec4(Ui::Col::Secondary), ICON_FA_STOPWATCH "  管线耗时");
        const auto& job = p.lastJob;
        const auto& scrollJob = p.lastScrollJob;
        DrawKeyValueGrid("##AmbientPipelineKv", {
            {"当前体素任务", p.runningJob == Assets::CPU::EAmbientVoxelJobKind::None
                                 ? std::string("空闲")
                                 : fmt::format("{} {}/{}", JobKindLabel(p.runningJob),
                                               s.voxelProgress.completedVoxelGroups,
                                               s.voxelProgress.totalVoxelGroups)},
            {"上次任务", fmt::format("{} {} brick / {} 任务", JobKindLabel(job.kind), job.bricks, job.tasks)},
            {"体素化 / 距离场", fmt::format("{} / {}", FormatMs(job.voxelizeMilliseconds),
                                           FormatMs(job.distanceFieldMilliseconds))},
            {"提交 / 合计", fmt::format("{} / {}", FormatMs(job.commitMilliseconds), FormatMs(job.totalMilliseconds))},
            {"上次滚动任务", fmt::format("{} brick · {}", scrollJob.bricks, FormatMs(scrollJob.totalMilliseconds))},
            {"滚动: 发布 / 收敛", fmt::format("{} / {}",
                                            churn.scrollPublishPending ? std::string("进行中")
                                                                       : FormatMs(churn.lastScrollPublishMilliseconds),
                                            churn.scrollConvergePending ? std::string("进行中")
                                                                        : FormatMs(churn.lastScrollConvergeMilliseconds))},
            {"整图: 体素/发布/收敛", fmt::format("{} / {} / {}", FormatMs(fb.voxelMilliseconds),
                                               FormatMs(fb.publishMilliseconds), FormatMs(fb.convergeMilliseconds))},
            {"整图批次 / brick", fmt::format("{} / {}", fb.bakeBatches, fb.allocatedBricks)},
            {"Bake 调度", fmt::format("目标 {} fps · 本帧外 {:.2f} ms", s.gpu.targetFps, s.gpu.nonBakeMilliseconds)},
            {"当前批次", s.gpu.batchActive ? fmt::format("C{} · {} brick · 第 {} 组", s.gpu.batchCascade,
                                                        s.gpu.batchBricks, s.gpu.batchNextGroup)
                                           : std::string("--")},
            {"磁盘缓存", s.diskCacheEnabled
                             ? fmt::format("{} · 恢复 {}", DiskCacheLabel(fb.diskCache), FormatMs(fb.diskRestoreMilliseconds))
                             : std::string("已关闭")},
            {"缓存写入", fb.saveInFlight ? std::string("进行中")
                                         : fmt::format("回读 {} · 压缩写 {}", FormatMs(fb.saveReadbackMilliseconds),
                                                       FormatMs(fb.saveWriteMilliseconds))},
        });
        if (fb.diskCacheKey != 0)
        {
            ImGui::TextColored(ToImVec4(Ui::Col::TextDim), "磁盘缓存 key %016llx（跨启动不变才会命中）",
                               static_cast<unsigned long long>(fb.diskCacheKey));
        }

        // Stability: everything that throws baked radiance away.
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
        ImGui::TextColored(ToImVec4(Ui::Col::Secondary), ICON_FA_SHIELD_HALVED "  缓存稳定性");
        const auto& cache = s.scroll.brickCache;
        DrawKeyValueGrid("##AmbientChurnKv", {
            {"滚动次数", fmt::format("{} · 几何重体素化 {}", s.scroll.scrollCount, s.scroll.dirtyRevoxelCount)},
            {"上次滚动", fmt::format("进入 {} · 回读 {} · 恢复 {}", churn.lastScrollEnteredBricks,
                                    churn.lastScrollCapturedBricks, s.scroll.lastScrollRestoredBricks)},
            {"有缓存无 slot", fmt::format("{}", churn.lastScrollCachedWithoutSlot)},
            {"Brick 缓存", fmt::format("{} 块 · {} / {} MB", cache.entries, FormatCompactBytes(cache.bytes),
                                      s.brickCacheBudgetMB)},
            {"缓存命中/存/淘汰", fmt::format("{} / {} / {}", cache.hits, cache.stores, cache.evictions)},
            {"池重置 (GPU 清空)", fmt::format("{} ({})", churn.poolResets, s.gpu.poolClears)},
            {"Slot 清零", fmt::format("累计 {} · 上次 {}", churn.slotsCleared, churn.lastCommitSlotsCleared)},
            {"几何重排 brick", fmt::format("{} · 脏盒 {}{}", churn.requeuedBricks, churn.dirtyBoxes,
                                          s.dynamicUpdate ? "" : " (已关)")},
            {"Brick 表代数", fmt::format("{} · 发布修订 {}", churn.brickTableRebuilds, churn.publishRevision)},
            {"Pong 拷贝", fmt::format("整级 {} · 增量 {} · 上次 {}", s.gpu.fullPongCopies, s.gpu.partialPongCopies,
                                     FormatCompactBytes(s.gpu.lastPongCopyBytes))},
            {"Arena 显存", fmt::format("Cube {} · Voxel {} · Pong {}", FormatCompactBytes(s.arenaCubeBytes),
                                      FormatCompactBytes(s.arenaVoxelBytes), FormatCompactBytes(s.arenaPongBytes))},
            {"CPU 体素内存", FormatCompactBytes(s.cpuGiBytes)},
        });
    }

    void FDevPerfPanel::DrawExpandedDrawer(const FPerfSnapshot& snap)
    {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        if (vp == nullptr)
        {
            return;
        }

        const float drawerWidth = std::clamp(vp->Size.x - 24.0f, 580.0f, 740.0f);
        const float maxDrawerHeight = std::max(300.0f, vp->Size.y - (topBarBottomY_ - vp->Pos.y) - 18.0f);
        const float drawerHeight = std::min(820.0f, maxDrawerHeight);
        const ImVec2 drawerPos(vp->Pos.x + vp->Size.x - 12.0f - drawerWidth, topBarBottomY_ + 6.0f);

        ImGui::SetNextWindowPos(drawerPos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(drawerWidth, drawerHeight), ImGuiCond_Always);
        ImGui::SetNextWindowViewport(vp->ID);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 6.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ToImVec4(IM_COL32(12, 16, 22, 244)));
        ImGui::PushStyleColor(ImGuiCol_Border, ToImVec4(WithAlpha(Ui::Col::Amber, 0.55f)));
        ImGui::PushStyleColor(ImGuiCol_Button, ToImVec4(IM_COL32(28, 37, 48, 235)));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ToImVec4(IM_COL32(42, 56, 74, 245)));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ToImVec4(WithAlpha(Ui::Col::Amber, 0.85f)));
        ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, ToImVec4(IM_COL32(20, 27, 36, 240)));
        ImGui::PushStyleColor(ImGuiCol_TableRowBg, ToImVec4(IM_COL32(14, 19, 26, 180)));
        ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, ToImVec4(IM_COL32(18, 24, 33, 190)));
        ImGui::PushStyleColor(ImGuiCol_TableBorderLight, ToImVec4(Ui::Col::Hairline));
        ImGui::PushStyleColor(ImGuiCol_TableBorderStrong, ToImVec4(IM_COL32(255, 255, 255, 52)));

        const ImGuiWindowFlags drawerFlags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;

        if (ImGui::Begin("##NextWanderingDevDrawer", nullptr, drawerFlags))
        {
            ImGui::SetWindowFontScale(0.86f);

            // ---- Toolbar header ---------------------------------------------------------------
            ImGui::TextColored(ToImVec4(Ui::Col::Amber), ICON_FA_GAUGE_HIGH "  DEV MONITOR");
            ImGui::SameLine(0.0f, 10.0f);
            ImGui::TextColored(ToImVec4(Ui::Col::TextDim), "%s · %s · %ux%u",
                               snap.rendererName.c_str(), snap.upscalerName.c_str(),
                               snap.renderWidth, snap.renderHeight);

            // Action buttons right-aligned
            const double now = ImGui::GetTime();
            const bool showCopied = now < copyNoticeUntil_;
            const float buttonsWidth = baseline_.active ? 268.0f : 212.0f;
            ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f,
                                     ImGui::GetWindowContentRegionMax().x - buttonsWidth));

            if (ImGui::SmallButton(baseline_.active ? ICON_FA_THUMBTACK " 重设基准" : ICON_FA_THUMBTACK " 设为基准"))
            {
                PinBaseline();
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("锁定当前内存占用为基准，实时对比后续内存增减（排查泄漏）");
            }
            if (baseline_.active)
            {
                ImGui::SameLine(0.0f, 4.0f);
                if (ImGui::SmallButton("清基准"))
                {
                    ClearBaseline();
                }
            }
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::SmallButton(showCopied ? ICON_FA_CHECK " 已复制" : ICON_FA_COPY " 复制"))
            {
                ImGui::SetClipboardText(BuildClipboardReport().c_str());
                copyNoticeUntil_ = now + 1.5;
            }
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::SmallButton(paused_ ? ICON_FA_PLAY : ICON_FA_PAUSE))
            {
                paused_ = !paused_;
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip(paused_ ? "恢复实时采样" : "暂停采样（冻结数据）");
            }
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::SmallButton(ICON_FA_XMARK))
            {
                SetExpanded(false);
            }

            ImGui::Dummy(ImVec2(0.0f, 2.0f));

            if (ImGui::BeginChild("##DevDrawerScroll", ImVec2(0.0f, 0.0f), false))
            {
                // ---- Section 1: CPU / GPU Timing ----------------------------------------------
                const char* bottleneck = "均衡";
                if (snap.gpuValid && snap.gpuMs > snap.cpuTotalMs * 1.25f && snap.gpuMs > 8.0f)
                {
                    bottleneck = "GPU 受限";
                }
                else if (snap.cpuTotalMs > snap.gpuMs * 1.25f && snap.cpuTotalMs > 8.0f)
                {
                    bottleneck = "CPU 受限";
                }
                else if (snap.frameMs > std::max(snap.cpuTotalMs, snap.gpuMs) * 1.4f + 2.0f)
                {
                    bottleneck = "限帧 / VSync 等待";
                }

                DrawSectionHeader(ICON_FA_MICROCHIP, "性能耗时 · CPU / GPU", bottleneck);

                const float availW = ImGui::GetContentRegionAvail().x;
                const float cardGap = 8.0f;
                const float cardW = (availW - cardGap * 3.0f) / 4.0f;

                const ImU32 fpsCol = snap.fps >= 50.0f ? Ui::Col::Ok : (snap.fps >= 28.0f ? Ui::Col::Amber : Ui::Col::Danger);
                const ImU32 cpuCol = snap.cpuTotalMs <= 12.0f ? Ui::Col::Nav : (snap.cpuTotalMs <= 20.0f ? Ui::Col::Amber : Ui::Col::Danger);
                const ImU32 gpuCol = !snap.gpuValid ? Ui::Col::TextDim
                                                    : (snap.gpuMs <= 14.0f ? Ui::Col::Amber : Ui::Col::Danger);

                DrawMetricCard("帧率 FPS", fmt::format("{:.1f}", snap.fps),
                               fmt::format("整帧 {:.2f} ms", snap.frameMs), cardW, fpsCol, fpsCol);
                ImGui::SameLine(0.0f, cardGap);
                DrawMetricCard("CPU 工作耗时", fmt::format("{:.2f} ms", snap.cpuTotalMs),
                               fmt::format("峰值 {:.2f} ms", snap.cpuPeakMs), cardW, Ui::Col::Nav, cpuCol);
                ImGui::SameLine(0.0f, cardGap);
                DrawMetricCard("GPU 耗时", snap.gpuValid ? fmt::format("{:.2f} ms", snap.gpuMs) : "采集中...",
                               fmt::format("峰值 {:.2f} ms", snap.gpuPeakMs), cardW, Ui::Col::Amber, gpuCol);
                ImGui::SameLine(0.0f, cardGap);
                DrawMetricCard("渲染负载", fmt::format("{} Draws", snap.visibleDraws),
                               fmt::format("{} Tris · {} Body",
                                           Utilities::metricFormatter(static_cast<double>(snap.visibleTris), ""),
                                           snap.physicsBodies),
                               cardW, Ui::Col::Ok, Ui::Col::Text);

                ImGui::Dummy(ImVec2(0.0f, 4.0f));
                if (ImGui::BeginTable("##DevTimingCharts", 2, ImGuiTableFlags_SizingStretchSame))
                {
                    ImGui::TableNextColumn();
                    DrawSparklineChart("CPU 工作曲线 (不含限帧等待)", cpuHistory_.data(), timingHistoryFilled_,
                                       timingHistoryCursor_, kTimingHistoryCount, 40.0f, Ui::Col::Nav,
                                       16.67f, "16.7ms", fmt::format("{:.2f} ms", snap.cpuTotalMs));

                    ImGui::TableNextColumn();
                    DrawSparklineChart("GPU 渲染曲线", gpuHistory_.data(), timingHistoryFilled_,
                                       timingHistoryCursor_, kTimingHistoryCount, 40.0f, Ui::Col::Amber,
                                       16.67f, "16.7ms",
                                       snap.gpuValid ? fmt::format("{:.2f} ms", snap.gpuMs) : "--");
                    ImGui::EndTable();
                }

                // CPU phase breakdown bar + table
                struct FCpuPhase
                {
                    const char* name;
                    float ms;
                    ImU32 color;
                };
                const std::array<FCpuPhase, 5> phases{{
                    {"Game Tick", snap.cpuGameMs, IM_COL32(113, 212, 255, 255)},
                    {"Scene / Rig", snap.cpuSceneMs, IM_COL32(125, 216, 143, 255)},
                    {"Physics", snap.cpuPhysicsMs, IM_COL32(255, 156, 26, 255)},
                    {"UI Build", snap.cpuUiMs, IM_COL32(204, 132, 245, 255)},
                    {"Render/Pres", snap.cpuRenderMs, IM_COL32(242, 116, 134, 255)},
                }};
                const float phaseSum = std::max(0.01f, snap.cpuGameMs + snap.cpuSceneMs + snap.cpuPhysicsMs +
                                                        snap.cpuUiMs + snap.cpuRenderMs);
                {
                    const ImVec2 barPos = ImGui::GetCursorScreenPos();
                    const float barW = ImGui::GetContentRegionAvail().x;
                    constexpr float barH = 7.0f;
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    dl->AddRectFilled(barPos, ImVec2(barPos.x + barW, barPos.y + barH), IM_COL32(24, 30, 38, 220), 3.0f);
                    float cx = barPos.x;
                    for (const FCpuPhase& p : phases)
                    {
                        const float segW = barW * (p.ms / phaseSum);
                        if (segW >= 1.0f)
                        {
                            dl->AddRectFilled(ImVec2(cx, barPos.y), ImVec2(cx + segW, barPos.y + barH), p.color, 2.0f);
                        }
                        cx += segW;
                    }
                    ImGui::Dummy(ImVec2(barW, barH + 2.0f));
                }

                if (ImGui::BeginTable("##CpuPhaseRow", 5, ImGuiTableFlags_SizingStretchSame))
                {
                    for (const FCpuPhase& p : phases)
                    {
                        ImGui::TableNextColumn();
                        ImGui::TextColored(ToImVec4(p.color), "%s", p.name);
                        ImGui::Text("%.2f ms (%.0f%%)", p.ms, (p.ms / phaseSum) * 100.0f);
                    }
                    ImGui::EndTable();
                }

                // ---- Section 1b: Ambient GI (AmbientCube / Voxel) ----------------------------
                DrawAmbientSection();

                // ---- Section 2: Categorized RAM Breakdown -------------------------------------
                const uint64_t procRef = usePrivateAsRamBase_
                    ? (snap.processPrivateBytes > 0 ? snap.processPrivateBytes : snap.processWorkingSetBytes)
                    : (snap.processWorkingSetBytes > 0 ? snap.processWorkingSetBytes : snap.processPrivateBytes);
                const float trackedPct = procRef > 0
                    ? std::clamp(100.0f * static_cast<float>(snap.trackedRamBytes) / static_cast<float>(procRef), 0.0f, 100.0f)
                    : 0.0f;
                const std::string ramRightHint = fmt::format("已归类占比 {:.1f}% ({})",
                                                             trackedPct, usePrivateAsRamBase_ ? "基准:提交Private" : "基准:物理WS");
                DrawSectionHeader(ICON_FA_MEMORY, "系统内存占用 (RAM) · 按使用类别细分", ramRightHint.c_str());

                const float ramCardW = (availW - cardGap * 2.0f) / 3.0f;
                std::string wsSub = fmt::format("峰值 {}", FormatBytes(snap.processPeakWorkingSetBytes));
                if (baseline_.active)
                {
                    const int64_t diff = static_cast<int64_t>(snap.processWorkingSetBytes) -
                                         static_cast<int64_t>(baseline_.processWorkingSetBytes);
                    wsSub = fmt::format("较基准 {} · 峰{}", FormatSignedBytes(diff),
                                        FormatCompactBytes(snap.processPeakWorkingSetBytes));
                }
                DrawMetricCard("物理常驻 (RSS / WS)", FormatBytes(snap.processWorkingSetBytes), wsSub,
                               ramCardW, Ui::Col::Nav, Ui::Col::Text);
                ImGui::SameLine(0.0f, cardGap);
                std::string privSub = "进程虚拟提交 (含驱动)";
                if (baseline_.active)
                {
                    const int64_t diff = static_cast<int64_t>(snap.processPrivateBytes) -
                                         static_cast<int64_t>(baseline_.processPrivateBytes);
                    privSub = fmt::format("较基准 {}", FormatSignedBytes(diff));
                }
                DrawMetricCard("私有提交 (Private)", FormatBytes(snap.processPrivateBytes), privSub,
                               ramCardW, Ui::Col::Amber, Ui::Col::Text);
                ImGui::SameLine(0.0f, cardGap);
                const uint64_t unaccBytes = snap.ramCategories[static_cast<size_t>(ERamCategory::Unaccounted)].bytes;
                DrawMetricCard("已归类 / 未归类", FormatBytes(snap.trackedRamBytes),
                               fmt::format("未归类 {}", FormatBytes(unaccBytes)),
                               ramCardW, Ui::Col::Ok, Ui::Col::Text);

                if (ImGui::SmallButton(usePrivateAsRamBase_ ? "占比基准: 私有提交 (点击切物理WS)"
                                                            : "占比基准: 物理常驻WS (点击切私有提交)"))
                {
                    usePrivateAsRamBase_ = !usePrivateAsRamBase_;
                    lastFullMemSampleTime_ = -10.0;
                }

                ImGui::Dummy(ImVec2(0.0f, 3.0f));
                DrawSparklineChart("RAM 变化趋势 (橙=Private, 蓝=WorkingSet, 近 90s)",
                                   ramPrivateMbHistory_.data(), ramHistoryFilled_, ramHistoryCursor_,
                                   kRamHistoryCount, 42.0f, Ui::Col::Amber, 0.0f, nullptr,
                                   fmt::format("Priv {} · WS {}", FormatBytes(snap.processPrivateBytes),
                                               FormatBytes(snap.processWorkingSetBytes)),
                                   ramWsMbHistory_.data(), WithAlpha(Ui::Col::Nav, 0.75f));

                // Sort categories by descending bytes for display
                std::array<size_t, static_cast<size_t>(ERamCategory::Count)> sortedIdx{};
                for (size_t i = 0; i < sortedIdx.size(); ++i)
                {
                    sortedIdx[i] = i;
                }
                std::sort(sortedIdx.begin(), sortedIdx.end(), [&](size_t a, size_t b)
                {
                    return snap.ramCategories[a].bytes > snap.ramCategories[b].bytes;
                });

                // Stacked proportion bar
                {
                    const ImVec2 barPos = ImGui::GetCursorScreenPos();
                    const float barW = ImGui::GetContentRegionAvail().x;
                    constexpr float barH = 9.0f;
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    dl->AddRectFilled(barPos, ImVec2(barPos.x + barW, barPos.y + barH), IM_COL32(22, 28, 36, 220), 4.0f);
                    const double totalForBar = static_cast<double>(std::max<uint64_t>(1u, std::max(procRef, snap.trackedRamBytes)));
                    float cx = barPos.x;
                    for (size_t idx : sortedIdx)
                    {
                        const uint64_t bytes = snap.ramCategories[idx].bytes;
                        const float segW = static_cast<float>(static_cast<double>(barW) * (static_cast<double>(bytes) / totalForBar));
                        if (segW >= 1.5f)
                        {
                            dl->AddRectFilled(ImVec2(cx, barPos.y), ImVec2(cx + segW, barPos.y + barH),
                                              CategoryColor(idx), 2.0f);
                            cx += segW;
                        }
                    }
                    ImGui::Dummy(ImVec2(barW, barH + 3.0f));
                }

                // Detailed categorized RAM table
                const int colCount = baseline_.active ? 5 : 4;
                ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(7.0f, 4.0f));
                if (ImGui::BeginTable("##RamCategoryTable", colCount,
                                      ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                      ImGuiTableFlags_BordersOuter | ImGuiTableFlags_SizingStretchProp))
                {
                    ImGui::TableSetupColumn("类别", ImGuiTableColumnFlags_WidthFixed, 168.0f);
                    ImGui::TableSetupColumn("占用", ImGuiTableColumnFlags_WidthFixed, 76.0f);
                    ImGui::TableSetupColumn("占比", ImGuiTableColumnFlags_WidthFixed, 46.0f);
                    if (baseline_.active)
                    {
                        ImGui::TableSetupColumn("较基准", ImGuiTableColumnFlags_WidthFixed, 76.0f);
                    }
                    ImGui::TableSetupColumn("细项说明", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                    ImGui::TableHeadersRow();

                    const double denom = static_cast<double>(std::max<uint64_t>(1u, std::max(procRef, snap.trackedRamBytes)));
                    for (size_t idx : sortedIdx)
                    {
                        const FRamCategoryEntry& cat = snap.ramCategories[idx];
                        const float pct = static_cast<float>(100.0 * static_cast<double>(cat.bytes) / denom);
                        ImGui::TableNextRow();

                        int col = 0;
                        ImGui::TableSetColumnIndex(col++);
                        const ImVec2 p = ImGui::GetCursorScreenPos();
                        const float lh = ImGui::GetTextLineHeight();
                        ImGui::GetWindowDrawList()->AddRectFilled(
                            ImVec2(p.x, p.y + (lh - 8.0f) * 0.5f),
                            ImVec2(p.x + 8.0f, p.y + (lh + 8.0f) * 0.5f),
                            CategoryColor(idx), 2.0f);
                        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 13.0f);
                        ImGui::TextColored(ToImVec4(cat.bytes > 0 ? Ui::Col::Text : Ui::Col::TextDim), "%s", cat.name);

                        ImGui::TableSetColumnIndex(col++);
                        DrawRightAligned(FormatBytes(cat.bytes), cat.bytes > 0 ? Ui::Col::Text : Ui::Col::TextDim);

                        ImGui::TableSetColumnIndex(col++);
                        DrawRightAligned(fmt::format("{:.1f}%", pct), Ui::Col::Secondary);

                        if (baseline_.active)
                        {
                            ImGui::TableSetColumnIndex(col++);
                            const int64_t diff = static_cast<int64_t>(cat.bytes) -
                                                 static_cast<int64_t>(baseline_.categoryBytes[idx]);
                            const ImU32 diffCol = diff > (4 * 1024 * 1024) ? Ui::Col::Danger
                                                : (diff > 0 ? Ui::Col::Amber
                                                : (diff < 0 ? Ui::Col::Ok : Ui::Col::TextDim));
                            DrawRightAligned(FormatSignedBytes(diff), diffCol);
                        }

                        ImGui::TableSetColumnIndex(col++);
                        ImGui::TextColored(ToImVec4(Ui::Col::TextDim), "%s", cat.detail.c_str());
                    }

                    ImGui::EndTable();
                }
                ImGui::PopStyleVar();

                // ---- Section 3: VRAM Breakdown ------------------------------------------------
                const float vramFrac = snap.vramBudgetBytes > 0
                    ? static_cast<float>(static_cast<double>(snap.vramUsageBytes) / static_cast<double>(snap.vramBudgetBytes))
                    : 0.0f;
                const ImU32 vramBarCol = vramFrac >= 0.85f ? Ui::Col::Danger
                                       : (vramFrac >= 0.70f ? Ui::Col::Amber : Ui::Col::Nav);
                std::string vramHint = fmt::format("{} / {} ({:.1f}%)",
                                                   FormatBytes(snap.vramUsageBytes),
                                                   FormatBytes(snap.vramBudgetBytes),
                                                   vramFrac * 100.0f);
                if (baseline_.active)
                {
                    const int64_t vramDiff = static_cast<int64_t>(snap.vramUsageBytes) -
                                             static_cast<int64_t>(baseline_.vramUsageBytes);
                    vramHint += fmt::format("  Δ{}", FormatSignedBytes(vramDiff));
                }
                DrawSectionHeader(ICON_FA_DISPLAY, "显存占用 (VRAM)", vramHint.c_str());

                {
                    const ImVec2 pos = ImGui::GetCursorScreenPos();
                    const float w = ImGui::GetContentRegionAvail().x;
                    constexpr float h = 8.0f;
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), IM_COL32(22, 28, 36, 220), 4.0f);
                    const float fillW = w * std::clamp(vramFrac, 0.0f, 1.0f);
                    if (fillW > 1.0f)
                    {
                        dl->AddRectFilled(pos, ImVec2(pos.x + fillW, pos.y + h), vramBarCol, 4.0f);
                    }
                    ImGui::Dummy(ImVec2(w, h + 2.0f));
                }

                const float managedPct = snap.vramManagedBlockBytes > 0
                    ? 100.0f * static_cast<float>(snap.vramManagedAllocBytes) / static_cast<float>(snap.vramManagedBlockBytes)
                    : 0.0f;
                ImGui::TextColored(ToImVec4(Ui::Col::Secondary),
                                   "VMA 托管: %s / 块 %s (利用率 %.1f%%)   ·   共享堆(RAM侧): %s   ·   纹理数: %u",
                                   FormatBytes(snap.vramManagedAllocBytes).c_str(),
                                   FormatBytes(snap.vramManagedBlockBytes).c_str(),
                                   managedPct,
                                   FormatBytes(snap.vulkanSharedUsageBytes).c_str(),
                                   snap.textureCount);

                if (!snap.vramCategories.empty())
                {
                    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(7.0f, 4.0f));
                    if (ImGui::BeginTable("##VramCategoryTable", 4,
                                          ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                          ImGuiTableFlags_BordersOuter | ImGuiTableFlags_SizingStretchProp))
                    {
                        ImGui::TableSetupColumn("显存类别 (VMA DeviceLocal)", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                        ImGui::TableSetupColumn("占用", ImGuiTableColumnFlags_WidthFixed, 82.0f);
                        ImGui::TableSetupColumn("占比", ImGuiTableColumnFlags_WidthFixed, 52.0f);
                        ImGui::TableSetupColumn("分配数", ImGuiTableColumnFlags_WidthFixed, 64.0f);
                        ImGui::TableHeadersRow();

                        uint64_t vramCatTotal = 0;
                        for (const auto& vc : snap.vramCategories) vramCatTotal += vc.bytes;
                        const double vramDenom = static_cast<double>(std::max<uint64_t>(1u, vramCatTotal));

                        for (const FVramCategoryEntry& vc : snap.vramCategories)
                        {
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::TextUnformatted(vc.name);
                            ImGui::TableSetColumnIndex(1);
                            DrawRightAligned(FormatBytes(vc.bytes));
                            ImGui::TableSetColumnIndex(2);
                            DrawRightAligned(fmt::format("{:.1f}%", 100.0 * static_cast<double>(vc.bytes) / vramDenom),
                                             Ui::Col::Secondary);
                            ImGui::TableSetColumnIndex(3);
                            DrawRightAligned(fmt::format("{}", vc.count), Ui::Col::TextDim);
                        }
                        ImGui::EndTable();
                    }
                    ImGui::PopStyleVar();
                }

                if (!snap.vramTopAllocs.empty())
                {
                    ImGui::Dummy(ImVec2(0.0f, 2.0f));
                    if (ImGui::SmallButton(showTopVramAllocs_ ? ICON_FA_CARET_DOWN " 隐藏 Top 8 最大显存分配"
                                                              : ICON_FA_CARET_RIGHT " 查看 Top 8 最大显存分配"))
                    {
                        showTopVramAllocs_ = !showTopVramAllocs_;
                    }
                    if (showTopVramAllocs_)
                    {
                        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(7.0f, 3.0f));
                        if (ImGui::BeginTable("##VramTopAllocs", 4,
                                              ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                              ImGuiTableFlags_BordersOuter | ImGuiTableFlags_SizingStretchProp))
                        {
                            ImGui::TableSetupColumn("名称", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                            ImGui::TableSetupColumn("类型", ImGuiTableColumnFlags_WidthFixed, 108.0f);
                            ImGui::TableSetupColumn("Heap", ImGuiTableColumnFlags_WidthFixed, 44.0f);
                            ImGui::TableSetupColumn("大小", ImGuiTableColumnFlags_WidthFixed, 82.0f);
                            ImGui::TableHeadersRow();
                            for (const FVramTopAlloc& a : snap.vramTopAllocs)
                            {
                                ImGui::TableNextRow();
                                ImGui::TableSetColumnIndex(0);
                                ImGui::TextUnformatted(a.name.c_str());
                                ImGui::TableSetColumnIndex(1);
                                ImGui::TextColored(ToImVec4(Ui::Col::Secondary), "%s", a.type.c_str());
                                ImGui::TableSetColumnIndex(2);
                                DrawRightAligned(fmt::format("H{}", a.heapIndex), Ui::Col::TextDim);
                                ImGui::TableSetColumnIndex(3);
                                DrawRightAligned(FormatBytes(a.bytes));
                            }
                            ImGui::EndTable();
                        }
                        ImGui::PopStyleVar();
                    }
                }
            }
            ImGui::EndChild();
            ImGui::SetWindowFontScale(1.0f);
        }
        ImGui::End();

        ImGui::PopStyleColor(10);
        ImGui::PopStyleVar(4);
    }
}
