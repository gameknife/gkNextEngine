#pragma once

#include "Engine/Common/CoreMinimal.hpp"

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
    };

    class FWanderingHud
    {
    public:
        void Draw(const FHudSnapshot& snapshot) const;
    };
}
