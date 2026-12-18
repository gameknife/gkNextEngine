#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Modules/NextUI/IconsGamepad.hpp"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <iterator>
#include <string>
#include <vector>

namespace NextWandering::Ui
{
    namespace
    {
        // One UTF-8 code point at `i`; advances `i` past it.
        unsigned DecodeUtf8(std::string_view s, size_t& i)
        {
            const auto lead = static_cast<unsigned char>(s[i]);
            const size_t n = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
            unsigned c = n == 1 ? lead : n == 2 ? (lead & 0x1Fu) : n == 3 ? (lead & 0x0Fu) : (lead & 0x07u);
            for (size_t k = 1; k < n && i + k < s.size(); ++k)
            {
                c = (c << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
            }
            i = std::min(s.size(), i + n);
            return c;
        }

        // Characters a line may break before or after without a space.
        bool Ideographic(unsigned c)
        {
            return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) ||
                   (c >= 0xFF00 && c <= 0xFFEF) || c == 0x2014 || c == 0x2026 || c == 0x00B7;
        }

        // Closing punctuation stays at the end of the line before it; opening punctuation with what follows.
        bool NoLineStart(unsigned c)
        {
            constexpr std::u32string_view closing = U"，。、；：？！）」』】》〉”’…—·,.;:?!)]%";
            return closing.find(static_cast<char32_t>(c)) != std::u32string_view::npos;
        }

        bool NoLineEnd(unsigned c)
        {
            constexpr std::u32string_view opening = U"（「『【《〈“‘([";
            return opening.find(static_cast<char32_t>(c)) != std::u32string_view::npos;
        }

        std::vector<std::string_view> WrapLines(EFont role, std::string_view text, float wrapWidth, float sizeScale)
        {
            std::vector<std::string_view> lines;
            ImFont* font = Font(role);
            const float size = Size(role) * sizeScale;
            ImFontBaked* baked = font->GetFontBaked(size);
            const float scale = baked->Size > 0.0f ? size / baked->Size : 1.0f;
            size_t start = 0;
            size_t breakAt = 0; // last place this line may end; not past `start` means none yet
            float width = 0.0f;
            float widthAtBreak = 0.0f;
            unsigned prev = 0;
            const auto emit = [&](size_t end)
            {
                while (end > start && text[end - 1] == ' ') --end;
                lines.push_back(text.substr(start, end - start));
            };
            size_t i = 0;
            while (i < text.size())
            {
                const size_t at = i;
                const unsigned c = DecodeUtf8(text, i);
                if (c == '\n')
                {
                    emit(at);
                    start = i;
                    width = 0.0f;
                    prev = 0;
                    continue;
                }
                if (at > start && c != ' ' &&
                    (prev == ' ' || ((Ideographic(c) || Ideographic(prev)) && !NoLineStart(c) && !NoLineEnd(prev))))
                {
                    breakAt = at;
                    widthAtBreak = width;
                }
                const float advance = baked->GetCharAdvance(static_cast<ImWchar>(c)) * scale;
                if (c != ' ' && at > start && width + advance > wrapWidth)
                {
                    const bool atBreak = breakAt > start;
                    const size_t end = atBreak ? breakAt : at;
                    width = atBreak ? width - widthAtBreak : 0.0f;
                    emit(end);
                    start = end;
                }
                width += advance;
                prev = c;
            }
            emit(text.size());
            return lines;
        }
    }

    void Plate(ImDrawList* dl, ImVec2 min, ImVec2 max, float alpha, const FPlateStyle& style)
    {
        const float c = std::min({Px(style.Chamfer), (max.x - min.x) * 0.3f, (max.y - min.y) * 0.3f});
        const ImVec2 pts[6] = {
            {min.x, min.y}, {max.x - c, min.y}, {max.x, min.y + c}, {max.x, max.y}, {min.x + c, max.y}, {min.x, max.y - c},
        };
        dl->AddConvexPolyFilled(pts, 6, Alpha(style.Fill, alpha));
        if (style.Outline != 0)
        {
            dl->AddPolyline(pts, 6, Alpha(style.Outline, alpha), ImDrawFlags_Closed, std::max(1.0f, Px(1.0f)));
        }
        if (style.AccentBar != 0)
        {
            const float w = std::max(2.0f, Px(3.0f));
            dl->AddRectFilled(ImVec2(min.x, min.y), ImVec2(min.x + w, max.y - c), Alpha(style.AccentBar, alpha));
        }
    }

    void Scrim(ImDrawList* dl, ImVec2 min, ImVec2 max, float feather, float alpha)
    {
        // Sample a smooth falloff on both axes. Four corner colours alone give
        // diagonal seams where ImGui splits each gradient quad into triangles.
        constexpr int steps = 5;
        constexpr int count = steps * 2 + 2;
        float offsets[count];
        float weights[count];
        for (int i = 0; i <= steps; ++i)
        {
            const float t = static_cast<float>(i) / steps;
            offsets[i] = -(1.0f - t) * feather;
            offsets[count - i - 1] = -offsets[i];
            weights[i] = weights[count - i - 1] = t * t * (3.0f - 2.0f * t);
        }
        auto point = [&](int x, int y)
        {
            return ImVec2((x <= steps ? min.x : max.x) + offsets[x], (y <= steps ? min.y : max.y) + offsets[y]);
        };
        auto colour = [&](int x, int y) { return Alpha(Col::Plate, alpha * weights[x] * weights[y]); };
        const ImVec2 lo = dl->GetClipRectMin();
        const ImVec2 hi = dl->GetClipRectMax();
        for (int y = 0; y < count - 1; ++y)
        {
            for (int x = 0; x < count - 1; ++x)
            {
                const ImVec2 p = point(x, y);
                const ImVec2 q = point(x + 1, y + 1);
                if (q.x > lo.x && q.y > lo.y && p.x < hi.x && p.y < hi.y)
                {
                    dl->AddRectFilledMultiColor(p, q, colour(x, y), colour(x + 1, y), colour(x + 1, y + 1), colour(x, y + 1));
                }
            }
        }
    }

