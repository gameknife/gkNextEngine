#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Vehicle/WinchSystem.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace NextWandering
{
    struct FHudSnapshot
    {
        std::string ModeName = "shot";
        float ShotTime = 0.0f;
        float ShotDuration = 54.0f;
        int Beat = 1;
        int BeatCount = 10;
        float StationTitleAlpha = 0.0f;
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
        float FuelLiters = 360.0f;
        float FuelCapacity = 360.0f;
        float FuelBurnLPerMin = 0.0f;
        std::string SurfaceName = "压实冻土路";
        std::string CameraViewName = "重卡越野视角";
        std::array<float, 8> WheelSlips{};
        std::array<float, 8> WheelSinks{};
        std::array<ESurfaceType, 8> WheelSurfaces{};

        // Multi-point Winch & Flint Mission
        bool WinchAttached = false;
        bool WinchReeling = false;
        std::string WinchHookName = "车头前绞盘";
        std::string WinchTargetLabel;
        float WinchLength = 0.0f;
        std::vector<FWinchAnchorCandidate> WinchCandidates;

        float FlintIntegrity = 100.0f;
        bool RelayDelivered = false;
        bool RefuelingNow = false;
        float DistanceToRelay = 0.0f;
        float MissionElapsedSeconds = 0.0f;
        glm::vec3 RelayMarkerWorldPos{0.0f, 12.0f, -320.0f};

        // Camera projection for world-space anchor & objective rings
        glm::mat4 CameraView{1.0f};
        float CameraFovDeg = 54.0f;
    };

    class FWanderingHud
    {
    public:
        void Draw(const FHudSnapshot& snapshot) const;
    };
}
