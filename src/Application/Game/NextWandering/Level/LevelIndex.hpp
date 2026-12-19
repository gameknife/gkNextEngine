#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"
#include "Application/Game/NextWandering/World/TrailPath.hpp"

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
        float CruiseSpeed = 6.2f; // m/s along the authored heading; 0 = parked
        // Part of the playable fleet (fleet = false: a film-only truck, e.g. the antarctic plaza line-up).
        bool Fleet = true;
        bool ExplicitId = false;
        std::shared_ptr<Assets::Node> Root;
        std::shared_ptr<Assets::Node> Chassis;
        std::array<std::shared_ptr<Assets::Node>, 2> CabDoors;
        std::array<std::shared_ptr<Assets::Node>, 2> Mudflaps{};
        struct FWhipSection
        {
            std::shared_ptr<Assets::Node> Node;
            glm::vec3 Rest;
        };
        std::vector<FWhipSection> Whip;
        std::shared_ptr<Assets::Node> ParcelShutter;
        std::shared_ptr<Assets::Node> FlintCore;
        std::shared_ptr<Assets::Node> RescueMarker;
        std::shared_ptr<Assets::Node> BedFrame;
        std::array<std::shared_ptr<Assets::Node>, 2> Modules{};
        std::array<std::shared_ptr<Assets::Node>, 2> Weathering{};
        std::shared_ptr<Assets::Node> Saddle;
        std::array<std::shared_ptr<Assets::Node>, 3> Accessories{};
        // Hopper ore + flint glow (child of FlintCore): shown while the bay carries bulk flint.
        std::shared_ptr<Assets::Node> OreLoad;
        std::vector<std::shared_ptr<Assets::Node>> Wheels;
        std::vector<std::shared_ptr<Assets::Node>> IceStuds;
        std::vector<std::shared_ptr<Assets::Node>> SnowLugs;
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

    // Haul map markers (n017_level.scad Layer 1e).
    struct FSiteMarker
    {
        std::string Id;
        std::string Kind;
        float Radius = 15.0f;
        glm::vec3 Position{0.0f};
        glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
    };

    struct FCargoNode
    {
        std::string Type;
        std::string Home;
        int Index = 0;
        std::shared_ptr<Assets::Node> Node;
        glm::vec3 Position{0.0f};
        glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
    };

    struct FStateNode
    {
        std::string Contract;
        std::string Phase = "done";
        std::shared_ptr<Assets::Node> Node;
    };

    // A local cloud volume placed by the scene (wa_cloud_anchor): its centre and shape.
    struct FCloudAnchor
    {
        std::string Kind;           // face | summit | shaft | sea
        glm::vec3 Center{0.0f};     // engine space
        float OuterRadius = 1000.0f;
        float HalfHeight = 200.0f;
        float InnerRadius = 0.0f;
        float EdgeWidth = 300.0f;
        float Extinction = 0.02f;
        float NoiseScale = 0.004f;
    };

    struct FLevelIndex
    {
        std::vector<FCameraKey> CameraKeys;
        std::vector<FTransporterNodeSet> Transporters;
        std::array<FTransporterNodeSet, 2> Semi;
        std::array<std::shared_ptr<Assets::Node>, 2> Legs;
        std::vector<FWinchAnchor> WinchAnchors;
        std::vector<FPlumeNode> Plumes;
        std::vector<Runtime::TerrainComponent*> Terrains;
        std::unordered_set<uint32_t> IceBridgeBodyIds;
        // Structure surfaces that drive like packed road (metadata deck = true, e.g. the new steel bridge).
        std::unordered_set<uint32_t> DeckBodyIds;
        std::vector<FSiteMarker> Sites;
        // Authored old tracks (nw_trail) and the lanes of the firm ones, which pack deep snow.
        std::vector<FTrailPath> Trails;
        std::shared_ptr<FTrailLanes> TrailLanes;
        std::vector<FCargoNode> Cargo;
        std::vector<FStateNode> States;
        // Top lamp-head world positions of we_prop_light_mast / we_prop_light_tower nodes.
        std::vector<glm::vec3> LightMasts;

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
        std::shared_ptr<Assets::Node> NozzleCloudsNode;
        std::shared_ptr<Assets::Node> EarthArcNode;
        std::shared_ptr<Assets::Node> EarthSurfaceNode;
        std::shared_ptr<Assets::Node> EarthCloudsNode;
        float EarthSurfaceRadius = 0.0f;
        std::shared_ptr<Assets::Node> EarthLimbNode;
        // Earth radius (the limb module's R) and the limb ring's authored placement, which the game
        // slides onto the planet's tangent circle as the camera approaches or leaves.
        float EarthRadius = 4600.0f;
        glm::vec3 EarthLimbBaseTranslation{0.0f};
        glm::vec3 EarthLimbBaseScale{1.0f};
        std::shared_ptr<Assets::Node> SunNode;
        glm::vec3 SunBaseTranslation{0.0f}; // authored local translation (the second take moves the sun)
        std::shared_ptr<Assets::Node> StarsNode;
        std::shared_ptr<Assets::Node> StationHeroNode;

        // Second take (kit_wandering_antarctic): cloud volumes and the memorial plaque.
        std::vector<FCloudAnchor> CloudAnchors;
        std::shared_ptr<Assets::Node> PlaqueNode;
        const FCloudAnchor* FindCloudAnchor(const std::string& kind) const;

        // Deep-space sun light direction (engine space, towards the sun): the visible sun node
        // relative to the Earth centre, so the directional light always agrees with the sun disc.
        bool HasSpaceSun = false;
        glm::vec3 SpaceSunDirection{0.0f, 1.0f, 0.0f};
        // Pull axis (engine space): Earth centre -> station centre.
        bool HasStationAxis = false;
        glm::vec3 StationAxis{0.0f, 0.0f, 1.0f};

        float SampleGroundHeight(float worldX, float worldZ, float fallbackY = 0.0f) const;
        static FLevelIndex Build(Assets::Scene& scene, const std::string& pathName);
    };
}
