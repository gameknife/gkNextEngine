#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/StoryHud.hpp"

#include "Application/Game/NextWandering/UI/Kit/UiAnim.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"

#include <ThirdParty/fontawesome/IconsFontAwesome6.h>

#include <algorithm>
#include <cfloat>
#include <string_view>
#include <vector>

namespace NextWandering::Ui
{
    namespace
    {
        constexpr float typeRate = 22.0f;   // glyphs per second
        constexpr float readRate = 7.0f;    // glyphs per second a player reads
        constexpr float readFloor = 1.6f;   // seconds every line holds, however short
        constexpr float fadeSeconds = 0.35f;

        bool Continuation(unsigned char c) { return (c & 0xC0u) == 0x80u; }

        int Glyphs(std::string_view text)
        {
            return static_cast<int>(std::count_if(text.begin(), text.end(), [](char c) { return !Continuation(static_cast<unsigned char>(c)); }));
        }

        // The first `count` glyphs of a UTF-8 string.
        std::string_view Prefix(std::string_view text, int count)
        {
            size_t i = 0;
            for (int n = 0; i < text.size(); ++n)
            {
                if (n == count) break;
                ++i;
                while (i < text.size() && Continuation(static_cast<unsigned char>(text[i]))) ++i;
            }
            return text.substr(0, i);
        }
    }

    float FStoryRadio::LineSeconds(std::string_view text, float audioSeconds)
    {
        const float glyphs = static_cast<float>(Glyphs(text));
        const float textSeconds = glyphs / typeRate + readFloor + glyphs / readRate + fadeSeconds;
        return audioSeconds > 0.0f ? std::max(textSeconds, audioSeconds + fadeSeconds) : textSeconds;
    }

    void FStoryRadio::Push(std::string who, std::string text, std::string topic, std::string id, float audioSeconds)
    {
        if (text.empty()) return;
        if (queue_.empty())
        {
            age_ = -gapSeconds;
            aired_ = false;
        }
        const float seconds = LineSeconds(text, audioSeconds);
        const int glyphs = Glyphs(text);
        queue_.push_back({std::move(id), std::move(who), std::move(text), std::move(topic), glyphs, seconds});
        // A player who rushes ahead should not hear a backlog: keep the line on air and the last few.
        constexpr size_t maxWaiting = 6;
        while (queue_.size() > maxWaiting + 1)
        {
            queue_.erase(queue_.begin() + 1);
        }
    }

    void FStoryRadio::Drop(std::string_view topic)
    {
        if (topic.empty() || queue_.empty()) return;
        // The line on air finishes; only those still waiting go.
        const auto first = age_ >= 0.0f ? queue_.begin() + 1 : queue_.begin();
        queue_.erase(std::remove_if(first, queue_.end(), [&](const FLine& line) { return line.Topic == topic; }), queue_.end());
        if (queue_.empty())
        {
            age_ = 0.0f;
            aired_ = false;
        }
    }

    void FStoryRadio::Clear()
    {
        queue_.clear();
        age_ = 0.0f;
        aired_ = false;
    }

    void FStoryRadio::Update(float dt)
    {
        if (queue_.empty()) return;
        age_ += dt;
        if (age_ >= 0.0f && !aired_)
        {
            aired_ = true;
            ++airSerial_;
        }
        if (age_ >= queue_.front().Seconds)
        {
            queue_.pop_front();
            ++played_;
            age_ = -gapSeconds;
            aired_ = false;
        }
    }

