#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class NextEngine;

namespace NextWandering
{
    // Ambient cube / voxel pipeline state the panel samples (defined in DevPerfPanel.cpp so this
    // header stays free of the acceleration-structure and renderer headers).
    struct FAmbientPanelState;

    struct FGameMemorySummary
    {
        uint64_t estimatedBytes = 0;
        uint32_t wheelTrackStrokes = 0;
        uint32_t wheelTrackRidges = 0;
        uint32_t voiceEntryCount = 0;
        std::string modeName;
        std::string takeId;
    };

    // Always-on top developer telemetry bar with click-to-expand performance,
    // VRAM and categorized RAM breakdown drawer for NextWandering.
    class FDevPerfPanel final
    {
    public:
        FDevPerfPanel();
        ~FDevPerfPanel();
        FDevPerfPanel(const FDevPerfPanel&) = delete;
        FDevPerfPanel& operator=(const FDevPerfPanel&) = delete;

        void SetVisible(bool visible) { visible_ = visible; }
        bool IsVisible() const { return visible_; }

        void SetExpanded(bool expanded);
        bool IsExpanded() const { return visible_ && expanded_; }
        void ToggleExpanded() { SetExpanded(!expanded_); }

        // True while the pointer is hovering the bar or expanded drawer (used to avoid
        // forwarding clicks/scrolls to gameplay).
        bool WantsPointer() const { return visible_ && (expanded_ || barHovered_); }

        // Call once per UI frame (even on menus / cinema / roaming).
        void Draw(NextEngine& engine, const FGameMemorySummary& gameStats);

        // Latest sampled metrics for agent queries / diagnostics.
        uint64_t LastProcessPrivateBytes() const { return snapshot_.processPrivateBytes; }
        uint64_t LastProcessWorkingSetBytes() const { return snapshot_.processWorkingSetBytes; }
        uint64_t LastTrackedRamBytes() const { return snapshot_.trackedRamBytes; }
        uint64_t LastVramUsageBytes() const { return snapshot_.vramUsageBytes; }

    private:
        enum class ERamCategory : uint8_t
        {
            CpuBvh = 0,
            CpuGiVoxel,
            PhysicsJolt,
            TerrainGrid,
            SceneModelCpu,
            SceneGraphProxies,
            TextureCpuCache,
            AudioCache,
            VulkanHostShared,
            GameState,
            Unaccounted,
            Count
        };

        struct FRamCategoryEntry
        {
            ERamCategory id = ERamCategory::Unaccounted;
            const char* name = "";
            uint64_t bytes = 0;
            std::string detail;
        };

        struct FVramCategoryEntry
        {
            const char* name = "";
            uint64_t bytes = 0;
            uint32_t count = 0;
        };

        struct FVramTopAlloc
        {
            std::string name;
            std::string type;
            uint64_t bytes = 0;
            uint32_t heapIndex = 0;
        };

        struct FPerfSnapshot
        {
            // Smoothed timing (ms)
            float fps = 0.0f;
            float frameMs = 0.0f;
            float cpuTotalMs = 0.0f;
            float cpuGameMs = 0.0f;
            float cpuSceneMs = 0.0f;
            float cpuPhysicsMs = 0.0f;
            float cpuUiMs = 0.0f;
            float cpuRenderMs = 0.0f;
            float gpuMs = 0.0f;
            bool gpuValid = false;

            float cpuPeakMs = 0.0f;
            float gpuPeakMs = 0.0f;

            // Process RAM
            uint64_t processWorkingSetBytes = 0;
            uint64_t processPeakWorkingSetBytes = 0;
            uint64_t processPrivateBytes = 0;
            uint64_t trackedRamBytes = 0;
            bool processMemoryValid = false;
            std::array<FRamCategoryEntry, static_cast<size_t>(ERamCategory::Count)> ramCategories{};

            // VRAM
            uint64_t vramUsageBytes = 0;
            uint64_t vramBudgetBytes = 0;
            uint64_t vramManagedAllocBytes = 0;
            uint64_t vramManagedBlockBytes = 0;
            uint64_t vulkanSharedUsageBytes = 0;
            uint64_t vulkanSharedBlockBytes = 0;
            std::vector<FVramCategoryEntry> vramCategories;
            std::vector<FVramTopAlloc> vramTopAllocs;

            // Scene / render workload
            uint32_t visibleDraws = 0;
            uint32_t totalDraws = 0;
            uint32_t visibleTris = 0;
            uint32_t totalTris = 0;
            uint32_t nodeCount = 0;
            uint32_t instanceCount = 0;
            uint32_t textureCount = 0;
            uint32_t physicsBodies = 0;
            uint32_t renderWidth = 0;
            uint32_t renderHeight = 0;
            uint32_t outputWidth = 0;
            uint32_t outputHeight = 0;
            std::string rendererName;
            std::string upscalerName;
            std::string modeName;
            std::string takeId;
        };

        struct FMemoryBaseline
        {
            bool active = false;
            uint64_t processPrivateBytes = 0;
            uint64_t processWorkingSetBytes = 0;
            uint64_t vramUsageBytes = 0;
            std::array<uint64_t, static_cast<size_t>(ERamCategory::Count)> categoryBytes{};
        };

        void SampleFrame(NextEngine& engine);
        void SampleMemory(NextEngine& engine, const FGameMemorySummary& gameStats, bool fullDetail);
        // fullDetail adds the per-cascade walk, pipeline timings and churn counters.
        void SampleAmbient(NextEngine& engine, bool fullDetail);
        void PinBaseline();
        void ClearBaseline();
        std::string BuildClipboardReport() const;
        std::string BuildAmbientReport() const;

        void DrawTopBar(const FPerfSnapshot& snap);
        void DrawExpandedDrawer(const FPerfSnapshot& snap);
        void DrawAmbientSection();

        bool visible_ = true;
        bool expanded_ = false;
        bool paused_ = false;
        bool barHovered_ = false;
        bool showTopVramAllocs_ = false;
        bool usePrivateAsRamBase_ = false; // false = WorkingSet (Task Manager RAM), true = Private Commit
        double lastQuickMemSampleTime_ = -10.0;
        double lastFullMemSampleTime_ = -10.0;
        double copyNoticeUntil_ = 0.0;
        float topBarBottomY_ = 32.0f;

        FPerfSnapshot snapshot_{};
        FMemoryBaseline baseline_{};

        static constexpr int kTimingHistoryCount = 96;
        std::array<float, kTimingHistoryCount> cpuHistory_{};
        std::array<float, kTimingHistoryCount> gpuHistory_{};
        int timingHistoryCursor_ = 0;
        int timingHistoryFilled_ = 0;

        static constexpr int kRamHistoryCount = 180;
        std::array<float, kRamHistoryCount> ramPrivateMbHistory_{};
        std::array<float, kRamHistoryCount> ramWsMbHistory_{};
        int ramHistoryCursor_ = 0;
        int ramHistoryFilled_ = 0;

        std::unique_ptr<FAmbientPanelState> ambient_;
        double lastAmbientSampleTime_ = -10.0;
        double lastAmbientDetailTime_ = -10.0;
    };
}
