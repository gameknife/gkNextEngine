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
                          std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials, size_t ridgePoolSize = 1792);
        void Bind(Assets::Scene& scene, const std::vector<Runtime::TerrainComponent*>& terrains);
        void Clear();

        // Lays an authored trail into the marks and berms, as if a truck had driven it earlier.
        void LayTrail(const FTrailPath& trail);
        void StampBoot(glm::vec2 ankle, glm::vec2 forward);
        void Record(const FTransporterVehicle& vehicle, float wheelWidth, float wheelRadius);
        void UpdateVisuals(glm::vec3 cameraPosition, bool showGeometry);

        // The visible finish under a wheel contact: the marked terrain when the wheel is on one,
        // otherwise the physics surface (decks drive as concrete, ice bridges as ice). Deep snow the
        // physics drives as firmer (a packed nw_trail lane) reads as shallow snow.
        EGroundFinish FinishUnder(const FNextWheelContact& contact, ESurfaceType physicsSurface) const;
        // The finish of the topmost marked terrain at a world XZ point, else the fallback surface's.
        EGroundFinish FinishAtWorld(glm::vec2 position, ESurfaceType fallback) const;

        float SnowLoad() const { return snowLoad_; }
        size_t TileCount() const { return atlas_ ? atlas_->TileCount() : 0; }
        size_t VisibleRidges() const { return visibleRidges_; }
        size_t FootprintCount() const { return footprintCount_; }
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
            // Free ground ahead of each end for its ramp ([0] From, [1] To), as of a berm revision.
            std::array<float, 2> RampRun{};
            std::array<float, 2> RampRequest{};
            std::array<uint64_t, 2> RampRevision{};
        };
        struct FInstance
        {
            std::shared_ptr<Assets::Node> Node;
            uint64_t Ridge = 0;
            float Height = 0.0f;
            EBermLook Look = EBermLook::None;
            uint8_t Variant = 0;
            uint32_t Model = 0;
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
        // How long the ramp at a free end can run, at most run, before it meets another berm.
        float FreeRampRun(uint32_t index, bool atTo, glm::vec3 end, glm::vec3 outward, float run);
        void Place(FInstance& instance, const FRidge& ridge, glm::vec3 from, glm::vec3 to, float height,
                   uint8_t variant, uint32_t model) const;
        // The level (index into the joint height/width scales) of a piece's end.
        size_t JointLevel(uint32_t index, bool atTo) const;

        Assets::FGroundMarkAtlas* atlas_ = nullptr;
        std::unordered_map<uint32_t, FReceiver> receivers_;
        std::vector<FReceiver> receiverList_;
        std::array<FWheelHistory, FTransporterVehicle::kWheelCount> history_{};
        // One tyre shoulder and one leading snow wedge per wheel. The mesh is shared with berms.
        std::vector<std::shared_ptr<Assets::Node>> snowNodes_;
        std::unordered_map<int, float> carriedSnow_;
        float snowLoad_ = 0.0f;
        bool recorded_ = false;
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
        // Lumpy copies of each berm shape, so no two neighbouring pieces read as the same sausage,
        // each built for every pair of joint levels at its two ends.
        static constexpr size_t bermNoiseVariants = 4;
        static constexpr size_t bermLevels = 3;
        // Shapes 0..3 are pieces (bit 0 = open at From, bit 1 = open at To), 4 and 5 the ramps a
        // berm line starts and ends with.
        static constexpr size_t BermModelSlot(size_t noise, size_t levelFrom, size_t levelTo, size_t shape)
        {
            return ((noise * bermLevels + levelFrom) * bermLevels + levelTo) * 6 + shape;
        }
        std::array<uint32_t, bermNoiseVariants * bermLevels * bermLevels * 6> models_{};
        uint64_t nextRidge_ = 1;
        uint64_t ridgeSignature_ = 0;
        uint64_t ridgeRevision_ = 1;
        size_t footprintCount_ = 0;
        size_t strokeCount_ = 0;
        size_t reusedStrokeCount_ = 0;
        size_t cutRidgeCount_ = 0;
        size_t visibleRidges_ = 0;
        size_t trailRidgeCount_ = 0;
        size_t linkedRidgeCount_ = 0;
        size_t trailCount_ = 0;
    };
}