    void FStoryRadio::Draw(ImDrawList* dl, const ImGuiViewport* vp, float alpha, bool cinema, float barHeight) const
    {
        if (queue_.empty() || age_ < 0.0f || alpha <= 0.0f) return;
        const FLine& line = queue_.front();
        const float in = std::clamp(age_ / 0.18f, 0.0f, 1.0f);
        const float out = std::clamp((line.Seconds - age_) / fadeSeconds, 0.0f, 1.0f);
        const float a = alpha * std::min(in, out);
        const std::string_view shown = Prefix(line.Text, static_cast<int>(age_ * typeRate) + 1);
        const bool narration = line.Who.empty();

        if (cinema)
        {
            // Film subtitles: centred in the lower bar, the speaker's name in amber before the line.
            const float wrap = std::min(vp->Size.x * 0.72f, Px(1100.0f));
            const std::string who = narration ? std::string() : line.Who + "：";
            const float whoW = who.empty() ? 0.0f : Measure(EFont::Bold, who).x;
            // Film subtitles fade as a whole. Only radio messages use the typewriter effect.
            const float fullW = std::min(wrap - whoW, Measure(EFont::Body, line.Text, 1.65f).x);
            const float h = std::max(Size(EFont::Body) * 1.65f, WrappedHeight(EFont::Body, line.Text, wrap - whoW, 1.65f));
            const float bar = std::max(barHeight, h + Px(36.0f));
            const float x = vp->Pos.x + (vp->Size.x - whoW - fullW) * 0.5f;
            const float y = vp->Pos.y + vp->Size.y - bar * 0.5f - h * 0.5f;
            if (!who.empty()) Text(dl, EFont::Bold, ImVec2(x, y), Col::Amber, who, a, true);
            const ImU32 colour = narration ? IM_COL32(214, 222, 230, 255) : Col::Text;
            TextWrapped(dl, EFont::Body, ImVec2(x + whoW, y), colour, line.Text, wrap - whoW, a, 1.65f);
            return;
        }

        // Radio plate, low centre: channel, speaker, the line typed out.
        const float wrap = Px(560.0f);
        const float pad = Px(14.0f);
        const std::string who = narration ? "调度频道" : line.Who;
        const ImVec2 whoSize = Measure(EFont::Bold, who);
        const float textH = WrappedHeight(EFont::Body, line.Text, wrap);
        const float textW = std::min(wrap, Measure(EFont::Body, line.Text).x);
        const float w = std::max(textW, whoSize.x + Px(110.0f)) + pad * 2.0f + Px(30.0f);
        const float h = pad * 2.0f + whoSize.y + Px(6.0f) + textH;
        const float cx = vp->Pos.x + vp->Size.x * 0.5f;
        // Just above the key strip, clear of the interaction prompts higher up.
        const ImVec2 min(cx - w * 0.5f, vp->Pos.y + vp->Size.y - Px(76.0f) - h);
        const ImVec2 max(cx + w * 0.5f, min.y + h);
        Plate(dl, min, max, a, FPlateStyle{.Fill = IM_COL32(10, 14, 19, 226), .AccentBar = Col::Amber});
        // A small signal meter beside the name: the channel is alive while a line is typing.
        const float typing = std::clamp(1.0f - (age_ * typeRate - static_cast<float>(line.Glyphs)) / 8.0f, 0.0f, 1.0f);
        Icon(dl, ImVec2(min.x + pad + Px(12.0f), min.y + pad + whoSize.y * 0.5f), ICON_FA_WALKIE_TALKIE, Col::Amber, a, 0.8f);
        const float nameX = min.x + pad + Px(30.0f);
        Text(dl, EFont::Bold, ImVec2(nameX, min.y + pad), Col::Amber, who, a);
        for (int i = 0; i < 4; ++i)
        {
            const float level = 0.35f + 0.65f * typing * (0.5f + 0.5f * std::sin(age_ * 17.0f + static_cast<float>(i) * 1.7f));
            const float bh = Px(4.0f + 3.0f * static_cast<float>(i)) * level;
            const float bx = nameX + whoSize.x + Px(12.0f + 7.0f * static_cast<float>(i));
            const float by = min.y + pad + whoSize.y * 0.8f;
            dl->AddRectFilled(ImVec2(bx, by - bh), ImVec2(bx + Px(4.0f), by), Alpha(Col::Amber, a * 0.8f));
        }
        const ImVec2 textPos(nameX, min.y + pad + whoSize.y + Px(6.0f));
        TextWrapped(dl, EFont::Body, textPos, narration ? Col::Secondary : Col::Text, line.Text, wrap, a, 1.0f, shown.size());
    }

