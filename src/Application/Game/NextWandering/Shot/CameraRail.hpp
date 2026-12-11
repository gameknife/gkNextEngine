#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Assets
{
    struct Camera;
}

namespace NextWandering
{
    // Key easing only shapes the two ends of the whole rail: "in" on the first key starts the move
    // from rest, "out" on the last key settles it to rest. Interior keys never stop the camera —
    // a long take keeps flying through its keys with a continuous velocity. "split" on an interior
    // key marks a spatial scale boundary (e.g. 1:1 ground -> 1:1000 Earth swap) so position tangents
    // and speed slopes are solved independently on either side while rotation and FOV stay C1.
    enum class EKeyEase : uint8_t
    {
        Linear,
        EaseIn,
        EaseOut,
        EaseInOut,
        Split,
    };

    struct FCameraKey
    {
        float Time = 0.0f;
        glm::vec3 Position{0.0f};
        glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
        float FovDeg = 45.0f;
        float FocalDistance = 20.0f;
        float Aperture = 0.0f;
        EKeyEase Ease = EKeyEase::Linear;
    };

    struct FCameraSample
    {
        glm::vec3 Position{0.0f};
        glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
        float FovDeg = 45.0f;
        float FocalDistance = 20.0f;
        float Aperture = 0.0f;
    };

    // Long-take camera rail with the path shape and the pacing solved separately:
    //   * shape    — centripetal Catmull-Rom through the key positions (no cusps, no loops);
    //   * pacing   — distance travelled along that curve is a monotone cubic (PCHIP) of time
    //                through the keys' cumulative arc length, so speed is C1-continuous, never
    //                negative and never overshoots; the camera does not brake at every key;
    //   * rotation — cubic quaternion Bezier whose control points come from a time-weighted
    //                angular velocity at each key, so turning rate is continuous too;
    //   * fov/focal/aperture — PCHIP over time.
    class FCameraRail
    {
    public:
        static EKeyEase ParseEase(std::string_view text);
        static float ApplyEase(float u, EKeyEase ease);

        void Clear();
        void SetKeys(std::vector<FCameraKey> keys);

        bool HasKeys() const { return !keys_.empty(); }
        size_t KeyCount() const { return keys_.size(); }
        float Duration() const { return keys_.empty() ? 0.0f : keys_.back().Time; }
        const std::vector<FCameraKey>& Keys() const { return keys_; }

        FCameraSample Sample(float timeSeconds) const;
        // Camera speed (m/s) along the rail at the given time; used by tests and HUD diagnostics.
        float SpeedAt(float timeSeconds) const;
        static void FillEngineCamera(const FCameraSample& sample, Assets::Camera& outCamera);

    private:
        static constexpr int kArcSamples = 256;

        struct FSegment
        {
            float Length = 0.0f;
            float ArcSlope0 = 0.0f;
            float ArcSlope1 = 0.0f;
            // Cumulative arc length at u = i / kArcSamples, i = 0..kArcSamples.
            float ArcLut[kArcSamples + 1] = {};
            glm::quat CtrlA{1.0f, 0.0f, 0.0f, 0.0f};
            glm::quat CtrlB{1.0f, 0.0f, 0.0f, 0.0f};
        };

        void Rebuild();
        size_t FindSegment(float timeSeconds) const;
        glm::vec3 EvalShape(size_t seg, float u) const;
        float ArcToU(size_t seg, float arc) const;
        float EvalArc(size_t seg, float timeSeconds) const;

        std::vector<FCameraKey> keys_;
        std::vector<FSegment> segments_;
        std::vector<float> cumArc_;
        std::vector<float> fovSlope_;
        std::vector<float> focalSlope_;
        std::vector<float> apertureSlope_;
    };
}
