#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Assets
{
    class Node;
    class Scene;
}

namespace Runtime
{
    class TerrainComponent;
}

namespace NextWandering
{
    struct FTransporterNodeSet
    {
        std::string Id;
        int ConvoyIndex = 0;
        std::shared_ptr<Assets::Node> Root;
        std::shared_ptr<Assets::Node> Chassis;
        std::shared_ptr<Assets::Node> FlintCore;
        std::vector<std::shared_ptr<Assets::Node>> Wheels;
        glm::vec3 InitialPosition{0.0f};
        glm::quat InitialRotation{1.0f, 0.0f, 0.0f, 0.0f};
    };

    struct FWinchAnchor
    {
        std::string Label;
        glm::vec3 WorldPos{0.0f};
        std::shared_ptr<Assets::Node> Node;
    };

    struct FPlumeNode
    {
        std::shared_ptr<Assets::Node> Node;
        glm::vec3 BaseScale{1.0f};
        glm::quat BaseRotation{1.0f, 0.0f, 0.0f, 0.0f};
        float Phase = 0.0f;
    };

    struct FLevelIndex
    {
        std::vector<FCameraKey> CameraKeys;
        std::vector<FTransporterNodeSet> Transporters;
        std::vector<FWinchAnchor> WinchAnchors;
        std::vector<FPlumeNode> Plumes;
        std::vector<Runtime::TerrainComponent*> Terrains;
        std::unordered_set<uint32_t> IceBridgeBodyIds;

        std::shared_ptr<Assets::Node> PortalGateNode;
        glm::vec3 PortalGateBasePos{0.0f};
        bool HasRelayPad = false;
        glm::vec3 RelayPadPos{0.0f, 0.0f, -320.0f};
        std::shared_ptr<Assets::Node> RelayBeaconNode;
        bool HasFuelTanker = false;
        glm::vec3 FuelTankerPos{80.0f, 0.0f, -60.0f};

        // Layered cosmic pull-out stage nodes driven purely by f(shotTime) and play mode.
        std::vector<std::shared_ptr<Assets::Node>> GroundStageNodes;
        std::shared_ptr<Assets::Node> CloudRingNode;
        std::shared_ptr<Assets::Node> NozzleNode;
        std::shared_ptr<Assets::Node> EarthArcNode;
        std::shared_ptr<Assets::Node> EarthSunNode;
        std::shared_ptr<Assets::Node> StationHeroNode;
        glm::quat StationHeroBaseRot{1.0f, 0.0f, 0.0f, 0.0f};

        float SampleGroundHeight(float worldX, float worldZ, float fallbackY = 0.0f) const;
        static FLevelIndex Build(Assets::Scene& scene, const std::string& pathName);
    };
}
