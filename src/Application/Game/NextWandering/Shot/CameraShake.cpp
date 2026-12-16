#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraShake.hpp"

#include "Application/Game/NextWandering/Shot/ShotStages.hpp"

#include <algorithm>
#include <cmath>

namespace NextWandering
{
    namespace
    {
        float SmoothStep(float e0, float e1, float x)
        {
            const float t = std::clamp((x - e0) / std::max(1.0e-4f, e1 - e0), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        float Window(float in0, float in1, float out0, float out1, float x)
        {
            return SmoothStep(in0, in1, x) * (1.0f - SmoothStep(out0, out1, x));
        }

        // Smooth multi-harmonic deterministic signal in approximately [-1, 1].
        float HarmonicNoise(float t, float baseFreq, float phase)
        {
            const float w0 = 6.2831853f * baseFreq;
            return 0.52f * std::sin(t * w0 + phase) +
                   0.31f * std::sin(t * w0 * 1.73205f + phase * 1.618f + 1.13f) +
                   0.17f * std::sin(t * w0 * 2.82843f + phase * 2.414f + 2.71f);
        }
    }

    glm::quat FCameraShakeSample::ApplyToRotation(const glm::quat& baseRotation) const
    {
        if (EulerDeg.x == 0.0f && EulerDeg.y == 0.0f && EulerDeg.z == 0.0f)
        {
            return baseRotation;
        }
        const glm::quat pitch = glm::angleAxis(glm::radians(EulerDeg.x), glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::quat yaw = glm::angleAxis(glm::radians(EulerDeg.y), glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::quat roll = glm::angleAxis(glm::radians(EulerDeg.z), glm::vec3(0.0f, 0.0f, 1.0f));
        return glm::normalize(baseRotation * yaw * pitch * roll);
    }

    FCameraShakeSample FCameraShake::EvaluateHandheld(float seconds, float strength)
    {
        // Handheld breathing at a fixed vantage point. No orbit or zoom.
        FCameraShakeSample sample{};
        sample.EulerDeg = glm::vec3(0.095f * HarmonicNoise(seconds, 0.115f, 0.7f),
                                    0.135f * HarmonicNoise(seconds, 0.076f, 2.4f),
                                    0.055f * HarmonicNoise(seconds, 0.093f, 4.1f)) *
                          std::clamp(strength, 0.f, 1.f);
        return sample;
    }

    FCameraShakeSample FCameraShake::EvaluateShot(float shotTimeSeconds, float strength)
    {
        FCameraShakeSample out{};
        if (strength <= 0.0f || shotTimeSeconds >= 30.5f)
        {
            return out;
        }

        const float t = std::max(0.0f, shotTimeSeconds);
        // Smooth vacuum cutoff: reaches strictly zero by 30.5 s for space-silence contrast.
        const float atmosphereGate = 1.0f - SmoothStep(29.8f, 30.5f, t);
        if (atmosphereGate <= 0.0f)
        {
            return out;
        }

        glm::vec3 eulerDeg(0.0f);
        float fovDeltaDeg = 0.0f;

        // 1. Opening convoy wake & blizzard buffeting (0 - 3.8 s, peak ~0.22 deg).
        const float convoyEnv = (1.0f - SmoothStep(2.6f, 3.8f, t)) * SmoothStep(0.0f, 0.35f, t);
        if (convoyEnv > 0.0f)
        {
            eulerDeg.x += 0.20f * convoyEnv * HarmonicNoise(t, 4.6f, 0.4f);
            eulerDeg.y += 0.14f * convoyEnv * HarmonicNoise(t, 3.8f, 2.1f);
            eulerDeg.z += 0.22f * convoyEnv * HarmonicNoise(t, 5.3f, 4.3f);
            fovDeltaDeg += 0.12f * convoyEnv * HarmonicNoise(t, 2.7f, 1.2f);
        }

        // 2. Giant BWE crawler archway low-frequency mechanical rumble (13.0 - 16.8 s).
        const float bweEnv = Window(13.0f, 13.8f, 15.9f, 16.8f, t);
        if (bweEnv > 0.0f)
        {
            eulerDeg.x += 0.17f * bweEnv * HarmonicNoise(t, 2.4f, 1.7f);
            eulerDeg.y += 0.11f * bweEnv * HarmonicNoise(t, 2.1f, 3.5f);
            eulerDeg.z += 0.15f * bweEnv * HarmonicNoise(t, 2.9f, 5.1f);
        }

        // 3. Nozzle thermal updraft turbulence (26.0 - 29.8 s) + 28.83 s ignition shockwave pulse.
        const float nozzleEnv = Window(26.0f, 26.8f, 29.5f, 30.4f, t);
        if (nozzleEnv > 0.0f)
        {
            eulerDeg.x += 0.16f * nozzleEnv * HarmonicNoise(t, 5.8f, 0.9f);
            eulerDeg.y += 0.13f * nozzleEnv * HarmonicNoise(t, 5.1f, 2.8f);
            eulerDeg.z += 0.18f * nozzleEnv * HarmonicNoise(t, 6.4f, 4.9f);
        }

        if (t >= ShotStages::kNozzleIgnitionIn)
        {
            const float dtIgn = t - ShotStages::kNozzleIgnitionIn;
            const float shock = SmoothStep(0.0f, 0.05f, dtIgn) * std::exp(-3.8f * dtIgn);
            eulerDeg.x += 0.55f * shock * HarmonicNoise(t, 9.5f, 0.3f);
            eulerDeg.y += 0.34f * shock * HarmonicNoise(t, 8.7f, 2.2f);
            eulerDeg.z += 0.48f * shock * HarmonicNoise(t, 10.3f, 4.1f);
            fovDeltaDeg += 0.45f * shock;
        }

        const float scale = strength * atmosphereGate;
        out.EulerDeg = eulerDeg * scale;
        out.FovDeltaDeg = fovDeltaDeg * scale;
        return out;
    }
}
