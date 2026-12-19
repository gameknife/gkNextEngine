#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiTheme.hpp"

#include "Modules/NextUI/FontAtlas.hpp"
#include "Modules/NextUI/IconsGamepad.hpp"

#include <algorithm>
#include <imgui_freetype.h>

namespace NextWandering::Ui
{
    namespace
    {
#include "Application/Game/NextWandering/UI/Kit/UiGlyphs.inl"

        constexpr const char* kRegular = "assets/fonts/Roboto-Regular.ttf";
        constexpr const char* kCondensed = "assets/fonts/Roboto-BoldCondensed.ttf";
        constexpr const char* kCjk = "assets/fonts/DroidSansFallback.ttf";

        FFonts GFonts{};
        float GScale = 1.0f;

        constexpr float kBaseSizes[] = {18.0f, 21.0f, 30.0f, 64.0f, 14.0f, 28.0f};

        ImFont* LoadCondensedWithCjk(float size, float density, const ImWchar* cjkRanges, bool icons)
        {
            ImFont* font = NextUI::LoadFont(NextUI::FFontRequest{
                .filePath = kCondensed,
                .pixelSize = size,
                .rasterizerDensity = density,
            });
            if (!font)
            {
                return nullptr;
            }
            if (icons)
            {
                NextUI::MergeFontAwesomeIcons(size, density);
                NextUI::MergeGamepadIcons(size, density);
            }
            ImFontConfig bold;
            bold.MergeMode = true;
            bold.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_Bold | ImGuiFreeTypeLoaderFlags_LightHinting;
            NextUI::LoadFont(NextUI::FFontRequest{
                .filePath = kCjk,
                .pixelSize = size,
                .glyphRanges = cjkRanges,
                .fontConfig = &bold,
                .rasterizerDensity = density,
            });
            return font;
        }

        // Roboto (supersampled) with the CJK fallback merged at one texel per pixel. A thin horizontal
        // stroke (一, the bars of 二 and 三) is one texel tall; supersampled, its quad is under a pixel tall,
        // and on lines that start half a pixel down (a 13.5 px line height) it falls between pixel centres and
        // the character vanishes. At one texel per pixel the quad always covers a pixel centre.
        ImFont* LoadBodyWithCjk(float size, float density)
        {
            ImFont* font = NextUI::LoadFont(NextUI::FFontRequest{
                .filePath = kRegular,
                .pixelSize = size,
                .rasterizerDensity = density,
                .warnOnFailure = false,
                .setAsDefault = true,
            });
            if (!font)
            {
                return NextUI::LoadDefaultUiFont(kCjk, size, density, true);
            }
            NextUI::MergeFontAwesomeIcons(size, density);
            NextUI::MergeGamepadIcons(size, density);
            ImFontConfig cjk;
            cjk.MergeMode = true;
            NextUI::LoadFont(NextUI::FFontRequest{
                .filePath = kCjk,
                .pixelSize = size,
                .includeChineseFull = true,
                .fontConfig = &cjk,
                .rasterizerDensity = 1.0f,
                .warnOnFailure = false,
            });
            return font;
        }
    }

    void LoadFonts(float uiScale, const std::string& glyphTextUtf8)
    {
        ImGuiIO& io = ImGui::GetIO();
        // Supersampled like NextDayz: crisp at 1080p and still sharp when the HUD scales up.
        const float density = std::max(uiScale, 1.35f);
        io.Fonts->FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;

        static ImVector<ImWchar> boldCjk;
        boldCjk.clear();
        {
            ImFontGlyphRangesBuilder builder;
            builder.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
            builder.AddText(kUiGlyphs);
            builder.AddText(glyphTextUtf8.c_str());
            builder.BuildRanges(&boldCjk);
        }

        GFonts.Body = LoadBodyWithCjk(kBaseSizes[0], density);
        GFonts.Bold = LoadCondensedWithCjk(kBaseSizes[1], density, boldCjk.Data, true);
        GFonts.Heading = LoadCondensedWithCjk(kBaseSizes[2], density, boldCjk.Data, false);
        GFonts.Numeral = NextUI::LoadFont(NextUI::FFontRequest{
            .filePath = kCondensed,
            .pixelSize = kBaseSizes[3],
            .rasterizerDensity = density,
        });
        GFonts.Caption = NextUI::LoadFont(NextUI::FFontRequest{
            .filePath = kCondensed,
            .pixelSize = kBaseSizes[4],
            .rasterizerDensity = density,
        });
        GFonts.Gamepad = NextUI::LoadFont(NextUI::FFontRequest{
            .filePath = FONT_ICON_FILE_NAME_GP,
            .pixelSize = kBaseSizes[5],
            .glyphRanges = NextUI::GetGamepadIconGlyphRanges(),
            .rasterizerDensity = density,
            .warnOnFailure = false,
        });

        ImFont* fallback = GFonts.Body ? GFonts.Body : io.FontDefault;
        if (!GFonts.Body) GFonts.Body = fallback;
        if (!GFonts.Bold) GFonts.Bold = GFonts.Body;
        if (!GFonts.Heading) GFonts.Heading = GFonts.Bold;
        if (!GFonts.Numeral) GFonts.Numeral = GFonts.Heading;
        if (!GFonts.Caption) GFonts.Caption = GFonts.Bold;
        if (!GFonts.Gamepad) GFonts.Gamepad = GFonts.Bold;
    }

    const FFonts& Fonts()
    {
        return GFonts;
    }

    ImFont* Font(EFont role)
    {
        ImFont* font = nullptr;
        switch (role)
        {
        case EFont::Body: font = GFonts.Body; break;
        case EFont::Bold: font = GFonts.Bold; break;
        case EFont::Heading: font = GFonts.Heading; break;
        case EFont::Numeral: font = GFonts.Numeral; break;
        case EFont::Caption: font = GFonts.Caption; break;
        case EFont::Gamepad: font = GFonts.Gamepad; break;
        }
        return font ? font : ImGui::GetFont();
    }

    float BaseSize(EFont role)
    {
        return kBaseSizes[static_cast<int>(role)];
    }

    void BeginFrame(const ImGuiViewport* viewport)
    {
        GScale = viewport ? std::clamp(viewport->Size.y / 1080.0f, 0.75f, 1.6f) * interfaceMagnification : 1.0f;
    }

    float Scale()
    {
        return GScale;
    }

    ImU32 Alpha(ImU32 colour, float alpha)
    {
        const float a = static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFFu) * std::clamp(alpha, 0.0f, 1.0f);
        return (colour & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a + 0.5f) << IM_COL32_A_SHIFT);
    }

    ImU32 Mix(ImU32 a, ImU32 b, float t)
    {
        const ImVec4 ca = ImGui::ColorConvertU32ToFloat4(a);
        const ImVec4 cb = ImGui::ColorConvertU32ToFloat4(b);
        const float k = std::clamp(t, 0.0f, 1.0f);
        return ImGui::ColorConvertFloat4ToU32(ImVec4(ca.x + (cb.x - ca.x) * k, ca.y + (cb.y - ca.y) * k,
                                                     ca.z + (cb.z - ca.z) * k, ca.w + (cb.w - ca.w) * k));
    }
}
