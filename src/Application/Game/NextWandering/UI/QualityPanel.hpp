#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <SDL3/SDL_keycode.h>

class NextEngine;

namespace NextWandering
{
    // Graphics settings page, shared by the title and pause menus. Changes apply to the live
    // scene and are saved to the user cvar file when returning to the parent menu.
    class FQualityPanel
    {
    public:
        bool IsOpen() const { return open_; }
        void SetOpen(NextEngine& engine, bool open);
        void OnKey(SDL_Keycode key);
        bool Draw(NextEngine& engine, const char* backLabel);
        // Every frame, open or not: frame and GPU time smoothed over about half a second, for the
        // header and the game.frameMs / game.gpuMs agent queries.
        void Sample(NextEngine& engine);
        float FrameMs() const { return frameMs_; }
        float GpuMs() const { return gpuMs_; }

    private:
        enum class EPage { General, Lighting, Lens, Hdr, Count };
        void SelectPage(EPage page);
        bool Set(NextEngine& engine, const char* cvar, double value);

        EPage page_ = EPage::General;
        bool draggingWhite_ = false;
        bool confirm_ = false;
        bool open_ = false;
        bool dirty_ = false;
        int selectedRow_ = 0;
        int move_ = 0;
        int step_ = 0;
        // DLSS-RR needs the full path tracer; choosing the light one swaps it out and
        // switching back restores it.
        bool rayReconstructionDisplaced_ = false;
        float frameMs_ = 0.0f;
        float gpuMs_ = 0.0f;
    };
}
