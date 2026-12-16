#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

namespace NextWandering
{
    // An authored line of old tyre tracks (SCAD nw_trail): a route hint across open ground. The
    // world reads two lanes of a truck that came through earlier: tread marks, berms beside them
    // and, when Firm, snow packed hard enough that a deep drift drives like crust inside the lanes.
    struct FTrailPath
    {
        std::vector<glm::vec2> Points; // world XZ, smoothed and resampled (see Smooth)
        float Gauge = 3.1f;            // centre-to-centre distance of the two lanes
        float Wheel = 0.62f;           // tyre width of the vehicle that made it
        float Age = 0.35f;             // 0 fresh .. 1 snowed over: fainter marks, lower and rounder berms
        bool Firm = true;
        bool Bogged = false; // An abandoned attempt, with churn at the stopping axles.

        // Uniform Catmull-Rom through the control points, resampled every `spacing`
        // metres along the curve. Sparse authored corners become a line a truck could have driven.
        static std::vector<glm::vec2> Smooth(const std::vector<glm::vec2>& controls, float spacing)
        {
            std::vector<glm::vec2> dense;
            if (controls.size() < 2)
            {
                return controls;
            }
            const size_t count = controls.size();
            for (size_t i = 0; i + 1 < count; ++i)
            {
                const glm::vec2 p0 = controls[i == 0 ? 0 : i - 1];
                const glm::vec2 p1 = controls[i];
                const glm::vec2 p2 = controls[i + 1];
                const glm::vec2 p3 = controls[std::min(i + 2, count - 1)];
                const int steps = std::max(2, static_cast<int>(std::ceil(glm::distance(p1, p2) / 0.25f)));
                for (int s = 0; s < steps; ++s)
                {
                    const float t = static_cast<float>(s) / static_cast<float>(steps);
                    const float t2 = t * t;
                    const float t3 = t2 * t;
                    dense.push_back(0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                                            (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3));
                }
            }
            dense.push_back(controls.back());

            std::vector<glm::vec2> out{dense.front()};
            float carried = 0.0f;
            for (size_t i = 1; i < dense.size(); ++i)
            {
                glm::vec2 from = dense[i - 1];
                float segment = glm::distance(from, dense[i]);
                while (carried + segment >= spacing && segment > 1e-5f)
                {
                    const float take = spacing - carried;
                    from += (dense[i] - from) * (take / segment);
                    segment -= take;
                    carried = 0.0f;
                    out.push_back(from);
                }
                carried += segment;
            }
            if (glm::distance(out.back(), dense.back()) > 0.05f * spacing)
            {
                out.push_back(dense.back());
            }
            return out;
        }
    };

    // Lane footprint of firm trails, for the per-wheel surface query.
    class FTrailLanes
    {
    public:
        void Add(const FTrailPath& trail)
        {
            if (!trail.Firm || trail.Points.size() < 2)
            {
                return;
            }
            // Wide enough to hold a tyre that rides the rut, its walls included.
            const float halfWidth = 0.80f * trail.Wheel + 0.25f;
            for (const float lane : {-0.5f * trail.Gauge, 0.5f * trail.Gauge})
            {
                glm::vec2 previous{0.0f};
                for (size_t i = 0; i < trail.Points.size(); ++i)
                {
                    const glm::vec2 point = trail.Points[i] + Side(trail.Points, i) * lane;
                    if (i > 0)
                    {
                        AddSegment(previous, point, halfWidth);
                    }
                    previous = point;
                }
            }
        }

        bool OnLane(glm::vec2 position) const
        {
            const auto cell = cells_.find(Key(glm::ivec2(glm::floor(position / cellSize))));
            if (cell == cells_.end())
            {
                return false;
            }
            for (const uint32_t index : cell->second)
            {
                const FSegment& s = segments_[index];
                const glm::vec2 ab = s.B - s.A;
                const float t = glm::clamp(glm::dot(position - s.A, ab) / std::max(glm::dot(ab, ab), 1e-8f), 0.0f, 1.0f);
                if (glm::distance(position, s.A + ab * t) <= s.HalfWidth)
                {
                    return true;
                }
            }
            return false;
        }

        bool Empty() const { return segments_.empty(); }

        // Unit vector to the left of travel at point i (the lanes sit at +-gauge/2 along it).
        static glm::vec2 Side(const std::vector<glm::vec2>& points, size_t i)
        {
            const glm::vec2 ahead = points[std::min(i + 1, points.size() - 1)];
            const glm::vec2 behind = points[i == 0 ? 0 : i - 1];
            const glm::vec2 tangent = ahead - behind;
            const float length = glm::length(tangent);
            return length > 1e-5f ? glm::vec2(-tangent.y, tangent.x) / length : glm::vec2(0.0f, 1.0f);
        }

    private:
        static constexpr float cellSize = 16.0f;
        struct FSegment
        {
            glm::vec2 A;
            glm::vec2 B;
            float HalfWidth;
        };

        static uint64_t Key(glm::ivec2 cell)
        {
            return (static_cast<uint64_t>(static_cast<uint32_t>(cell.x)) << 32) | static_cast<uint32_t>(cell.y);
        }

        void AddSegment(glm::vec2 a, glm::vec2 b, float halfWidth)
        {
            const auto index = static_cast<uint32_t>(segments_.size());
            segments_.push_back({a, b, halfWidth});
            const glm::ivec2 lo(glm::floor((glm::min(a, b) - halfWidth) / cellSize));
            const glm::ivec2 hi(glm::floor((glm::max(a, b) + halfWidth) / cellSize));
            for (int z = lo.y; z <= hi.y; ++z)
            {
                for (int x = lo.x; x <= hi.x; ++x)
                {
                    cells_[Key({x, z})].push_back(index);
                }
            }
        }

        std::vector<FSegment> segments_;
        std::unordered_map<uint64_t, std::vector<uint32_t>> cells_;
    };
}
