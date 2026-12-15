#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include <array>
#include <cmath>

namespace NextWandering
{
    struct FDriveMix
    {
        enum ELayer : size_t { Idle, Pull, High, Road, Ice, Snow, Deep, SkidRoad, SkidIce, SkidSnow, Reel, Count };
        static constexpr std::array<const char*, Count> names = {
            "idle", "pull", "high", "road", "ice", "snow", "deep", "skid_road", "skid_ice", "skid_snow", "reel"
        };
        std::array<float, Count> Gain{};
        std::array<float, Count> Pitch{};

        FDriveMix(float rpm, float throttle, float load, bool powered, bool reeling, float kmh)
        {
            Pitch.fill(1.0f);
            const float rev = glm::smoothstep(650.0f, 2350.0f, rpm);
            const float pull = glm::smoothstep(0.0f, 0.46f, rev + throttle * 0.26f);
            const float high = glm::smoothstep(0.38f, 0.94f, rev);
            const float effort = powered ? 0.16f + throttle * (0.12f + 0.055f * load) : 0.0f;
            Gain[Idle] = powered ? 0.19f * std::sqrt(1.0f - pull) : 0.0f;
            Gain[Pull] = effort * std::sqrt(pull * (1.0f - high));
            Gain[High] = effort * std::sqrt(high);
            Pitch[Idle] = 1.0f + rev * 0.24f;
            Pitch[Pull] = 0.85f + rev * 0.40f;
            Pitch[High] = 0.82f + rev * 0.26f;
            Gain[Reel] = reeling ? 0.13f : 0.0f;
            const float speed = glm::smoothstep(0.3f, 30.0f, kmh);
            roll_ = glm::smoothstep(0.3f, 6.0f, kmh) * (0.12f + 0.11f * speed);
            for (size_t i = Road; i <= Deep; ++i)
            {
                Pitch[i] = 0.83f + 0.36f * speed;
            }
        }

        // Each contacting tyre contributes its share, including on mixed ground.
        void AddContact(ESurfaceType surface, float slip, int wheels = 8)
        {
            constexpr size_t surfaces = static_cast<size_t>(ESurfaceType::Count);
            constexpr std::array<ELayer, surfaces> rolling = {Road, Ice, Snow, Deep, Road, Ice, Deep};
            constexpr std::array<ELayer, surfaces> sliding = {SkidRoad, SkidIce, SkidSnow, SkidSnow, SkidRoad, SkidIce, SkidSnow};
            constexpr std::array<float, surfaces> texture = {0.68f, 0.78f, 0.90f, 1.16f, 1.18f, 0.96f, 1.28f};
            const size_t index = static_cast<size_t>(surface);
            const float spin = glm::smoothstep(0.13f, 0.72f, std::abs(slip));
            Gain[rolling[index]] += roll_ * texture[index] * (1.0f - 0.45f * spin) / wheels;
            Gain[sliding[index]] += spin * 0.20f / wheels;
        }

    private:
        float roll_ = 0.0f;
    };
}