    ImVec2 Measure(EFont role, std::string_view text, float sizeScale)
    {
        ImFont* font = Font(role);
        return font->CalcTextSizeA(Size(role) * sizeScale, FLT_MAX, 0.0f, text.data(), text.data() + text.size());
    }

    float Text(ImDrawList* dl, EFont role, ImVec2 pos, ImU32 colour, std::string_view text, float alpha, bool shadow,
               float sizeScale)
    {
        if (text.empty())
        {
            return 0.0f;
        }
        ImFont* font = Font(role);
        const float size = Size(role) * sizeScale;
        if (shadow)
        {
            const float o = std::max(1.0f, std::round(Px(1.0f)));
            const ImVec2 offsets[] = {{-o, 0}, {o, 0}, {0, -o}, {0, o}};
            for (ImVec2 offset : offsets)
            {
                dl->AddText(font, size, ImVec2(pos.x + offset.x, pos.y + offset.y), Alpha(Col::Ink, alpha),
                            text.data(), text.data() + text.size());
            }
        }
        dl->AddText(font, size, pos, Alpha(colour, alpha), text.data(), text.data() + text.size());
        return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.data(), text.data() + text.size()).x;
    }

    float TextWrapped(ImDrawList* dl, EFont role, ImVec2 pos, ImU32 colour, std::string_view text, float wrapWidth,
                      float alpha, float sizeScale, size_t visibleBytes)
    {
        if (text.empty())
        {
            return 0.0f;
        }
        ImFont* font = Font(role);
        const float size = Size(role) * sizeScale;
        const std::vector<std::string_view> lines = WrapLines(role, text, wrapWidth, sizeScale);
        float y = pos.y;
        for (std::string_view line : lines)
        {
            const size_t offset = static_cast<size_t>(line.data() - text.data());
            if (offset >= visibleBytes) break;
            const size_t n = std::min(line.size(), visibleBytes - offset);
            if (n > 0)
            {
                dl->AddText(font, size, ImVec2(pos.x, y), Alpha(colour, alpha), line.data(), line.data() + n);
            }
            y += size;
        }
        return size * static_cast<float>(lines.size());
    }

    float WrappedHeight(EFont role, std::string_view text, float wrapWidth, float sizeScale)
    {
        if (text.empty())
        {
            return 0.0f;
        }
        return Size(role) * sizeScale * static_cast<float>(WrapLines(role, text, wrapWidth, sizeScale).size());
    }

    namespace
    {
        constexpr float kCaptionTracking = 1.6f;

        std::string Upper(std::string_view text)
        {
            std::string out(text);
            for (char& ch : out)
            {
                ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            }
            return out;
        }
    }

    float CaptionWidth(std::string_view text)
    {
        const std::string upper = Upper(text);
        ImFont* font = Font(EFont::Caption);
        const float size = Size(EFont::Caption);
        float w = 0.0f;
        for (char ch : upper)
        {
            w += font->CalcTextSizeA(size, FLT_MAX, 0.0f, &ch, &ch + 1).x + Px(kCaptionTracking);
        }
        return std::max(0.0f, w - Px(kCaptionTracking));
    }

    float Caption(ImDrawList* dl, ImVec2 pos, ImU32 colour, std::string_view text, float alpha)
    {
        const std::string upper = Upper(text);
        ImFont* font = Font(EFont::Caption);
        const float size = Size(EFont::Caption);
        float x = pos.x;
        for (char ch : upper)
        {
            dl->AddText(font, size, ImVec2(x, pos.y), Alpha(colour, alpha), &ch, &ch + 1);
            x += font->CalcTextSizeA(size, FLT_MAX, 0.0f, &ch, &ch + 1).x + Px(kCaptionTracking);
        }
        return std::max(0.0f, x - pos.x - Px(kCaptionTracking));
    }

    namespace
    {
        // Authentic matte-grey controller button cap palette (Xbox-style dark charcoal body,
        // subtle metallic grey bevel rim, hardware-accurate legend colors).
        constexpr ImU32 kPadCapFill = IM_COL32(44, 49, 57, 250);
        constexpr ImU32 kPadCapActive = IM_COL32(62, 69, 80, 252);
        constexpr ImU32 kPadRing = IM_COL32(146, 156, 170, 236);
        constexpr ImU32 kPadShadow = IM_COL32(6, 9, 14, 175);
        constexpr ImU32 kPadNeutral = IM_COL32(234, 240, 246, 255);
        constexpr ImU32 kPadGreen = IM_COL32(94, 214, 108, 255);   // A
        constexpr ImU32 kPadRed = IM_COL32(242, 92, 84, 255);      // B
        constexpr ImU32 kPadBlue = IM_COL32(78, 168, 255, 255);    // X
        constexpr ImU32 kPadYellow = IM_COL32(248, 198, 52, 255);  // Y

        struct FPadGlyphLayers
        {
            const char* Bg = nullptr;
            const char* Ring = nullptr;
            const char* Fg = nullptr;
            ImU32 FgColour = kPadNeutral;
        };

        std::string_view TrimSpaces(std::string_view s)
        {
            while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
            while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
            return s;
        }

        FPadGlyphLayers ResolvePadGlyph(std::string_view token)
        {
            if (token == "A") return {ICON_GP_CIRCLE_BG, ICON_GP_CIRCLE_RING, ICON_GP_A_FG, kPadGreen};
            if (token == "B") return {ICON_GP_CIRCLE_BG, ICON_GP_CIRCLE_RING, ICON_GP_B_FG, kPadRed};
            if (token == "X") return {ICON_GP_CIRCLE_BG, ICON_GP_CIRCLE_RING, ICON_GP_X_FG, kPadBlue};
            if (token == "Y") return {ICON_GP_CIRCLE_BG, ICON_GP_CIRCLE_RING, ICON_GP_Y_FG, kPadYellow};
            if (token == "D-PAD" || token == "DPAD") return {ICON_GP_DPAD_BG, ICON_GP_DPAD_RING, ICON_GP_DPAD_FG, kPadNeutral};
            if (token == "DPAD_UP" || token == "UP") return {ICON_GP_DPAD_BG, ICON_GP_DPAD_RING, ICON_GP_DPAD_UP_FG, kPadNeutral};
            if (token == "DPAD_DOWN" || token == "DOWN") return {ICON_GP_DPAD_BG, ICON_GP_DPAD_RING, ICON_GP_DPAD_DOWN_FG, kPadNeutral};
            if (token == "DPAD_LEFT" || token == "LEFT") return {ICON_GP_DPAD_BG, ICON_GP_DPAD_RING, ICON_GP_DPAD_LEFT_FG, kPadNeutral};
            if (token == "DPAD_RIGHT" || token == "RIGHT") return {ICON_GP_DPAD_BG, ICON_GP_DPAD_RING, ICON_GP_DPAD_RIGHT_FG, kPadNeutral};
            if (token == "DPAD_UD") return {ICON_GP_DPAD_BG, ICON_GP_DPAD_RING, ICON_GP_DPAD_UD_FG, kPadNeutral};
            if (token == "DPAD_LR") return {ICON_GP_DPAD_BG, ICON_GP_DPAD_RING, ICON_GP_DPAD_LR_FG, kPadNeutral};
            if (token == "LB") return {ICON_GP_LB_BG, ICON_GP_LB_RING, ICON_GP_LB_FG, kPadNeutral};
            if (token == "RB") return {ICON_GP_RB_BG, ICON_GP_RB_RING, ICON_GP_RB_FG, kPadNeutral};
            if (token == "LT") return {ICON_GP_LT_BG, ICON_GP_LT_RING, ICON_GP_LT_FG, kPadNeutral};
            if (token == "RT") return {ICON_GP_RT_BG, ICON_GP_RT_RING, ICON_GP_RT_FG, kPadNeutral};
            if (token == "LS") return {ICON_GP_STICK_BG, ICON_GP_STICK_RING, ICON_GP_LS_FG, kPadNeutral};
            if (token == "RS") return {ICON_GP_STICK_BG, ICON_GP_STICK_RING, ICON_GP_RS_FG, kPadNeutral};
            if (token == "L3") return {ICON_GP_STICK_BG, ICON_GP_STICK_CLICK_RING, ICON_GP_L3_FG, kPadNeutral};
            if (token == "R3") return {ICON_GP_STICK_BG, ICON_GP_STICK_CLICK_RING, ICON_GP_R3_FG, kPadNeutral};
            if (token == "VIEW") return {ICON_GP_SYS_BG, ICON_GP_SYS_RING, ICON_GP_VIEW_FG, kPadNeutral};
            if (token == "START" || token == "MENU") return {ICON_GP_SYS_BG, ICON_GP_SYS_RING, ICON_GP_MENU_FG, kPadNeutral};
            return {};
        }

        float PadFontSizeForHeight(float height)
        {
            // Circle cap spans 816/1000 of the glyph EM square, so 28/24 maps a 24px box cleanly.
            return Px(height) * (28.0f / 24.0f);
        }

        float PadTokenWidth(std::string_view token, float height)
        {
            const float iconSize = PadFontSizeForHeight(height);
            const FPadGlyphLayers layers = ResolvePadGlyph(token);
            if (layers.Bg)
            {
                ImFont* font = Font(EFont::Gamepad);
                return font->CalcTextSizeA(iconSize, FLT_MAX, 0.0f, layers.Bg).x;
            }
            const float textScale = 0.78f * (height / 24.0f);
            return std::max(Px(height), Measure(EFont::Bold, token, textScale).x + Px(12.0f * (height / 24.0f)));
        }

        float DrawPadToken(ImDrawList* dl, ImVec2 pos, std::string_view token, float alpha, float height, bool active)
        {
            const float h = Px(height);
            const float iconSize = PadFontSizeForHeight(height);
            const FPadGlyphLayers layers = ResolvePadGlyph(token);
            if (layers.Bg)
            {
                ImFont* font = Font(EFont::Gamepad);
                const float w = font->CalcTextSizeA(iconSize, FLT_MAX, 0.0f, layers.Bg).x;
                const ImVec2 gp(pos.x, pos.y + (h - iconSize) * 0.5f);
                const float shadowOff = std::max(1.0f, Px(1.2f));
                dl->AddText(font, iconSize, ImVec2(gp.x, gp.y + shadowOff), Alpha(kPadShadow, alpha), layers.Bg);
                dl->AddText(font, iconSize, gp, Alpha(active ? kPadCapActive : kPadCapFill, alpha), layers.Bg);
                if (layers.Ring)
                {
                    dl->AddText(font, iconSize, gp, Alpha(kPadRing, alpha), layers.Ring);
                }
                if (layers.Fg)
                {
                    dl->AddText(font, iconSize, gp, Alpha(layers.FgColour, alpha), layers.Fg);
                }
                return w;
            }
            // Fallback for any non-icon token: neutral matte charcoal pill with metallic border.
            const float textScale = 0.78f * (height / 24.0f);
            const ImVec2 ts = Measure(EFont::Bold, token, textScale);
            const float w = std::max(h, ts.x + Px(12.0f * (height / 24.0f)));
            const float r = h * 0.5f;
            dl->AddRectFilled(ImVec2(pos.x, pos.y + Px(1.0f)), ImVec2(pos.x + w, pos.y + h + Px(1.0f)),
                              Alpha(kPadShadow, alpha), r);
            dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), Alpha(active ? kPadCapActive : kPadCapFill, alpha), r);
            dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), Alpha(kPadRing, alpha), r, 0, std::max(1.0f, Px(1.2f)));
            Text(dl, EFont::Bold, ImVec2(pos.x + (w - ts.x) * 0.5f, pos.y + (h - ts.y) * 0.5f), kPadNeutral, token, alpha,
                 false, textScale);
            return w;
        }
    }

    float PadPromptWidth(std::string_view spec, float height)
    {
        if (spec.empty()) return 0.0f;
        const float sepScale = 0.80f * (height / 24.0f);
        const float sepPad = Px(2.5f * (height / 24.0f));
        float total = 0.0f;
        size_t i = 0;
        while (i < spec.size())
        {
            const size_t next = spec.find_first_of("+/", i);
            const std::string_view token = TrimSpaces(next == spec.npos ? spec.substr(i) : spec.substr(i, next - i));
            if (!token.empty())
            {
                total += PadTokenWidth(token, height);
            }
            if (next == spec.npos) break;
            const std::string_view sep = spec.substr(next, 1);
            total += sepPad + Measure(EFont::Bold, sep, sepScale).x + sepPad;
            i = next + 1;
        }
        return total;
    }

    float PadPrompt(ImDrawList* dl, ImVec2 pos, std::string_view spec, float alpha, float height, bool active)
    {
        if (spec.empty() || alpha <= 0.0f) return 0.0f;
        const float h = Px(height);
        const float sepScale = 0.80f * (height / 24.0f);
        const float sepPad = Px(2.5f * (height / 24.0f));
        float x = pos.x;
        size_t i = 0;
        while (i < spec.size())
        {
            const size_t next = spec.find_first_of("+/", i);
            const std::string_view token = TrimSpaces(next == spec.npos ? spec.substr(i) : spec.substr(i, next - i));
            if (!token.empty())
            {
                x += DrawPadToken(dl, ImVec2(x, pos.y), token, alpha, height, active);
            }
            if (next == spec.npos) break;
            const std::string_view sep = spec.substr(next, 1);
            const ImVec2 ss = Measure(EFont::Bold, sep, sepScale);
            x += sepPad;
            Text(dl, EFont::Bold, ImVec2(x, pos.y + (h - ss.y) * 0.5f), Col::Secondary, sep, alpha, true, sepScale);
            x += ss.x + sepPad;
            i = next + 1;
        }
        return x - pos.x;
    }

    // Explicit mappings override the common gameplay shortcuts.
    static std::string_view PadBadge(std::string_view key)
    {
        if (!GamepadHints) return {};
        if (const auto split = key.find('@'); split != key.npos) return key.substr(split + 1);
        if (key == "Enter" || key == "T") return "A";
        if (key == "Esc" || key == "P") return "B";
        if (key == "E") return "Y";
        if (key == "C") return "X";
        if (key == "F") return "RB";
        if (key == "G") return "LB";
        if (key == "M") return "VIEW";
        if (key == "W") return "RT";
        return {};
    }

    // Existing mission text also embeds shortcuts. Match action phrases, leaving gear
    // letters, vehicle identifiers and quantities (e.g. 600 L) untouched.
    void AdaptGameplayHints(std::string& line)
    {
        if (!GamepadHints || line.empty()) return;
        static constexpr std::pair<std::string_view, std::string_view> hints[] = {
            {"按 Esc", "按 START"}, {"Esc 菜单", "START 菜单"}, {"Esc 救援", "START 菜单救援"},
            {"按 P 解除", "按 B 解除"}, {"按 Enter 查看交班", "在暂停菜单查看交班"},
            {"按 Enter 接管", "按 A 接管"}, {"按 M", "按 VIEW"}, {"M 换车", "VIEW 换车"},
            {"M 接管", "VIEW 接管"}, {"M 全图", "VIEW 全图"}, {"M 调度台", "VIEW 调度台"},
            {"W 前进", "RT 前进"}, {"A / D 转向", "LS 转向"}, {"S 制动", "LT 制动"},
            {"E 下车", "Y 下车"}, {"按 T", "按 A"}, {"T 装件", "A 装件"},
            {"按 C", "按 X"}, {"C 切换视角", "X 切换视角"}, {"C 对位视角", "X 对位视角"},
            {"F 绞收", "RB 绞收"}, {"G 脱钩", "LB 脱钩"},
            {"按 Q", "按十字键左"}, {"Q 全驱", "十字键左 全驱"},
            {"按 X 锁差速", "按十字键右 锁差速"}, {"X 锁差速", "十字键右 锁差速"}, {"X 差速锁", "十字键右 差速锁"},
            {"按 1 切低挡", "用十字键上下切低挡"}, {"按 1 换低速挡", "用十字键上下换低速挡"}
        };
        for (const auto& [from, to] : hints)
            if (const auto pos = line.find(from); pos != line.npos) line.replace(pos, from.size(), to);
    }

    static float KeyboardWidth(std::string_view key)
    {
        return std::max(Px(24.0f), Measure(EFont::Bold, key, 0.82f).x + Px(12.0f));
    }

    float KeycapWidth(std::string_view key)
    {
        const auto badge = PadBadge(key);
        if (!badge.empty()) return PadPromptWidth(badge, 24.0f);
        if (key.starts_with("@") || GamepadHints) return 0.f;
        return KeyboardWidth(key.substr(0, key.find('@')));
    }

    float Keycap(ImDrawList* dl, ImVec2 pos, std::string_view key, float alpha, bool active)
    {
        const float total = KeycapWidth(key);
        if (total == 0.f) return 0.f;
        const auto badge = PadBadge(key);
        if (!badge.empty())
        {
            return PadPrompt(dl, pos, badge, alpha, 24.0f, active);
        }
        key = key.substr(0, key.find('@'));
        const float w = KeyboardWidth(key);
        const float h = Px(24.0f);
        const ImVec2 max(pos.x + w, pos.y + h);
        const float r = Px(3.0f);
        dl->AddRectFilled(ImVec2(pos.x, pos.y + Px(2.0f)), ImVec2(max.x, max.y + Px(2.0f)),
                          Alpha(IM_COL32(0, 0, 0, 150), alpha), r);
        dl->AddRectFilled(pos, max, Alpha(active ? Col::Amber : IM_COL32(226, 232, 238, 240), alpha), r);
        const ImVec2 ts = Measure(EFont::Bold, key, 0.82f);
        dl->AddText(Font(EFont::Bold), Size(EFont::Bold) * 0.82f,
                    ImVec2(pos.x + (w - ts.x) * 0.5f, pos.y + (h - ts.y) * 0.5f), Alpha(Col::Ink, alpha),
                    key.data(), key.data() + key.size());
        return total;
    }

    float KeyHintWidth(std::string_view key, std::string_view action)
    {
        if (!KeycapWidth(key)) return 0.f;
        return KeycapWidth(key) + Px(7.0f) + Measure(EFont::Body, action).x;
    }

    float KeyHint(ImDrawList* dl, ImVec2 pos, std::string_view key, std::string_view action, float alpha,
                  ImU32 actionColour)
    {
        const float kw = Keycap(dl, pos, key, alpha);
        if (!kw) return 0.f;
        const ImVec2 ts = Measure(EFont::Body, action);
        const float tw = Text(dl, EFont::Body, ImVec2(pos.x + kw + Px(7.0f), pos.y + (Px(24.0f) - ts.y) * 0.5f),
                              actionColour, action, alpha, true);
        return kw + Px(7.0f) + tw;
    }

    namespace
    {
        constexpr float kKeyStripGap = 22.0f;
    }

    float KeyStripWidth(std::span<const FKeyHintItem> items)
    {
        float w = 0.0f;
        for (const FKeyHintItem& item : items)
        {
            w += KeyHintWidth(item.Key, item.Action);
        }
        return w + Px(kKeyStripGap) * static_cast<float>(items.empty() ? 0 : items.size() - 1);
    }

    void KeyStrip(ImDrawList* dl, float centreX, float top, std::span<const FKeyHintItem> items, float alpha, bool backing)
    {
        if (items.empty() || alpha <= 0.0f)
        {
            return;
        }
        const float w = KeyStripWidth(items);
        float x = centreX - w * 0.5f;
        if (backing)
        {
            Plate(dl, ImVec2(x - Px(12.0f), top - Px(6.0f)), ImVec2(x + w + Px(12.0f), top + Px(30.0f)), alpha,
                  FPlateStyle{.Chamfer = 8.0f});
        }
        for (const FKeyHintItem& item : items)
        {
            x += KeyHint(dl, ImVec2(x, top), item.Key, item.Action, alpha, backing ? Col::TextDim : Col::Secondary) + Px(kKeyStripGap);
        }
    }

    void SegmentMeter(ImDrawList* dl, ImVec2 min, ImVec2 max, float value, int segments, ImU32 fill, float alpha,
                      ImU32 empty)
    {
        segments = std::max(1, segments);
        const float gap = std::max(1.0f, Px(3.0f));
        const float w = (max.x - min.x - gap * static_cast<float>(segments - 1)) / static_cast<float>(segments);
        const float v = std::clamp(value, 0.0f, 1.0f) * static_cast<float>(segments);
        // Parallelogram segments, slanted like the plates' chamfer.
        const float slant = std::min(w * 0.35f, (max.y - min.y) * 0.45f);
        for (int i = 0; i < segments; ++i)
        {
            const float x0 = min.x + static_cast<float>(i) * (w + gap);
            const float x1 = x0 + w;
            const float f = std::clamp(v - static_cast<float>(i), 0.0f, 1.0f);
            const ImVec2 quad[4] = {{x0 + slant, min.y}, {x1, min.y}, {x1 - slant, max.y}, {x0, max.y}};
            dl->AddConvexPolyFilled(quad, 4, Alpha(empty, alpha));
            if (f > 0.0f)
            {
                const float xf = x0 + (x1 - x0) * f;
                const ImVec2 part[4] = {{std::min(x0 + slant, xf), min.y}, {xf, min.y}, {std::max(x0, xf - slant), max.y},
                                        {x0, max.y}};
                dl->AddConvexPolyFilled(part, 4, Alpha(fill, alpha));
            }
        }
    }

    float SectionTitle(ImDrawList* dl, ImVec2 pos, std::string_view title, std::string_view code, float alpha,
                       ImU32 colour)
    {
        const ImVec2 ts = Measure(EFont::Bold, title);
        Text(dl, EFont::Bold, pos, colour, title, alpha, true);
        if (!code.empty())
        {
            const float ch = Measure(EFont::Caption, "A").y;
            Caption(dl, ImVec2(pos.x + ts.x + Px(10.0f), pos.y + ts.y - ch - Px(2.0f)), Col::TextDim, code, alpha);
        }
        return ts.y;
    }

    void HazardBanner(ImDrawList* dl, ImVec2 min, ImVec2 max, std::string_view text, ImU32 stripe, float alpha)
    {
        dl->AddRectFilled(min, max, Alpha(IM_COL32(10, 10, 12, 220), alpha));
        const float h = max.y - min.y;
        const float band = Px(5.0f);
        dl->PushClipRect(min, ImVec2(max.x, min.y + band), true);
        for (float x = min.x - h; x < max.x + h; x += Px(14.0f))
        {
            dl->AddQuadFilled(ImVec2(x, min.y + band), ImVec2(x + Px(7.0f), min.y + band), ImVec2(x + Px(7.0f) + band, min.y),
                              ImVec2(x + band, min.y), Alpha(stripe, alpha));
        }
        dl->PopClipRect();
        dl->PushClipRect(ImVec2(min.x, max.y - band), max, true);
        for (float x = min.x - h; x < max.x + h; x += Px(14.0f))
        {
            dl->AddQuadFilled(ImVec2(x, max.y), ImVec2(x + Px(7.0f), max.y), ImVec2(x + Px(7.0f) + band, max.y - band),
                              ImVec2(x + band, max.y - band), Alpha(stripe, alpha));
        }
        dl->PopClipRect();
        const ImVec2 ts = Measure(EFont::Bold, text);
        Text(dl, EFont::Bold, ImVec2((min.x + max.x - ts.x) * 0.5f, (min.y + max.y - ts.y) * 0.5f), stripe, text, alpha);
    }

    void Icon(ImDrawList* dl, ImVec2 centre, std::string_view glyph, ImU32 colour, float alpha, float sizeScale)
    {
        const ImVec2 ts = Measure(EFont::Bold, glyph, sizeScale);
        dl->AddText(Font(EFont::Bold), Size(EFont::Bold) * sizeScale, ImVec2(centre.x - ts.x * 0.5f, centre.y - ts.y * 0.5f),
                    Alpha(colour, alpha), glyph.data(), glyph.data() + glyph.size());
    }

    namespace
    {
        // Advance of one code point at a drawn size.
        float Advance(ImFont* font, float size, unsigned c)
        {
            ImFontBaked* baked = font->GetFontBaked(size);
            const float scale = baked->Size > 0.0f ? size / baked->Size : 1.0f;
            return baked->GetCharAdvance(static_cast<ImWchar>(c)) * scale;
        }
    }

    float TrackedWidth(EFont role, std::string_view text, float tracking, float sizeScale)
    {
        ImFont* font = Font(role);
        const float size = Size(role) * sizeScale;
        float w = 0.0f;
        int count = 0;
        for (size_t i = 0; i < text.size();)
        {
            w += Advance(font, size, DecodeUtf8(text, i));
            ++count;
        }
        return w + tracking * size * static_cast<float>(std::max(0, count - 1));
    }

    float Tracked(ImDrawList* dl, EFont role, ImVec2 pos, ImU32 colour, std::string_view text, float alpha,
                  float tracking, float sizeScale, bool shadow)
    {
        ImFont* font = Font(role);
        const float size = Size(role) * sizeScale;
        const float o = std::max(1.0f, std::round(Px(1.0f)));
        float x = pos.x;
        for (size_t i = 0; i < text.size();)
        {
            const size_t at = i;
            const unsigned c = DecodeUtf8(text, i);
            const char* begin = text.data() + at;
            const char* end = text.data() + i;
            if (shadow)
            {
                const ImU32 ink = Alpha(Col::Ink, alpha * 0.55f);
                dl->AddText(font, size, ImVec2(x, pos.y + o), ink, begin, end);
                dl->AddText(font, size, ImVec2(x + o, pos.y), ink, begin, end);
            }
            dl->AddText(font, size, ImVec2(x, pos.y), Alpha(colour, alpha), begin, end);
            x += Advance(font, size, c) + tracking * size;
        }
        return text.empty() ? 0.0f : x - pos.x - tracking * size;
    }

    namespace
    {
#include "Application/Game/NextWandering/UI/Kit/UiBrandLogo.inl"

        // Concave fill for the brand shapes: anti-aliased, transformed from SVG space.
        void BrandFill(ImDrawList* dl, const ImVec2* points, int count, ImVec2 origin, ImVec2 offset, float scale, ImU32 col)
        {
            ImVec2 buffer[96];
            count = std::min(count, static_cast<int>(std::size(buffer)));
            for (int i = 0; i < count; ++i)
            {
                buffer[i] = ImVec2(offset.x + (points[i].x - origin.x) * scale, offset.y + (points[i].y - origin.y) * scale);
            }
            dl->AddConcavePolyFilled(buffer, count, col);
        }
    }

    float EngineLogo(ImDrawList* dl, ImVec2 centre, float width, ImU32 colour, float alpha, bool markOnly)
    {
        if (alpha <= 0.0f || width <= 0.0f) return 0.0f;
        const ImVec4 b = markOnly ? kBrandIconBounds
                                  : ImVec4(kBrandIconBounds.x, std::min(kBrandIconBounds.y, kBrandWordBounds.y),
                                           kBrandWordBounds.z, std::max(kBrandIconBounds.w, kBrandWordBounds.w));
        const float scale = width / (b.z - b.x);
        const float height = (b.w - b.y) * scale;
        const ImVec2 origin(b.x, b.y);
        const ImVec2 offset(centre.x - width * 0.5f, centre.y - height * 0.5f);
        const ImU32 col = Alpha(colour, alpha);
        for (const FBrandPolygon& p : kBrandIconSolid) BrandFill(dl, p.Points, p.Count, origin, offset, scale, col);
        // The outlined shape: its band in exact (aliased) quads, so neighbouring quads leave no seam, then both
        // contours stroked one pixel wide to anti-alias the edges.
        for (const FBrandRing& ring : kBrandIconRings)
        {
            ImVec2 outer[8], hole[8];
            const int n = std::min(ring.Count, 8);
            for (int i = 0; i < n; ++i)
            {
                outer[i] = ImVec2(offset.x + (ring.Outer[i].x - origin.x) * scale, offset.y + (ring.Outer[i].y - origin.y) * scale);
                hole[i] = ImVec2(offset.x + (ring.Hole[i].x - origin.x) * scale, offset.y + (ring.Hole[i].y - origin.y) * scale);
            }
            const ImDrawListFlags flags = dl->Flags;
            dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
            for (int i = 0; i < n; ++i)
            {
                const int j = (i + 1) % n;
                const ImVec2 quad[4] = {outer[i], outer[j], hole[j], hole[i]};
                dl->AddConvexPolyFilled(quad, 4, col);
            }
            dl->Flags = flags;
            dl->AddPolyline(outer, n, col, ImDrawFlags_Closed, 1.0f);
            dl->AddPolyline(hole, n, col, ImDrawFlags_Closed, 1.0f);
        }
        if (!markOnly)
        {
            for (const FBrandPolygon& p : kBrandLetters) BrandFill(dl, p.Points, p.Count, origin, offset, scale, col);
        }
        return height;
    }

    void GameEmblem(ImDrawList* dl, ImVec2 pos, float size, float alpha)
    {
        if (alpha <= 0.0f) return;
        const auto p = [&](float x, float y) { return ImVec2(pos.x + x * size, pos.y + y * size); };
        // Two peaks: snow above the line, rock below it, the line itself in signal orange.
        const ImVec2 snow[] = {p(0.21f, 0.50f), p(0.42f, 0.04f), p(0.60f, 0.40f), p(0.75f, 0.22f), p(0.836f, 0.50f)};
        dl->AddConcavePolyFilled(snow, static_cast<int>(std::size(snow)), Alpha(IM_COL32_WHITE, alpha));
        const ImVec2 rock[] = {p(0.0f, 0.96f), p(0.162f, 0.61f), p(0.876f, 0.61f), p(1.0f, 0.96f)};
        dl->AddConvexPolyFilled(rock, 4, Alpha(Col::Snow, alpha * 0.3f));
        dl->AddRectFilled(p(0.0f, 0.535f), p(1.0f, 0.575f), Alpha(Col::Brand, alpha));
    }

    namespace
    {
        // Where the SNOWLINE FREIGHT lockup puts its parts, for a cap height of `height`.
        struct FTitleLayout
        {
            float Scale = 1.0f;   // of the Numeral face
            float CapTop = 0.0f;  // of the line box, in font sizes
            float Gap = 0.0f;
            float Emblem = 0.0f;
            float WordsX = 0.0f;  // from the left edge
            float Wide = 0.0f;    // SNOWLINE's width
            float Rule = 0.0f;    // from the top edge
            float Cjk = 1.0f;     // of the Bold face
            float Below = 0.0f;   // from the top edge
            ImVec2 Size{};
        };

        FTitleLayout TitleLayout(float height)
        {
            // Size the condensed face by its measured cap height, and place it by the cap top, so the
            // words line up with the emblem whatever the font's line box is.
            ImFont* font = Font(EFont::Numeral);
            ImFontBaked* probe = font->GetFontBaked(Size(EFont::Numeral));
            const ImFontGlyph* cap = probe->FindGlyph('H');
            const float capRatio = cap && cap->Y1 > cap->Y0 ? (cap->Y1 - cap->Y0) / probe->Size : 0.607f;
            FTitleLayout l;
            l.CapTop = cap ? cap->Y0 / probe->Size : 0.185f;
            l.Scale = height / capRatio / Size(EFont::Numeral);
            l.Gap = 0.34f * height;
            l.Emblem = 2.0f * height + l.Gap;
            l.WordsX = l.Emblem + 0.42f * height;
            l.Wide = TrackedWidth(EFont::Numeral, "SNOWLINE", 0.05f, l.Scale);
            l.Rule = l.Emblem + 0.55f * height;
            l.Cjk = 0.33f * height / Size(EFont::Bold);
            l.Below = l.Rule + 0.2f * height;
            l.Size = ImVec2(l.WordsX + l.Wide, l.Below + Size(EFont::Bold) * l.Cjk);
            return l;
        }
    }

    ImVec2 GameTitleSize(float height) { return TitleLayout(height).Size; }

    ImVec2 GameTitle(ImDrawList* dl, ImVec2 pos, float height, float alpha)
    {
        const FTitleLayout l = TitleLayout(height);
        const float fontSize = Size(EFont::Numeral) * l.Scale;
        GameEmblem(dl, pos, l.Emblem, alpha);

        const float x = pos.x + l.WordsX;
        const float top = pos.y - l.CapTop * fontSize;
        Tracked(dl, EFont::Numeral, ImVec2(x, top), IM_COL32_WHITE, "SNOWLINE", alpha, 0.05f, l.Scale, true);
        // FREIGHT is spaced out to the width of SNOWLINE: the two words read as one block.
        const float natural = TrackedWidth(EFont::Numeral, "FREIGHT", 0.0f, l.Scale);
        const float spread = (l.Wide - natural) / (fontSize * 6.0f);
        Tracked(dl, EFont::Numeral, ImVec2(x, top + height + l.Gap), IM_COL32_WHITE, "FREIGHT", alpha, spread, l.Scale, true);

        const float right = x + l.Wide;
        const float rule = pos.y + l.Rule;
        dl->AddRectFilled(ImVec2(pos.x, rule), ImVec2(right, rule + std::max(1.0f, 0.022f * height)),
                          Alpha(Col::Snow, alpha * 0.55f));
        const float below = pos.y + l.Below;
        Tracked(dl, EFont::Bold, ImVec2(pos.x, below), Col::Snow, "雪地运输", alpha * 0.92f, 0.9f, l.Cjk, true);
        const float tag = 0.2f * height / Size(EFont::Bold);
        constexpr std::string_view tagline = "POLAR HEAVY HAULAGE";
        const float tw = TrackedWidth(EFont::Bold, tagline, 0.38f, tag);
        Tracked(dl, EFont::Bold, ImVec2(right - tw, below + 0.08f * height), Col::Snow, tagline, alpha * 0.62f, 0.38f, tag);
        return l.Size;
    }

    float MenuRowHeight(float unit, bool note, float size)
    {
        return (note ? 82.0f : 54.0f) * unit * size / 30.0f;
    }

    float MenuRow(ImDrawList* dl, ImVec2 pos, float unit, std::string_view label, bool active, float alpha,
                  std::string_view note, ImU32 noteColour, float size)
    {
        const float u = unit * size / 30.0f;
        if (active)
        {
            const ImU32 band = Alpha(IM_COL32(255, 255, 255, 30), alpha);
            dl->AddRectFilledMultiColor({pos.x - 18.0f * u, pos.y + 4.0f * u}, {pos.x + 440.0f * u, pos.y + 46.0f * u}, band, 0, 0, band);
            dl->AddRectFilled({pos.x - 18.0f * u, pos.y + 12.0f * u}, {pos.x - 15.0f * u, pos.y + 38.0f * u}, Alpha(Col::Brand, alpha));
        }
        const float lift = active ? 6.0f * u : 0.0f;
        Tracked(dl, EFont::Bold, {pos.x + lift, pos.y + 6.0f * u}, Col::Snow, label, alpha * (active ? 1.0f : 0.62f), 0.12f,
                30.0f * u / Size(EFont::Bold), true);
        if (!note.empty())
        {
            Text(dl, EFont::Body, {pos.x + lift, pos.y + 48.0f * u}, noteColour, note, alpha * (active ? 0.9f : 0.55f), true,
                 18.0f * u / Size(EFont::Body));
        }
        return MenuRowHeight(unit, !note.empty(), size);
    }

    bool Project(const glm::vec3& world, const glm::mat4& viewProj, const ImGuiViewport* vp, ImVec2& out, float margin)
    {
        const glm::vec4 clip = viewProj * glm::vec4(world, 1.0f);
        if (clip.w <= 0.25f)
        {
            return false;
        }
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (std::abs(ndc.x) > margin || std::abs(ndc.y) > margin)
        {
            return false;
        }
        out.x = vp->Pos.x + (ndc.x * 0.5f + 0.5f) * vp->Size.x;
        out.y = vp->Pos.y + (0.5f - ndc.y * 0.5f) * vp->Size.y;
        return true;
    }
}
