#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"
#include "Application/Game/NextWandering/World/HaulBook.hpp"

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

    // Minimap of the 1 km terrain sampled once per scene load: one byte per cell.
    struct FHaulMinimap
    {
        enum ECell : uint8_t
        {
            Snow = 0,
            Road = 1,
            Ice = 2,
            Shallow = 3,
            Pit = 4,
            High = 5,
        };
        int Resolution = 0;
        glm::vec2 Min{-500.0f};
        glm::vec2 Max{500.0f};
        std::vector<uint8_t> Cells; // row-major, row = engine +Z
    };

    // Binds FHaulBook to the scene: cargo props, hopper ore loads, contract-driven structures (and their
    // static colliders), fuel points, the relay beacon and the minimap.
    class FHaulWorld
    {
    public:
        bool LoadContracts(const std::string& assetPath);
        void Bind(const Assets::Scene& scene, const FLevelIndex& index, NextPhysics* physics);
        void Clear();

        FHaulBook& Book() { return book_; }
        const FHaulBook& Book() const { return book_; }
        const std::vector<FSiteMarker>& Sites() const { return sites_; }
        const FSiteMarker* FindSite(std::string_view id) const;
        // Site whose ring contains the ground position (nearest centre wins), or null.
        const FSiteMarker* SiteAt(const glm::vec3& groundPos) const;
        const FHaulMinimap& Minimap() const { return minimap_; }

        // Garage parking spot: ground position and heading (local +X of the garage marker).
        bool GarageSpot(glm::vec3& outPos, glm::quat& outRot) const;

        // Driving tick for the active truck: fuel points and fragile-cargo shocks.
        FHaulTickResult TickDrive(float deltaSeconds, int truck, const glm::vec3& groundPos,
                                  const glm::vec3& velocity, float speedMs, float fuelFraction);
        void ResetShockTracking() { hasPrevVel_ = false; }

        // Place props and toggle structures. film = the long take is playing (every hopper full, props
        // on trucks hidden); groundVisible = the ground layer is shown; forceVisibility after anything
        // else (stage switches) touched node visibility.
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
            std::vector<FBodyHome> Bodies;
            int Applied = -1; // -1 unknown, 0 hidden, 1 shown
        };

        struct FCargoBinding
        {
            FCargoNode Node;
            int Instance = -1;
            float BaseHeight = 0.0f; // prop height for stacking on the bed
        };

        bool StateActive(const FStateBinding& binding) const;
        void PlaceCargo(FCargoBinding& binding, bool film);
        void BuildMinimap();

        FHaulBook book_;
        std::string contractsJson_;
        std::vector<FSiteMarker> sites_;
        std::vector<FCargoBinding> cargo_;
        std::vector<FStateBinding> states_;
        std::vector<FTransporterNodeSet> trucks_;
        std::vector<Runtime::TerrainComponent*> terrains_;
        std::shared_ptr<Assets::Node> relayBeacon_;
        glm::vec3 beaconBaseScale_{1.0f};
        FHaulMinimap minimap_{};

        uint64_t appliedRevision_ = 0;
        bool appliedFilm_ = false;
        bool appliedGround_ = true;
        bool hasPrevVel_ = false;
        glm::vec3 prevVel_{0.0f};
    };
}
