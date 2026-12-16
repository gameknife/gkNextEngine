#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/RoadGraph.hpp"

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <limits>
#include <nlohmann/json.hpp>
#include <queue>

namespace NextWandering
{
    namespace
    {
        constexpr float kEndJoin = 10.0f;    // a road end meets a road within its half width + this
        constexpr float kHubMin = 20.0f;     // a site's hub reaches road points at least this far
        constexpr float kHubEndReach = 40.0f; // ... and road ends this far past its pad
        constexpr float kTurnLook = 30.0f;   // the turn angle compares the route this far each side

        float ProjectT(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b)
        {
            const glm::vec2 d = b - a;
            const float len2 = glm::dot(d, d);
            return len2 > 1e-6f ? std::clamp(glm::dot(p - a, d) / len2, 0.0f, 1.0f) : 0.0f;
        }

        float Cross(const glm::vec2& a, const glm::vec2& b) { return a.x * b.y - a.y * b.x; }

        const std::string kEmpty;
    }

    void FRoadGraph::Clear()
    {
        nodes_.clear();
        roads_.clear();
        segments_.clear();
        gates_.clear();
        sites_.clear();
    }

    const std::string& FRoadGraph::RoadLabel(int road) const
    {
        if (road < 0 || road >= RoadCount()) return kEmpty;
        return roads_[road].Label.empty() ? roads_[road].Name : roads_[road].Label;
    }

    const std::string& FRoadGraph::RoadName(int road) const
    {
        return road >= 0 && road < RoadCount() ? roads_[road].Name : kEmpty;
    }

    int FRoadGraph::AddNode(const glm::vec2& p)
    {
        nodes_.push_back({p, {}});
        return static_cast<int>(nodes_.size()) - 1;
    }

    void FRoadGraph::Link(int a, int b, int road, int gate)
    {
        const float len = glm::length(nodes_[a].Point - nodes_[b].Point);
        nodes_[a].Edges.push_back({b, len, road, gate});
        nodes_[b].Edges.push_back({a, len, road, gate});
    }

    int FRoadGraph::Gate(const std::string& contract)
    {
        if (contract.empty()) return -1;
        const auto it = std::find(gates_.begin(), gates_.end(), contract);
        if (it != gates_.end()) return static_cast<int>(it - gates_.begin());
        gates_.push_back(contract);
        return static_cast<int>(gates_.size()) - 1;
    }

    int FRoadGraph::Split(const FSegment& s, float t)
    {
        if (t <= 1e-4f) return s.A;
        if (t >= 1.0f - 1e-4f) return s.B;
        const int n = AddNode(glm::mix(nodes_[s.A].Point, nodes_[s.B].Point, t));
        Link(n, s.A, s.Road, s.Gate);
        Link(n, s.B, s.Road, s.Gate);
        return n;
    }

