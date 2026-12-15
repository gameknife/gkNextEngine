#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Assets/GPU/GroundMarkAtlas.hpp"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"
#include "Application/Game/NextWandering/World/GroundFinish.hpp"
#include "Application/Game/NextWandering/World/TrailPath.hpp"

namespace NextWandering
{
    class FWheelTracks final
    {
    public:
        void InjectAssets(std::vector<std::shared_ptr<Assets::Node>>& nodes,
                          std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials);
        void Bind(Assets::Scene& scene, const std::vector<Runtime::TerrainComponent*>& terrains);
        void Clear();

        // Lays an authored trail into the marks and berms, as if a truck had driven it earlier.
        void LayTrail(const FTrailPath& trail);
        void Record(const FTransporterVehicle& vehicle, float wheelWidth, float wheelRadius);
        void UpdateVisuals(glm::vec3 cameraPosition, bool showGeometry);

        // The visible finish under a wheel contact: the marked terrain when the wheel is on one,
        // otherwise the physics surface (decks drive as concrete, ice bridges as ice). Deep snow the
        // physics drives as firmer (a packed nw_trail lane) reads as shallow snow.
        EGroundFinish FinishUnder(const FNextWheelContact& contact, ESurfaceType physicsSurface) const;
        // The finish of the topmost marked terrain at a world XZ point, else the fallback surface's.
        EGroundFinish FinishAtWorld(glm::vec2 position, ESurfaceType fallback) const;

        size_t TileCount() const { return atlas_ ? atlas_->TileCount() : 0; }
        size_t VisibleRidges() const { return visibleRidges_; }
        size_t StrokeCount() const { return strokeCount_; }
        size_t ReusedStrokeCount() const { return reusedStrokeCount_; }
        size_t CutRidgeCount() const { return cutRidgeCount_; }
        size_t RidgeCount() const { return ridges_.size(); }
        size_t TrailRidgeCount() const { return trailRidgeCount_; }
        // Ridge pieces that continue a neighbour through an open joint instead of ending in a tip.
        size_t LinkedRidgeCount() const { return linkedRidgeCount_; }
        size_t TrailCount() const { return trailCount_; }

    private:
        static constexpr uint32_t noRidge = ~0u;

        struct FReceiver
        {
            const Runtime::TerrainComponent* Terrain = nullptr;
            uint32_t Layer = 0;
            bool Mud = false;
        };
        // One side of one wheel's rut: the last berm piece and the joint the next one continues from.
        struct FBermChain
        {
            uint32_t Ridge = noRidge;
        };
        struct FWheelHistory
        {
            glm::vec2 Last{0.0f};
            glm::vec2 Anchor{0.0f};
            uint32_t Layer = 0;
            EGroundFinish Finish = EGroundFinish::None;
            std::array<FBermChain, 2> Chains{}; // [0] right of travel, [1] left
        };
        struct FRidge
        {
            static constexpr size_t maxSections = 4;

            glm::vec3 From;
            glm::vec3 To;
            glm::vec3 Normal;
            float Height;
            float Width;
            glm::vec2 VehicleAxis;
            uint32_t Layer;
            EBermLook Look;
            uint64_t Id;
            uint64_t Pass;
            float LastWriteDistance;
            // Neighbours sharing this piece's From / To point; the joint is drawn open when both show.
            uint32_t LinkFrom = noRidge;
            uint32_t LinkTo = noRidge;
            bool Authored = false;
            std::array<float, maxSections> Wear{};
            size_t CutSections = 0;
        };
        struct FInstance
        {
            std::shared_ptr<Assets::Node> Node;
            uint64_t Ridge = 0;
            float Height = 0.0f;
            EBermLook Look = EBermLook::None;
            uint8_t Variant = 0;
            glm::vec3 From{0.0f};
            glm::vec3 To{0.0f};
        };
        // Berm laying parameters for one stroke.
        struct FBermStroke
        {
            EBermLook Look;
            float Height;
            float Width;
            bool Authored;
        };

        static EGroundFinish FinishAt(const FReceiver& receiver, glm::vec2 position);
        const FReceiver* ReceiverAt(glm::vec2 position) const;
        void CutCrossingRidges(uint32_t layer, glm::vec2 from, glm::vec2 to, float width);
        void AddBerms(const FReceiver& receiver, FWheelHistory& history, const FGroundFinishFx& fx,
                      glm::vec2 from, glm::vec2 to, float width, float rut, float age, bool authored);
        void AddBermSpan(const FReceiver& receiver, const FBermStroke& stroke, glm::vec2 nearPoint, glm::vec2 farPoint,
                         bool left, FBermChain& chain, int depth);
        // Closes a chain, first joining its far end to a free end of the same berm line ahead.
        void EndChain(const FReceiver& receiver, FBermChain& chain, bool left);
        void EndChains(const FReceiver& receiver, FWheelHistory& history);
        bool JoinFreeEnd(const FReceiver& receiver, uint32_t index, bool atTo);
        void Place(FInstance& instance, const FRidge& ridge, glm::vec3 from, glm::vec3 to, float height,
                   uint8_t variant) const;

        Assets::FGroundMarkAtlas* atlas_ = nullptr;
        std::unordered_map<uint32_t, FReceiver> receivers_;
        std::vector<FReceiver> receiverList_;
        std::array<FWheelHistory, FTransporterVehicle::kWheelCount> history_{};
        uint32_t poseRevision_ = 0;
        NextVehicleID vehicleId_ = invalidNextVehicleId;
        glm::vec2 lastBodyPosition_{0.0f};
        glm::vec2 vehicleAxis_{1.0f, 0.0f};
        uint64_t pass_ = 0;
        float passDistance_ = 0.0f;
        std::vector<FRidge> ridges_;
        std::unordered_map<uint64_t, std::vector<uint32_t>> ridgeTiles_;
        std::vector<FInstance> instances_;
        std::array<uint32_t, static_cast<size_t>(EBermLook::Count)> materials_{};
        // Indexed by variant: bit 0 = open at From, bit 1 = open at To.
        std::array<uint32_t, 4> models_{};
        uint64_t nextRidge_ = 1;
        size_t strokeCount_ = 0;
        size_t reusedStrokeCount_ = 0;
        size_t cutRidgeCount_ = 0;
        size_t visibleRidges_ = 0;
        size_t trailRidgeCount_ = 0;
        size_t linkedRidgeCount_ = 0;
        size_t trailCount_ = 0;
    };
}
