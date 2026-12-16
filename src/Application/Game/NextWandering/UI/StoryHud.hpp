#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/HaulWorld.hpp"

#include <deque>
#include <string>

#include <imgui.h>

namespace NextWandering::Ui
{
    // Radio traffic of the north story (contracts.json "radio", "story"): one line at a time,
    // typed out, held long enough to read, then the next. Lines wait while the map is up.
    class FStoryRadio
    {
    public:
        // Seconds a line stays up (typing, reading, fade), so a film can be cut to its lines.
        static float LineSeconds(std::string_view text, float audioSeconds = 0.0f);
        static constexpr float gapSeconds = 0.35f;

        // `topic` groups lines (a contract's opening, its close) so stale ones can be dropped unplayed.
        void Push(std::string who, std::string text, std::string topic = {}, std::string id = {}, float audioSeconds = 0.0f);
        void Drop(std::string_view topic);
        void Clear();
        void Update(float dt);
        // `cinema`: film subtitles centred in the lower letterbox bar instead of the radio plate.
        void Draw(ImDrawList* dl, const ImGuiViewport* vp, float alpha, bool cinema, float barHeight) const;
        bool Busy() const { return !queue_.empty(); }
        bool OnAir() const { return !queue_.empty() && age_ >= 0.0f; }
        const std::string& CurrentId() const { return OnAir() ? queue_.front().Id : emptyId_; }
        int AirSerial() const { return airSerial_; }
        int Played() const { return played_; }
        int Pending() const { return static_cast<int>(queue_.size()); }

    private:
        struct FLine
        {
            std::string Id;
            std::string Who;
            std::string Text;
            std::string Topic;
            int Glyphs = 0;
            float Seconds = 0.0f;
        };
        std::deque<FLine> queue_;
        float age_ = 0.0f; // seconds the front line has been up (negative: the gap before it)
        bool aired_ = false;
        int airSerial_ = 0;
        int played_ = 0;
        std::string emptyId_;
    };

    // The tracked contract as a page to read (L): chapter, title, its story, what the cargo is.
    void DrawBriefCard(ImDrawList* dl, const ImGuiViewport* vp, const FHaulHudContract& contract, float top, float alpha);

    // The opening film over the work area: letterbox, title card, black cuts between shots.
    struct FPrologueHud
    {
        std::string Title;        // the opening card ("N-017 ...") or the shot's place
        std::string Kicker;       // the small line above a place card
        bool Opening = false;     // the first shot: the area's title, centred
        float Countdown = -1.0f;  // seconds left on the shot's clock (< 0: no clock)
        float Black = 0.0f;       // black over the picture (cuts, the opening and the hand-over)
        float TitleAlpha = 0.0f;  // the shot's card
        float GameTitle = 0.0f;   // the game's title on black, closing the film
        float SkipHint = 0.0f;    // the skip prompt, up once the player has pressed a key
        float Progress = 0.0f;    // 0..1 through the whole film
    };
    // Returns the lower bar height (for the subtitles).
    float DrawPrologue(ImDrawList* dl, const ImGuiViewport* vp, const FPrologueHud& film);
}
