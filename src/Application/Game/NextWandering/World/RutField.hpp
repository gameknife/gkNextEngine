#pragma once

#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <glm/glm.hpp>

namespace NextWandering
{
    // Map-local tyre cuts. Four surrounding samples spread a tyre contact over roughly
    // one metre, avoiding cell-boundary jumps. Only locations with actual spin allocate.
    class FRutField
    {
    public:
        static float DigRate(ESurfaceType surface, float spinMs, float travelMs,
                             float throttle, float range, float tyre, float pressure)
        {
            const float softness = surface == ESurfaceType::Mud ? 1.24f :
                surface == ESurfaceType::DeepSnow ? 1.f : surface == ESurfaceType::ShallowSnow ? 0.16f : 0.f;
            if (softness == 0.f || std::abs(throttle) < 0.05f) return 0.f;
            const float churn = glm::smoothstep(0.6f, 4.8f, spinMs);
            const float dwell = 1.f - glm::smoothstep(0.35f, 3.8f, std::abs(travelMs));
            return 0.40f * softness * churn * dwell * std::abs(throttle) * range * tyre * (1.f + 0.4f * pressure);
        }

        float Sample(glm::vec2 position, float cut = 0.f)
        {
            const auto grid = position / 1.15f;
            const auto base = glm::floor(grid);
            const auto f = grid - base;
            float depth = 0.f;
            for (int i = 0; i < 4; ++i)
            {
                const int x = i & 1, z = i >> 1;
                const float w = (x ? f.x : 1.f - f.x) * (z ? f.y : 1.f - f.y);
                if (w <= 0.f) continue;
                const uint64_t key = (uint64_t(uint32_t(int(base.x) + x)) << 32) | uint32_t(int(base.y) + z);
                auto it = cells_.find(key);
                if (cut > 0.f)
                {
                    if (it == cells_.end())
                    {
                        if (cells_.size() >= 16384)
                        {
                            cells_.erase(order_.front());
                            order_.pop_front();
                        }
                        order_.push_back(key);
                        it = cells_.emplace(key, 0.f).first;
                    }
                    it->second = std::min(1.f, it->second + cut * std::min(1.f, 4.f * w));
                }
                if (it != cells_.end()) depth += w * it->second;
            }
            return depth;
        }

    private:
        std::deque<uint64_t> order_;
        std::unordered_map<uint64_t, float> cells_;
    };
}
