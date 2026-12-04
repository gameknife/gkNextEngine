#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include <array>
#include <string>

namespace NextWandering
{
    struct FHudSnapshot
    {
        std::string ModeName = "shot";
        float ShotTime = 0.0f;
        float ShotDuration = 54.0f;
        int Beat = 1;
        bool Paused = false;
        bool Letterbox = true;
        float LetterboxAlpha = 1.0f;
        float LetterboxAspect = 2.39f;
        bool ShowHud = true;
        bool LiveScad = false;
        std::string LiveError;
        std::string Toast;

        // Foot scouting prompts
        bool NearTransporter = false;
        float NearTransporterDist = 999.0f;
        bool NearBoundary = false;

        // SnowRunner 8x8 driving cluster
        bool Driving = false;
        float SpeedKmh = 0.0f;
        float Rpm = 0.0f;
        std::string GearCode = "A";
        bool Awd = false;
        bool DiffLock = false;
        bool Handbrake = false;
        float FuelLiters = 320.0f;
        float FuelCapacity = 320.0f;
        float FuelBurnLPerMin = 0.0f;
        std::string SurfaceName = "压实冻土路";
        std::string CameraViewName = "重卡越野视角";
        std::array<float, 8> WheelSlips{};
        std::array<float, 8> WheelSinks{};
        std::array<ESurfaceType, 8> WheelSurfaces{};
    };

    class FWanderingHud
    {
    public:
        void Draw(const FHudSnapshot& snapshot) const;
    };
}
