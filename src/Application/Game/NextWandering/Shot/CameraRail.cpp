#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"

#include "Engine/Assets/Core/Model.hpp"

#include <algorithm>
#include <cmath>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

namespace NextWandering
{
    namespace
    {
        // Centripetal Catmull-Rom (alpha = 0.5) avoids cusps and overshoots across unequal spans.
        glm::vec3 CentripetalCatmullRom(const glm::vec3& p0, const glm::vec3& p1,
                                        const glm::vec3& p2, const glm::vec3& p3, float u)
        {
            auto knot = [](float ti, const glm::vec3& a, const glm::vec3& b)
            {
                const float d = glm::length(b - a);
                return ti + std::max(std::sqrt(d), 1.0e-3f);
            };
            const float t0 = 0.0f;
            const float t1 = knot(t0, p0, p1);
            const float t2 = knot(t1, p1, p2);
            const float t3 = knot(t2, p2, p3);
            const float t = glm::mix(t1, t2, std::clamp(u, 0.0f, 1.0f));

            auto lerpRatio = [](const glm::vec3& a, const glm::vec3& b, float ta, float tb, float tv)
            {
                const float span = std::max(tb - ta, 1.0e-5f);
                return ((tb - tv) / span) * a + ((tv - ta) / span) * b;
            };

            const glm::vec3 a1 = lerpRatio(p0, p1, t0, t1, t);
            const glm::vec3 a2 = lerpRatio(p1, p2, t1, t2, t);
            const glm::vec3 a3 = lerpRatio(p2, p3, t2, t3, t);
            const glm::vec3 b1 = lerpRatio(a1, a2, t0, t2, t);
            const glm::vec3 b2 = lerpRatio(a2, a3, t1, t3, t);
            return lerpRatio(b1, b2, t1, t2, t);
        }

        glm::quat AlignHemisphere(const glm::quat& ref, const glm::quat& q)
        {
            return glm::dot(ref, q) < 0.0f ? -q : q;
        }
    }

    EKeyEase FCameraRail::ParseEase(std::string_view text)
    {
        if (text == "in")
        {
            return EKeyEase::EaseIn;
        }
        if (text == "out")
        {
            return EKeyEase::EaseOut;
        }
        if (text == "inout" || text == "smooth")
        {
            return EKeyEase::EaseInOut;
        }
        return EKeyEase::Linear;
    }

    float FCameraRail::ApplyEase(float u, EKeyEase ease)
    {
        const float t = std::clamp(u, 0.0f, 1.0f);
        switch (ease)
        {
        case EKeyEase::EaseIn:
            return t * t;
        case EKeyEase::EaseOut:
            return 1.0f - (1.0f - t) * (1.0f - t);
        case EKeyEase::EaseInOut:
            return t * t * (3.0f - 2.0f * t);
        case EKeyEase::Linear:
        default:
            return t;
        }
    }

    void FCameraRail::Clear()
    {
        keys_.clear();
    }

    void FCameraRail::SetKeys(std::vector<FCameraKey> keys)
    {
        keys_ = std::move(keys);
        std::sort(keys_.begin(), keys_.end(),
                  [](const FCameraKey& a, const FCameraKey& b) { return a.Time < b.Time; });
        for (size_t i = 0; i < keys_.size(); ++i)
        {
            keys_[i].Rotation = glm::normalize(keys_[i].Rotation);
            if (i > 0)
            {
                keys_[i].Rotation = AlignHemisphere(keys_[i - 1].Rotation, keys_[i].Rotation);
            }
        }
    }

    FCameraSample FCameraRail::Sample(float timeSeconds) const
    {
        FCameraSample out{};
        if (keys_.empty())
        {
            return out;
        }
        if (keys_.size() == 1 || timeSeconds <= keys_.front().Time)
        {
            const FCameraKey& k = keys_.front();
            return {k.Position, k.Rotation, k.FovDeg, k.FocalDistance, k.Aperture};
        }
        if (timeSeconds >= keys_.back().Time)
        {
            const FCameraKey& k = keys_.back();
            return {k.Position, k.Rotation, k.FovDeg, k.FocalDistance, k.Aperture};
        }

        size_t i1 = 0;
        while (i1 + 1 < keys_.size() && keys_[i1 + 1].Time < timeSeconds)
        {
            ++i1;
        }
        const size_t i2 = std::min(i1 + 1, keys_.size() - 1);
        const size_t i0 = i1 > 0 ? i1 - 1 : i1;
        const size_t i3 = std::min(i2 + 1, keys_.size() - 1);

        const FCameraKey& k0 = keys_[i0];
        const FCameraKey& k1 = keys_[i1];
        const FCameraKey& k2 = keys_[i2];
        const FCameraKey& k3 = keys_[i3];

        const float span = std::max(k2.Time - k1.Time, 1.0e-5f);
        const float rawU = std::clamp((timeSeconds - k1.Time) / span, 0.0f, 1.0f);
        const float u = ApplyEase(rawU, k2.Ease);

        // Extrapolate virtual endpoints cleanly so start and end tangents are smooth.
        const glm::vec3 p0 = (i0 == i1) ? (k1.Position - (k2.Position - k1.Position)) : k0.Position;
        const glm::vec3 p3 = (i3 == i2) ? (k2.Position + (k2.Position - k1.Position)) : k3.Position;
        out.Position = CentripetalCatmullRom(p0, k1.Position, k2.Position, p3, u);

        const glm::quat q0 = AlignHemisphere(k1.Rotation, k0.Rotation);
        const glm::quat q2 = AlignHemisphere(k1.Rotation, k2.Rotation);
        const glm::quat q3 = AlignHemisphere(q2, k3.Rotation);
        const glm::quat s1 = glm::intermediate(q0, k1.Rotation, q2);
        const glm::quat s2 = glm::intermediate(k1.Rotation, q2, q3);
        out.Rotation = glm::normalize(glm::squad(k1.Rotation, q2, s1, s2, u));

        out.FovDeg = glm::mix(k1.FovDeg, k2.FovDeg, u);
        out.FocalDistance = glm::mix(k1.FocalDistance, k2.FocalDistance, u);
        out.Aperture = glm::mix(k1.Aperture, k2.Aperture, u);
        return out;
    }

    void FCameraRail::FillEngineCamera(const FCameraSample& sample, Assets::Camera& outCamera)
    {
        const glm::vec3 forward = sample.Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 up = sample.Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
        outCamera.ModelView = glm::lookAtRH(sample.Position, sample.Position + forward, up);
        outCamera.FieldOfView = std::clamp(sample.FovDeg, 15.0f, 110.0f);
        outCamera.FocalDistance = std::max(0.5f, sample.FocalDistance);
        outCamera.Aperture = std::max(0.0f, sample.Aperture);
    }
}
