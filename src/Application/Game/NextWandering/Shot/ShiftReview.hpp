#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"

#include <algorithm>

namespace NextWandering
{
    // Independent of the film clock. Both replay and skip leave the haul book untouched.
    struct FShiftReview
    {
        enum class EPage { Ground, Report, Flight };
        static constexpr float duration = 10.0f;
        EPage Page = EPage::Ground;
        float Time = 0.0f;

        bool Open() const { return Page != EPage::Ground; }
        bool Playing() const { return Page == EPage::Flight; }
        void ShowReport() { Page = EPage::Report; }
        void Play()
        {
            Time = 0.0f;
            Page = EPage::Flight;
        }
        void Advance(float dt)
        {
            if (Playing())
            {
                Time = std::min(Time + dt, duration);
                if (Time >= duration)
                {
                    ShowReport();
                }
            }
        }

        // A low pass over the deck, climbing across the ford and settling by the radar.
        FCameraSample Camera(glm::vec3 bridge, glm::vec3 station) const
        {
            const float t = Playing() ? glm::smoothstep(0.0f, duration, Time) : 1.0f;
            const float u = 1.0f - t;
            const auto curve = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
            {
                return u * u * u * a + 3.0f * u * u * t * b + 3.0f * u * t * t * c + t * t * t * d;
            };
            FCameraSample camera;
            camera.Position = curve(bridge + glm::vec3(35, 19, 31), bridge + glm::vec3(-10, 54, -111),
                                    station + glm::vec3(97, 53, 84), station + glm::vec3(34, 23, 30));
            const auto target = curve(bridge + glm::vec3(0, 4, 0), bridge + glm::vec3(-75, 5, -116),
                                      station + glm::vec3(58, -17, 17), station + glm::vec3(0, 10, 0));
            camera.Rotation = glm::quatLookAtRH(glm::normalize(target - camera.Position), glm::vec3(0, 1, 0));
            camera.FocalDistance = glm::distance(target, camera.Position);
            camera.FovDeg = glm::mix(52.0f, 44.0f, t);
            return camera;
        }
    };
}
