#pragma once

#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"
#include "Engine/Assets/GPU/GroundMarkAtlas.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include <glm/glm.hpp>

namespace NextWandering
{
    // The visible material a tyre rolls over. Grip lives in ESurfaceType; the finish decides what
    // the wheel leaves behind: a concrete haul road and a snow-crusted work pad both drive as
    // packed road, yet one shows damp lanes and road mist and the other polished tread in snow.
    enum class EGroundFinish : uint8_t
    {
        None,
        Concrete,
        PackedSnow,
        ShallowSnow,
        DeepSnow,
        Mud,
        Gravel,
        Ice,
        Count,
    };

    // Particle look of the wheel spray. The values are read by NextWandering.Snowfall.vert.slang.
    enum class ESprayLook : uint8_t
    {
        None = 0,
        Powder = 1,   // soft white puffs from crusted snow
        DeepSnow = 2, // tall rooster tail with falling clods
        Mud = 3,      // dark clumps on ballistic arcs and a thin brown mist
        Dust = 4,     // slow, drifting grey-brown cloud from gravel
        RoadMist = 5, // low flat haze lifted off a frosted road at speed
        Frost = 6,    // sparse glinting ice crystals while a wheel spins
    };

    // Berm geometry beside the rut; the index picks the ridge material.
    enum class EBermLook : uint8_t
    {
        None,
        ShallowSnow,
        DeepSnow,
        Mud,
        Count,
    };

    struct FGroundFinishFx
    {
        const char* Code;
        ESprayLook Spray;
        // Rolling spray ramps in between these speeds (m/s); wheelspin adds SlipGain on top.
        float SpraySpeedLo;
        float SpraySpeedHi;
        float SprayRollGain;
        float SpraySlipGain;
        Assets::FGroundMarkAtlas::EKind Mark;
        float MarkStrength; // 0 = no tread mark
        float MarkWidth;    // relative to the tyre width
        EBermLook Berm;
        float BermHeight; // metres, before the rut gain
        float BermWidth;  // metres across
        float BermRutGain; // extra height fraction per unit rut depth
    };

    namespace Detail
    {
        using EMark = Assets::FGroundMarkAtlas::EKind;
        inline constexpr std::array<FGroundFinishFx, static_cast<size_t>(EGroundFinish::Count)> groundFinishFx{{
            {"none", ESprayLook::None, 99.f, 100.f, 0.f, 0.f, EMark::Snow, 0.f, 1.f, EBermLook::None, 0.f, 0.f, 0.f},
            {"concrete", ESprayLook::RoadMist, 5.f, 16.f, 0.55f, 0.60f, EMark::Wet, 0.42f, 0.85f, EBermLook::None, 0.f, 0.f, 0.f},
            {"packed_snow", ESprayLook::Powder, 3.f, 13.f, 0.55f, 0.80f, EMark::Snow, 0.57f, 1.00f, EBermLook::None, 0.f, 0.f, 0.f},
            {"shallow_snow", ESprayLook::Powder, 1.8f, 10.5f, 1.00f, 0.85f, EMark::Snow, 0.78f, 1.35f,
             EBermLook::ShallowSnow, 0.19f, 0.62f, 0.90f},
            {"deep_snow", ESprayLook::DeepSnow, 0.8f, 7.f, 1.00f, 1.00f, EMark::Snow, 0.86f, 1.60f,
             EBermLook::DeepSnow, 0.44f, 1.05f, 0.50f},
            {"mud", ESprayLook::Mud, 0.6f, 6.f, 0.65f, 1.00f, EMark::Mud, 0.85f, 1.15f, EBermLook::Mud, 0.075f, 0.36f, 1.40f},
            {"gravel", ESprayLook::Dust, 2.5f, 12.f, 0.80f, 0.90f, EMark::Scuff, 0.55f, 1.00f, EBermLook::None, 0.f, 0.f, 0.f},
            {"ice", ESprayLook::Frost, 9.f, 22.f, 0.25f, 0.70f, EMark::Snow, 0.f, 1.f, EBermLook::None, 0.f, 0.f, 0.f},
        }};
    }

    inline const FGroundFinishFx& GroundFinishFx(EGroundFinish finish)
    {
        return Detail::groundFinishFx[std::min(static_cast<size_t>(finish), Detail::groundFinishFx.size() - 1)];
    }

    // For contacts that are not a marked terrain: structure decks, ice bridges, unbound ground.
    inline EGroundFinish FinishForSurface(ESurfaceType surface)
    {
        switch (surface)
        {
        case ESurfaceType::PackedRoad: return EGroundFinish::Concrete;
        case ESurfaceType::BlackIce:
        case ESurfaceType::BareIce: return EGroundFinish::Ice;
        case ESurfaceType::DeepSnow: return EGroundFinish::DeepSnow;
        case ESurfaceType::Mud: return EGroundFinish::Mud;
        case ESurfaceType::Gravel: return EGroundFinish::Gravel;
        case ESurfaceType::ShallowSnow:
        default: return EGroundFinish::ShallowSnow;
        }
    }

    // How hard one wheel throws its spray, 0..1: rolling speed ramps it in, wheelspin and a deep
    // rut add to it. A wheel off the ground throws nothing.
    inline float SprayIntensity(EGroundFinish finish, float speedMs, float slip, float rut, bool contact)
    {
        const FGroundFinishFx& fx = GroundFinishFx(finish);
        if (!contact || fx.Spray == ESprayLook::None)
        {
            return 0.0f;
        }
        const float roll = glm::smoothstep(fx.SpraySpeedLo, fx.SpraySpeedHi, std::abs(speedMs)) * fx.SprayRollGain;
        const float spin = glm::smoothstep(0.12f, 0.70f, std::clamp(slip, 0.0f, 1.0f)) * fx.SpraySlipGain;
        return std::clamp(std::max(roll, spin) + 0.35f * std::clamp(rut, 0.0f, 1.0f) * fx.SpraySlipGain, 0.0f, 1.0f);
    }

    // One wheel's spray emitter for the snowfall pass, packed into 32 bits:
    // look (4) | intensity (6) | slip (6) | local x, 1/16 m (8) | local z, 1/32 m (8).
    // Local is truck space at ground level: x forward, z lateral.
    inline uint32_t PackSprayEmitter(ESprayLook look, float intensity, float slip, glm::vec2 local)
    {
        const auto quantize = [](float value, float scale, uint32_t max)
        { return static_cast<uint32_t>(std::clamp(std::round(value * scale), 0.0f, static_cast<float>(max))); };
        if (look == ESprayLook::None || intensity <= 0.0f)
        {
            return 0u;
        }
        return static_cast<uint32_t>(look) | quantize(intensity, 63.0f, 63u) << 4u |
               quantize(std::clamp(slip, 0.0f, 1.0f), 63.0f, 63u) << 10u |
               quantize(local.x + 8.0f, 16.0f, 255u) << 16u | quantize(local.y + 4.0f, 32.0f, 255u) << 24u;
    }
}
