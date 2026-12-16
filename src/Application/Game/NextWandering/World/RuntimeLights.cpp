#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/RuntimeLights.hpp"

#include "Application/Game/NextWandering/Shot/ShotStages.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/RenderComponent.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace NextWandering
{
    namespace
    {
        Assets::LightObject MakeDisabledAreaLight(uint32_t matIdx)
        {
            Assets::LightObject light{};
            light.p0 = glm::vec4(0.0f, -5000.0f, 0.0f, 0.0f);
            light.p1 = glm::vec4(0.0f, -5000.0f, 0.0f, 0.0f);
            light.p3 = glm::vec4(0.0f, -5000.0f, 0.0f, 0.0f);
            light.normal_area = glm::vec4(0.0f, -1.0f, 0.0f, 0.0f);
            light.lightMatIdx = matIdx;
            light.lightType = Assets::LightTypeArea;
            return light;
        }

        Assets::LightObject MakeAreaQuad(const glm::vec3& center, const glm::vec3& rightAxis,
                                         const glm::vec3& upAxis, const glm::vec3& normalDir,
                                         float width, float height, uint32_t matIdx)
        {
            const glm::vec3 halfR = rightAxis * (0.5f * width);
            const glm::vec3 halfU = upAxis * (0.5f * height);
            const glm::vec3 p0 = center - halfR - halfU;
            const glm::vec3 p1 = center + halfR - halfU;
            const glm::vec3 p3 = center - halfR + halfU;
            Assets::LightObject light{};
            light.p0 = glm::vec4(p0, 0.0f);
            light.p1 = glm::vec4(p1, 0.0f);
            light.p3 = glm::vec4(p3, 0.0f);
            light.normal_area = glm::vec4(glm::normalize(normalDir), std::max(width * height, 1.0e-4f));
            light.lightMatIdx = matIdx;
            light.lightType = Assets::LightTypeArea;
            return light;
        }

        Assets::LightObject MakePointLight(const glm::vec3& pos, uint32_t matIdx)
        {
            Assets::LightObject light{};
            light.p0 = glm::vec4(pos, 0.0f); // w = 0 -> invisible proxy, pure radiance
            light.normal_area = glm::vec4(0.0f, 1.0f, 0.0f, 1.0f);
            light.lightMatIdx = matIdx;
            light.lightType = Assets::LightTypePoint;
            return light;
        }
    }

    void FRuntimeLights::AddMenuLights(std::vector<Assets::FMaterial>& materials, std::vector<Assets::LightObject>& lights,
                                       glm::vec3 truck)
    {
        if (lights.size() + 4 > Assets::Scene::kMaxLightCount) return;
        const auto lamp = static_cast<uint32_t>(materials.size());
        materials.push_back({Assets::Material::DiffuseLight(glm::vec3(1.f, 0.88f, 0.68f) * 3200.f), "Menu headlights"});
        for (float z : {-1.08f, 1.08f})
            lights.push_back(MakeAreaQuad(truck + glm::vec3(6.14f, 1.42f, z), {0, 0, 1}, {0, 1, 0},
                                          glm::normalize(glm::vec3(1, -0.22f, 0)), 0.64f, 0.32f, lamp));

        // A warm courtesy light above the cab step and soft fill from the snow.
        const auto door = static_cast<uint32_t>(materials.size());
        materials.push_back({Assets::Material::DiffuseLight(glm::vec3(1.f, 0.74f, 0.49f) * 950.f), "Cab step light"});
        lights.push_back(MakePointLight(truck + glm::vec3(3.75f, 3.05f, 2.28f), door));
        const auto rim = static_cast<uint32_t>(materials.size());
        materials.push_back({Assets::Material::DiffuseLight(glm::vec3(1.f, 0.99f, 0.96f) * 3100.f), "Snow bounce"});
        lights.push_back(MakePointLight(truck + glm::vec3(0.3f, 3.4f, 4.25f), rim));
    }

    void FRuntimeLights::Reset()
    {
        reserved_ = false;
        baseLightIndex_ = 0;
        lastNozzleEmission_ = glm::vec3(-1.0f);
        lastTailEmission_ = glm::vec3(-1.0f);
    }

    void FRuntimeLights::ReserveSlots(std::vector<Assets::FMaterial>& materials,
                                      std::vector<Assets::LightObject>& lights)
    {
        Reset();
        if (lights.size() + kTotalSlots > Assets::Scene::kMaxLightCount)
        {
            return;
        }

        headlightMatIdx_ = static_cast<uint32_t>(materials.size());
        materials.push_back({Assets::Material::DiffuseLight(glm::vec3(1.0f, 0.94f, 0.84f) * 36000.0f),
                             "NW Runtime Headlight"});

        tailMatIdx_ = static_cast<uint32_t>(materials.size());
        materials.push_back({Assets::Material::DiffuseLight(glm::vec3(1.0f, 0.08f, 0.04f) * 14000.0f),
                             "NW Runtime Taillight"});

        flintMatIdx_ = static_cast<uint32_t>(materials.size());
        materials.push_back({Assets::Material::DiffuseLight(glm::vec3(0.26f, 0.78f, 1.0f) * 1800.0f),
                             "NW Runtime Flint Glow"});

        mastMatIdx_ = static_cast<uint32_t>(materials.size());
        materials.push_back({Assets::Material::DiffuseLight(glm::vec3(0.84f, 0.92f, 1.0f) * 12000.0f),
                             "NW Runtime Light Mast"});

        nozzleMatIdx_ = static_cast<uint32_t>(materials.size());
        materials.push_back({Assets::Material::DiffuseLight(glm::vec3(0.0f)),
                             "NW Runtime Nozzle Pulse"});

        baseLightIndex_ = static_cast<uint32_t>(lights.size());
        for (size_t t = 0; t < kMaxActiveTrucks; ++t)
        {
            lights.push_back(MakeDisabledAreaLight(headlightMatIdx_));
            lights.push_back(MakeDisabledAreaLight(headlightMatIdx_));
            lights.push_back(MakeDisabledAreaLight(tailMatIdx_));
            lights.push_back(MakeDisabledAreaLight(flintMatIdx_));
        }
        for (size_t m = 0; m < kMaxLightMasts; ++m)
        {
            lights.push_back(MakeDisabledAreaLight(mastMatIdx_));
        }
        lights.push_back(MakePointLight(glm::vec3(0.0f, -5000.0f, 0.0f), nozzleMatIdx_));
        reserved_ = true;
    }

    void FRuntimeLights::LightGarage(Assets::Scene& scene, glm::vec3 origin) const
    {
        auto& lights = scene.Lights();
        if (!reserved_ || lights.size() < baseLightIndex_ + kTotalSlots) return;
        // Use four reserved slots per lane, independent of which truck the camera follows.
        static_assert(garageBays.size() * 4 <= kTotalSlots);
        size_t slot = baseLightIndex_;
        for (float x : garageBays)
        {
            for (float dx : {-2.65f, 2.65f})
            {
                lights[slot++] = MakePointLight(origin + glm::vec3(x + dx, 7.6f, -3.5f), mastMatIdx_);
                lights[slot++] = MakePointLight(origin + glm::vec3(x + dx, 6.5f, 6.8f), mastMatIdx_);
            }
        }
    }

    void FRuntimeLights::Update(Assets::Scene& scene,
                                const FLevelIndex& levelIndex,
                                const glm::vec3& cameraWorldPos,
                                int activeTruckIndex,
                                bool inShot,
                                bool braking,
                                bool showGround,
                                float shotTime,
                                float decorTime,
                                bool enabled, float beamRange)
    {
        auto& env = scene.GetEnvSettings();
        env.Atmosphere.VolumetricSpots = {};

        if (!reserved_)
        {
            return;
        }
        auto& lights = scene.Lights();
        auto& materials = scene.Materials();
        if (baseLightIndex_ + kTotalSlots > lights.size() || nozzleMatIdx_ >= materials.size())
        {
            return;
        }

        const auto disableAll = [&]()
        {
            size_t slot = baseLightIndex_;
            for (size_t t = 0; t < kMaxActiveTrucks; ++t)
            {
                lights[slot++] = MakeDisabledAreaLight(headlightMatIdx_);
                lights[slot++] = MakeDisabledAreaLight(headlightMatIdx_);
                lights[slot++] = MakeDisabledAreaLight(tailMatIdx_);
                lights[slot++] = MakeDisabledAreaLight(flintMatIdx_);
            }
            for (size_t m = 0; m < kMaxLightMasts; ++m)
            {
                lights[slot++] = MakeDisabledAreaLight(mastMatIdx_);
            }
            lights[slot] = MakePointLight(glm::vec3(0.0f, -5000.0f, 0.0f), nozzleMatIdx_);
            if (glm::length(lastNozzleEmission_) > 0.0f)
            {
                materials[nozzleMatIdx_].gpuMaterial_.Diffuse = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
                lastNozzleEmission_ = glm::vec3(0.0f);
                scene.MarkMaterialsDirty();
            }
        };

        if (!enabled || !showGround)
        {
            disableAll();
            return;
        }

        bool materialsChanged = false;
        const glm::vec3 desiredTail = glm::vec3(1.0f, 0.08f, 0.04f) * (braking ? 30000.0f : 12000.0f);
        if (glm::length(desiredTail - lastTailEmission_) > 1.0f)
        {
            materials[tailMatIdx_].gpuMaterial_.Diffuse = glm::vec4(desiredTail, 1.0f);
            lastTailEmission_ = desiredTail;
            materialsChanged = true;
        }

        // 1. Pick active / nearest CN171 trucks for headlight, taillight, flint glow & volumetric cones.
        std::vector<int> truckOrder;
        truckOrder.reserve(levelIndex.Transporters.size());
        for (int i = 0; i < static_cast<int>(levelIndex.Transporters.size()); ++i)
        {
            if (levelIndex.Transporters[i].Root)
            {
                truckOrder.push_back(i);
            }
        }
        if (inShot)
        {
            // Keep convoy lead trucks first during opening blizzard & yard flyover.
            std::stable_sort(truckOrder.begin(), truckOrder.end(), [&](int a, int b)
            {
                return levelIndex.Transporters[a].ConvoyIndex < levelIndex.Transporters[b].ConvoyIndex;
            });
        }
        else
        {
            std::sort(truckOrder.begin(), truckOrder.end(), [&](int a, int b)
            {
                if (a == activeTruckIndex) return true;
                if (b == activeTruckIndex) return false;
                const float da = glm::length(levelIndex.Transporters[a].Root->WorldTranslation() - cameraWorldPos);
                const float db = glm::length(levelIndex.Transporters[b].Root->WorldTranslation() - cameraWorldPos);
                return da < db;
            });
        }

        const bool inNozzleStage = inShot && shotTime >= 24.5f;
        size_t slot = baseLightIndex_;
        size_t spotCursor = 0;
        for (size_t i = 0; i < kMaxActiveTrucks; ++i)
        {
            if (inNozzleStage || i >= truckOrder.size())
            {
                lights[slot++] = MakeDisabledAreaLight(headlightMatIdx_);
                lights[slot++] = MakeDisabledAreaLight(headlightMatIdx_);
                lights[slot++] = MakeDisabledAreaLight(tailMatIdx_);
                lights[slot++] = MakeDisabledAreaLight(flintMatIdx_);
                continue;
            }
            const FTransporterNodeSet& truck = levelIndex.Transporters[truckOrder[i]];
            const glm::vec3 pos = truck.Root->WorldTranslation();
            const glm::quat rot = truck.Root->Rotation();
            const float distToCam = glm::length(pos - cameraWorldPos);
            if (distToCam > 220.0f)
            {
                lights[slot++] = MakeDisabledAreaLight(headlightMatIdx_);
                lights[slot++] = MakeDisabledAreaLight(headlightMatIdx_);
                lights[slot++] = MakeDisabledAreaLight(tailMatIdx_);
                lights[slot++] = MakeDisabledAreaLight(flintMatIdx_);
                continue;
            }

            const glm::vec3 fwd = glm::normalize(rot * glm::vec3(1.0f, 0.0f, 0.0f));
            const glm::vec3 up = glm::normalize(rot * glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 right = glm::normalize(rot * glm::vec3(0.0f, 0.0f, 1.0f));
            const float range = !inShot && truckOrder[i] == activeTruckIndex ? beamRange : 36.f;
            const bool auxiliary = range > 36.f;
            const float width = auxiliary ? 0.95f : 0.65f;
            const glm::vec3 beamDir = glm::normalize(fwd - up * (auxiliary ? 0.055f : 0.08f));

            const bool scout = truck.Id == "scout_04";
            const auto ground = truck.Chassis ? truck.Chassis->WorldTranslation() : pos;
            const auto lamp = scout ? glm::vec3(2.8f, 1.26f, 0.81f) : truck.Id == "light_06" ?
                glm::vec3(5.7f, 1.94f, 1.16f) : glm::vec3(6.08f, 1.44f, 1.08f);
            const glm::vec3 leftLamp = ground + rot * (lamp * glm::vec3(1, 1, -1));
            const glm::vec3 rightLamp = ground + rot * lamp;
            lights[slot++] = MakeAreaQuad(leftLamp, right, up, beamDir, width, 0.40f, headlightMatIdx_);
            lights[slot++] = MakeAreaQuad(rightLamp, right, up, beamDir, width, 0.40f, headlightMatIdx_);

            const glm::vec3 tailPos = ground + rot * (scout ? glm::vec3(-2.7f, 1.26f, 0) : glm::vec3(-6.15f, 1.55f, 0.0f));
            lights[slot++] = MakeAreaQuad(tailPos, -right, up, glm::normalize(-fwd - up * 0.18f),
                                          1.25f, 0.35f, tailMatIdx_);

            bool hasFlint = false;
            if (truck.OreLoad)
            {
                if (const auto* rc = truck.OreLoad->GetComponent<Runtime::RenderComponent>())
                {
                    hasFlint = rc->GetVisible();
                }
                else
                {
                    hasFlint = !truck.OreLoad->Children().empty();
                }
            }
            if (hasFlint)
            {
                const glm::vec3 flintPos = pos + rot * glm::vec3(-1.6f, 3.15f, 0.0f);
                lights[slot++] = MakeAreaQuad(flintPos, right, fwd, up, 1.1f, 1.1f, flintMatIdx_);
            }
            else
            {
                lights[slot++] = MakeDisabledAreaLight(flintMatIdx_);
            }

            // Populate analytic volumetric headlight cones (up to 2 lead/active trucks = 4 cones).
            if (spotCursor + 2 <= env.Atmosphere.VolumetricSpots.size() && distToCam < 130.0f)
            {
                const auto coneRadiance = glm::vec3(340.f, 360.f, 395.f) * (auxiliary ? 1.25f : 1.f);
                const float fogGain = (inShot && shotTime < 4.2f) ? 1.85f : 1.25f;
                const float cosHalf = std::cos(glm::radians(auxiliary ? 26.0f : 21.0f));
                env.Atmosphere.VolumetricSpots[spotCursor++] = {
                    .Origin = leftLamp,
                    .Range = range,
                    .Direction = beamDir,
                    .CosHalfAngle = cosHalf,
                    .Radiance = coneRadiance,
                    .FogGain = fogGain,
                };
                env.Atmosphere.VolumetricSpots[spotCursor++] = {
                    .Origin = rightLamp,
                    .Range = range,
                    .Direction = beamDir,
                    .CosHalfAngle = cosHalf,
                    .Radiance = coneRadiance,
                    .FogGain = fogGain,
                };
            }
        }

        // 2. Nearest 6 industrial light masts within 180 m of the camera.
        std::vector<std::pair<float, glm::vec3>> nearMasts;
        if (!inNozzleStage && !levelIndex.LightMasts.empty())
        {
            nearMasts.reserve(levelIndex.LightMasts.size());
            for (const glm::vec3& mastPos : levelIndex.LightMasts)
            {
                const float d = glm::length(mastPos - cameraWorldPos);
                if (d < 180.0f)
                {
                    nearMasts.emplace_back(d, mastPos);
                }
            }
            std::sort(nearMasts.begin(), nearMasts.end(),
                      [](const auto& a, const auto& b) { return a.first < b.first; });
        }
        for (size_t m = 0; m < kMaxLightMasts; ++m)
        {
            if (m < nearMasts.size())
            {
                lights[slot++] = MakeAreaQuad(
                    nearMasts[m].second,
                    glm::vec3(1.0f, 0.0f, 0.0f),
                    glm::vec3(0.0f, 0.0f, 1.0f),
                    glm::vec3(0.0f, -1.0f, 0.0f),
                    1.4f, 1.4f, mastMatIdx_);
            }
            else
            {
                lights[slot++] = MakeDisabledAreaLight(mastMatIdx_);
            }
        }

        // 3. Planetary Engine nozzle ignition dynamic pulse key light (25.7 - 30.15 s).
        using namespace ShotStages;
        glm::vec3 nozzleEmission(0.0f);
        if (inShot && levelIndex.NozzleNode && shotTime >= kNozzlePilotIn && shotTime < kEarthSwap)
        {
            const float pilot = glm::smoothstep(kNozzlePilotIn, kNozzlePilotIn + 0.8f, shotTime);
            const float ign = glm::smoothstep(kNozzleIgnitionIn, kNozzleIgnitionFull, shotTime);
            const float flicker = 0.86f + 0.14f * std::sin(decorTime * 27.0f) * std::cos(decorTime * 11.3f);
            const glm::vec3 pilotColor = glm::vec3(1.0f, 0.44f, 0.11f) * (3.8e6f * pilot * flicker);
            const glm::vec3 ignColor = glm::vec3(0.76f, 0.90f, 1.0f) * (2.2e7f * ign);
            nozzleEmission = glm::mix(pilotColor, ignColor, ign * 0.72f) + pilotColor * (0.35f * ign);

            const glm::vec3 nozzlePos = levelIndex.NozzleNode->WorldTranslation() + glm::vec3(0.0f, 52.0f, 0.0f);
            lights[slot] = MakePointLight(nozzlePos, nozzleMatIdx_);
        }
        else
        {
            lights[slot] = MakePointLight(glm::vec3(0.0f, -5000.0f, 0.0f), nozzleMatIdx_);
        }

        if (glm::length(nozzleEmission - lastNozzleEmission_) > 100.0f ||
            (glm::length(nozzleEmission) == 0.0f && glm::length(lastNozzleEmission_) > 0.0f))
        {
            materials[nozzleMatIdx_].gpuMaterial_.Diffuse = glm::vec4(nozzleEmission, 1.0f);
            lastNozzleEmission_ = nozzleEmission;
            materialsChanged = true;
        }

        if (materialsChanged)
        {
            scene.MarkMaterialsDirty();
        }
    }
}
