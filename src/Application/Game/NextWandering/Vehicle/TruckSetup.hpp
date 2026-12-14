#pragma once

#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

namespace NextWandering
{
    enum class ETire { Road, Snow, Studded };

    struct FTruckSetup
    {
        bool Heavy = false;
        ETire Tire = ETire::Road;
        bool Bare = false;
        bool Lamps = false;
        bool Guard = false;
        bool Rack = false;

        const char* EngineName() const { return Heavy ? "重载低转" : "原厂"; }
        const char* TireName() const { return Tire == ETire::Snow ? "深雪胎" : Tire == ETire::Studded ? "冰钉胎" : "公路胎"; }
        const char* TireId() const { return Tire == ETire::Snow ? "snow" : Tire == ETire::Studded ? "studded" : "road"; }
        float WidthScale() const { return Tire == ETire::Snow ? 1.20f : Tire == ETire::Studded ? 0.92f : 1.0f; }
        float TorqueScale() const { return Heavy ? 1.32f : 1.0f; }
        float FuelScale(float throttle) const { return Heavy ? 1.0f + 0.40f * throttle : 1.0f; }

        float Grip(ESurfaceType surface) const
        {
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
            if (surface == ESurfaceType::DeepSnow)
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
