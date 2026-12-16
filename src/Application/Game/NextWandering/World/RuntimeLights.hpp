#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"
#include "Engine/Assets/Core/Model.hpp"
#include "Engine/Assets/Data/Material.hpp"
#include "Engine/Assets/GPU/UniformBuffer.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace Assets
{
    class Scene;
}

namespace NextWandering
{
    // Pre-allocates fixed runtime LightObject + DiffuseLight material slots during BeforeSceneRebuild
    // so dynamic truck headlights, industrial light masts, and nozzle ignition pulses update smoothly
    // every frame without resizing GPU light buffers or invalidating ReSTIR reservoirs.
    class FRuntimeLights final
    {
    public:
        static constexpr size_t kMaxActiveTrucks = 3;
        static constexpr size_t kLightsPerTruck = 4; // L/R headlight, rear brake/tail, flint core glow
        static constexpr size_t kMaxLightMasts = 6;
        static constexpr size_t kTotalSlots = kMaxActiveTrucks * kLightsPerTruck + kMaxLightMasts + 1; // +1 nozzle pulse

        static void AddMenuLights(std::vector<Assets::FMaterial>& materials, std::vector<Assets::LightObject>& lights,
                                  glm::vec3 truck);
        void ReserveSlots(std::vector<Assets::FMaterial>& materials, std::vector<Assets::LightObject>& lights);
        void Reset();
        // Shed-local centres, left to right seen from the yard (nw_garage_lane_x).
        static constexpr std::array<float, 4> garageBays{13.5f, 4.5f, -4.5f, -13.5f};
        void LightGarage(Assets::Scene& scene, glm::vec3 origin) const;

        void Update(Assets::Scene& scene,
                    const FLevelIndex& levelIndex,
                    const glm::vec3& cameraWorldPos,
                    int activeTruckIndex,
                    bool inShot,
                    bool braking,
                    bool showGround,
                    float shotTime,
                    float decorTime,
                    bool enabled, float beamRange = 36.f);

    private:
        uint32_t baseLightIndex_ = 0;
        uint32_t headlightMatIdx_ = 0;
        uint32_t tailMatIdx_ = 0;
        uint32_t flintMatIdx_ = 0;
        uint32_t mastMatIdx_ = 0;
        uint32_t nozzleMatIdx_ = 0;
        glm::vec3 lastNozzleEmission_{0.0f};
        glm::vec3 lastTailEmission_{0.0f};
        bool reserved_ = false;
    };
}
