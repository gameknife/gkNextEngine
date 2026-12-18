#pragma once

#include "Engine/Common/CoreMinimal.hpp"

// Core-facing audio service contract. The concrete backend lives in the
// optional Modules/NextAudio library and is installed by the application.
class NextAudio
{
public:
    GK_NON_COPIABLE(NextAudio)

    NextAudio() = default;
    virtual ~NextAudio() = default;

    virtual void Start() = 0;
    virtual void Stop() = 0;

    virtual void PlaySound(const std::string& soundName, bool loop = false, float volume = 1.0f) = 0;
    // Keep a non-looping sound aligned to a running timeline. Returns false if the sound cannot play.
    virtual bool SyncSound(const std::string& soundName, float seconds, float volume = 1.0f) = 0;
    // Start or adjust a continuous loop without seeking on parameter changes.
    virtual bool UpdateLoop(const std::string& soundName, float volume, float pitch) = 0;
    // Change a loaded sound's volume without starting, seeking or changing its looping (fades).
    virtual void SetSoundVolume(const std::string& soundName, float volume) = 0;
    // Length in seconds, loading the sound if needed; 0 when it cannot be loaded.
    virtual float GetSoundLength(const std::string& soundName) = 0;
    virtual void PauseSound(const std::string& soundName, bool pause) = 0;
    virtual bool IsSoundPlaying(const std::string& soundName) = 0;
    virtual void PlaySfx(const std::string& path, float volume = 1.0f, uint64_t minIntervalMs = 50) = 0;
    virtual void PlaySfxVariant(std::initializer_list<std::string_view> candidates,
                                float volume = 1.0f,
                                uint64_t minIntervalMs = 50) = 0;
    virtual void PlayMusic(const std::string& path, float volume = 1.0f) = 0;
    virtual void StopMusic() = 0;
    virtual void SetMusicVolume(float volume) = 0;
    virtual const std::string& GetCurrentMusicPath() const = 0;
    virtual uint64_t GetCachedAudioMemoryBytes() const { return 0; }
    virtual uint32_t GetLoadedSoundCount() const { return 0; }
};
