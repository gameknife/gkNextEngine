#include "Engine/Common/CoreMinimal.hpp"
#include "Modules/NextAudio/MiniaudioBackend.hpp"

#include "Engine/Utilities/FileHelper.hpp"

#include <chrono>
#include <cmath>
#include <random>

#define MINIAUDIO_IMPLEMENTATION
#include "ThirdParty/miniaudio/miniaudio.h"

namespace Modules::Audio
{
    FMiniaudioBackend::FMiniaudioBackend() = default;

    FMiniaudioBackend::~FMiniaudioBackend()
    {
        Stop();
    }

    void FMiniaudioBackend::Start()
    {
        if (audioEngine_)
        {
            return;
        }

        audioEngine_ = std::make_unique<ma_engine>();
        if (ma_engine_init(nullptr, audioEngine_.get()) != MA_SUCCESS)
        {
            audioEngine_.reset();
        }
    }

    void FMiniaudioBackend::Stop()
    {
        for (auto& [name, sound] : soundMaps_)
        {
            ma_sound_uninit(sound.get());
        }
        for (auto& [name, decoder] : soundDecoderMaps_)
        {
            ma_decoder_uninit(decoder.get());
        }
        soundMaps_.clear();
        soundDecoderMaps_.clear();
        // Memory decoders borrow these buffers, including on the audio thread.
        // Release the sounds and decoders before freeing their backing data.
        soundDataMaps_.clear();

        if (audioEngine_)
        {
            ma_engine_uninit(audioEngine_.get());
            audioEngine_.reset();
        }
    }

    ma_sound* FMiniaudioBackend::GetOrLoadSound(const std::string& soundName)
    {
        if (!audioEngine_)
        {
            return nullptr;
        }

        if (const auto found = soundMaps_.find(soundName); found != soundMaps_.end())
        {
            return found->second.get();
        }

        std::vector<uint8_t> data;
        if (!Utilities::Package::FPackageFileSystem::GetInstance().LoadFile(soundName, data))
        {
            return nullptr;
        }

        // Seeking and the node's atomic playback clock use the same sample rate.
        const auto decoderConfig = ma_decoder_config_init(ma_format_unknown, 0, ma_engine_get_sample_rate(audioEngine_.get()));
        auto decoder = std::make_unique<ma_decoder>();
        if (ma_decoder_init_memory(data.data(), data.size(), &decoderConfig, decoder.get()) != MA_SUCCESS)
        {
            spdlog::warn("[NextAudio] cannot decode sound '{}'", soundName);
            return nullptr;
        }

        auto sound = std::make_unique<ma_sound>();
        if (ma_sound_init_from_data_source(audioEngine_.get(), decoder.get(), 0, nullptr, sound.get()) != MA_SUCCESS)
        {
            ma_decoder_uninit(decoder.get());
            spdlog::warn("[NextAudio] cannot initialize sound '{}'", soundName);
            return nullptr;
        }

        ma_sound* result = sound.get();
        soundDataMaps_.emplace(soundName, std::move(data));
        soundDecoderMaps_.emplace(soundName, std::move(decoder));
        soundMaps_.emplace(soundName, std::move(sound));
        return result;
    }

    void FMiniaudioBackend::PlaySound(const std::string& soundName, bool loop, float volume)
    {
        ma_sound* sound = GetOrLoadSound(soundName);
        if (!sound)
        {
            return;
        }
        ma_sound_stop(sound);
        ma_sound_set_looping(sound, loop);
        ma_sound_set_volume(sound, volume);
        ma_sound_seek_to_pcm_frame(sound, 0);
        ma_sound_start(sound);
    }

    bool FMiniaudioBackend::UpdateLoop(const std::string& soundName, float volume, float pitch)
    {
        ma_sound* sound = GetOrLoadSound(soundName);
        if (!sound)
        {
            return false;
        }
        ma_sound_set_volume(sound, std::clamp(volume, 0.0f, 1.0f));
        ma_sound_set_pitch(sound, std::clamp(pitch, 0.25f, 4.0f));
        if (ma_sound_is_playing(sound))
        {
            return true;
        }
        ma_sound_set_looping(sound, true);
        return ma_sound_start(sound) == MA_SUCCESS;
    }

    void FMiniaudioBackend::SetSoundVolume(const std::string& soundName, float volume)
    {
        const auto sound = soundMaps_.find(soundName);
        if (sound != soundMaps_.end())
        {
            ma_sound_set_volume(sound->second.get(), std::clamp(volume, 0.0f, 1.0f));
        }
    }

    float FMiniaudioBackend::GetSoundLength(const std::string& soundName)
    {
        ma_sound* sound = GetOrLoadSound(soundName);
        float length = 0.0f;
        if (!sound || ma_sound_get_length_in_seconds(sound, &length) != MA_SUCCESS || !std::isfinite(length))
        {
            return 0.0f;
        }
        return length;
    }