    void DrawBriefCard(ImDrawList* dl, const ImGuiViewport* vp, const FHaulHudContract& c, float top, float alpha)
    {
        if (alpha <= 0.0f) return;
        const float pad = Px(18.0f);
        const float w = Px(450.0f);
        const float inner = w - pad * 2.0f;
        const float x0 = vp->Pos.x + Px(28.0f);
        const float slide = (1.0f - FUiAnim::EaseOut(alpha)) * Px(-24.0f);

        // Lay out first, then draw the plate behind it.
        struct FRow
        {
            EFont Font;
            ImU32 Colour;
            std::string Text;
            float Gap;
        };
        std::vector<FRow> rows;
        if (!c.Chapter.empty()) rows.push_back({EFont::Body, Col::Amber, c.Chapter, Px(4.0f)});
        rows.push_back({EFont::Heading, Col::Text, c.Title, Px(10.0f)});
        if (!c.Story.empty()) rows.push_back({EFont::Body, IM_COL32(226, 216, 196, 255), c.Story, Px(14.0f)});
        std::vector<std::string_view> described;
        for (const FHaulHudTask& t : c.Tasks)
        {
            if (t.Done || t.CargoDesc.empty() ||
                std::find(described.begin(), described.end(), t.CargoName) != described.end())
            {
                continue;
            }
            described.push_back(t.CargoName);
            std::string name = t.CargoName;
            if (t.Hand) name += " · 手提";
            if (t.Fragile) name += " · 易碎";
            rows.push_back({EFont::Bold, Col::Secondary, name, Px(2.0f)});
            rows.push_back({EFont::Body, IM_COL32(160, 170, 182, 255), t.CargoDesc, Px(10.0f)});
        }

        float h = pad + Measure(EFont::Caption, "A").y + Px(8.0f);
        for (const FRow& r : rows) h += WrappedHeight(r.Font, r.Text, inner) + r.Gap;
        h += Px(30.0f) + pad;
        const float bottomLimit = vp->Pos.y + vp->Size.y - Px(150.0f);
        top = std::max(vp->Pos.y + Px(24.0f), std::min(top, bottomLimit - h));

        const ImVec2 min(x0 + slide, top);
        const ImVec2 max(min.x + w, top + h);
        Plate(dl, min, max, alpha, FPlateStyle{.Fill = IM_COL32(14, 16, 19, 238), .AccentBar = Col::Amber});
        float y = top + pad;
        Caption(dl, ImVec2(min.x + pad, y), Col::TextDim, "DISPATCH  /  BRIEF", alpha);
        Icon(dl, ImVec2(max.x - pad - Px(8.0f), y + Px(6.0f)), ICON_FA_BOOK_OPEN, Col::TextDim, alpha, 0.7f);
        y += Measure(EFont::Caption, "A").y + Px(8.0f);
        for (const FRow& r : rows)
        {
            y += TextWrapped(dl, r.Font, ImVec2(min.x + pad, y), r.Colour, r.Text, inner, alpha) + r.Gap;
        }
        KeyHint(dl, ImVec2(min.x + pad, max.y - pad - Px(24.0f)), "L", "收起", alpha * 0.9f, Col::TextDim);
    }

    float DrawPrologue(ImDrawList* dl, const ImGuiViewport* vp, const FPrologueHud& film)
    {
        const ImVec2 v0 = vp->Pos;
        const ImVec2 v1(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
        constexpr float aspect = 2.39f;
        const float bar = std::max(Px(70.0f), (vp->Size.y - vp->Size.x / aspect) * 0.5f);
        if (film.Black > 0.0f) dl->AddRectFilled(v0, v1, IM_COL32(0, 0, 0, static_cast<int>(255.0f * std::clamp(film.Black, 0.0f, 1.0f))));
        dl->AddRectFilled(v0, ImVec2(v1.x, v0.y + bar), IM_COL32(0, 0, 0, 255));
        dl->AddRectFilled(ImVec2(v0.x, v1.y - bar), v1, IM_COL32(0, 0, 0, 255));

        if (film.TitleAlpha > 0.0f)
        {
            const float a = film.TitleAlpha;
            const float x = v0.x + vp->Size.x * 0.055f - Px(24) * (1 - a);
            const float y = v0.y + bar + vp->Size.y * 0.09f;
            const ImU32 tint = Alpha(IM_COL32(3, 11, 24, 170), a);
            dl->AddRectFilledMultiColor({v0.x, v0.y + bar}, {v0.x + vp->Size.x * 0.45f, v1.y - bar}, tint, 0, 0, tint);
            const std::string_view title = film.Title;
            const auto split = title.find(' ');
            if (title.starts_with("N-") && split != std::string_view::npos)
            {
                Text(dl, EFont::Numeral, {x, y}, IM_COL32_WHITE, title.substr(0, split), a, true, 1.25f);
                dl->AddLine({x, y + Px(90)}, {x + Px(325), y + Px(90)}, Alpha(Col::Text, a), Px(2));
                Text(dl, EFont::Heading, {x, y + Px(108)}, IM_COL32_WHITE, title.substr(split + 1), a, true, 1.16f);
            }
            else
            {
                dl->AddRectFilled({x, y}, {x + Px(4), y + Px(34)}, Alpha(Col::Amber, a));
                Text(dl, EFont::Heading, {x + Px(18), y}, IM_COL32_WHITE, title, a, true, 1.16f);
            }
        }
        const float hw = KeyHintWidth("Space", "跳过");
        KeyHint(dl, ImVec2(v1.x - hw - Px(28.0f), v0.y + (bar - Px(24.0f)) * 0.5f), "Space", "跳过", 0.95f, Col::Text);
        const float x = v1.x - hw - Px(28);
        const float y = v0.y + bar * 0.5f + Px(20);
        dl->AddLine({x, y}, {x + hw, y}, Col::Hairline, Px(2));
        dl->AddLine({x, y}, {x + hw * std::clamp(film.Progress, 0.0f, 1.0f), y}, Col::Amber, Px(2));
        return bar;
    }
}
