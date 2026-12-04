#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/FreeCam.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>

#include <fmt/format.h>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    void FFreeCam::SyncFromSample(const FCameraSample& sample)
    {
        position_ = sample.Position;
        fovDeg_ = sample.FovDeg;
        const glm::vec3 fwd = glm::normalize(sample.Rotation * glm::vec3(0.0f, 0.0f, -1.0f));
        pitchRad_ = std::asin(std::clamp(fwd.y, -0.999f, 0.999f));
        yawRad_ = std::atan2(fwd.x, -fwd.z);
    }

    void FFreeCam::AddLookDelta(float dx, float dy)
    {
        constexpr float kSensitivity = 0.0045f;
        yawRad_ += dx * kSensitivity;
        pitchRad_ = std::clamp(pitchRad_ - dy * kSensitivity, glm::radians(-85.0f), glm::radians(85.0f));
    }

    void FFreeCam::AdjustSpeed(float scrollY)
    {
        moveSpeed_ = std::clamp(moveSpeed_ * std::pow(1.18f, scrollY), 2.0f, 400.0f);
    }

    void FFreeCam::Update(float deltaSeconds, bool forward, bool back, bool left, bool right, bool up, bool down, bool fast)
    {
        const glm::vec3 fwd(
            std::sin(yawRad_) * std::cos(pitchRad_),
            std::sin(pitchRad_),
            -std::cos(yawRad_) * std::cos(pitchRad_));
        const glm::vec3 rightDir = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
        glm::vec3 move(0.0f);
        if (forward) move += fwd;
        if (back) move -= fwd;
        if (right) move += rightDir;
        if (left) move -= rightDir;
        if (up) move.y += 1.0f;
        if (down) move.y -= 1.0f;
        if (glm::length(move) > 1.0e-4f)
        {
            const float speed = moveSpeed_ * (fast ? 3.5f : 1.0f);
            position_ += glm::normalize(move) * speed * deltaSeconds;
        }
    }

    FCameraSample FFreeCam::CurrentSample() const
    {
        const glm::quat qYaw = glm::angleAxis(-yawRad_, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::quat qPitch = glm::angleAxis(pitchRad_, glm::vec3(1.0f, 0.0f, 0.0f));
        return FCameraSample{position_, glm::normalize(qYaw * qPitch), fovDeg_, 40.0f, 0.0f};
    }

    bool FFreeCam::AppendKeyframeToScad(const std::string& scenePath, const std::string& pathName,
                                        float shotTimeSeconds, std::string& outLine) const
    {
        if (scenePath.empty())
        {
            return false;
        }
        const FCameraSample s = CurrentSample();
        const glm::vec3 fwd = s.Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 target = s.Position + fwd * 80.0f;

        // Engine Y-up (x, y, z) -> SCAD Z-up (x, -z, y)
        const glm::vec3 scadEye(s.Position.x, -s.Position.z, s.Position.y);
        const glm::vec3 scadTarget(target.x, -target.z, target.y);

        outLine = fmt::format(
            "gk_camera_lookat_key(eye = [{:.2f}, {:.2f}, {:.2f}], target = [{:.2f}, {:.2f}, {:.2f}], "
            "path = \"{}\", t = {:.2f}, fov = {:.1f}, ease = \"inout\");",
            scadEye.x, scadEye.y, scadEye.z,
            scadTarget.x, scadTarget.y, scadTarget.z,
            pathName, shotTimeSeconds, s.FovDeg);

        std::ofstream file(scenePath, std::ios::app);
        if (!file.is_open())
        {
            return false;
        }
        file << "\n// captured via F9/K\n" << outLine << "\n";
        return file.good();
    }
}
