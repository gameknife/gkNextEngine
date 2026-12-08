#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Assets/GPU/GroundMarkAtlas.hpp"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"

namespace NextWandering
{
    class FWheelTracks final
    {
    public:
        void InjectAssets(std::vector<std::shared_ptr<Assets::Node>>& nodes,
                          std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials);
        void Bind(Assets::Scene& scene, const std::vector<Runtime::TerrainComponent*>& terrains);
        void Clear();

        void Record(const FTransporterVehicle& vehicle, float wheelWidth, float wheelRadius);
        void UpdateVisuals(glm::vec3 cameraPosition, bool showGeometry);

        size_t TileCount() const { return atlas_ ? atlas_->TileCount() : 0; }
        size_t VisibleRidges() const { return visibleRidges_; }
        size_t StrokeCount() const { return strokeCount_; }
        size_t ReusedStrokeCount() const { return reusedStrokeCount_; }
        size_t CutRidgeCount() const { return cutRidgeCount_; }

    private:
        enum class EProfile : uint8_t { Off, PackedSnow, ShallowSnow, DeepSnow, Mud };
        struct FReceiver
        {
            const Runtime::TerrainComponent* Terrain = nullptr;
            uint32_t Layer = 0;
            bool Mud = false;
        };
        struct FWheelHistory
        {
            glm::vec2 Last{0.0f};
            glm::vec2 Anchor{0.0f};
            uint32_t Layer = 0;
            EProfile Profile = EProfile::Off;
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
            EProfile Profile;
            uint64_t Id;
            uint64_t Pass;
            float LastWriteDistance;
            std::array<float, maxSections> Wear{};
            size_t CutSections = 0;
        };
        struct FInstance
        {
            std::shared_ptr<Assets::Node> Node;
            uint64_t Ridge = 0;
            float Height = 0.0f;
            EProfile Profile = EProfile::Off;
            glm::vec3 From{0.0f};
            glm::vec3 To{0.0f};
        };

        static EProfile SurfaceAt(const FReceiver& receiver, glm::vec2 position);
        void CutCrossingRidges(uint32_t layer, glm::vec2 from, glm::vec2 to, float width);
        void AddRidges(const FReceiver& receiver, EProfile profile, glm::vec2 from, glm::vec2 to, float width);
        void AddRidge(const FReceiver& receiver, EProfile profile, glm::vec2 from, glm::vec2 to,
                      float height, float width);
        void Place(FInstance& instance, const FRidge& ridge, float height) const;

        Assets::FGroundMarkAtlas* atlas_ = nullptr;
        std::unordered_map<uint32_t, FReceiver> receivers_;
        std::array<FWheelHistory, FTransporterVehicle::kWheelCount> history_{};
        uint32_t poseRevision_ = 0;
        NextVehicleID vehicleId_ = invalidNextVehicleId;
        glm::vec2 lastBodyPosition_{0.0f};
        glm::vec2 vehicleAxis_{1.0f, 0.0f};
        uint64_t pass_ = 0;
        float passDistance_ = 0.0f;
        std::unordered_map<uint64_t, std::vector<FRidge>> ridges_;
        std::vector<FInstance> instances_;
        std::array<uint32_t, 5> materials_{};
        uint64_t nextRidge_ = 1;
        size_t strokeCount_ = 0;
        size_t reusedStrokeCount_ = 0;
        size_t cutRidgeCount_ = 0;
        size_t visibleRidges_ = 0;
    };
}
