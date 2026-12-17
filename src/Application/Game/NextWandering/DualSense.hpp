#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include <SDL3/SDL.h>
#include <mutex>

struct ma_device;
struct ma_context;

namespace NextWandering
{
    struct FDriveFeel
    {
        float Rpm = 0;
        float Power = 0;
        float Brake = 0;
        float Speed = 0;
        float Slip = 0;
        float Bump = 0;
        std::array<float, 2> Road{};
        bool ReversePedal = false;
    };

    // Owns only the optional four-channel endpoint. The game owns the SDL gamepad.
    class FDualSense
    {
    public:
        FDualSense() = default;
        GK_NON_COPIABLE(FDualSense)
        ~FDualSense() { Disconnect(); }
        void Connect(SDL_Gamepad* pad);
        bool Connected() const { return pad_ != nullptr; }
        void Disconnect();
        void Stop();
        bool Update(const FDriveFeel& feel); // true when PCM replaces conventional rumble

        using FReport = std::array<Uint8, 47>;
        static FReport Pedals(const FDriveFeel& feel);

    private:
        static void Feed(ma_device* device, void* output, const void*, uint32_t frames);
        void Render(float* samples, int frames, const FDriveFeel& target);
        void CloseAudio();
        SDL_Gamepad* pad_ = nullptr;
        static void ReleaseDevice(ma_device* device);
        static void ReleaseContext(ma_context* context);
        std::unique_ptr<ma_context, decltype(&ReleaseContext)> context_{nullptr, ReleaseContext};
        std::unique_ptr<ma_device, decltype(&ReleaseDevice)> device_{nullptr, ReleaseDevice};
        bool running_ = false;
        bool triggers_ = false;
        FReport last_{};
        Uint64 nextReport_ = 0;
        // The audio callback never waits for the simulation.
        std::mutex mutex_;
        FDriveFeel previous_{};
        FDriveFeel target_{};
        Uint64 updated_ = 0;
        std::atomic<Uint64> lastFeed_{0};
        FDriveFeel smooth_{};
        float enginePhase_ = 0;
        float brakePhase_ = 0;
        float roadPhase_ = 0;
        float bumpPhase_ = 0;
    };
}
