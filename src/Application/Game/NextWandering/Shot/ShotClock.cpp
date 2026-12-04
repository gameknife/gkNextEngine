#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/ShotClock.hpp"

#include <algorithm>
#include <cmath>

namespace NextWandering
{
    void FShotClock::Configure(float durationSeconds, const std::vector<float>& beatTimes)
    {
        duration_ = std::max(1.0f, durationSeconds);
        if (!beatTimes.empty())
        {
            beatTimes_ = beatTimes;
            std::sort(beatTimes_.begin(), beatTimes_.end());
        }
        time_ = std::clamp(time_, 0.0f, duration_);
    }

    void FShotClock::Tick(float deltaSeconds, bool frozenByRoam)
    {
        const float dt = std::max(0.0f, deltaSeconds);
        if (!decorLockToShot_)
        {
            decorTime_ += dt;
        }
        if (forcedTime_ >= 0.0f)
        {
            time_ = std::clamp(forcedTime_, 0.0f, duration_);
            return;
        }
        if (paused_ || frozenByRoam)
        {
            return;
        }
        time_ += dt;
        if (time_ >= duration_)
        {
            time_ = std::fmod(time_, duration_);
        }
    }

    void FShotClock::SetTime(float seconds)
    {
        time_ = std::clamp(seconds, 0.0f, duration_);
    }

    void FShotClock::Step(float deltaSeconds)
    {
        SetTime(ShotTime() + deltaSeconds);
    }

    void FShotClock::JumpToBeat(int oneBasedBeat)
    {
        if (beatTimes_.empty())
        {
            return;
        }
        const size_t idx = static_cast<size_t>(std::clamp(oneBasedBeat - 1, 0, static_cast<int>(beatTimes_.size()) - 1));
        SetTime(beatTimes_[idx]);
    }

    float FShotClock::ShotTime() const
    {
        return forcedTime_ >= 0.0f ? std::clamp(forcedTime_, 0.0f, duration_) : time_;
    }

    float FShotClock::DecorTime() const
    {
        return decorLockToShot_ ? ShotTime() : decorTime_;
    }

    int FShotClock::CurrentBeat() const
    {
        const float t = ShotTime();
        int beat = 1;
        for (size_t i = 0; i < beatTimes_.size(); ++i)
        {
            if (t + 1.0e-3f >= beatTimes_[i])
            {
                beat = static_cast<int>(i) + 1;
            }
        }
        return beat;
    }
}