    bool FMiniaudioBackend::SyncSound(const std::string& soundName, float seconds, float volume)
    {
        ma_sound* sound = GetOrLoadSound(soundName);
        if (!sound)
        {
            return false;
        }

        float length = 0.0f;
        if (ma_sound_get_length_in_seconds(sound, &length) != MA_SUCCESS || !std::isfinite(seconds) || seconds < 0.0f)
        {
            return false;
        }
        if (seconds >= length)
        {
            ma_sound_stop(sound);
            return true;
        }

        constexpr float driftTolerance = 0.10f;
        const ma_uint32 sampleRate = ma_engine_get_sample_rate(audioEngine_.get());
        const float cursor = static_cast<float>(ma_sound_get_time_in_pcm_frames(sound)) / sampleRate;
        if (!ma_sound_is_playing(sound) || std::abs(cursor - seconds) > driftTolerance)
        {
            if (ma_sound_seek_to_pcm_frame(sound, static_cast<ma_uint64>(seconds * sampleRate)) != MA_SUCCESS)
            {
                return false;
            }
        }
        ma_sound_set_looping(sound, false);
        ma_sound_set_volume(sound, volume);
        return ma_sound_start(sound) == MA_SUCCESS;
    }

    bool FMiniaudioBackend::IsSoundAssetAvailable(const std::string& path)
    {
        return Utilities::FileHelper::IsAssetAvailable(path);
    }

    void FMiniaudioBackend::PlaySfx(const std::string& path, float volume, uint64_t minIntervalMs)
    {
        if (path.empty())
        {
            return;
        }

        using namespace std::chrono;
        const uint64_t nowMs = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
        const auto lastPlayIt = lastPlayMsBySound_.find(path);
        if (lastPlayIt != lastPlayMsBySound_.end() && nowMs - lastPlayIt->second < minIntervalMs)
        {
            return;
        }
        lastPlayMsBySound_[path] = nowMs;

        if (!IsSoundAssetAvailable(path))
        {
            if (missingSounds_.insert(path).second)
            {
                spdlog::warn("[NextAudio] missing sound '{}'", path);
            }
            return;
        }

        PlaySound(path, false, std::clamp(volume, 0.0f, 1.0f));
    }

    void FMiniaudioBackend::PlaySfxVariant(std::initializer_list<std::string_view> candidates,
                                           float volume,
                                           uint64_t minIntervalMs)
    {
        if (candidates.size() == 0)
        {
            return;
        }

        static std::mt19937 rng(std::random_device{}());
        std::uniform_int_distribution<size_t> dist(0, candidates.size() - 1);
        auto iter = candidates.begin();
        std::advance(iter, static_cast<std::ptrdiff_t>(dist(rng)));
        PlaySfx(std::string(*iter), volume, minIntervalMs);
    }

    void FMiniaudioBackend::PlayMusic(const std::string& path, float volume)
    {
        if (path.empty())
        {
            return;
        }
        if (currentMusicPath_ == path)
        {
            SetMusicVolume(volume);
            return;
        }

        StopMusic();
        if (!IsSoundAssetAvailable(path))
        {
            if (missingSounds_.insert(path).second)
            {
                spdlog::warn("[NextAudio] missing music '{}'", path);
            }
            return;
        }

        currentMusicPath_ = path;
        musicVolume_ = std::clamp(volume, 0.0f, 1.0f);
        PlaySound(currentMusicPath_, true, musicVolume_);
    }

    void FMiniaudioBackend::StopMusic()
    {
        if (!currentMusicPath_.empty())
        {
            PauseSound(currentMusicPath_, true);
            currentMusicPath_.clear();
        }
    }

    void FMiniaudioBackend::SetMusicVolume(float volume)
    {
        musicVolume_ = std::clamp(volume, 0.0f, 1.0f);
        if (!currentMusicPath_.empty())
        {
            const std::string path = currentMusicPath_;
            PauseSound(path, true);
            PlaySound(path, true, musicVolume_);
        }
    }

    void FMiniaudioBackend::PauseSound(const std::string& soundName, bool pause)
    {
        const auto sound = soundMaps_.find(soundName);
        if (sound != soundMaps_.end())
        {
            pause ? ma_sound_stop(sound->second.get()) : ma_sound_start(sound->second.get());
        }
    }

    bool FMiniaudioBackend::IsSoundPlaying(const std::string& soundName)
    {
        const auto sound = soundMaps_.find(soundName);
        return sound != soundMaps_.end() && ma_sound_is_playing(sound->second.get());
    }

    uint64_t FMiniaudioBackend::GetCachedAudioMemoryBytes() const
    {
        uint64_t bytes = 0;
        for (const auto& [name, buffer] : soundDataMaps_)
        {
            bytes += static_cast<uint64_t>(name.capacity());
            bytes += static_cast<uint64_t>(buffer.capacity());
        }
        bytes += static_cast<uint64_t>(soundMaps_.size()) * (sizeof(ma_sound) + 48u);
        bytes += static_cast<uint64_t>(soundDecoderMaps_.size()) * (sizeof(ma_decoder) + 48u);
        return bytes;
    }
}
