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
    enum class EKeyEase : uint8_t
    {
        Linear,
        EaseIn,
        EaseOut,
        EaseInOut,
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

    // Centripetal Catmull-Rom + normalized cubic quaternion (Squad) camera spline
    // with per-segment easing and FOV / focal interpolation.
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
        static void FillEngineCamera(const FCameraSample& sample, Assets::Camera& outCamera);

    private:
        std::vector<FCameraKey> keys_;
    };
}
