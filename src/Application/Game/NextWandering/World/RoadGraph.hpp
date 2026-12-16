#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <glm/vec2.hpp>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace NextWandering
{
    // Route guidance over a map's road network (`roads_<take>.json`, written by the map generator),
    // in authoring coordinates (x east, y north). The file only lists polylines; the junctions are
    // found here:
    //   - a road's end meets the road it touches (within that road's half width + 10 m);
    //   - two roads that cross meet where they cross;
    //   - a site is a hub: road points on its pad meet it, and so do road ends up to 40 m past the pad.
    //     A site off every road (a truck in a drift) meets the road at its nearest point.
    // A road with `until` (a bridge) and the road stretches near a closure stay shut until their
    // contract is done.
    class FRoadGraph
    {
    public:
        struct FRoute
        {
            // From the point on the road nearest the start to the site.
            std::vector<glm::vec2> Points;
            // Road of the stretch that ends at each point (Points[0] has its start road); -1 across a pad.
            std::vector<int> Roads;
            float Length = 0.f;
            // How far the start is from the road it joins.
            float StartOffset = 0.f;
        };
        struct FTurn
        {
            int Index = -1;      // first route point on the new road
            int Road = -1;
            float Distance = 0.f; // along the route from its start
            float AngleDeg = 0.f; // + left, - right
        };
        using FIsDone = std::function<bool(std::string_view contract)>;

        bool Load(std::string_view json, std::string* error = nullptr);
        void Clear();
        bool Empty() const { return nodes_.empty(); }
        bool HasSite(std::string_view id) const { return sites_.contains(std::string(id)); }
        int RoadCount() const { return static_cast<int>(roads_.size()); }
        const std::string& RoadLabel(int road) const;
        const std::string& RoadName(int road) const;

        // Shortest route along open roads; false when the site is unknown or cut off.
        bool Route(const glm::vec2& from, std::string_view site, const FIsDone& done, FRoute& out) const;
        // The next point where the route changes to a road with another label; Index -1 if none.
        static FTurn NextTurn(const FRoute& route, const FRoadGraph& graph);

    private:
        struct FEdge
        {
            int To = -1;
            float Length = 0.f;
            int Road = -1;
            int Gate = -1; // index into gates_, -1 = always open
        };
        struct FNode
        {
            glm::vec2 Point{0.f};
            std::vector<FEdge> Edges;
        };
        struct FRoad
        {
            std::string Name;
            std::string Label;
            float HalfWidth = 4.f;
            int First = 0; // first node
            int Count = 0;
        };
        struct FSegment
        {
            int A = -1;
            int B = -1;
            int Road = -1;
            int Gate = -1;
        };

        int AddNode(const glm::vec2& p);
        void Link(int a, int b, int road, int gate);
        int Gate(const std::string& contract);
        // Puts a node on segment s at parameter t (0..1), wired to both ends; returns it.
        int Split(const FSegment& s, float t);

        std::vector<FNode> nodes_;
        std::vector<FRoad> roads_;
        std::vector<FSegment> segments_;
        std::vector<std::string> gates_;
        std::unordered_map<std::string, int> sites_;
    };
}
