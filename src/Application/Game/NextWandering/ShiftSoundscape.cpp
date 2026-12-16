#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Subsystems/NextAudio.hpp"
#include "Engine/Utilities/FileHelper.hpp"

#include <algorithm>
#include <random>

// Polar ambience and music (docs/projects/nextwandering/nextwandering-soundscape.md). The mixing and
// the music director live in World/Soundscape.cpp; this file only measures the player's surroundings
// and forwards story beats as cues.

namespace
{
    class FEngineSoundOut final : public NextWandering::ISoundOut
    {
    public:
        explicit FEngineSoundOut(NextAudio& audio) : audio_(audio) {}

        bool Exists(const std::string& path) override { return Utilities::FileHelper::IsAssetAvailable(path); }
        float Length(const std::string& path) override { return audio_.GetSoundLength(path); }
        bool Playing(const std::string& path) override { return audio_.IsSoundPlaying(path); }
        void Loop(const std::string& path, float volume) override { audio_.UpdateLoop(path, volume, 1.0f); }
        void Play(const std::string& path, float volume, float offset) override
        {
            if (offset > 0.0f) audio_.SyncSound(path, offset, volume);
            else audio_.PlaySound(path, false, volume);
        }
        void Volume(const std::string& path, float volume) override { audio_.SetSoundVolume(path, volume); }
        void Stop(const std::string& path) override { audio_.PauseSound(path, true); }

    private:
        NextAudio& audio_;
    };

    bool IsIce(NextWandering::ESurfaceType surface)
    {
        return surface == NextWandering::ESurfaceType::BlackIce || surface == NextWandering::ESurfaceType::BareIce;
    }
}

NextWandering::ESoundContext NextWanderingGameInstance::SoundContext() const
{
    using Context = NextWandering::ESoundContext;
    if (!sceneReady_ || loadingTake_) return Context::Off;
    if (break_ == EBreak::Workshop) return Context::Garage;
    // The long takes, the home page and the free camera keep their own sound (or none).
    if (mode_ != EMode::Drive && mode_ != EMode::Foot) return Context::Off;
    if (break_ != EBreak::None) return Context::Menu;
    if (review_.Open()) return Context::Review;
    if (prologue_.Active) return Context::Film;
    if (orbitalMap_.IsOpen() || northDispatch_) return Context::Map;
    return Context::Field;
}

