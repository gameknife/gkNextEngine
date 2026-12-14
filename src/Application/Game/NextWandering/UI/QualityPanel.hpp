#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <imgui.h>

class NextEngine;

namespace NextWandering
{
    // In-game graphics panel (F5): the path tracer's cost knobs, the upscaler and the heavier
    // post effects, applied live through their cvars while the game keeps running, with the
    // frame and GPU time on top so a change can be judged while driving. Mouse only, so it never
    // takes a driving key: left click steps a row forward, right click back. Changes are written
    // to the user cvar file when the panel closes (the engine also saves it at exit).
    class FQualityPanel
    {
    public:
        bool IsOpen() const { return open_; }
        void SetOpen(NextEngine& engine, bool open);
        void Toggle(NextEngine& engine) { SetOpen(engine, !open_); }
        // The cursor was over the panel last frame: its mouse buttons belong to the panel.
        bool Hovered() const { return open_ && hovered_; }
        void Draw(NextEngine& engine);
        // Every frame, open or not: frame and GPU time smoothed over about half a second, for the
        // header and the game.frameMs / game.gpuMs agent queries.
        void Sample(NextEngine& engine);
        float FrameMs() const { return frameMs_; }
        float GpuMs() const { return gpuMs_; }

    private:
        bool Set(NextEngine& engine, const char* cvar, double value);

        bool open_ = false;
        bool dirty_ = false;
        bool hovered_ = false;
        // DLSS-RR needs the full path tracer; choosing the light one swaps it out and
        // switching back restores it.
        bool rayReconstructionDisplaced_ = false;
        float frameMs_ = 0.0f;
        float gpuMs_ = 0.0f;
    };
}
