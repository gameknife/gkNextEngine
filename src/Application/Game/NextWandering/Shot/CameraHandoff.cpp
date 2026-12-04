#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraHandoff.hpp"

#include <algorithm>

#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    void FCameraHandoff::Begin(const FCameraSample& from, float durationSeconds)
    {
        from_ = from;
        elapsed_ = 0.0f;
        duration_ = std::max(0.05f, durationSeconds);
        active_ = true;
    }

    void FCameraHandoff::Cancel()
    {
        active_ = false;
        elapsed_ = 0.0f;
    }

    FCameraSample FCameraHandoff::Update(float deltaSeconds, const FCameraSample& target)
    {
        if (!active_)
        {
            return target;
        }
        elapsed_ += std::max(0.0f, deltaSeconds);
        const float u = std::clamp(elapsed_ / duration_, 0.0f, 1.0f);
        if (u >= 1.0f)
        {
            active_ = false;
            return target;
        }
        const float s = u * u * (3.0f - 2.0f * u);
        FCameraSample out{};
        out.Position = glm::mix(from_.Position, target.Position, s);
        const glm::quat qTarget = glm::dot(from_.Rotation, target.Rotation) < 0.0f ? -target.Rotation : target.Rotation;
        out.Rotation = glm::normalize(glm::slerp(from_.Rotation, qTarget, s));
        out.FovDeg = glm::mix(from_.FovDeg, target.FovDeg, s);
        out.FocalDistance = glm::mix(from_.FocalDistance, target.FocalDistance, s);
        out.Aperture = glm::mix(from_.Aperture, target.Aperture, s);
        return out;
    }
}
