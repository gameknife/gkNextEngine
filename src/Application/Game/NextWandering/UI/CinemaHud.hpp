#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiAnim.hpp"

#include <imgui.h>

namespace NextWandering
{
    struct FHudSnapshot;
}

namespace NextWandering::Ui
{
    // Cinema mode (design §4.1): the timeline and key hints inside the lower letterbox bar while
    // paused or shortly after input, and the closing station title card. `barHeight` is the
    // current lower bar (0 when the window is already wider than the letterbox).
    void DrawCinemaHud(ImDrawList* dl, const ImGuiViewport* vp, const FHudSnapshot& s, float barHeight, FUiAnim& anim);

    // Free camera (F9, an authoring tool): a key strip along the bottom.
    void DrawFreeCamHints(ImDrawList* dl, const ImGuiViewport* vp, float alpha);
}
