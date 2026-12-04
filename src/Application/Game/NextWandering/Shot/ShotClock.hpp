#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <vector>

namespace NextWandering
{
    // Single source of truth for the 54 s long-take timeline.
    // Every cinematic element is a pure function f(ShotTime()).
    // Plume / ambient oscillations read DecorTime(), which keeps running while frozen.
    class FShotClock
    {
    public:
        void Configure(float durationSeconds, const std::vector<float>& beatTimes);

        void Tick(float deltaSeconds, bool frozenByRoam);

        void Play() { paused_ = false; }
        void Pause() { paused_ = true; }
        void TogglePause() { paused_ = !paused_; }
        bool IsPaused() const { return paused_; }

        void SetTime(float seconds);
        void Step(float deltaSeconds);
        void JumpToBeat(int oneBasedBeat);

        // Forced time from CVar nw.shotTime (>= 0 locks shot time deterministically).
        void SetForcedTime(float seconds) { forcedTime_ = seconds; }
        float ForcedTime() const { return forcedTime_; }
        bool HasForcedTime() const { return forcedTime_ >= 0.0f; }

        void SetDecorLockToShot(bool lock) { decorLockToShot_ = lock; }

        float ShotTime() const;
        float DecorTime() const;
        float Duration() const { return duration_; }
        int CurrentBeat() const; // 1-based beat index

    private:
        float duration_ = 54.0f;
        std::vector<float> beatTimes_ = {0.0f, 5.5f, 11.5f, 18.0f, 24.5f, 31.0f, 38.0f, 45.0f, 50.0f};
        float time_ = 0.0f;
        float decorTime_ = 0.0f;
        float forcedTime_ = -1.0f;
        bool paused_ = false;
        bool decorLockToShot_ = false;
    };
}
