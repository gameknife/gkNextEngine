#pragma once

#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace NextWandering
{
    // What the player is looking at, as far as the soundscape cares.
    enum class ESoundContext : uint8_t
    {
        Off,    // film take, home page, loading: everything fades out
        Field,  // driving or walking
        Map,    // the orbital map or the dispatch console over the field
        Film,   // the story's opening film
        Garage, // the indoor workshop
        Review, // the shift review flight and report
        Menu,   // the pause menu over the field
        Count,
    };

    // Per-frame ambience inputs (0..1) the game measures around the player. Garage is not one of
    // them: the context decides it.
    enum class EAmbienceDrive : uint8_t
    {
        Outdoor,  // always 1 outside
        Exposure, // how open and high the ground is: the strong wind
        Height,   // the top of the map: the howl
        Industry, // nearness to a station
        Ice,      // ice under the truck or the boots
        Garage,
        Count,
    };

    struct FSoundscapeInput
    {
        ESoundContext Context = ESoundContext::Off;
        std::array<float, static_cast<size_t>(EAmbienceDrive::Count)> Drive{};
        bool InCab = false;   // the cab muffles the outside
        bool Voice = false;   // a radio line is playing: music and ambience step back
        bool Trouble = false; // stuck or overturned: calm music steps aside
        bool Music = true;
        bool Ambience = true;
        float MusicVolume = 1.0f;
        float AmbienceVolume = 1.0f;
    };

    // assets/configs/nextwandering/soundscape.json; file names are relative to LocalRoot (the
    // local trial copy, preferred) or AssetRoot (committed originals).
    struct FSoundscapeConfig
    {
        struct FBed
        {
            std::string Id;
            std::string File;
            float Gain = 0.4f;
            EAmbienceDrive Drive = EAmbienceDrive::Outdoor;
        };
        struct FSpot
        {
            std::string Id;
            std::vector<std::string> Files;
            float Gain = 0.4f;
            EAmbienceDrive Drive = EAmbienceDrive::Outdoor;
            float MinGap = 10.0f;
            float MaxGap = 25.0f;
        };
        struct FTrack
        {
            std::string Id;
            std::string File;
            float Start = 0.0f; // seconds into the file
        };
        struct FMood
        {
            std::string Id;
            std::vector<std::string> Tracks;
            int Priority = 1;
            float FadeIn = 3.0f;
            bool Loop = false; // restart when it ends while its context lasts (the garage)
        };
        struct FSting
        {
            std::string Id;
            std::string File;
            float Gain = 0.75f;
            int Rank = 0; // a sting does not cut off a higher-ranked one that just started
        };
        struct FCue
        {
            std::string Sting;
            std::string Mood;
            float Delay = 0.0f;
            bool IfSilent = false; // only when no music is playing or waiting
        };

        std::string LocalRoot = "local/nextwandering/soundscape";
        std::string AssetRoot = "assets/sounds/nextwandering/soundscape";

        std::vector<FBed> Beds;
        std::vector<FSpot> Spots;
        float CabGain = 0.55f;
        float VoiceDuckAmbience = 0.7f;
        std::array<float, static_cast<size_t>(ESoundContext::Count)> ContextAmbience{0.0f, 1.0f, 0.6f, 0.85f, 1.0f, 0.6f, 0.45f};

        std::vector<FTrack> Tracks;
        std::vector<FMood> Moods;
        std::vector<FSting> Stings;
        std::unordered_map<std::string, FCue> Cues;
        std::string CalmMood = "calm";
        std::string GarageMood = "garage";
        float MusicGain = 0.5f;
        float VoiceDuck = 0.42f;
        float StingDuck = 0.3f;
        float FadeOut = 4.0f;
        // Off keeps 1: leaving the field fades the track out through its envelope instead.
        std::array<float, static_cast<size_t>(ESoundContext::Count)> ContextMusic{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.9f, 0.6f};
        std::array<float, 2> FirstGap{25.0f, 45.0f}; // field seconds before the first calm track
        std::array<float, 2> Gap{80.0f, 170.0f};     // silence after a track ends
        std::array<float, 2> ReturnGap{20.0f, 40.0f}; // after leaving the garage

        const FMood* FindMood(std::string_view id) const;
        const FTrack* FindTrack(std::string_view id) const;
        const FSting* FindSting(std::string_view id) const;
        // Rejects unknown drives, moods that name missing tracks and cues that name missing moods
        // or stings, so a typo fails at load instead of going quiet.
        static bool Parse(std::string_view json, FSoundscapeConfig& out, std::string& error);
    };

    // The audio calls the soundscape makes: NextAudio in the game, a recorder in the tests.
    class ISoundOut
    {
    public:
        virtual ~ISoundOut() = default;
        virtual bool Exists(const std::string& path) = 0;
        virtual float Length(const std::string& path) = 0;
        virtual bool Playing(const std::string& path) = 0;
        virtual void Loop(const std::string& path, float volume) = 0;               // start or adjust a loop
        virtual void Play(const std::string& path, float volume, float offset) = 0; // one pass from offset
        virtual void Volume(const std::string& path, float volume) = 0;
        virtual void Stop(const std::string& path) = 0;
    };

    // Polar ambience beds and spot sounds mixed from what is around the player, plus a music
    // director: sparse calm tracks while driving, story cues on emotional beats, stings on
    // finished jobs, ducking under the radio.
    class FSoundscape
    {
    public:
        // Resolves every file once: the local trial copy unless originalOnly, else the asset.
        void Configure(const FSoundscapeConfig& config, ISoundOut& out, bool originalOnly, uint32_t seed);
        bool Configured() const { return configured_; }
        // A named event from contracts and the story; unknown names are ignored. Cues wait up to a
        // few seconds for the context to allow music (a cue sent while the scene loads still plays).
        void Cue(std::string_view name);
        bool HasCue(std::string_view name) const { return config_.Cues.contains(std::string(name)); }
        void Update(float dt, const FSoundscapeInput& in, ISoundOut& out);
        // Silences everything at once (scene unload); the configuration stays.
        void Stop(ISoundOut& out);

        const std::string& Mood() const { return current_.Mood; }
        const std::string& Track() const { return current_.Track; }
        bool StingPlaying() const { return sting_.Remaining > 0.0f; }
        int AudibleBeds() const;
        float AmbienceLevel() const;
        int AvailableTracks() const;
        int AvailableBeds() const;

    private:
        struct FBedState
        {
            std::string Path;
            float Gain = 0.0f;
            bool Live = false;
        };
        struct FSpotState
        {
            std::vector<std::string> Paths;
            float Timer = 0.0f;
            int Last = -1;
            std::string Playing;
        };
        struct FSlot
        {
            std::string Track;
            std::string Mood;
            std::string Path;
            int Priority = 0;
            bool Loop = false;
            float Start = 0.0f;
            float Elapsed = 0.0f;
            float Env = 0.0f;  // fade envelope 0..1
            float Rate = 0.5f; // envelope change per second
            bool Empty() const { return Path.empty(); }
        };
        struct FPending
        {
            std::string Mood;
            int Priority = 0;
            float Delay = 0.0f;
            float Age = 0.0f;
        };
        struct FQueuedCue
        {
            std::string Name;
            float Age = 0.0f;
        };
        struct FSting
        {
            std::string Path;
            float Remaining = 0.0f;
            float Age = 0.0f;
            int Rank = 0;
        };

        std::string Resolve(const std::string& file, ISoundOut& out, bool originalOnly) const;
        float Random(float lo, float hi);
        float Random(const std::array<float, 2>& range) { return Random(range[0], range[1]); }
        void UpdateAmbience(float dt, const FSoundscapeInput& in, ISoundOut& out);
        void UpdateMusic(float dt, const FSoundscapeInput& in, ISoundOut& out);
        bool RunCue(const FSoundscapeConfig::FCue& cue, const FSoundscapeInput& in, ISoundOut& out);
        void Request(const std::string& mood, float delay);
        bool StartMood(const std::string& mood, ISoundOut& out);
        void FadeCurrent(float seconds);
        void PlaySting(const FSoundscapeConfig::FSting& sting, const FSoundscapeInput& in, ISoundOut& out);
        static float Shape(float env);
        static float DriveValue(EAmbienceDrive drive, const FSoundscapeInput& in);

        FSoundscapeConfig config_;
        bool configured_ = false;
        std::mt19937 rng_{1u};
        std::vector<FBedState> beds_;
        std::vector<FSpotState> spots_;
        std::unordered_map<std::string, std::string> trackPaths_;
        std::unordered_map<std::string, std::string> stingPaths_;
        std::unordered_map<std::string, std::vector<int>> bags_; // shuffle bag per mood
        std::unordered_map<std::string, std::string> lastTrack_;
        float voiceAmbience_ = 1.0f;

        FSlot current_;
        std::vector<FSlot> fading_;
        FPending pending_;
        std::vector<FQueuedCue> cues_;
        FSting sting_;
        ESoundContext context_ = ESoundContext::Off;
        float fieldClock_ = 0.0f;
        float calmAt_ = 0.0f;
        float duck_ = 1.0f;
        float level_ = 1.0f;
    };
}
