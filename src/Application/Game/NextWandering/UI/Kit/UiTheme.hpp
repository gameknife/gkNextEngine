#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <imgui.h>

namespace NextWandering::Ui
{
    // Colour tokens (see docs/projects/nextwandering/nextwandering-ui-design.md §2.1). Every
    // screen takes its colours from here; nothing else writes IM_COL32 literals for UI chrome.
    namespace Col
    {
        // Near-opaque: UI blends in linear space, so a lighter alpha washes out over snow.
        constexpr ImU32 Plate = IM_COL32(13, 17, 22, 236);
        constexpr ImU32 PlateRaised = IM_COL32(24, 32, 42, 242);
        constexpr ImU32 Hairline = IM_COL32(255, 255, 255, 36);
        constexpr ImU32 Text = IM_COL32(233, 238, 242, 255);
        constexpr ImU32 Secondary = IM_COL32(192, 207, 220, 255); // secondary text over terrain
        constexpr ImU32 TextDim = IM_COL32(142, 154, 166, 255);
        constexpr ImU32 Amber = IM_COL32(255, 156, 26, 255);
        constexpr ImU32 Danger = IM_COL32(232, 68, 47, 255);
        constexpr ImU32 Nav = IM_COL32(113, 212, 255, 255);
        constexpr ImU32 Ok = IM_COL32(125, 216, 143, 255);
        constexpr ImU32 Shadow = IM_COL32(0, 0, 0, 200);
        constexpr ImU32 Ink = IM_COL32(12, 14, 18, 255); // text on an amber fill
        // Title-screen identity (wordmark, menu selection, the emblem's snowline): signal orange.
        constexpr ImU32 Brand = IM_COL32(255, 88, 24, 255);
        constexpr ImU32 Snow = IM_COL32(245, 248, 250, 255);

        // Site categories (map only, desaturated).
        constexpr ImU32 SiteGarage = IM_COL32(125, 216, 143, 255);
        constexpr ImU32 SiteLoad = IM_COL32(113, 212, 255, 255);
        constexpr ImU32 SiteDeliver = IM_COL32(255, 156, 26, 255);
        constexpr ImU32 SiteFuel = IM_COL32(242, 208, 75, 255);
    }

    // Font roles (design §2.3). Sizes are the 1080p reference; draw with Size(role) so they
    // follow the UI scale.
    enum class EFont : uint8_t
    {
        Body,    // 18: body text, lists (Latin + full CJK + icons)
        Bold,    // 21: titles, buttons, labels (condensed bold + bold CJK + icons)
        Heading, // 30: panel titles, the contract banner
        Numeral, // 64: speed and other big numbers (Latin/digits)
        Caption, // 14: English codes and units (Latin, upper case, spaced)
        Gamepad, // 28: custom gamepad hardware icon font (assets/fonts/gamepad-icons.ttf)
    };

    struct FFonts
    {
        ImFont* Body = nullptr;
        ImFont* Bold = nullptr;
        ImFont* Heading = nullptr;
        ImFont* Numeral = nullptr;
        ImFont* Caption = nullptr;
        ImFont* Gamepad = nullptr;
    };

    // Loads the five fonts into the ImGui atlas; call from OnInitUI after the base class.
    // `glyphTextUtf8` adds text (contract data) whose characters the bold CJK fonts must carry.
    void LoadFonts(float uiScale, const std::string& glyphTextUtf8);
    const FFonts& Fonts();
    ImFont* Font(EFont role);
    float BaseSize(EFont role);

#if IOS
    inline constexpr float interfaceMagnification = 1.25f;
#else
    inline constexpr float interfaceMagnification = 1.0f;
#endif

    // Fit the UI to the logical viewport and apply the platform magnification.
    void BeginFrame(const ImGuiViewport* viewport);
    float Scale();
    inline float Px(float referencePixels) { return referencePixels * Scale(); }
    inline float Size(EFont role) { return BaseSize(role) * Scale(); }

    ImU32 Alpha(ImU32 colour, float alpha);
    ImU32 Mix(ImU32 a, ImU32 b, float t);
}