    bool FRoadGraph::Load(std::string_view json, std::string* error)
    {
        Clear();
        const auto fail = [&](const std::string& why)
        {
            Clear();
            if (error) *error = why;
            return false;
        };
        nlohmann::json root;
        try
        {
            root = nlohmann::json::parse(json.begin(), json.end());
        }
        catch (const std::exception& e)
        {
            return fail(e.what());
        }
        const auto roads = root.find("roads");
        if (roads == root.end() || !roads->is_array() || roads->empty()) return fail("no roads");

        for (const auto& r : *roads)
        {
            FRoad road;
            road.Name = r.value("name", std::string());
            road.Label = r.value("label", std::string());
            road.HalfWidth = r.value("hw", 4.0f);
            const auto pts = r.find("pts");
            if (pts == r.end() || !pts->is_array() || pts->size() < 2)
                return fail(fmt::format("road '{}' needs two points or more", road.Name));
            const int index = static_cast<int>(roads_.size());
            const int gate = Gate(r.value("until", std::string()));
            road.First = static_cast<int>(nodes_.size());
            for (const auto& p : *pts)
            {
                if (!p.is_array() || p.size() < 2) return fail(fmt::format("road '{}' has a bad point", road.Name));
                AddNode({p[0].get<float>(), p[1].get<float>()});
            }
            road.Count = static_cast<int>(pts->size());
            for (int i = 1; i < road.Count; ++i)
            {
                const int a = road.First + i - 1;
                const int b = road.First + i;
                segments_.push_back({a, b, index, gate});
            }
            roads_.push_back(std::move(road));
        }

        // Closures shut every stretch that passes near them.
        if (const auto closures = root.find("closures"); closures != root.end() && closures->is_array())
        {
            for (const auto& c : *closures)
            {
                const glm::vec2 at(c.value("x", 0.0f), c.value("y", 0.0f));
                const float r = c.value("r", 10.0f);
                const int gate = Gate(c.value("until", std::string()));
                if (gate < 0) continue;
                for (FSegment& s : segments_)
                {
                    const glm::vec2 a = nodes_[s.A].Point;
                    const glm::vec2 b = nodes_[s.B].Point;
                    if (glm::length(at - glm::mix(a, b, ProjectT(at, a, b))) < r) s.Gate = gate;
                }
            }
        }
        const size_t roadSegments = segments_.size();
        for (const FSegment& s : segments_) Link(s.A, s.B, s.Road, s.Gate);

        // Crossings: two roads meet where their stretches cross.
        for (size_t i = 0; i < roadSegments; ++i)
        {
            const FSegment si = segments_[i];
            const glm::vec2 a = nodes_[si.A].Point;
            const glm::vec2 b = nodes_[si.B].Point;
            for (size_t j = i + 1; j < roadSegments; ++j)
            {
                const FSegment sj = segments_[j];
                if (sj.Road == si.Road) continue;
                const glm::vec2 c = nodes_[sj.A].Point;
                const glm::vec2 d = nodes_[sj.B].Point;
                if (std::max(a.x, b.x) < std::min(c.x, d.x) || std::max(c.x, d.x) < std::min(a.x, b.x) ||
                    std::max(a.y, b.y) < std::min(c.y, d.y) || std::max(c.y, d.y) < std::min(a.y, b.y))
                    continue;
                const glm::vec2 r = b - a;
                const glm::vec2 q = d - c;
                const float den = Cross(r, q);
                if (std::abs(den) < 1e-6f) continue;
                const float t = Cross(c - a, q) / den;
                const float u = Cross(c - a, r) / den;
                if (t <= 0.0f || t >= 1.0f || u <= 0.0f || u >= 1.0f) continue;
                const int x = Split(si, t);
                const int y = Split(sj, u);
                if (x != y) Link(x, y, -1, -1);
            }
        }

        // Road ends meet the road they touch.
        for (int ri = 0; ri < RoadCount(); ++ri)
        {
            const FRoad& road = roads_[ri];
            for (const int end : {road.First, road.First + road.Count - 1})
            {
                const glm::vec2 p = nodes_[end].Point;
                for (int rj = 0; rj < RoadCount(); ++rj)
                {
                    if (rj == ri) continue;
                    float best = roads_[rj].HalfWidth + kEndJoin;
                    int bestSegment = -1;
                    float bestT = 0.0f;
                    for (size_t s = 0; s < roadSegments; ++s)
                    {
                        if (segments_[s].Road != rj) continue;
                        const glm::vec2 a = nodes_[segments_[s].A].Point;
                        const glm::vec2 b = nodes_[segments_[s].B].Point;
                        const float t = ProjectT(p, a, b);
                        const float dist = glm::length(p - glm::mix(a, b, t));
                        if (dist < best)
                        {
                            best = dist;
                            bestSegment = static_cast<int>(s);
                            bestT = t;
                        }
                    }
                    if (bestSegment >= 0)
                    {
                        const int n = Split(segments_[bestSegment], bestT);
                        if (n != end) Link(end, n, -1, -1);
                    }
                }
            }
        }

        // Sites are hubs.
        const int roadNodes = static_cast<int>(nodes_.size());
        if (const auto sites = root.find("sites"); sites != root.end() && sites->is_array())
        {
            for (const auto& s : *sites)
            {
                const std::string id = s.value("id", std::string());
                if (id.empty()) continue;
                const glm::vec2 at(s.value("x", 0.0f), s.value("y", 0.0f));
                const float pad = std::max(s.value("r", 0.0f), kHubMin);
                const int hub = AddNode(at);
                sites_[id] = hub;
                for (int n = 0; n < roadNodes; ++n)
                {
                    const float dist = glm::length(nodes_[n].Point - at);
                    if (dist < pad) Link(hub, n, -1, -1);
                }
                for (const FRoad& road : roads_)
                {
                    for (const int end : {road.First, road.First + road.Count - 1})
                    {
                        const float dist = glm::length(nodes_[end].Point - at);
                        if (dist >= pad && dist < pad + kHubEndReach) Link(hub, end, -1, -1);
                    }
                }
                if (nodes_[hub].Edges.empty())
                {
                    // Off the road (a truck stuck in a drift): leave the road at its nearest point.
                    int nearest = 0;
                    for (int n = 1; n < roadNodes; ++n)
                    {
                        if (glm::length(nodes_[n].Point - at) < glm::length(nodes_[nearest].Point - at)) nearest = n;
                    }
                    Link(hub, nearest, -1, -1);
                }
            }
        }
        return true;
    }

