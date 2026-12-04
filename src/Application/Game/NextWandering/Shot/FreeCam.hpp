#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"

#include <string>

#include <glm/glm.hpp>

namespace NextWandering
{
    // Authoring fly camera (F9): inspect the frozen world and press K to append a
    // gk_camera_lookat_key(...) directly to the live .scad file.
    class FFreeCam
    {
    public:
        void SyncFromSample(const FCameraSample& sample);
        void AddLookDelta(float dx, float dy);
        void AdjustSpeed(float scrollY);
        void Update(float deltaSeconds, bool forward, bool back, bool left, bool right, bool up, bool down, bool fast);
        FCameraSample CurrentSample() const;

        // Formats a SCAD-space gk_camera_lookat_key line and appends it to scenePath.
        bool AppendKeyframeToScad(const std::string& scenePath, const std::string& pathName,
                                  float shotTimeSeconds, std::string& outLine) const;

    private:
        glm::vec3 position_{0.0f, 10.0f, 180.0f};
        float yawRad_ = 0.0f;   // 0 = looking along -Z (SCAD +Y)
        float pitchRad_ = 0.0f;
        float fovDeg_ = 45.0f;
        float moveSpeed_ = 28.0f;
    };
}
