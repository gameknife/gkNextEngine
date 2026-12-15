#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiTheme.hpp"

#include <span>
#include <string_view>

#include <glm/glm.hpp>
#include <imgui.h>

namespace NextWandering::Ui
{
    // Drawing primitives of the NextWandering UI kit (design §3). All sizes are in reference
    // pixels at 1080p unless the name says otherwise; the functions apply Px() themselves.

    struct FPlateStyle
    {
        ImU32 Fill = Col::Plate;
        ImU32 Outline = 0;         // 0 = no outline
        ImU32 AccentBar = 0;       // 0 = no left accent bar
        float Chamfer = 10.0f;     // top-right and bottom-left corner cut
    };

    // Chamfered plate (screen-space rect, already scaled).
    void Plate(ImDrawList* dl, ImVec2 min, ImVec2 max, float alpha, const FPlateStyle& style = {});

    // Fade out beyond the content bounds, in screen pixels.
    void Scrim(ImDrawList* dl, ImVec2 min, ImVec2 max, float feather, float alpha);

    ImVec2 Measure(EFont role, std::string_view text, float sizeScale = 1.0f);
    // Text in a font role; returns the advance width. `shadow` adds a thin dark contour for text over scenery.
    float Text(ImDrawList* dl, EFont role, ImVec2 pos, ImU32 colour, std::string_view text, float alpha,
               bool shadow = false, float sizeScale = 1.0f);
    // Wrapped text; returns its height. Lines break at spaces and between Chinese characters (closing
    // punctuation stays on its line), so a Latin code like "N-017" never drags the rest of a sentence to the
    // next line. `visibleBytes` draws only a prefix (typed-out text) on the full text's line breaks.
    float TextWrapped(ImDrawList* dl, EFont role, ImVec2 pos, ImU32 colour, std::string_view text, float wrapWidth,
                      float alpha, float sizeScale = 1.0f, size_t visibleBytes = std::string_view::npos);
    // Height TextWrapped would take.
    float WrappedHeight(EFont role, std::string_view text, float wrapWidth, float sizeScale = 1.0f);
    // Upper-case Latin caption with widened letter spacing (codes such as "CN171-11"); returns width.
    float Caption(ImDrawList* dl, ImVec2 pos, ImU32 colour, std::string_view text, float alpha);
    float CaptionWidth(std::string_view text);

    // Keycap: a small raised square with the key's label; returns its width.
    float Keycap(ImDrawList* dl, ImVec2 pos, std::string_view key, float alpha, bool active = false);
    float KeycapWidth(std::string_view key);
    // "[key] action" pair; returns the total width.
    float KeyHint(ImDrawList* dl, ImVec2 pos, std::string_view key, std::string_view action, float alpha,
                  ImU32 actionColour = Col::Text);
    float KeyHintWidth(std::string_view key, std::string_view action);

    // A row of key hints, e.g. [Space] 暂停   [F8] 步行勘路.
    struct FKeyHintItem
    {
        std::string_view Key;
        std::string_view Action;
    };
    float KeyStripWidth(std::span<const FKeyHintItem> items);
    // Centred on `centreX`, top at `top`; `backing` puts it on a plate (over the bright scene).
    void KeyStrip(ImDrawList* dl, float centreX, float top, std::span<const FKeyHintItem> items, float alpha,
                  bool backing = true);

    // Segmented meter in a screen rect.
    void SegmentMeter(ImDrawList* dl, ImVec2 min, ImVec2 max, float value, int segments, ImU32 fill, float alpha,
                      ImU32 empty = IM_COL32(255, 255, 255, 30));

    // Chinese title with a small English code after it; returns the line height.
    float SectionTitle(ImDrawList* dl, ImVec2 pos, std::string_view title, std::string_view code, float alpha,
                       ImU32 colour = Col::Text);

    // 45-degree warning stripes with centred text.
    void HazardBanner(ImDrawList* dl, ImVec2 min, ImVec2 max, std::string_view text, ImU32 stripe, float alpha);

    // FontAwesome glyph (UTF-8, e.g. ICON_FA_WAREHOUSE) in the bold font, centred on `centre`.
    void Icon(ImDrawList* dl, ImVec2 centre, std::string_view glyph, ImU32 colour, float alpha, float sizeScale = 1.0f);

    // World -> screen through a view-projection (false when behind the camera or far off screen).
    bool Project(const glm::vec3& world, const glm::mat4& viewProj, const ImGuiViewport* vp, ImVec2& out,
                 float margin = 1.05f);
}
