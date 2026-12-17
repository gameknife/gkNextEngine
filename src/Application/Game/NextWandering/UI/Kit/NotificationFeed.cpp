#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/NotificationFeed.hpp"

#include "Application/Game/NextWandering/UI/Kit/UiAnim.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"

#include <ThirdParty/fontawesome/IconsFontAwesome6.h>

#include <algorithm>
#include <cmath>

namespace NextWandering::Ui
{
    namespace
    {
        ImU32 KindColour(ENoticeKind kind)
        {
            switch (kind)
            {
            case ENoticeKind::Success: return Col::Ok;
            case ENoticeKind::Warning: return Col::Danger;
            case ENoticeKind::Milestone: return Col::Amber;
            case ENoticeKind::Info:
            default: return Col::Nav;
            }
        }

        const char* KindIcon(ENoticeKind kind)
        {
            switch (kind)
            {
            case ENoticeKind::Success: return ICON_FA_CHECK;
            case ENoticeKind::Warning: return ICON_FA_TRIANGLE_EXCLAMATION;
            case ENoticeKind::Milestone: return ICON_FA_FLAG_CHECKERED;
            case ENoticeKind::Info:
            default: return ICON_FA_CIRCLE_INFO;
            }
        }

        // 0..1 envelope: quick in, hold, fade over the last 0.45 s.
        float Envelope(const FNotice& n, float inSeconds)
        {
            const float in = std::clamp(n.Age / inSeconds, 0.0f, 1.0f);
            const float out = std::clamp((n.Duration - n.Age) / 0.45f, 0.0f, 1.0f);
            return std::min(FUiAnim::EaseOut(in), out);
        }
    }

    void FNotificationFeed::Push(ENoticeKind kind, std::string title, std::string detail, float seconds)
    {
        if (title.empty())
        {
            return;
        }
        latest_ = detail.empty() ? title : title + " " + detail;
        FNotice n{};
        n.Kind = kind;
        n.Title = std::move(title);
        n.Detail = std::move(detail);
        n.Duration = seconds > 0.0f ? seconds : (kind == ENoticeKind::Milestone ? 5.0f : 3.2f);
        if (kind == ENoticeKind::Handoff || kind == ENoticeKind::Milestone)
        {
            // A new delivery supersedes directions for a contract just completed.
            std::erase_if(milestones_, [](const FNotice& notice) { return notice.Kind == ENoticeKind::Handoff; });
            milestones_.push_back(std::move(n));
            return;
        }
        // The same message again (a repeated key press) restarts its timer instead of stacking.
        for (auto it = feed_.begin(); it != feed_.end(); ++it)
        {
            if (it->Title == n.Title && it->Detail == n.Detail)
            {
                feed_.erase(it);
                break;
            }
        }
        feed_.push_front(std::move(n));
        while (feed_.size() > kMaxFeed)
        {
            feed_.pop_back();
        }
    }

    void FNotificationFeed::Update(float deltaSeconds)
    {
        for (FNotice& n : feed_)
        {
            n.Age += deltaSeconds;
        }
        feed_.erase(std::remove_if(feed_.begin(), feed_.end(), [](const FNotice& n) { return n.Age >= n.Duration; }),
                    feed_.end());
        if (!milestones_.empty())
        {
            milestones_.front().Age += deltaSeconds;
            if (milestones_.front().Age >= milestones_.front().Duration)
            {
                milestones_.pop_front();
            }
        }
    }

    void FNotificationFeed::Clear()
    {
        feed_.clear();
        milestones_.clear();
        latest_.clear();
    }

    void FNotificationFeed::Draw(ImDrawList* dl, const ImGuiViewport* vp, float alpha, float rightInset) const
    {
        DrawFeed(dl, vp, alpha, rightInset);
        if (!milestones_.empty())
        {
            if (GamepadHints)
            {
                auto notice = milestones_.front();
                AdaptGameplayHints(notice.Title);
                AdaptGameplayHints(notice.Detail);
                DrawMilestone(dl, vp, notice, alpha);
            }
            else DrawMilestone(dl, vp, milestones_.front(), alpha);
        }
    }

