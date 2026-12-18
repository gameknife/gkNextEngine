#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"
#include "Application/Game/NextWandering/World/HaulBook.hpp"
#include "Application/Game/NextWandering/World/RoadGraph.hpp"

#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Assets
{
    class Node;
    class Scene;
}

namespace NextWandering
{
    struct FHaulTickResult
    {
        bool Refueling = false;
        float RefuelLiters = 0.0f;
        std::string Toast;
    };

    // The rectangle the minimap and the orbital map cover (engine XZ), and what reads as a pit on it:
    // ground lower than PitBelowY within PitRadius of PitCenter (the N-017 open pit, the S-1 shaft).
    struct FHaulMapArea
    {
        glm::vec2 Min{-800.0f};
        glm::vec2 Max{800.0f};
        glm::vec2 PitCenter{0.0f};
        float PitRadius = 215.0f;
        float PitBelowY = -5.0f;
    };

    // Minimap of the play terrain sampled once per scene load: one byte per cell.
    struct FHaulMinimap
    {
        // Drivability classes, matching FSurfaceQuery: packed road, black ice, deep snow (snow and
        // river-bed biomes), shallow snow elsewhere; plus terrain that reads as an obstacle.
        enum ECell : uint8_t
        {
            Shallow = 0,
            Road = 1,
            Ice = 2,
            Deep = 3,
            Pit = 4,  // ravine floors and gullies
            High = 5, // slopes too steep to drive
        };
        int Resolution = 0;
        // The whole 1.6 km play terrain (engine XZ).
        glm::vec2 Min{-800.0f};
        glm::vec2 Max{800.0f};
        std::vector<uint8_t> Cells; // row-major, row = engine +Z
    };

    // What the HUD shows of the haul: built once per frame by FHaulWorld::BuildHud.
    struct FHaulHudTask
    {
        std::string Text; // "钢桁梁段 1/2  工业区综合仓库 至 西线断桥工地"
        bool Done = false;
        std::string CargoName;
        std::string From; // site ids
        std::string To;
        std::string FromName;
        std::string ToName;
        int Delivered = 0;
        int Count = 1;
        std::string CargoDesc;
        bool Hand = false;   // walked to a door from the parked truck
        bool Fragile = false;
    };

    // Site card (map console): what the site hands out, what it is waiting for, what finishing
    // that changes in the world.
    struct FHaulHudSupply
    {
        std::string CargoName;
        int Stock = -1; // props waiting at the depot; -1 = bulk, unlimited
        bool Fragile = false;
    };

    struct FHaulHudDemand
    {
        std::string ContractTitle;
        std::string CargoName;
        int Delivered = 0;
        int Count = 1;
        EContractState State = EContractState::Locked;
    };

    struct FHaulHudChange
    {
        std::string Text; // the contract's reward line
        bool Done = false;
    };

    // One N-017 staging-area system and the contracts that restore it.
    struct FHaulHudSystem
    {
        std::string Name;
        std::string Code;
        int Done = 0;
        int Total = 0;
        bool Started = false; // a contract of it is active or done
    };

    struct FHaulHudContract
    {
        std::string Id;
        std::string Title;
        std::string Brief;
        std::string Reward;
        std::string Requires; // titles of the contracts that unlock it, joined
        std::string SystemName;
        std::string Chapter;
        std::string Story;
        EContractState State = EContractState::Locked;
        bool Tracked = false;
        std::vector<FHaulHudTask> Tasks;
    };

    struct FHaulHudSite
    {
        std::string Id;
        std::string Name;
        std::string Kind;     // marker role from the level (garage, load, deliver, fuel): map colour
        std::string Category; // contracts.json kind (relay, bridge, ...): map icon
        std::string Code;     // RELAY-3
        glm::vec3 Position{0.0f};
        float Radius = 15.0f;
        bool HasFuel = false; // a fuel point, open or not yet
        bool FuelOpen = false;
        std::string FuelRequires; // title of the contract that opens it
        bool Target = false;
        std::vector<FHaulHudSupply> Supplies;
        std::vector<FHaulHudDemand> Demands;
        std::vector<FHaulHudChange> Changes;
        std::string TargetContract; // what "设为目标" would track (FHaulBook::ContractForSite); empty = nothing
        bool TargetTracked = false; // ... and it is already the tracked one
        bool Foot = false;          // a door reached on foot: no card of its own, a marker near its parent
    };

    struct FHaulHudTruck
    {
        int Index = 0;
        std::string Code; // CN171-11
        std::string RelayStation;
        glm::vec3 Position{0.0f};
        float Heading = 0.0f; // radians on the map: 0 = east, counter-clockwise towards north
        bool Player = false;  // the truck the player drives, or left parked on foot
        bool Active = false;  // being driven right now
        float FuelFraction = 1.0f;
        int BayCapacity = 4;
        std::string Equipment;
        std::string BedName;
        int BayUsed = 0;
        const char* ChassisLabel = "CN171 8X8 TRANSPORTER";
        const char* Tyres = nullptr;
    };

