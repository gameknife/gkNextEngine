#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"

#include "Engine/Assets/Core/Model.hpp"

#include <algorithm>
#include <cmath>

#define GLM_ENABLE_EXPERIMENTAL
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

        // Rotation vector (axis * angle, radians) of a unit quaternion, shortest arc.
        glm::vec3 ToRotVec(glm::quat q)
        {
            if (q.w < 0.0f)
            {
                q = -q;
            }
            const glm::vec3 v(q.x, q.y, q.z);
            const float s = glm::length(v);
            if (s < 1.0e-7f)
            {
                return 2.0f * v;
            }
            const float angle = 2.0f * std::atan2(s, q.w);
            return v * (angle / s);
        }

        glm::quat FromRotVec(const glm::vec3& r)
        {
            const float angle = glm::length(r);
            if (angle < 1.0e-7f)
            {
                return glm::normalize(glm::quat(1.0f, 0.5f * r.x, 0.5f * r.y, 0.5f * r.z));
            }
            const glm::vec3 axis = r / angle;
            const float s = std::sin(0.5f * angle);
            return glm::quat(std::cos(0.5f * angle), axis.x * s, axis.y * s, axis.z * s);
        }

        // Shape-preserving piecewise cubic Hermite slopes (Fritsch-Butland weighting, as scipy's
        // PchipInterpolator): monotone data stays monotone, no overshoot, C1 everywhere.
        std::vector<float> PchipSlopes(const std::vector<float>& t, const std::vector<float>& y,
                                       bool flatStart, bool flatEnd)
        {
            const size_t n = t.size();
            std::vector<float> d(n, 0.0f);
            if (n < 2)
            {
                return d;
            }
            std::vector<float> h(n - 1), delta(n - 1);
            for (size_t k = 0; k + 1 < n; ++k)
            {
                h[k] = std::max(t[k + 1] - t[k], 1.0e-5f);
                delta[k] = (y[k + 1] - y[k]) / h[k];
            }
            if (n == 2)
            {
                d[0] = delta[0];
                d[1] = delta[0];
            }
            else
            {
                for (size_t k = 1; k + 1 < n; ++k)
                {
                    const float a = delta[k - 1];
                    const float b = delta[k];
                    if (a * b <= 0.0f)
                    {
                        d[k] = 0.0f;
                        continue;
                    }
                    const float w1 = 2.0f * h[k] + h[k - 1];
                    const float w2 = h[k] + 2.0f * h[k - 1];
                    d[k] = (w1 + w2) / (w1 / a + w2 / b);
                }
                auto edge = [](float h0, float h1, float m0, float m1)
                {
                    float dd = ((2.0f * h0 + h1) * m0 - h0 * m1) / (h0 + h1);
                    if (dd * m0 <= 0.0f)
                    {
                        dd = 0.0f;
                    }
                    else if (m0 * m1 <= 0.0f && std::abs(dd) > 3.0f * std::abs(m0))
                    {
                        dd = 3.0f * m0;
                    }
                    return dd;
                };
                d[0] = edge(h[0], h[1], delta[0], delta[1]);
                d[n - 1] = edge(h[n - 2], h[n - 3], delta[n - 2], delta[n - 3]);
            }
            if (flatStart)
            {
                d[0] = 0.0f;
            }
            if (flatEnd)
            {
                d[n - 1] = 0.0f;
            }
            return d;
        }

        float Hermite(float y0, float y1, float d0, float d1, float h, float s)
        {
            const float s2 = s * s;
            const float s3 = s2 * s;
            return (2.0f * s3 - 3.0f * s2 + 1.0f) * y0 + (s3 - 2.0f * s2 + s) * h * d0 +
                   (-2.0f * s3 + 3.0f * s2) * y1 + (s3 - s2) * h * d1;
        }

        float HermiteDerivative(float y0, float y1, float d0, float d1, float h, float s)
        {
            const float s2 = s * s;
            return ((6.0f * s2 - 6.0f * s) * y0 + (3.0f * s2 - 4.0f * s + 1.0f) * h * d0 +
                    (-6.0f * s2 + 6.0f * s) * y1 + (3.0f * s2 - 2.0f * s) * h * d1) /
                   std::max(h, 1.0e-5f);
        }

        bool StartsFromRest(EKeyEase e)
        {
            return e == EKeyEase::EaseIn || e == EKeyEase::EaseInOut;
        }

        bool EndsAtRest(EKeyEase e)
        {
            return e == EKeyEase::EaseOut || e == EKeyEase::EaseInOut;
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
        if (text == "split")
        {
            return EKeyEase::Split;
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
        segments_.clear();
        cumArc_.clear();
        fovSlope_.clear();
        focalSlope_.clear();
        apertureSlope_.clear();
    }

    void FCameraRail::SetKeys(std::vector<FCameraKey> keys)
    {
        keys_ = std::move(keys);
        std::stable_sort(keys_.begin(), keys_.end(),
                         [](const FCameraKey& a, const FCameraKey& b) { return a.Time < b.Time; });
        // Drop exact time duplicates: a zero-length span has no defined velocity.
        keys_.erase(std::unique(keys_.begin(), keys_.end(),
                                [](const FCameraKey& a, const FCameraKey& b)
                                { return std::abs(a.Time - b.Time) < 1.0e-4f; }),
                    keys_.end());
        for (size_t i = 0; i < keys_.size(); ++i)
        {
            keys_[i].Rotation = glm::normalize(keys_[i].Rotation);
            if (i > 0)
            {
                keys_[i].Rotation = AlignHemisphere(keys_[i - 1].Rotation, keys_[i].Rotation);
            }
        }
        Rebuild();
    }

    glm::vec3 FCameraRail::EvalShape(size_t seg, float u) const
    {
        const size_t i1 = seg;
        const size_t i2 = seg + 1;
        const glm::vec3& p1 = keys_[i1].Position;
        const glm::vec3& p2 = keys_[i2].Position;
        // Extrapolate virtual endpoints at rail ends and spatial scale splits so tangents stay smooth
        // without bleeding a 1:1 ground span into a 1:1000 orbital span.
        const bool breakStart = (i1 == 0) || (keys_[i1].Ease == EKeyEase::Split);
        const bool breakEnd = (i2 + 1 >= keys_.size()) || (keys_[i2].Ease == EKeyEase::Split);
        const glm::vec3 p0 = !breakStart ? keys_[i1 - 1].Position : p1 - (p2 - p1);
        const glm::vec3 p3 = !breakEnd ? keys_[i2 + 1].Position : p2 + (p2 - p1);
        return CentripetalCatmullRom(p0, p1, p2, p3, u);
    }

    void FCameraRail::Rebuild()
    {
        segments_.clear();
        cumArc_.clear();
        fovSlope_.clear();
        focalSlope_.clear();
        apertureSlope_.clear();
        const size_t n = keys_.size();
        if (n < 2)
        {
            return;
        }

        // 1) Shape: per-segment arc-length tables.
        segments_.resize(n - 1);
        cumArc_.assign(n, 0.0f);
        for (size_t s = 0; s + 1 < n; ++s)
        {
            FSegment& seg = segments_[s];
            glm::vec3 prev = keys_[s].Position;
            seg.ArcLut[0] = 0.0f;
            for (int i = 1; i <= kArcSamples; ++i)
            {
                const glm::vec3 p = EvalShape(s, static_cast<float>(i) / static_cast<float>(kArcSamples));
                seg.ArcLut[i] = seg.ArcLut[i - 1] + glm::length(p - prev);
                prev = p;
            }
            seg.Length = seg.ArcLut[kArcSamples];
            cumArc_[s + 1] = cumArc_[s] + seg.Length;
        }

        // 2) Pacing: monotone cubic of travelled distance over time (solved independently across
        //    any spatial scale Split keys), plus continuous fov/focal/aperture.
        std::vector<float> times(n), fov(n), focal(n), aperture(n);
        for (size_t i = 0; i < n; ++i)
        {
            times[i] = keys_[i].Time;
            fov[i] = keys_[i].FovDeg;
            focal[i] = keys_[i].FocalDistance;
            aperture[i] = keys_[i].Aperture;
        }
        const bool flatStart = StartsFromRest(keys_.front().Ease);
        const bool flatEnd = EndsAtRest(keys_.back().Ease);
        size_t spanStart = 0;
        while (spanStart + 1 < n)
        {
            size_t spanEnd = spanStart + 1;
            while (spanEnd + 1 < n && keys_[spanEnd].Ease != EKeyEase::Split)
            {
                ++spanEnd;
            }
            const size_t spanCount = spanEnd - spanStart + 1;
            std::vector<float> spanTimes(spanCount), spanArc(spanCount);
            for (size_t i = 0; i < spanCount; ++i)
            {
                spanTimes[i] = times[spanStart + i];
                spanArc[i] = cumArc_[spanStart + i];
            }
            const std::vector<float> slopes =
                PchipSlopes(spanTimes, spanArc, spanStart == 0 && flatStart, spanEnd == n - 1 && flatEnd);
            for (size_t s = spanStart; s < spanEnd; ++s)
            {
                segments_[s].ArcSlope0 = slopes[s - spanStart];
                segments_[s].ArcSlope1 = slopes[s - spanStart + 1];
            }
            spanStart = spanEnd;
        }
        fovSlope_ = PchipSlopes(times, fov, false, false);
        focalSlope_ = PchipSlopes(times, focal, false, false);
        apertureSlope_ = PchipSlopes(times, aperture, false, false);

        // 3) Rotation: body-frame angular rate per segment, time-weighted at each key, limited
        //    so a Bezier handle never turns further than its own segment does (no overshoot).
        std::vector<glm::vec3> segRate(n - 1);
        std::vector<float> h(n - 1);
        for (size_t s = 0; s + 1 < n; ++s)
        {
            h[s] = std::max(keys_[s + 1].Time - keys_[s].Time, 1.0e-4f);
            segRate[s] = ToRotVec(glm::conjugate(keys_[s].Rotation) * keys_[s + 1].Rotation) / h[s];
        }
        std::vector<glm::vec3> omega(n, glm::vec3(0.0f));
        for (size_t k = 0; k < n; ++k)
        {
            if (k == 0)
            {
                omega[k] = flatStart ? glm::vec3(0.0f) : segRate[0];
                continue;
            }
            if (k == n - 1)
            {
                omega[k] = flatEnd ? glm::vec3(0.0f) : segRate[n - 2];
                continue;
            }
            const glm::vec3& a = segRate[k - 1];
            const glm::vec3& b = segRate[k];
            glm::vec3 w = (h[k] * a + h[k - 1] * b) / (h[k - 1] + h[k]);
            const float limit = 3.0f * std::min(glm::length(a), glm::length(b));
            const float mag = glm::length(w);
            if (mag > limit && mag > 1.0e-7f)
            {
                w *= limit / mag;
            }
            omega[k] = w;
        }
        for (size_t s = 0; s + 1 < n; ++s)
        {
            FSegment& seg = segments_[s];
            seg.CtrlA = AlignHemisphere(keys_[s].Rotation,
                                        keys_[s].Rotation * FromRotVec(omega[s] * (h[s] / 3.0f)));
            seg.CtrlB = AlignHemisphere(seg.CtrlA,
                                        keys_[s + 1].Rotation * FromRotVec(-omega[s + 1] * (h[s] / 3.0f)));
        }
    }

    size_t FCameraRail::FindSegment(float timeSeconds) const
    {
        // keys_ sorted by time; returns s with keys_[s].Time <= t < keys_[s + 1].Time.
        const auto it = std::upper_bound(keys_.begin(), keys_.end(), timeSeconds,
                                         [](float t, const FCameraKey& k) { return t < k.Time; });
        const size_t idx = static_cast<size_t>(std::distance(keys_.begin(), it));
        return std::clamp<size_t>(idx == 0 ? 0 : idx - 1, 0, keys_.size() - 2);
    }

    float FCameraRail::EvalArc(size_t seg, float timeSeconds) const
    {
        const float t0 = keys_[seg].Time;
        const float h = std::max(keys_[seg + 1].Time - t0, 1.0e-5f);
        const float s = std::clamp((timeSeconds - t0) / h, 0.0f, 1.0f);
        const FSegment& sg = segments_[seg];
        const float arc = Hermite(cumArc_[seg], cumArc_[seg + 1], sg.ArcSlope0, sg.ArcSlope1, h, s);
        return std::clamp(arc, cumArc_[seg], cumArc_[seg + 1]);
    }

    float FCameraRail::ArcToU(size_t seg, float arc) const
    {
        const FSegment& sg = segments_[seg];
        if (sg.Length <= 1.0e-5f)
        {
            return 0.0f;
        }
        const float target = std::clamp(arc, 0.0f, sg.Length);
        const float* begin = sg.ArcLut;
        const float* end = sg.ArcLut + kArcSamples + 1;
        const float* it = std::lower_bound(begin, end, target);
        const int hi = std::clamp(static_cast<int>(it - begin), 1, kArcSamples);
        const int lo = hi - 1;
        const float span = std::max(sg.ArcLut[hi] - sg.ArcLut[lo], 1.0e-6f);
        const float frac = std::clamp((target - sg.ArcLut[lo]) / span, 0.0f, 1.0f);
        return (static_cast<float>(lo) + frac) / static_cast<float>(kArcSamples);
    }

    FCameraSample FCameraRail::Sample(float timeSeconds) const
    {
        FCameraSample out{};
        if (keys_.empty())
        {
            return out;
        }
        if (keys_.size() == 1 || segments_.empty() || timeSeconds <= keys_.front().Time)
        {
            const FCameraKey& k = keys_.front();
            return {k.Position, k.Rotation, k.FovDeg, k.FocalDistance, k.Aperture};
        }
        if (timeSeconds >= keys_.back().Time)
        {
            const FCameraKey& k = keys_.back();
            return {k.Position, k.Rotation, k.FovDeg, k.FocalDistance, k.Aperture};
        }

        const size_t seg = FindSegment(timeSeconds);
        const FCameraKey& k1 = keys_[seg];
        const FCameraKey& k2 = keys_[seg + 1];
        const float h = std::max(k2.Time - k1.Time, 1.0e-5f);
        const float s = std::clamp((timeSeconds - k1.Time) / h, 0.0f, 1.0f);

        const float arc = EvalArc(seg, timeSeconds) - cumArc_[seg];
        out.Position = EvalShape(seg, ArcToU(seg, arc));

        const FSegment& sg = segments_[seg];
        const glm::quat q01 = glm::slerp(k1.Rotation, sg.CtrlA, s);
        const glm::quat q12 = glm::slerp(sg.CtrlA, sg.CtrlB, s);
        const glm::quat q23 = glm::slerp(sg.CtrlB, k2.Rotation, s);
        const glm::quat q012 = glm::slerp(q01, q12, s);
        const glm::quat q123 = glm::slerp(q12, q23, s);
        out.Rotation = glm::normalize(glm::slerp(q012, q123, s));

        out.FovDeg = Hermite(k1.FovDeg, k2.FovDeg, fovSlope_[seg], fovSlope_[seg + 1], h, s);
        out.FocalDistance = Hermite(k1.FocalDistance, k2.FocalDistance, focalSlope_[seg], focalSlope_[seg + 1], h, s);
        out.Aperture = Hermite(k1.Aperture, k2.Aperture, apertureSlope_[seg], apertureSlope_[seg + 1], h, s);
        return out;
    }

    float FCameraRail::SpeedAt(float timeSeconds) const
    {
        if (segments_.empty() || timeSeconds < keys_.front().Time || timeSeconds > keys_.back().Time)
        {
            return 0.0f;
        }
        const size_t seg = FindSegment(timeSeconds);
        const float t0 = keys_[seg].Time;
        const float h = std::max(keys_[seg + 1].Time - t0, 1.0e-5f);
        const float s = std::clamp((timeSeconds - t0) / h, 0.0f, 1.0f);
        const FSegment& sg = segments_[seg];
        return std::max(0.0f, HermiteDerivative(cumArc_[seg], cumArc_[seg + 1], sg.ArcSlope0, sg.ArcSlope1, h, s));
    }

    void FCameraRail::FillEngineCamera(const FCameraSample& sample, Assets::Camera& outCamera)
    {
        // Build the view axes directly to preserve direction precision far from the origin.
        const glm::mat3 viewRotation = glm::mat3_cast(glm::conjugate(sample.Rotation));
        outCamera.ModelView = glm::mat4(viewRotation);
        outCamera.ModelView[3] = glm::vec4(-(viewRotation * sample.Position), 1.0f);
        outCamera.FieldOfView = std::clamp(sample.FovDeg, 15.0f, 110.0f);
        outCamera.FocalDistance = std::max(0.5f, sample.FocalDistance);
        outCamera.Aperture = std::max(0.0f, sample.Aperture);
    }
}