    void FNotificationFeed::DrawFeed(ImDrawList* dl, const ImGuiViewport* vp, float alpha, float rightInset) const
    {
        const float wrap = Px(380.0f);
        const float right = vp->Pos.x + vp->Size.x - Px(28.0f) - rightInset;
        float y = vp->Pos.y + vp->Size.y * 0.30f;
        for (const FNotice& source : feed_)
        {
            FNotice adapted;
            if (GamepadHints)
            {
                adapted = source;
                AdaptGameplayHints(adapted.Title);
                AdaptGameplayHints(adapted.Detail);
            }
            const auto& n = GamepadHints ? adapted : source;
            const float a = alpha * Envelope(n, 0.22f);
            const float slide = (1.0f - FUiAnim::EaseOut(std::clamp(n.Age / 0.22f, 0.0f, 1.0f))) * Px(48.0f);
            const ImVec2 titleSize = ImVec2(std::min(wrap, Measure(EFont::Bold, n.Title).x),
                                            WrappedHeight(EFont::Bold, n.Title, wrap));
            const float detailH = n.Detail.empty()
                ? 0.0f
                : WrappedHeight(EFont::Body, n.Detail, wrap) + Px(2.0f);
            const float detailW = n.Detail.empty() ? 0.0f : std::min(wrap, Measure(EFont::Body, n.Detail).x);
            const float w = std::max(titleSize.x, detailW) + Px(58.0f);
            const float h = titleSize.y + detailH + Px(18.0f);
            const ImVec2 min(right - w + slide, y);
            const ImVec2 max(right + slide, y + h);
            const ImU32 col = KindColour(n.Kind);
            Plate(dl, min, max, a, FPlateStyle{.AccentBar = col});
            Icon(dl, ImVec2(min.x + Px(22.0f), min.y + Px(9.0f) + Size(EFont::Bold) * 0.5f), KindIcon(n.Kind), col, a, 0.85f);
            TextWrapped(dl, EFont::Bold, ImVec2(min.x + Px(42.0f), min.y + Px(9.0f)), Col::Text, n.Title, wrap, a);
            if (!n.Detail.empty())
            {
                TextWrapped(dl, EFont::Body, ImVec2(min.x + Px(42.0f), min.y + Px(9.0f) + titleSize.y + Px(2.0f)), Col::TextDim,
                            n.Detail, wrap, a);
            }
            y += h + Px(8.0f);
        }
    }

    void FNotificationFeed::DrawMilestone(ImDrawList* dl, const ImGuiViewport* vp, const FNotice& n, float alpha) const
    {
        const float a = alpha * Envelope(n, 0.35f);
        const float open = FUiAnim::EaseOut(std::clamp(n.Age / 0.45f, 0.0f, 1.0f));
        const char* kicker = n.Kind == ENoticeKind::Handoff ? "新任务已追踪" : "合同完成";
        const ImVec2 ks = Measure(EFont::Bold, kicker);
        const ImVec2 ts = Measure(EFont::Heading, n.Title);
        const ImVec2 ds = Measure(EFont::Body, n.Detail);
        const float contentW = std::max({ks.x, ts.x, ds.x});
        const float w = (contentW + Px(120.0f)) * (0.7f + 0.3f * open);
        const float h = ks.y + ts.y + (n.Detail.empty() ? 0.0f : ds.y + Px(6.0f)) + Px(34.0f);
        const float cx = vp->Pos.x + vp->Size.x * 0.5f;
        const float top = vp->Pos.y + vp->Size.y * 0.12f;
        const ImVec2 min(cx - w * 0.5f, top);
        const ImVec2 max(cx + w * 0.5f, top + h);
        Plate(dl, min, max, a, FPlateStyle{.Fill = IM_COL32(13, 17, 22, 222), .Outline = Alpha(Col::Amber, 0.55f), .Chamfer = 14.0f});
        // Amber rules either side of the kicker.
        const float ky = min.y + Px(12.0f);
        const float rule = Px(46.0f) * open;
        dl->AddLine(ImVec2(cx - ks.x * 0.5f - Px(12.0f) - rule, ky + ks.y * 0.5f), ImVec2(cx - ks.x * 0.5f - Px(12.0f), ky + ks.y * 0.5f),
                    Alpha(Col::Amber, a), Px(2.0f));
        dl->AddLine(ImVec2(cx + ks.x * 0.5f + Px(12.0f), ky + ks.y * 0.5f), ImVec2(cx + ks.x * 0.5f + Px(12.0f) + rule, ky + ks.y * 0.5f),
                    Alpha(Col::Amber, a), Px(2.0f));
        Text(dl, EFont::Bold, ImVec2(cx - ks.x * 0.5f, ky), Col::Amber, kicker, a);
        Text(dl, EFont::Heading, ImVec2(cx - ts.x * 0.5f, ky + ks.y + Px(4.0f)), Col::Text, n.Title, a, true);
        if (!n.Detail.empty())
        {
            Text(dl, EFont::Body, ImVec2(cx - ds.x * 0.5f, ky + ks.y + ts.y + Px(10.0f)), Col::TextDim, n.Detail, a);
        }
    }
}
