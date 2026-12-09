#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/CinemaHud.hpp"

#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"

#include <ThirdParty/fontawesome/IconsFontAwesome6.h>

#include <algorithm>
#include <cmath>
#include <string>

#include <fmt/format.h>

namespace NextWandering::Ui
{
    namespace
    {
        std::string ClockText(float seconds)
        {
            const int s = std::max(0, static_cast<int>(std::floor(seconds)));
            return fmt::format("{:02d}:{:02d}", s / 60, s % 60);
        }

        // Thin timeline: beat ticks, progress, playhead; clock either side. Returns its height.
        float DrawTimeline(ImDrawList* dl, float centreX, float top, float width, const FHudSnapshot& s, float a)
        {
            const float lineH = Measure(EFont::Bold, "0").y;
            const std::string now = ClockText(s.ShotTime);
            const std::string total = ClockText(s.ShotDuration);
            const float nowW = Measure(EFont::Bold, "00:00").x;
            const float x0 = centreX - width * 0.5f;
            const float x1 = centreX + width * 0.5f;

            // Left: play state + current time.
            const ImU32 stateCol = s.Paused ? Col::Amber : Col::Text;
            Icon(dl, ImVec2(x0 + Px(8.0f), top + lineH * 0.5f), s.Paused ? ICON_FA_PAUSE : ICON_FA_PLAY, stateCol, a, 0.72f);
            Text(dl, EFont::Bold, ImVec2(x0 + Px(24.0f), top), stateCol, now, a);
            // Right: total length.
            Text(dl, EFont::Bold, ImVec2(x1 - Measure(EFont::Bold, total).x, top), Col::TextDim, total, a);

            const float t0 = x0 + Px(24.0f) + nowW + Px(18.0f);
            const float t1 = x1 - nowW - Px(18.0f);
            const float cy = top + lineH * 0.5f;
            const float duration = std::max(0.01f, s.ShotDuration);
            const float frac = std::clamp(s.ShotTime / duration, 0.0f, 1.0f);
            const float px = t0 + (t1 - t0) * frac;
            const float th = std::max(1.0f, Px(2.0f));
            dl->AddRectFilled(ImVec2(t0, cy - th * 0.5f), ImVec2(t1, cy + th * 0.5f), Alpha(IM_COL32(255, 255, 255, 60), a));
            dl->AddRectFilled(ImVec2(t0, cy - th * 0.5f), ImVec2(px, cy + th * 0.5f), Alpha(Col::Amber, a));

            // Beat ticks; the current beat's tick is lit.
            for (size_t i = 0; i < s.BeatTimes.size(); ++i)
            {
                const float bf = std::clamp(s.BeatTimes[i] / duration, 0.0f, 1.0f);
                const float bx = t0 + (t1 - t0) * bf;
                const bool current = static_cast<int>(i) + 1 == s.Beat;
                const bool passed = s.BeatTimes[i] <= s.ShotTime;
                const float h = Px(current ? 7.0f : 5.0f);
                dl->AddRectFilled(ImVec2(bx - th * 0.5f, cy - h), ImVec2(bx + th * 0.5f, cy + h),
                                  Alpha(current ? Col::Amber : (passed ? Col::Text : Col::TextDim), a));
            }
            // Playhead.
            const float d = Px(6.0f);
            dl->AddQuadFilled(ImVec2(px, cy - d), ImVec2(px + d, cy), ImVec2(px, cy + d), ImVec2(px - d, cy), Alpha(Col::Text, a));
            return lineH;
        }

        void DrawStationTitle(ImDrawList* dl, const ImGuiViewport* vp, float alpha, const std::string& titleText,
                              const std::string& subtitleText)
        {
            const float a = std::clamp(alpha, 0.0f, 1.0f);
            const char* title = titleText.empty() ? "领航员国际空间站" : titleText.c_str();
            const char* subtitle =
                subtitleText.empty() ? "THE NAVIGATION PLATFORM INTERNATIONAL SPACE STATION" : subtitleText.c_str();
            const float x = vp->Pos.x + vp->Size.x * 0.068f;
            const float y = vp->Pos.y + vp->Size.y * 0.665f;
            const float titleScale = 1.7f;
            const ImVec2 ts = Measure(EFont::Heading, title, titleScale);
            const float capH = Measure(EFont::Caption, "A").y;
            const float barH = ts.y + Px(10.0f) + capH;
            // Slide in from the left with the fade.
            const float slide = (1.0f - FUiAnim::EaseOut(a)) * Px(24.0f);
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + Px(7.0f), y + barH), Alpha(Col::Danger, a));
            Text(dl, EFont::Heading, ImVec2(x + Px(20.0f) + slide, y - Px(4.0f)), Col::Text, title, a, true, titleScale);
            Caption(dl, ImVec2(x + Px(22.0f) + slide, y + ts.y + Px(6.0f)), IM_COL32(204, 214, 226, 255), subtitle, a);
        }
    }

    void DrawCinemaHud(ImDrawList* dl, const ImGuiViewport* vp, const FHudSnapshot& s, float barHeight, FUiAnim& anim)
    {
        if (s.StationTitleAlpha > 0.01f)
        {
            DrawStationTitle(dl, vp, s.StationTitleAlpha, s.TitleText, s.TitleSubtitle);
        }

        const float a = anim.Fade("cinema.controls", s.CinemaUi, 0.25f, 0.6f);
        if (a <= 0.0f)
        {
            return;
        }
        static constexpr FKeyHintItem kKeys[] = {
            {"Space", "暂停 / 继续"},
            {ICON_FA_ARROW_LEFT " / " ICON_FA_ARROW_RIGHT, "后退 / 前进 1 秒"},
            {"Tab", "下车勘路"},
            {"PgUp / PgDn", "切换长镜头"},
        };
        const float lineH = Measure(EFont::Bold, "0").y;
        const float gap = Px(14.0f);
        const float blockH = lineH + gap + Px(24.0f);
        const float width = std::min(vp->Size.x * 0.6f, Px(980.0f));
        const float cx = vp->Pos.x + vp->Size.x * 0.5f;
        const float bottom = vp->Pos.y + vp->Size.y;
        // Inside the lower letterbox bar when it is tall enough, else on a plate above the bottom edge.
        const bool inBar = barHeight >= blockH + Px(20.0f);
        float top = inBar ? bottom - barHeight + (barHeight - blockH) * 0.5f : bottom - blockH - Px(36.0f);
        if (!inBar)
        {
            Plate(dl, ImVec2(cx - width * 0.5f - Px(20.0f), top - Px(14.0f)), ImVec2(cx + width * 0.5f + Px(20.0f), top + blockH + Px(14.0f)),
                  a);
        }
        top += (1.0f - FUiAnim::EaseOut(a)) * Px(8.0f);
        DrawTimeline(dl, cx, top, width, s, a);
        KeyStrip(dl, cx, top + lineH + gap, kKeys, a, false);
    }

    void DrawFreeCamHints(ImDrawList* dl, const ImGuiViewport* vp, float alpha)
    {
        static constexpr FKeyHintItem kKeys[] = {
            {"WASD / QE", "移动"},
            {"右键", "视角"},
            {"滚轮", "速度"},
            {"K", "关键帧写入 SCAD"},
            {"F9", "返回镜头"},
        };
        KeyStrip(dl, vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y - Px(52.0f), kKeys, alpha);
    }
}