    struct FHaulHud
    {
        bool Roaming = false;
        int ContractsDone = 0;
        int ContractsTotal = 0;
        int RequiredCount = 0;
        int RequiredDone = 0;
        std::string RouteHint;
        std::vector<glm::vec3> Route;
        std::array<std::vector<glm::vec3>, 2> Alternatives;
        std::string Branch;
        std::string Landmark;
        glm::vec3 LandmarkPosition{0.0f};
        float LandmarkDistance = 0.0f;
        bool GullyWarning = false;
        FAreaDef Area{};
        std::vector<FHaulHudContract> Contracts;
        std::vector<FHaulHudSystem> Systems;

        int BayUsed = 0;
        int BayCapacity = 4;
        std::string Equipment;
        std::array<std::string, 2> SemiLabel;
        std::string HitchHint;
        std::array<glm::vec3, 2> SemiPos{};
        bool Workshop = false;
        int ServiceStock = -1;
        bool RepairBody = false;
        bool ParkedInBay = false;
        int GarageLane = 0;
        std::string BedName;
        std::vector<std::string> BayItems;
        bool HasFragile = false;
        float FragileIntegrity = 100.0f;

        // Site ring the player (or their truck) is in, and what T would do there.
        std::string SiteName;
        EHaulAction PromptAction = EHaulAction::None;
        std::string Prompt;            // what T does here (or why it does nothing)
        bool PromptActionable = false; // T would act here once the truck is stopped
        bool PromptReady = false;      // ... and it is stopped

        bool NeedsFrame = false;
        int TargetTruck = -1;
        std::string TargetCargo;
        bool HasTarget = false;
        bool TargetInRange = false; // already inside the target's ring
        bool TargetFoot = false;    // a door: park near it and walk the cargo over
        std::string TargetName;
        glm::vec3 TargetPosition{0.0f};
        float TargetDistance = 0.0f;

        bool ShowMap = false;
        const FHaulMinimap* Minimap = nullptr;
        std::vector<FHaulHudSite> Sites;
        std::vector<FHaulHudTruck> Trucks;
        bool PlayerOnFoot = false;
        glm::vec3 PlayerPosition{0.0f};
    };

    // Binds FHaulBook to the scene: cargo props, hopper ore loads, contract-driven structures (and their
    // static colliders), fuel points, the relay beacon and the minimap.
    class FHaulWorld
    {
    public:
        bool LoadContracts(const std::string& assetPath);
        // Area of the next Bind's minimap.
        void SetMapArea(const FHaulMapArea& area) { mapArea_ = area; }
        void Bind(const Assets::Scene& scene, const FLevelIndex& index, NextPhysics* physics);
        void Clear();

        // Transient presentation only. Saves always contain the committed delivery.
        enum class EReveal { None, Bridge, Ridge };
        EReveal Reveal = EReveal::None;
        float RevealTime = 0.f;
        static constexpr float closureTime = 5.2f;

        FHaulBook& Book() { return book_; }
        const FHaulBook& Book() const { return book_; }
        const std::vector<FSiteMarker>& Sites() const { return sites_; }
        const FSiteMarker* FindSite(std::string_view id) const;
        // Site whose ring contains the ground position (nearest centre wins), or null.
        FHaulDestination Destination(int truck, const glm::vec3& groundPos) const;
        const FSiteMarker* FreightSite(int truck, const glm::vec3& ground) const;
        const FSiteMarker* SiteAt(const glm::vec3& groundPos) const;
        // Foot-only site (a door) whose ring contains the suit's position, or null.
        const FSiteMarker* FootSiteAt(const glm::vec3& groundPos) const;

        // The prop the suit carries follows its hands instead of its truck slot (-1 = none).
        glm::vec3 ParcelPosition(int instance) const;
        glm::vec3 DoorPosition(const FSiteMarker& site, int index = -1) const;
        void SetHeld(int instance, const glm::vec3& position, const glm::quat& rotation);
        void ClearHeld() { held_ = -1; }
        int Held() const { return held_; }
        const FHaulMinimap& Minimap() const { return minimap_; }

        // Garage parking spot: ground position and heading (local +X of the garage marker).
        bool GarageSpot(glm::vec3& outPos, glm::quat& outRot) const;
        // The garage a rescue takes a truck or the suit at `pos` to: the nearest one with a marker.
        const FSiteMarker* NearestGarage(const glm::vec3& pos) const;

        // HUD data for the player: truck = the truck they drive or left on foot (-1 none); driving
        // asks for the T prompt of the site under the truck.
        void BuildHud(FHaulHud& out, int truck, const glm::vec3& playerGround, bool driving, float speedMs,
                      float maxHaulSpeedMs);

