#pragma once

#include "Engine/Assets/AssetsFwd.hpp"
#include "Engine/Assets/Data/RigAsset.hpp"
#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"
#include "Gameplay/Character/NextCharacterController.h"
#include "Gameplay/Sim/ScadRigVisual.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

class NextPhysics;

namespace Runtime
{
    class TerrainComponent;
}

namespace NextWandering
{
    struct FFootInput
    {
        float Forward = 0.0f; // -1..+1
        float Right = 0.0f;   // -1..+1
        bool Sprint = false;
        bool Jump = false;
    };

    class FSuitPlayer final
    {
    public:
        void InjectRigAssets(std::vector<Assets::Model>& models, std::vector<Assets::FMaterial>& materials);
        void OnSceneLoaded(Assets::Scene& scene);
        void OnSceneUnloaded();

        void Spawn(NextPhysics* physics, const glm::vec3& worldFootPos, float yawRad);
        void Despawn();

        void AddLookDelta(float deltaX, float deltaY);
        void AdjustZoom(float wheelDelta);

        void Update(float deltaSeconds, const FFootInput& input,
                    const std::vector<Runtime::TerrainComponent*>& terrains, float basinHalfExtent = 460.0f);

        FCameraSample BuildCameraSample() const;

        bool IsActive() const { return active_; }
        glm::vec3 Position() const { return position_; }
        float Yaw() const { return facingYaw_; }
        bool IsNearBoundary() const { return nearBoundary_; }

    private:
        bool rigLoaded_ = false;
        Assets::FRigAsset rigAsset_{};
        std::vector<uint32_t> partModelIds_;
        std::vector<std::array<uint32_t, 16>> partMaterialIds_;

        std::unique_ptr<NextGameplay::Sim::FScadRigVisual> visual_;
        NextCharacterController controller_;

        bool active_ = false;
        bool nearBoundary_ = false;
        glm::vec3 position_{0.0f};
        float facingYaw_ = 0.0f;
        float cameraYaw_ = 0.0f;
        float cameraPitch_ = 0.24f;
        float cameraDistance_ = 5.4f;
    };
}