void NextWanderingGameInstance::UpdateSoundscape(float dt)
{
    auto* audio = GetEngine().GetAudio();
    if (!audio) return;
    FEngineSoundOut out(*audio);
    if (!soundscapeLoaded_)
    {
        soundscapeLoaded_ = true;
        constexpr const char* path = "assets/configs/nextwandering/soundscape.json";
        std::vector<uint8_t> bytes;
        NextWandering::FSoundscapeConfig config;
        std::string error;
        if (!Utilities::Package::FPackageFileSystem::GetInstance().LoadFile(path, bytes))
        {
            SPDLOG_WARN("[NextWandering] no soundscape config '{}'", path);
            return;
        }
        if (!NextWandering::FSoundscapeConfig::Parse({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, config, error))
        {
            SPDLOG_ERROR("[NextWandering] soundscape config '{}': {}", path, error);
            return;
        }
        // The north sample ships original sound only, like its drive loops: no local trial files.
        soundscape_.Configure(config, out, NextWandering::northSample, std::random_device{}());
        SPDLOG_INFO("[NextWandering] soundscape: {}/{} ambience beds, {}/{} music tracks",
                    soundscape_.AvailableBeds(), config.Beds.size(), soundscape_.AvailableTracks(), config.Tracks.size());
    }
    if (!soundscape_.Configured()) return;

    using Drive = NextWandering::EAmbienceDrive;
    NextWandering::FSoundscapeInput in;
    in.Context = SoundContext();
    in.Music = musicEnabled_;
    in.Ambience = ambienceEnabled_;
    in.MusicVolume = musicVolume_;
    in.AmbienceVolume = ambienceVolume_;
    in.Voice = !voPlayingPath_.empty() && !voPaused_ && audio->IsSoundPlaying(voPlayingPath_);

    const bool outside = in.Context != NextWandering::ESoundContext::Off && in.Context != NextWandering::ESoundContext::Garage;
    if (outside)
    {
        const glm::vec3 ground = PlayerGround();
        const auto& sites = haul_.Sites();
        if (!siteSpanKnown_ && !sites.empty())
        {
            siteSpanKnown_ = true;
            siteLow_ = siteHigh_ = sites.front().Position.y;
            for (const auto& site : sites)
            {
                siteLow_ = std::min(siteLow_, site.Position.y);
                siteHigh_ = std::max(siteHigh_, site.Position.y);
            }
            SPDLOG_INFO("[NextWandering] soundscape: stations from {:.0f} m to {:.0f} m", siteLow_, siteHigh_);
        }
        // High ground (the upper part of the stations' height range) takes the full wind.
        const float span = siteHigh_ - siteLow_;
        const float height = span > 20.0f ? glm::smoothstep(siteLow_ + span * 0.4f, siteHigh_ + 10.0f, ground.y) : 0.0f;
        float industry = 0.0f;
        for (const auto& site : sites)
        {
            if (site.Kind == "door") continue;
            const float d = glm::distance(glm::vec2(site.Position.x, site.Position.z), glm::vec2(ground.x, ground.z));
            industry = std::max(industry, 1.0f - glm::smoothstep(site.Radius + 20.0f, site.Radius + 160.0f, d));
        }
        float ice = 0.0f;
        if (mode_ == EMode::Drive && vehicle_.IsActive())
        {
            int contacts = 0;
            int icy = 0;
            for (size_t i = 0; i < vehicle_.WheelContacts().size(); ++i)
            {
                if (!vehicle_.WheelContacts()[i]) continue;
                ++contacts;
                icy += IsIce(vehicle_.WheelSurfaces()[i]);
            }
            ice = contacts > 0 ? static_cast<float>(icy) / static_cast<float>(contacts) : 0.0f;
        }
        else if (mode_ == EMode::Foot)
        {
            ice = IsIce(suitPlayer_.Surface()) ? 1.0f : 0.0f;
        }
        in.Drive[static_cast<size_t>(Drive::Outdoor)] = 1.0f;
        in.Drive[static_cast<size_t>(Drive::Exposure)] = 0.35f + 0.65f * height;
        in.Drive[static_cast<size_t>(Drive::Height)] = height;
        in.Drive[static_cast<size_t>(Drive::Industry)] = industry;
        in.Drive[static_cast<size_t>(Drive::Ice)] = ice;
        in.InCab = mode_ == EMode::Drive && vehicle_.IsActive() &&
                   vehicleCamera_.ViewMode() == NextWandering::FVehicleCamera::EViewMode::InCab &&
                   in.Context == NextWandering::ESoundContext::Field;
    }

    // Stuck or overturned: calm music gives way to the wind. Getting free after a real struggle
    // (and staying free a few seconds) earns a short sting.
    const int truck = HaulTruck();
    in.Trouble = outside && truck >= 0 && NeedsSupport(truck);
    if (in.Trouble)
    {
        troubleSeconds_ += dt;
        clearSeconds_ = 0.0f;
    }
    else if (troubleSeconds_ > 0.0f)
    {
        clearSeconds_ += dt;
        if (clearSeconds_ >= 4.0f)
        {
            if (troubleSeconds_ >= 6.0f && in.Context == NextWandering::ESoundContext::Field) soundscape_.Cue("relief");
            troubleSeconds_ = 0.0f;
            clearSeconds_ = 0.0f;
        }
    }

    soundscape_.Update(dt, in, out);
}

void NextWanderingGameInstance::StopSoundscape()
{
    if (auto* audio = GetEngine().GetAudio(); audio && soundscape_.Configured())
    {
        FEngineSoundOut out(*audio);
        soundscape_.Stop(out);
    }
    siteSpanKnown_ = false;
    troubleSeconds_ = 0.0f;
    clearSeconds_ = 0.0f;
}
