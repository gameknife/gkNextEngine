#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/EnginePlume.hpp"

#include "Engine/Assets/Core/Node.hpp"

#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    void FEnginePlume::Bind(const std::vector<FPlumeNode>& plumes)
    {
        plumes_ = plumes;
    }

    void FEnginePlume::Clear()
    {
        plumes_.clear();
    }

    void FEnginePlume::Update(float decorTimeSeconds)
    {
        for (const FPlumeNode& plume : plumes_)
        {
            if (!plume.Node)
            {
                continue;
            }
            const float p = decorTimeSeconds * 3.1f + plume.Phase;
            const float radialPulse = 1.0f + 0.045f * std::sin(p) + 0.025f * std::sin(p * 2.37f);
            const float heightPulse = 1.0f + 0.02f * std::cos(p * 1.41f);
            const float twist = 0.08f * std::sin(decorTimeSeconds * 1.7f + plume.Phase);

            // Engine Y-up corresponds to SCAD Z-up plume axis.
            plume.Node->SetScale(glm::vec3(
                plume.BaseScale.x * radialPulse,
                plume.BaseScale.y * heightPulse,
                plume.BaseScale.z * radialPulse));
            plume.Node->SetRotation(plume.BaseRotation * glm::angleAxis(twist, glm::vec3(0.0f, 1.0f, 0.0f)));
            plume.Node->RecalcTransform(true);
        }
    }
}
