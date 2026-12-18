#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiAnim.hpp"

#include <glm/glm.hpp>
#include <imgui.h>

namespace NextWandering
{
    struct FHudSnapshot;
}

namespace NextWandering::Ui
{
    // Driving and on-foot HUD (design §4.2, §4.3): contract tracker, compass, vehicle status,
    // drive cluster, winch, interaction prompts, the boundary warning and world markers.
    void DrawGroundHud(ImDrawList* dl, const ImGuiViewport* vp, const FHudSnapshot& s, const glm::mat4& viewProj,
                       FUiAnim& anim);

    // Esc: full key reference over a dimmed screen, with a manual Keyboard / Gamepad tab bar.
    void DrawControlsOverlay(ImDrawList* dl, const ImGuiViewport* vp, float alpha, bool& gamepadTab,
                             bool* closeRequested = nullptr);
}
