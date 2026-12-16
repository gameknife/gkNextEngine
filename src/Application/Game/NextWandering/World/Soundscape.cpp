#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/Soundscape.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace NextWandering
{
    namespace
    {
        constexpr float silent = 0.003f;
        constexpr float cueLife = 6.0f; // seconds a cue or a mood request may wait for music to be allowed

        constexpr std::array<std::string_view, static_cast<size_t>(EAmbienceDrive::Count)> driveNames{
            "outdoor", "exposure", "height", "industry", "ice", "garage"};
        constexpr std::array<std::string_view, static_cast<size_t>(ESoundContext::Count)> contextNames{
            "off", "field", "map", "film", "garage", "review", "menu"};

        bool FieldContext(ESoundContext context)
        {
            return context == ESoundContext::Field || context == ESoundContext::Map;
        }

        float Approach(float value, float target, float perSecond, float dt)
        {
            const float step = perSecond * dt;
            return value < target ? std::min(target, value + step) : std::max(target, value - step);
        }

        std::array<float, 2> Range(const nlohmann::json& j, const char* key, std::array<float, 2> fallback)
        {
            const auto it = j.find(key);
            if (it == j.end()) return fallback;
            if (!it->is_array() || it->size() != 2) throw std::runtime_error(std::string(key) + " must be [min, max]");
            std::array<float, 2> range{(*it)[0].get<float>(), (*it)[1].get<float>()};
            if (range[1] < range[0]) std::swap(range[0], range[1]);
            return range;
        }

        template <size_t N>
        void ReadContexts(const nlohmann::json& j, const std::array<std::string_view, N>& names, std::array<float, N>& out)
        {
            const auto it = j.find("contexts");
            if (it == j.end()) return;
            for (const auto& [name, value] : it->items())
            {
                const auto found = std::find(names.begin(), names.end(), name);
                if (found == names.end()) throw std::runtime_error("unknown context '" + name + "'");
                out[static_cast<size_t>(found - names.begin())] = value.get<float>();
            }
        }

        EAmbienceDrive ReadDrive(const nlohmann::json& j, const std::string& owner)
        {
            const std::string name = j.value("drive", std::string("outdoor"));
            const auto found = std::find(driveNames.begin(), driveNames.end(), name);
            if (found == driveNames.end()) throw std::runtime_error(owner + ": unknown drive '" + name + "'");
            return static_cast<EAmbienceDrive>(found - driveNames.begin());
        }
    }

    const FSoundscapeConfig::FMood* FSoundscapeConfig::FindMood(std::string_view id) const
    {
        const auto it = std::find_if(Moods.begin(), Moods.end(), [id](const FMood& m) { return m.Id == id; });
        return it != Moods.end() ? &*it : nullptr;
    }

    const FSoundscapeConfig::FTrack* FSoundscapeConfig::FindTrack(std::string_view id) const
    {
        const auto it = std::find_if(Tracks.begin(), Tracks.end(), [id](const FTrack& t) { return t.Id == id; });
        return it != Tracks.end() ? &*it : nullptr;
    }

    const FSoundscapeConfig::FSting* FSoundscapeConfig::FindSting(std::string_view id) const
    {
        const auto it = std::find_if(Stings.begin(), Stings.end(), [id](const FSting& s) { return s.Id == id; });
        return it != Stings.end() ? &*it : nullptr;
    }

    bool FSoundscapeConfig::Parse(std::string_view json, FSoundscapeConfig& out, std::string& error)
    {
        FSoundscapeConfig c;
        try
        {
            const auto root = nlohmann::json::parse(json.begin(), json.end());
            c.LocalRoot = root.value("local", c.LocalRoot);
            c.AssetRoot = root.value("assets", c.AssetRoot);

            if (const auto amb = root.find("ambience"); amb != root.end())
            {
                c.CabGain = amb->value("cabGain", c.CabGain);
                c.VoiceDuckAmbience = amb->value("voiceDuck", c.VoiceDuckAmbience);
                ReadContexts(*amb, contextNames, c.ContextAmbience);
                for (const auto& j : amb->value("beds", nlohmann::json::array()))
                {
                    FBed bed;
                    bed.Id = j.at("id").get<std::string>();
                    bed.File = j.at("file").get<std::string>();
                    bed.Gain = j.value("gain", bed.Gain);
                    bed.Drive = ReadDrive(j, "bed " + bed.Id);
                    c.Beds.push_back(std::move(bed));
                }
                for (const auto& j : amb->value("spots", nlohmann::json::array()))
                {
                    FSpot spot;
                    spot.Id = j.at("id").get<std::string>();
                    spot.Files = j.at("files").get<std::vector<std::string>>();
                    spot.Gain = j.value("gain", spot.Gain);
                    spot.Drive = ReadDrive(j, "spot " + spot.Id);
                    const auto every = Range(j, "every", {spot.MinGap, spot.MaxGap});
                    spot.MinGap = std::max(1.0f, every[0]);
                    spot.MaxGap = std::max(spot.MinGap, every[1]);
                    if (spot.Files.empty()) throw std::runtime_error("spot " + spot.Id + " has no files");
                    c.Spots.push_back(std::move(spot));
                }
            }

            if (const auto music = root.find("music"); music != root.end())
            {
                c.MusicGain = music->value("gain", c.MusicGain);
                c.VoiceDuck = music->value("voiceDuck", c.VoiceDuck);
                c.StingDuck = music->value("stingDuck", c.StingDuck);
                c.FadeOut = music->value("fadeOut", c.FadeOut);
                c.FirstGap = Range(*music, "firstGap", c.FirstGap);
                c.Gap = Range(*music, "gap", c.Gap);
                c.ReturnGap = Range(*music, "returnGap", c.ReturnGap);
                c.CalmMood = music->value("calm", c.CalmMood);
                c.GarageMood = music->value("garage", c.GarageMood);
                ReadContexts(*music, contextNames, c.ContextMusic);
                const nlohmann::json tracks = music->value("tracks", nlohmann::json::object());
                for (const auto& [id, j] : tracks.items())
                {
                    FTrack track;
                    track.Id = id;
                    track.File = j.is_string() ? j.get<std::string>() : j.at("file").get<std::string>();
                    track.Start = j.is_object() ? j.value("start", 0.0f) : 0.0f;
                    c.Tracks.push_back(std::move(track));
                }
                const nlohmann::json moods = music->value("moods", nlohmann::json::object());
                for (const auto& [id, j] : moods.items())
                {
                    FMood mood;
                    mood.Id = id;
                    mood.Tracks = j.at("tracks").get<std::vector<std::string>>();
                    mood.Priority = j.value("priority", mood.Priority);
                    mood.FadeIn = j.value("fadeIn", mood.FadeIn);
                    mood.Loop = j.value("loop", mood.Loop);
                    if (mood.Tracks.empty()) throw std::runtime_error("mood " + id + " has no tracks");
                    for (const auto& track : mood.Tracks)
                        if (!c.FindTrack(track)) throw std::runtime_error("mood " + id + ": unknown track '" + track + "'");
                    c.Moods.push_back(std::move(mood));
                }
                const nlohmann::json stings = music->value("stings", nlohmann::json::object());
                for (const auto& [id, j] : stings.items())
                {
                    FSting sting;
                    sting.Id = id;
                    sting.File = j.at("file").get<std::string>();
                    sting.Gain = j.value("gain", sting.Gain);
                    sting.Rank = j.value("rank", sting.Rank);
                    c.Stings.push_back(std::move(sting));
                }
                const nlohmann::json cues = music->value("cues", nlohmann::json::object());
                for (const auto& [name, j] : cues.items())
                {
                    FCue cue;
                    cue.Sting = j.value("sting", std::string());
                    cue.Mood = j.value("mood", std::string());
                    cue.Delay = j.value("delay", 0.0f);
                    cue.IfSilent = j.value("ifSilent", false);
                    if (!cue.Sting.empty() && !c.FindSting(cue.Sting))
                        throw std::runtime_error("cue " + name + ": unknown sting '" + cue.Sting + "'");
                    if (!cue.Mood.empty() && !c.FindMood(cue.Mood))
                        throw std::runtime_error("cue " + name + ": unknown mood '" + cue.Mood + "'");
                    c.Cues.emplace(name, std::move(cue));
                }
                if (!c.Moods.empty() && !c.FindMood(c.CalmMood))
                    throw std::runtime_error("calm mood '" + c.CalmMood + "' is not defined");
            }
        }
        catch (const std::exception& e)
        {
            error = e.what();
            return false;
        }
        out = std::move(c);
        return true;
    }

    std::string FSoundscape::Resolve(const std::string& file, ISoundOut& out, bool originalOnly) const
    {
        if (!originalOnly)
        {
            std::string local = config_.LocalRoot + "/" + file;
            if (out.Exists(local)) return local;
        }
        std::string asset = config_.AssetRoot + "/" + file;
        return out.Exists(asset) ? asset : std::string{};
    }

    float FSoundscape::Random(float lo, float hi)
    {
        return hi > lo ? std::uniform_real_distribution<float>(lo, hi)(rng_) : lo;
    }

    float FSoundscape::Shape(float env)
    {
        // Equal power: a crossfade keeps the loudness steady through the middle.
        return std::sin(std::clamp(env, 0.0f, 1.0f) * std::numbers::pi_v<float> * 0.5f);
    }

    float FSoundscape::DriveValue(EAmbienceDrive drive, const FSoundscapeInput& in)
    {
        const bool garage = in.Context == ESoundContext::Garage;
        if (drive == EAmbienceDrive::Garage) return garage ? 1.0f : 0.0f;
        return garage ? 0.0f : std::clamp(in.Drive[static_cast<size_t>(drive)], 0.0f, 1.0f);
    }

    void FSoundscape::Configure(const FSoundscapeConfig& config, ISoundOut& out, bool originalOnly, uint32_t seed)
    {
        if (configured_) Stop(out);
        config_ = config;
        rng_.seed(seed);
        beds_.clear();
        for (const auto& bed : config_.Beds) beds_.push_back({Resolve(bed.File, out, originalOnly)});
        spots_.clear();
        for (const auto& spot : config_.Spots)
        {
            FSpotState state;
            for (const auto& file : spot.Files)
                if (auto path = Resolve(file, out, originalOnly); !path.empty()) state.Paths.push_back(std::move(path));
            state.Timer = Random(spot.MinGap * 0.3f, spot.MinGap);
            spots_.push_back(std::move(state));
        }
        trackPaths_.clear();
        for (const auto& track : config_.Tracks)
            if (auto path = Resolve(track.File, out, originalOnly); !path.empty()) trackPaths_[track.Id] = std::move(path);
        stingPaths_.clear();
        for (const auto& sting : config_.Stings)
            if (auto path = Resolve(sting.File, out, originalOnly); !path.empty()) stingPaths_[sting.Id] = std::move(path);
        bags_.clear();
        lastTrack_.clear();
        configured_ = true;
    }

    void FSoundscape::Cue(std::string_view name)
    {
        if (!configured_ || !HasCue(name)) return;
        if (cues_.size() >= 8) cues_.erase(cues_.begin());
        cues_.push_back({std::string(name)});
    }

    void FSoundscape::Update(float dt, const FSoundscapeInput& in, ISoundOut& out)
    {
        if (!configured_) return;
        // A long hitch should not skip a fade: count at most half a second.
        dt = std::clamp(dt, 0.0f, 0.5f);
        UpdateAmbience(dt, in, out);
        UpdateMusic(dt, in, out);
    }

    void FSoundscape::UpdateAmbience(float dt, const FSoundscapeInput& in, ISoundOut& out)
    {
        const bool on = in.Ambience && in.Context != ESoundContext::Off;
        voiceAmbience_ = Approach(voiceAmbience_, in.Voice ? config_.VoiceDuckAmbience : 1.0f, in.Voice ? 1.5f : 0.4f, dt);
        const float master = on ? std::max(0.0f, in.AmbienceVolume) *
            config_.ContextAmbience[static_cast<size_t>(in.Context)] * voiceAmbience_ : 0.0f;
        const auto cab = [&](EAmbienceDrive drive)
        {
            return in.InCab && drive != EAmbienceDrive::Garage ? config_.CabGain : 1.0f;
        };

        // Beds glide: a door or a ridge changes the air over a couple of seconds, not at once.
        const float blend = 1.0f - std::exp(-dt * 1.6f);
        for (size_t i = 0; i < beds_.size(); ++i)
        {
            auto& bed = beds_[i];
            const auto& def = config_.Beds[i];
            if (bed.Path.empty()) continue;
            const float target = master * def.Gain * DriveValue(def.Drive, in) * cab(def.Drive);
            bed.Gain += (target - bed.Gain) * blend;
            if (bed.Gain < silent && target < silent)
            {
                if (bed.Live) out.Stop(bed.Path);
                bed.Gain = 0.0f;
                bed.Live = false;
                continue;
            }
            out.Loop(bed.Path, std::min(bed.Gain, 1.0f));
            bed.Live = true;
        }

        for (size_t i = 0; i < spots_.size(); ++i)
        {
            auto& spot = spots_[i];
            const auto& def = config_.Spots[i];
            if (spot.Paths.empty()) continue;
            spot.Timer -= dt;
            if (spot.Timer > 0.0f) continue;
            spot.Timer = Random(def.MinGap, def.MaxGap);
            const float volume = master * def.Gain * DriveValue(def.Drive, in) * cab(def.Drive) * Random(0.7f, 1.0f);
            if (volume < 0.02f) continue;
            const int count = static_cast<int>(spot.Paths.size());
            int pick = static_cast<int>(Random(0.0f, static_cast<float>(count) - 0.001f));
            if (count > 1 && pick == spot.Last) pick = (pick + 1 + static_cast<int>(Random(0.0f, count - 1.001f))) % count;
            spot.Last = pick;
            spot.Playing = spot.Paths[static_cast<size_t>(pick)];
            out.Play(spot.Playing, std::min(volume, 1.0f), 0.0f);
        }
    }

    void FSoundscape::FadeCurrent(float seconds)
    {
        if (current_.Empty()) return;
        current_.Rate = 1.0f / std::max(0.1f, seconds);
        fading_.push_back(std::move(current_));
        current_ = {};
    }

    void FSoundscape::Request(const std::string& mood, float delay)
    {
        const auto* def = config_.FindMood(mood);
        if (!def) return;
        if (!current_.Empty() && current_.Priority > def->Priority) return;
        if (!pending_.Mood.empty() && pending_.Priority > def->Priority) return;
        pending_ = {mood, def->Priority, std::max(0.0f, delay), 0.0f};
    }

    bool FSoundscape::StartMood(const std::string& mood, ISoundOut& out)
    {
        const auto* def = config_.FindMood(mood);
        if (!def) return false;
        auto& bag = bags_[mood];
        if (bag.empty())
        {
            for (int i = 0; i < static_cast<int>(def->Tracks.size()); ++i)
                if (trackPaths_.contains(def->Tracks[static_cast<size_t>(i)])) bag.push_back(i);
            std::shuffle(bag.begin(), bag.end(), rng_);
            // A fresh round never opens with the track that closed the last one.
            const auto last = lastTrack_.find(mood);
            if (bag.size() > 1 && last != lastTrack_.end() && def->Tracks[static_cast<size_t>(bag.back())] == last->second)
                std::swap(bag.front(), bag.back());
        }
        if (bag.empty()) return false;
        const std::string& trackId = def->Tracks[static_cast<size_t>(bag.back())];
        bag.pop_back();
        const std::string& path = trackPaths_[trackId];
        const auto* track = config_.FindTrack(trackId);
        lastTrack_[mood] = trackId;

        if (!current_.Empty() && current_.Path == path)
        {
            current_.Mood = mood; // already playing it: the new mood just takes it over
            current_.Priority = def->Priority;
            current_.Loop = def->Loop;
            return true;
        }
        FadeCurrent(std::min(config_.FadeOut, 3.0f));
        // One file is one voice: a track coming back while it still fades out restarts instead.
        std::erase_if(fading_, [&](const FSlot& slot) { return slot.Path == path; });
        current_.Track = trackId;
        current_.Mood = mood;
        current_.Path = path;
        current_.Priority = def->Priority;
        current_.Loop = def->Loop;
        current_.Start = track ? track->Start : 0.0f;
        current_.Elapsed = 0.0f;
        current_.Env = def->FadeIn <= 0.0f ? 1.0f : 0.0f;
        current_.Rate = 1.0f / std::max(0.1f, def->FadeIn);
        out.Play(path, 0.0f, current_.Start);
        return true;
    }

    void FSoundscape::PlaySting(const FSoundscapeConfig::FSting& def, const FSoundscapeInput& in, ISoundOut& out)
    {
        const auto it = stingPaths_.find(def.Id);
        if (it == stingPaths_.end()) return;
        if (sting_.Remaining > 0.0f && sting_.Age < 2.0f && sting_.Rank >= def.Rank) return;
        if (sting_.Remaining > 0.0f) out.Stop(sting_.Path);
        const float volume = def.Gain * std::max(0.0f, in.MusicVolume) * (in.Voice ? 0.7f : 1.0f) *
            config_.ContextMusic[static_cast<size_t>(in.Context)];
        out.Play(it->second, std::clamp(volume, 0.0f, 1.0f), 0.0f);
        sting_ = {it->second, std::max(0.5f, out.Length(it->second)), 0.0f, def.Rank};
    }

    bool FSoundscape::RunCue(const FSoundscapeConfig::FCue& cue, const FSoundscapeInput& in, ISoundOut& out)
    {
        if (cue.IfSilent && (!current_.Empty() || !pending_.Mood.empty() || sting_.Remaining > 0.0f)) return true;
        if (!cue.Sting.empty())
            if (const auto* sting = config_.FindSting(cue.Sting)) PlaySting(*sting, in, out);
        if (!cue.Mood.empty()) Request(cue.Mood, cue.Delay);
        return true;
    }

    void FSoundscape::UpdateMusic(float dt, const FSoundscapeInput& in, ISoundOut& out)
    {
        const ESoundContext context = in.Context;
        const bool allowed = in.Music && context != ESoundContext::Off;

        if (context != context_)
        {
            const ESoundContext was = context_;
            context_ = context;
            if (was == ESoundContext::Garage && current_.Mood == config_.GarageMood)
            {
                FadeCurrent(1.5f);
                calmAt_ = std::max(calmAt_, fieldClock_ + Random(config_.ReturnGap));
            }
            if (context == ESoundContext::Garage && allowed && config_.FindMood(config_.GarageMood))
            {
                pending_ = {};
                StartMood(config_.GarageMood, out);
            }
            // Arriving on the field from a load or the opening film: let the place breathe first.
            if (FieldContext(context) && (was == ESoundContext::Off || was == ESoundContext::Film) && current_.Empty())
                calmAt_ = std::max(calmAt_, fieldClock_ + Random(config_.FirstGap));
        }

        if (!allowed)
        {
            FadeCurrent(context == ESoundContext::Off ? 1.5f : 2.0f);
            if (!in.Music)
            {
                pending_ = {};
                cues_.clear();
                if (sting_.Remaining > 0.0f) out.Stop(sting_.Path);
                sting_ = {};
            }
        }

        for (auto it = cues_.begin(); it != cues_.end();)
        {
            it->Age += dt;
            const auto cue = config_.Cues.find(it->Name);
            if (allowed && context != ESoundContext::Garage && cue != config_.Cues.end())
            {
                RunCue(cue->second, in, out);
                it = cues_.erase(it);
            }
            else if (it->Age > cueLife) it = cues_.erase(it);
            else ++it;
        }

        if (!pending_.Mood.empty())
        {
            pending_.Age += dt;
            if (allowed && context != ESoundContext::Garage && pending_.Age >= pending_.Delay)
            {
                const std::string mood = pending_.Mood;
                pending_ = {};
                StartMood(mood, out);
            }
            else if (pending_.Age > pending_.Delay + cueLife) pending_ = {};
        }

        if (!current_.Empty())
        {
            current_.Elapsed += dt;
            if (current_.Elapsed > 0.75f && !out.Playing(current_.Path))
            {
                if (current_.Loop && allowed && context == ESoundContext::Garage)
                {
                    out.Play(current_.Path, 0.0f, current_.Start);
                    current_.Elapsed = 0.0f;
                }
                else
                {
                    out.Stop(current_.Path);
                    current_ = {};
                    calmAt_ = std::max(calmAt_, fieldClock_ + Random(config_.Gap));
                }
            }
        }

        // A stuck or overturned truck gets the wind, not a calm tune; music waits until it is over.
        if (in.Trouble && FieldContext(context))
        {
            if (current_.Mood == config_.CalmMood) FadeCurrent(3.0f);
            calmAt_ = std::max(calmAt_, fieldClock_ + 20.0f);
        }
        if (FieldContext(context)) fieldClock_ += dt;
        if (allowed && FieldContext(context) && current_.Empty() && pending_.Mood.empty() && fieldClock_ >= calmAt_ &&
            config_.FindMood(config_.CalmMood))
        {
            if (!StartMood(config_.CalmMood, out)) calmAt_ = fieldClock_ + Random(config_.Gap);
        }

        if (sting_.Remaining > 0.0f)
        {
            sting_.Remaining -= dt;
            sting_.Age += dt;
        }

        const float duckTarget = std::min(in.Voice ? config_.VoiceDuck : 1.0f, sting_.Remaining > 0.0f ? config_.StingDuck : 1.0f);
        duck_ = Approach(duck_, duckTarget, duckTarget < duck_ ? 2.5f : 0.45f, dt);
        level_ = Approach(level_, config_.ContextMusic[static_cast<size_t>(context)], 1.2f, dt);
        const float level = config_.MusicGain * std::max(0.0f, in.MusicVolume) * level_ * duck_;

        if (!current_.Empty())
        {
            current_.Env = std::min(1.0f, current_.Env + dt * current_.Rate);
            out.Volume(current_.Path, std::clamp(level * Shape(current_.Env), 0.0f, 1.0f));
        }
        for (auto it = fading_.begin(); it != fading_.end();)
        {
            it->Env -= dt * it->Rate;
            if (it->Env <= 0.0f)
            {
                out.Stop(it->Path);
                it = fading_.erase(it);
                continue;
            }
            out.Volume(it->Path, std::clamp(level * Shape(it->Env), 0.0f, 1.0f));
            ++it;
        }
    }

    void FSoundscape::Stop(ISoundOut& out)
    {
        for (auto& bed : beds_)
        {
            if (bed.Live) out.Stop(bed.Path);
            bed.Gain = 0.0f;
            bed.Live = false;
        }
        for (auto& spot : spots_)
        {
            if (!spot.Playing.empty()) out.Stop(spot.Playing);
            spot.Playing.clear();
        }
        if (!current_.Empty()) out.Stop(current_.Path);
        for (const auto& slot : fading_) out.Stop(slot.Path);
        if (sting_.Remaining > 0.0f) out.Stop(sting_.Path);
        current_ = {};
        fading_.clear();
        pending_ = {};
        cues_.clear();
        sting_ = {};
        context_ = ESoundContext::Off;
        duck_ = 1.0f;
        voiceAmbience_ = 1.0f;
    }

    int FSoundscape::AudibleBeds() const
    {
        return static_cast<int>(std::count_if(beds_.begin(), beds_.end(), [](const FBedState& b) { return b.Gain > 0.01f; }));
    }

    float FSoundscape::AmbienceLevel() const
    {
        float sum = 0.0f;
        for (const auto& bed : beds_) sum += bed.Gain;
        return sum;
    }

    int FSoundscape::AvailableTracks() const
    {
        return static_cast<int>(trackPaths_.size());
    }

    int FSoundscape::AvailableBeds() const
    {
        return static_cast<int>(std::count_if(beds_.begin(), beds_.end(), [](const FBedState& b) { return !b.Path.empty(); }));
    }
}
