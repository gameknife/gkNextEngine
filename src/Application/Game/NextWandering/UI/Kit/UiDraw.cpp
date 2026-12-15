#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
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

    float KeycapWidth(std::string_view key)
    {
        return std::max(Px(24.0f), Measure(EFont::Bold, key, 0.82f).x + Px(12.0f));
    }

    float Keycap(ImDrawList* dl, ImVec2 pos, std::string_view key, float alpha, bool active)
    {
        const float w = KeycapWidth(key);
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
        return w;
    }

    float KeyHintWidth(std::string_view key, std::string_view action)
    {
        return KeycapWidth(key) + Px(7.0f) + Measure(EFont::Body, action).x;
    }

    float KeyHint(ImDrawList* dl, ImVec2 pos, std::string_view key, std::string_view action, float alpha,
                  ImU32 actionColour)
    {
        const float kw = Keycap(dl, pos, key, alpha);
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
