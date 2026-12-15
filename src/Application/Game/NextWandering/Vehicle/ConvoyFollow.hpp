#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"

#include <deque>

namespace NextWandering
{
    class FConvoyFollow
    {
    public:
        void Reset();
        void Update(const FTransporterVehicle& front, const FTransporterVehicle& rear,
                    FDriveInput& frontInput, FDriveInput& rearInput, EGearMode gear,
                    float lockedLength, float cableLength);
        float MaxError() const { return maxError_; }

    private:
        struct FSample
        {
            glm::vec2 Position;
            glm::vec2 Heading;
            float Steer;
        };

        std::deque<FSample> trail_;
        float maxError_ = 0.f;
        bool reverse_ = false;
        bool braking_ = false;
    };
}