    bool FRoadGraph::Route(const glm::vec2& from, std::string_view site, const FIsDone& done, FRoute& out) const
    {
        out = {};
        const auto target = sites_.find(std::string(site));
        if (target == sites_.end() || segments_.empty()) return false;

        // Join the road network at the nearest road stretch, open or not.
        int start = -1;
        float startT = 0.0f;
        float startDist = std::numeric_limits<float>::max();
        for (size_t s = 0; s < segments_.size(); ++s)
        {
            const glm::vec2 a = nodes_[segments_[s].A].Point;
            const glm::vec2 b = nodes_[segments_[s].B].Point;
            const float t = ProjectT(from, a, b);
            const float dist = glm::length(from - glm::mix(a, b, t));
            if (dist < startDist)
            {
                startDist = dist;
                start = static_cast<int>(s);
                startT = t;
            }
        }
        const FSegment& seg = segments_[start];
        const glm::vec2 entry = glm::mix(nodes_[seg.A].Point, nodes_[seg.B].Point, startT);

        std::vector<char> open(gates_.size());
        for (size_t g = 0; g < gates_.size(); ++g) open[g] = done ? done(gates_[g]) : false;

        const float inf = std::numeric_limits<float>::max();
        std::vector<float> cost(nodes_.size(), inf);
        std::vector<int> prev(nodes_.size(), -1);
        std::vector<int> prevRoad(nodes_.size(), seg.Road);
        using FItem = std::pair<float, int>;
        std::priority_queue<FItem, std::vector<FItem>, std::greater<FItem>> queue;
        const float segLen = glm::length(nodes_[seg.B].Point - nodes_[seg.A].Point);
        cost[seg.A] = startT * segLen;
        cost[seg.B] = std::min(cost[seg.B], (1.0f - startT) * segLen);
        queue.push({cost[seg.A], seg.A});
        queue.push({cost[seg.B], seg.B});
        const int goal = target->second;
        while (!queue.empty())
        {
            const auto [c, n] = queue.top();
            queue.pop();
            if (c > cost[n]) continue;
            if (n == goal) break;
            for (const FEdge& e : nodes_[n].Edges)
            {
                if (e.Gate >= 0 && !open[e.Gate]) continue;
                const float next = c + e.Length;
                if (next < cost[e.To])
                {
                    cost[e.To] = next;
                    prev[e.To] = n;
                    prevRoad[e.To] = e.Road;
                    queue.push({next, e.To});
                }
            }
        }
        if (cost[goal] == inf) return false;

        std::vector<int> path;
        for (int n = goal; n >= 0; n = prev[n]) path.push_back(n);
        std::reverse(path.begin(), path.end());
        out.Points.push_back(entry);
        out.Roads.push_back(seg.Road);
        for (const int n : path)
        {
            if (glm::length(nodes_[n].Point - out.Points.back()) < 0.01f) continue;
            out.Points.push_back(nodes_[n].Point);
            out.Roads.push_back(prev[n] >= 0 ? prevRoad[n] : seg.Road);
        }
        if (out.Points.size() < 2)
        {
            out.Points.push_back(nodes_[goal].Point);
            out.Roads.push_back(-1);
        }
        out.Length = cost[goal];
        out.StartOffset = startDist;
        return true;
    }

    FRoadGraph::FTurn FRoadGraph::NextTurn(const FRoute& route, const FRoadGraph& graph)
    {
        FTurn turn;
        const size_t count = route.Points.size();
        std::string current;
        for (size_t i = 0; i < count && current.empty(); ++i)
        {
            if (route.Roads[i] >= 0) current = graph.RoadLabel(route.Roads[i]);
        }
        float along = 0.0f;
        for (size_t i = 1; i < count; ++i)
        {
            const int road = route.Roads[i];
            if (road >= 0 && graph.RoadLabel(road) != current)
            {
                // The junction is where the new road starts: the last point before it.
                const size_t j = i - 1;
                turn.Index = static_cast<int>(i);
                turn.Road = road;
                turn.Distance = along;
                const auto walk = [&](size_t from, int step)
                {
                    glm::vec2 p = route.Points[from];
                    float left = kTurnLook;
                    for (size_t k = from; left > 0.0f;)
                    {
                        if ((step < 0 && k == 0) || (step > 0 && k + 1 >= count)) break;
                        const size_t n = step < 0 ? k - 1 : k + 1;
                        const float d = glm::length(route.Points[n] - route.Points[k]);
                        if (d >= left)
                        {
                            p = glm::mix(route.Points[k], route.Points[n], left / std::max(d, 1e-4f));
                            break;
                        }
                        left -= d;
                        p = route.Points[n];
                        k = n;
                    }
                    return p;
                };
                const glm::vec2 at = route.Points[j];
                const glm::vec2 in = at - walk(j, -1);
                const glm::vec2 out = walk(j, 1) - at;
                if (glm::length(in) > 1e-3f && glm::length(out) > 1e-3f)
                {
                    turn.AngleDeg = glm::degrees(std::atan2(Cross(in, out), glm::dot(in, out)));
                }
                return turn;
            }
            along += glm::length(route.Points[i] - route.Points[i - 1]);
        }
        return turn;
    }
}
