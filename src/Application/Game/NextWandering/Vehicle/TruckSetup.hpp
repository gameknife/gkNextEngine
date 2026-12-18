#pragma once

#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"
#include <glm/common.hpp>

namespace NextWandering
{
    enum class ETire { Road, Snow, Studded };

    enum class EChassis { Heavy, Light, Scout };
    enum class EModule { None, Repair, Tank };

    // Jolt handles inertia and gravity on each body separately. Use combined weight
    // only for the power available at the wheels and tyre load sensitivity.
    struct FHaulResponse
    {
        float Burden;
        float CruiseMs;

        static FHaulResponse FromMass(float tare, float payload, float towed)
        {
            const float extra = payload + towed;
            const float burden = extra / (0.30f * tare + extra);
            const float emptyKmh = glm::clamp(62.f - tare / 1800.f, 49.f, 60.f);
            return {burden, emptyKmh * (1.f - 0.53f * burden) / 3.6f};
        }

        float Pull(float uphill, bool low) const
        {
            // Low range trades speed for torque. Auto loses its reserve on steep climbs.
            const float climb = glm::smoothstep(0.06f, 0.28f, uphill);
            return low ? 1.f + 0.24f * Burden : 1.f - Burden * (0.31f + 0.55f * climb);
        }
    };

    // Position relative to the physics body origin, +X towards the cab, +Y up.
    struct FPayload
    {
        float Kg = 0.f;
        float X = 0.f;
        float Height = 0.f;

        void Add(float kg, float x, float height)
        {
            if (kg <= 0) return;
            const float ratio = kg / (Kg + kg);
            X += (x - X) * ratio;
            Height += (height - Height) * ratio;
            Kg += kg;
        }

        glm::vec3 Center(float tare, glm::vec3 empty) const
        {
            return glm::mix(empty, glm::vec3(X, Height, 0.f), Kg / std::max(1.f, tare + Kg));
        }
    };

    struct FTruckSetup
    {
        bool Heavy = false;
        ETire Tire = ETire::Road;
        bool Bare = false;
        bool Lamps = false;
        bool Guard = false;
        bool Rack = false;

        EChassis Chassis = EChassis::Heavy;
        EModule Module = EModule::None;

        float ImpactScale() const { return Guard ? 0.75f : 1.f; }
        float CableExtension() const { return Rack ? 8.f : 0.f; }
        float BeamRange() const { return Lamps ? 48.f : 36.f; }

        bool Scout() const { return Chassis == EChassis::Scout; }
        bool Light() const { return Chassis == EChassis::Light; }
        // Ground-space anchors in the vehicle frame (+X forward, +Z right).
        glm::vec3 CabStep() const
        {
            return Scout() ? glm::vec3(-0.28f, 0, 1.51f) : Light() ? glm::vec3(3.40f, 0, 2.14f)
                                                                : glm::vec3(2.70f, 0, 2.32f);
        }
        glm::vec3 CabSeat(float side) const
        {
            return Scout() ? glm::vec3(-0.005f, 0.96f, side * 0.55f)
                           : glm::vec3(Light() ? 4.01f : 3.04f, Light() ? 1.72f : 1.97f, side * 0.81f);
        }
        float ParcelX() const { return Scout() ? -2.96f : -5.95f; }
        bool Service() const { return Module != EModule::None; }
        bool Repair() const { return Module == EModule::Repair; }
        glm::vec3 EmptyCenter(glm::vec3 heavy) const
        {
            // All chassis use the same 1.45 m body origin, even the smaller scout.
            heavy.y -= Scout() ? 0.65f : Light() ? 0.13f : 0.f;
            return heavy;
        }
        float Tare(float heavyKg) const { return Scout() ? 3600.f : Light() ? 10800.f : std::max(4000.f, heavyKg); }
        int Wheels() const { return Scout() ? 4 : Light() ? 6 : 8; }
        const char* ModuleId() const { return Repair() ? "repair" : Service() ? "tank" : "none"; }
        const char* EngineName() const
        {
            if (Scout()) return Heavy ? "S2 涡轮" : "S1 巡航";
            if (Light()) return Heavy ? "L6 增压" : "L4 柴油";
            return Heavy ? "重载低转" : "原厂";
        }
        const char* TireName() const
        {
            if (Scout()) return Tire == ETire::Snow ? "宽雪胎" : Tire == ETire::Studded ? "短钉胎" : "越野胎";
            return Tire == ETire::Snow ? "深雪胎" : Tire == ETire::Studded ? "冰钉胎" : "公路胎";
        }
        const char* TireId() const { return Tire == ETire::Snow ? "snow" : Tire == ETire::Studded ? "studded" : "road"; }
        float WidthScale() const { return Tire == ETire::Snow ? 1.20f : Tire == ETire::Studded ? 0.92f : 1.0f; }
        float TorqueScale() const { return Heavy ? (Scout() ? 1.18f : Light() ? 1.25f : 1.32f) : 1.0f; }
        float FuelScale(float throttle) const { return Heavy ? 1.0f + 0.40f * throttle : 1.0f; }

        float Grip(ESurfaceType surface) const
        {
            if (surface == ESurfaceType::Mud)
                return Tire == ETire::Snow ? 1.26f : Tire == ETire::Studded ? 0.79f : 1.f;
            if (surface == ESurfaceType::Gravel)
                return Tire == ETire::Snow ? 1.09f : Tire == ETire::Studded ? 0.95f : 1.f;
            if (surface == ESurfaceType::BareIce)
                return Tire == ETire::Studded ? 1.78f : Tire == ETire::Snow ? 0.9f : 1.f;
            if (Tire == ETire::Snow)
            {
                if (surface == ESurfaceType::DeepSnow) return 1.55f;
                if (surface == ESurfaceType::ShallowSnow) return 1.12f;
                return surface == ESurfaceType::BlackIce ? 0.82f : 0.86f;
            }
            if (Tire == ETire::Studded)
            {
                if (surface == ESurfaceType::BlackIce) return 2.15f;
                return surface == ESurfaceType::DeepSnow ? 0.78f : 0.92f;
            }
            return 1.0f;
        }

        FArcticSurfaceSpec Contact(ESurfaceType surface) const
        {
            auto spec = FSurfaceQuery::ParamsFor(surface);
            spec.LongitudinalFriction *= Grip(surface);
            spec.LateralFriction *= Grip(surface);
            if (surface == ESurfaceType::DeepSnow || surface == ESurfaceType::Mud)
            {
                const float sink = Tire == ETire::Snow ? 0.56f : Tire == ETire::Studded ? 1.18f : 1.0f;
                spec.ViscousDragPerWheel *= sink;
                spec.VisualSinkMeters *= sink;
            }
            else if (surface == ESurfaceType::PackedRoad && Tire != ETire::Road)
                spec.ViscousDragPerWheel += Tire == ETire::Snow ? 300.0f : 150.0f;
            return spec;
        }
    };
}