        // Driving tick for the active truck: fuel points and fragile-cargo shocks.
        FHaulTickResult TickDrive(float deltaSeconds, int truck, const glm::vec3& groundPos,
                                  const glm::vec3& velocity, float speedMs, float fuelFraction);
        void ResetShockTracking()
        {
            shockCount_ = 0;
            shockCooldown_ = 0.f;
            movingCarrier_ = -1;
            cargoOffset_ = cargoSpeed_ = glm::vec3(0);
        }
        void UpdateRide(int truck, glm::vec3 acceleration, float speed, ESurfaceType surface, float dt);
        bool Transferring() const;
        int ActiveSceneGroups(std::string_view phase) const
        {
            int count = 0;
            for (const auto& binding : states_)
            {
                if (binding.State.Phase == phase && binding.Applied == 1) ++count;
            }
            return count;
        }
        float SnowWear(int truck) const
        {
            return truck >= 0 && truck < static_cast<int>(wear_.size()) ? wear_[truck].Snow : 0.f;
        }

        // Place props and toggle structures. film = the long take is playing (every hopper full, props
        // on trucks hidden); groundVisible = the ground layer is shown; forceVisibility after anything
        // else (stage switches) touched node visibility.
        void EndService();
        void BeginService(int truck, bool refit);
        void SetTruckAppearance(int truck, bool flat, bool saddle, FTruckSetup setup, bool groundVisible);
        void UpdateVisuals(Assets::Scene& scene, NextPhysics* physics, bool film, bool groundVisible,
                           bool forceVisibility, float deltaSeconds);

    private:
        struct FBodyHome
        {
            NextBodyID Body;
            glm::vec3 Position{0.0f};
            glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
        };

        struct FStateBinding
        {
            FStateNode State;
            glm::vec3 Home{0.f};
            std::vector<FBodyHome> Bodies;
            int Applied = -1; // -1 unknown, 0 hidden, 1 shown
        };

        struct FCargoBinding
        {
            FCargoNode Node;
            int Instance = -1;
            ECargoLocation Previous = ECargoLocation::Depot;
            glm::vec3 Start{0.f};
            glm::quat Facing{1,0,0,0};
            float Progress = 1.f;
            float Duration = 1.25f;
            float Lift = 3.6f;
            bool Placed = false;
            bool WasHeld = false;
        };

        bool revealDirty_ = false;
        bool StateActive(const FStateBinding& binding) const;
        // Route and hint along the map's road network (maps whose contracts name `roads`).
        void GuideGraph(FHaulHud& hud, const glm::vec3& ground, std::string_view contract, std::string_view stop);
        bool FootSite(std::string_view id) const;
        void PlaceCargo(FCargoBinding& binding, bool film);
        void BuildMinimap();

        struct FRoadWear
        {
            float Snow = 0.f;
            float Dirt = 0.f;
            float Ore = -1.f;
            bool Filled = false;
        };
        struct FWorkProps
        {
            std::shared_ptr<Assets::Node> Sling, Case, Straps, Part;
            glm::vec3 Base{0.f};
            std::vector<std::shared_ptr<Assets::Node>> Stones;
            int ServiceTruck = -1;
            bool Refit = false;
            float Elapsed = 0.f;
            float CaseLift = 0.f;
            int Carrier = -1;
            bool SlingVisible = false;
            bool Pouring = false;
        } work_;
        void UpdateWorkProps(float dt, bool visible, bool reset);
        std::vector<FRoadWear> wear_;
        glm::vec3 cargoOffset_{0.f}, cargoSpeed_{0.f};
        int movingCarrier_ = -1;
        float roadPhase_ = 0.f;
        FHaulBook book_;
        std::string contractsJson_;
        FRoadGraph roads_;
        FRoadGraph::FRoute route_;
        bool routeOk_ = false;
        std::string routeKey_;
        glm::vec2 routeFrom_{1.0e9f};
        std::vector<FSiteMarker> sites_;
        std::vector<FCargoBinding> cargo_;
        std::vector<FStateBinding> states_;
        std::array<std::shared_ptr<Assets::Node>, 2> semiRoot_;
        std::vector<FTransporterNodeSet> trucks_;
        std::vector<Runtime::TerrainComponent*> terrains_;
        std::shared_ptr<Assets::Node> relayBeacon_;
        glm::vec3 beaconBaseScale_{1.0f};
        FHaulMinimap minimap_{};
        FHaulMapArea mapArea_{};

        int held_ = -1;
        glm::vec3 heldPosition_{0.f};
        glm::quat heldRotation_{1.f, 0.f, 0.f, 0.f};
        uint64_t appliedRevision_ = 0;
        bool appliedFilm_ = false;
        bool appliedGround_ = true;
        struct FShockSample
        {
            glm::vec3 Velocity;
            float Age;
        };
        std::array<FShockSample, 64> shocks_{};
        size_t shockCount_ = 0;
        float shockCooldown_ = 0.f;
    };
}
