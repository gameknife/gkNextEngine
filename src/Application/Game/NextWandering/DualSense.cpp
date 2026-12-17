#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/DualSense.hpp"

#include "ThirdParty/miniaudio/miniaudio.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace NextWandering
{
    namespace
    {
        constexpr int sampleRate = 48000;
        constexpr int channels = 4;
        const ma_device_id* FindHapticOutput(ma_context* context)
        {
            ma_device_info* devices = nullptr;
            ma_uint32 count = 0;
            if (ma_context_get_devices(context, &devices, &count, nullptr, nullptr) != MA_SUCCESS) return nullptr;
            const ma_device_id* match = nullptr;
            for (ma_uint32 i = 0; i < count; ++i)
            {
                const char* name = devices[i].name;
                if (!SDL_strcasestr(name, "DualSense") && !SDL_strcasestr(name, "Wireless Controller")) continue;
                // Never guess which controller to vibrate when several endpoints match.
                if (match) return nullptr;
                match = &devices[i].id;
            }
            return match;
        }

        // DualSense feedback (0x21) and vibration (0x26) share ten 3-bit force zones.
        // Leave free travel before the bite point and ramp up towards full pull.
        void SetPedal(Uint8* data, int start, int strength, int frequency)
        {
            data[0] = frequency ? 0x26 : 0x21;
            const unsigned mask = 0x3ffu & (~0u << start);
            data[1] = static_cast<Uint8>(mask);
            data[2] = static_cast<Uint8>(mask >> 8);
            unsigned forces = 0;
            for (int i = start; i < 10; ++i)
            {
                const int level = 1 + (strength - 1) * (i - start) / (9 - start);
                forces |= static_cast<unsigned>(level - 1) << (3 * i);
            }
            for (int i = 0; i < 4; ++i) data[3 + i] = static_cast<Uint8>(forces >> (8 * i));
            data[9] = static_cast<Uint8>(frequency);
        }
    }

    FDualSense::FReport FDualSense::Pedals(const FDriveFeel& feel)
    {
        // SDL supplies the USB/Bluetooth framing and checksum around this effects payload.
        FReport report{};
        report[0] = 0x0c;
        auto* accelerator = report.data() + 10; // R2
        auto* brake = report.data() + 21;       // L2
        if (feel.ReversePedal) std::swap(accelerator, brake);
        const int load = static_cast<int>(std::clamp(feel.Power, 0.f, 1.f) * 2.9f);
        const int pressure = static_cast<int>(std::clamp(feel.Brake, 0.f, 1.f) * 2.9f);
        const bool slipping = feel.Slip > .5f;
        SetPedal(accelerator, 2, 2 + load, slipping && feel.Power > .22f ? 23 : 0);
        SetPedal(brake, 1, 4 + pressure, slipping && feel.Brake > .35f ? 12 : 0);
        return report;
    }

    void FDualSense::Connect(SDL_Gamepad* pad)
    {
        Disconnect();
        if (!pad || SDL_GetRealGamepadType(pad) != SDL_GAMEPAD_TYPE_PS5 || SDL_GetGamepadVendor(pad) != 0x054c)
            return;
        pad_ = pad;
        triggers_ = true;
        if (SDL_GetGamepadConnectionState(pad) == SDL_JOYSTICK_CONNECTION_WIRELESS) return;
        auto context = std::make_unique<ma_context>();
        if (ma_context_init(nullptr, 0, nullptr, context.get()) != MA_SUCCESS) return;
        context_.reset(context.release());
        if (const auto* id = FindHapticOutput(context_.get()))
        {
            auto config = ma_device_config_init(ma_device_type_playback);
            config.playback.pDeviceID = id;
            config.playback.channels = channels;
            config.playback.format = ma_format_f32;
            config.sampleRate = sampleRate;
            config.dataCallback = Feed;
            config.pUserData = this;
            config.wasapi.noAutoConvertSRC = MA_TRUE;
            config.wasapi.noAutoStreamRouting = MA_TRUE;
            auto device = std::make_unique<ma_device>();
            if (ma_device_init(context_.get(), &config, device.get()) == MA_SUCCESS)
            {
                device_.reset(device.release());
                if (device_->playback.internalChannels == channels)
                {
                    SPDLOG_INFO("[NextWandering] DualSense haptic output: {}", device_->playback.name);
                    return;
                }
            }
        }
        SPDLOG_INFO("[NextWandering] DualSense four-channel output unavailable; using standard rumble");
        CloseAudio();
    }

    void FDualSense::ReleaseDevice(ma_device* device)
    {
        ma_device_uninit(device);
        delete device;
    }

    void FDualSense::ReleaseContext(ma_context* context)
    {
        ma_context_uninit(context);
        delete context;
    }

    void FDualSense::CloseAudio()
    {
        device_.reset();
        context_.reset();
        running_ = false;
    }

    void FDualSense::Disconnect()
    {
        Stop();
        CloseAudio();
        pad_ = nullptr;
        triggers_ = false;
    }

    void FDualSense::Stop()
    {
        if (running_)
        {
            ma_device_stop(device_.get());
            running_ = false;
        }
        if (last_[0] && pad_ && SDL_GamepadConnected(pad_))
        {
            FReport off{};
            off[0] = 0x0c;
            off[10] = off[21] = 0x05;
            if (!SDL_SendGamepadEffect(pad_, off.data(), static_cast<int>(off.size())))
                SPDLOG_WARN("[NextWandering] DualSense trigger reset failed: {}", SDL_GetError());
        }
        last_ = {};
        nextReport_ = 0;
    }

    bool FDualSense::Update(const FDriveFeel& feel)
    {
        if (!pad_) return false;
        const Uint64 now = SDL_GetTicks();
        if (triggers_ && now >= nextReport_)
        {
            const auto report = Pedals(feel);
            if (last_ != report)
            {
                if (SDL_SendGamepadEffect(pad_, report.data(), static_cast<int>(report.size())))
                    last_ = report;
                else
                {
                    SPDLOG_WARN("[NextWandering] DualSense adaptive triggers unavailable: {}", SDL_GetError());
                    triggers_ = false;
                }
                nextReport_ = now + 50;
            }
        }
        if (!device_) return false;
        if (running_ && now > lastFeed_.load() + 500)
        {
            SPDLOG_WARN("[NextWandering] DualSense haptic stream stalled; reverting to rumble");
            CloseAudio();
            return false;
        }
        {
            std::lock_guard lock(mutex_);
            target_ = feel;
            updated_ = now;
            if (!running_) smooth_ = {};
        }
        if (!running_)
        {
            lastFeed_ = now;
            running_ = ma_device_start(device_.get()) == MA_SUCCESS;
            if (!running_) CloseAudio();
        }
        return running_;
    }

    void FDualSense::Feed(ma_device* device, void* output, const void*, uint32_t frames)
    {
        auto& self = *static_cast<FDualSense*>(device->pUserData);
        const auto now = SDL_GetTicks();
        if (self.mutex_.try_lock())
        {
            self.previous_ = now > self.updated_ + 150 ? FDriveFeel{} : self.target_;
            self.mutex_.unlock();
        }
        self.Render(static_cast<float*>(output), static_cast<int>(frames), self.previous_);
        self.lastFeed_ = now;
    }

    void FDualSense::Render(float* samples, int frames, const FDriveFeel& target)
    {
        constexpr float tau = 2.f * std::numbers::pi_v<float>;
        auto wave = [](float& phase, float hz)
        {
            phase += hz * (tau / sampleRate);
            if (phase >= tau) phase -= tau;
            return std::sin(phase);
        };
        // Smooth the physics samples at audio rate, preserving phase across frame boundaries.
        auto follow = [](float& value, float goal) { value += (goal - value) * .002f; };
        for (int i = 0; i < frames; ++i)
        {
            follow(smooth_.Rpm, target.Rpm);
            follow(smooth_.Power, target.Power);
            follow(smooth_.Brake, target.Brake);
            follow(smooth_.Speed, target.Speed);
            follow(smooth_.Bump, target.Bump);
            follow(smooth_.Slip, target.Slip);
            const float motor = wave(enginePhase_, 29.f + smooth_.Rpm * .033f);
            const float engine = smooth_.Power * (.29f * motor + .065f * std::sin(enginePhase_ * 2.f));
            const float brakes = .31f * smooth_.Brake * wave(brakePhase_, 88.f + 3.f * smooth_.Speed);
            const float road = wave(roadPhase_, 52.f + 5.f * smooth_.Speed);
            const float impact = .24f * smooth_.Bump * wave(bumpPhase_, 43.f);
            const float texture = .12f * road + .08f * smooth_.Slip * std::sin(roadPhase_ * 3.f);
            // The front pair is ordinary speaker/headphone audio. Only drive the rear actuators.
            samples[0] = samples[1] = 0.f;
            for (int side = 0; side < 2; ++side)
            {
                follow(smooth_.Road[side], target.Road[side]);
                samples[2 + side] = std::clamp(engine + brakes * (side ? 1.f : .65f) + impact +
                                                texture * smooth_.Road[side], -.8f, .8f);
            }
            samples += channels;
        }
    }
}
