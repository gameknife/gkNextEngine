#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <deque>
#include <string>

#include <imgui.h>

namespace NextWandering::Ui
{
    enum class ENoticeKind : uint8_t
    {
        Info,
        Success,
        Warning,
        Handoff, // completed contract followed by a new tracked objective
        Milestone, // contract completed: the banner at the top centre
    };

    struct FNotice
    {
        ENoticeKind Kind = ENoticeKind::Info;
        std::string Title;
        std::string Detail;
        float Age = 0.0f;
        float Duration = 3.2f;
    };

    // Player notifications (design §4.2): short notices slide in on the right, milestones
    // (contract completed) take a banner at the top centre one at a time.
    class FNotificationFeed
    {
    public:
        void Push(ENoticeKind kind, std::string title, std::string detail = {}, float seconds = 0.0f);
        void Update(float deltaSeconds);
        void Clear();
        // rightInset: screen pixels the feed keeps clear on the right (the map console's detail card).
        void Draw(ImDrawList* dl, const ImGuiViewport* vp, float alpha, float rightInset = 0.0f) const;

        const std::string& LatestText() const { return latest_; }

    private:
        static constexpr size_t kMaxFeed = 4;

        void DrawFeed(ImDrawList* dl, const ImGuiViewport* vp, float alpha, float rightInset) const;
        void DrawMilestone(ImDrawList* dl, const ImGuiViewport* vp, const FNotice& n, float alpha) const;

        std::deque<FNotice> feed_;       // newest first
        std::deque<FNotice> milestones_; // oldest first; only the front one shows
        std::string latest_;
    };
}
