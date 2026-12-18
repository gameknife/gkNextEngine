#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiAnim.hpp"

#include <optional>
#include <string>

#include <glm/glm.hpp>
#include <imgui.h>

namespace NextWandering
{
    struct FHudSnapshot;

    // Left-column tab of the map console (keys 1 / 2 / 3).
    enum class EMapTab : uint8_t
    {
        Contracts,
        Fleet,
        Sites,
    };
    const char* MapTabName(EMapTab tab); // "contracts" / "fleet" / "sites"

    // What the console has selected; owned by the game, kept while the map is closed, cleared on
    // scene rebuild. Keys: "site:<id>", "contract:<id>", "truck:<n>", empty = nothing.
    struct FMapConsoleState
    {
        EMapTab Tab = EMapTab::Contracts;
        std::string Selected;
    };

    // UI -> game requests from one frame of the HUD (design §5); the game applies them after Draw.
    struct FHudActions
    {
        std::optional<EMapTab> SelectTab;
        std::optional<std::string> Select; // new selection key ("" clears)
        std::string Hover;                 // map marker under the cursor this frame ("" none)
        std::string FocusSite;             // fly the map camera over this site
        int FocusTruck = -1;               // ... or over this truck
        std::string TrackContract;         // make this contract the tracked one
        bool Review = false;
        int DriveTruck = -1;               // board this truck and drop out of the map
        std::optional<bool> ControlsGamepadTab;
        bool CloseControls = false;
    };
}

namespace NextWandering::Ui
{
    // The orbital map console (design §4.4): map markings on the live terrain, the top bar with
    // tabs and N-017 progress, the left tab column, the right detail card and the surface chart.
    // Panels are real ImGui windows so they take the mouse; picking on the map uses ImGui's
    // mouse state (a click is a release within 4 px of the press, anything more is a drag).
    class FMapConsole
    {
    public:
        void Draw(const ImGuiViewport* vp, const FHudSnapshot& s, const glm::mat4& viewProj, FUiAnim& anim,
                  FHudActions& out);
        // "Uplink" banner while the camera climbs.
        static void DrawUplink(ImDrawList* dl, const ImGuiViewport* vp, float alpha, float progress);
        // Width the console's right column takes (notifications move left of it).
        float RightInset() const { return rightInset_; }

    private:
        std::string cardKey_;     // what the detail card shows (kept while it fades out)
        float cardHeight_ = 0.0f; // last frame's card height: the window's hit area
        float rightInset_ = 0.0f;
    };
}
