#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/Kit/NotificationFeed.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiAnim.hpp"
#include "Application/Game/NextWandering/UI/MapConsole.hpp"
#include "Application/Game/NextWandering/UI/StoryHud.hpp"
#include "Application/Game/NextWandering/Vehicle/WinchSystem.hpp"
#include "Application/Game/NextWandering/World/HaulWorld.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <imgui.h>

namespace NextWandering
{
    // The orbital map (M): the camera is lifted over the work area and the HUD marks it up.
    struct FOrbitalMapHud
    {
        float Overlay = 0.0f; // map markings and console frame
        float Transit = 0.0f; // "uplink" banner while the camera climbs
        float Progress = 0.0f;
        glm::vec2 AreaMin{-800.0f};
        glm::vec2 AreaMax{800.0f};
        // The work area's edge (engine XZ), drawn as the boundary line inside the surveyed area.
        glm::vec2 BoundsMin{-770.0f, -640.0f};
        glm::vec2 BoundsMax{770.0f, 770.0f};
        float GroundY = 0.0f;
        glm::vec3 Focus{0.0f};
        float Yaw = 0.0f; // 0 = looking north (engine -Z), + towards east
        float Altitude = 0.0f;
    };

    struct FHudSnapshot
    {
        std::string ModeName = "shot";
        std::string SaveLabel;
        bool ShowSave = false;
        bool SaveWarning = false;
        bool NorthDispatch = false;
        float RoadX = 0;
        bool Reviewing = false;
        bool Flying = false;
        float FlightProgress = 0.0f;
        float ShotTime = 0.0f;
        float ShotDuration = 54.0f;
        int Beat = 1;
        int BeatCount = 10;
        std::vector<float> BeatTimes;
        // Cinema timeline and key hints: paused, or input in the last few seconds.
        bool CinemaUi = false;
        float StationTitleAlpha = 0.0f;
        bool Paused = false;
        bool Letterbox = true;
        float LetterboxAlpha = 1.0f;
        float LetterboxAspect = 2.39f;
        bool ShowHud = true;
        bool LiveScad = false;
        std::string LiveError;
        // nw.debugHud: mode, beat and shot time for development; never part of the player UI.
        bool DebugHud = false;

        // Foot scouting prompts
        bool NearTransporter = false;
        float NearTransporterDist = 999.0f;
        bool NearBoundary = false;
        std::string TruckCode = "CN171-11"; // the truck being driven, or the one parked for the suit
        bool CanPause = false;
        bool ShowControls = false;          // Esc key reference
        bool ControlsGamepadTab = false;    // manual tab in Controls overlay (false = KB/M, true = Gamepad)
        // Hand cargo on foot: take it off the truck, walk it to a door (empty Key = information only).
        std::optional<glm::vec3> FootTarget;
        std::string FootWhere;
        std::string FootKey;
        std::string FootAction;
        std::string FootNote;
        bool FootReady = false;

        // Unified contextual drive prompt (T / A): garage entry, semi hitch, fleet tow/service, self-upright.
        std::string DriveContextWhere;
        std::string DriveContextAction;
        std::string DriveContextNote;
        bool DriveContextReady = false;

        // Story: the brief card (L) over the ground HUD, and the opening film.
        bool BriefOpen = false;
        bool Prologue = false;
        Ui::FPrologueHud PrologueFilm;
        float Curtain = 0.0f; // black over everything as the film hands over to play

        // SnowRunner 8x8 driving cluster
        bool Driving = false;
        float SpeedKmh = 0.0f;
        float Rpm = 0.0f;
        std::string GearCode = "A";
        bool Awd = false;
        bool DiffLock = false;
        bool Handbrake = false;
        float FuelLiters = 360.0f;
        float FuelCapacity = 360.0f;
        float FuelBurnLPerMin = 0.0f;
        std::string SurfaceName = "压实冻土路";
        std::string CameraViewName = "重卡越野视角";
        int Axles = 4;
        std::array<float, 8> WheelSlips{};
        std::array<float, 8> WheelSinks{};
        std::array<ESurfaceType, 8> WheelSurfaces{};

        // Multi-point winch
        bool WinchAttached = false;
        bool WinchReeling = false;
        std::string WinchHookName = "车头前绞盘";
        std::string WinchTargetLabel;
        float WinchLength = 0.0f;
        std::vector<FWinchAnchorCandidate> WinchCandidates;

        bool RefuelingNow = false;

        // Contracts, bay, site prompt, objective marker and the full map (roaming only).
        FHaulHud Haul;
        FOrbitalMapHud Map;
        FMapConsoleState Console;

        // Camera projection for world-space anchor & objective rings
        bool HasCamera = false;
        glm::mat4 CameraView{1.0f};
        float CameraFovDeg = 54.0f;
    };

    enum class EMenuAction
    {
        None,
        OpenTake,
        StartShift,
        NewGame,
        Settings,
        Quit,
    };

    struct FMapSelectionResult
    {
        EMenuAction Action = EMenuAction::None;
        int SelectedTake = -1;
    };

    // A tool credited on the startup card: its name, and its icon when assets/brand/devtools has one.
    struct FSplashCredit
    {
        const char* Name = "";
        ImTextureID Icon = 0;
        ImVec2 IconSize{0.0f, 0.0f};
    };

    class FWanderingHud
    {
    public:
        // The engine card shown from launch until the title scene is up (NextUI startup overlay):
        // the gkNextEngine lockup, the tools it was developed with, then the black lifts off the menu.
        static void DrawStartupSplash();
        static void SetSplashCredit(int index, ImTextureID icon, ImVec2 size);
        // The title scene is ready; `instant` (validation) skips the hold and the fades.
        static void SplashReady(bool instant);
        static void SkipSplash();
        static bool SplashShowsMenu(); // the card has faded; the menu draws under the lifting black
        static bool SplashFinished();

        FMapSelectionResult DrawMapSelection(const std::vector<FTakeConfig>& takes, bool loadFailed, int resumeIndex,
                                             bool hasSave, bool& confirmNewGame, const std::string& label);
        void ResetMenu()
        {
            menuRow_ = 0;
            menuPage_ = 0;
            menuAge_ = 0.0f;
            activateMenu_ = false;
        }
        void MoveMenu(int delta) { menuRow_ += delta; }
        void ActivateMenu() { activateMenu_ = true; }
        // Esc on the title screen: out of a sub-page; false when already on the main page.
        bool MenuBack()
        {
            if (menuPage_ == 0) return false;
            menuPage_ = 0;
            menuRow_ = 0;
            return true;
        }

        // Draws this frame's HUD; returns what the player asked for through it (map console).
        FHudActions Draw(const FHudSnapshot& snapshot);

        void Notify(Ui::ENoticeKind kind, std::string title, std::string detail = {}, float seconds = 0.0f)
        {
            notices_.Push(kind, std::move(title), std::move(detail), seconds);
        }
        void ClearNotices() { notices_.Clear(); }
        void Radio(std::string who, std::string text, std::string topic = {}, std::string id = {}, float audioSeconds = 0.0f)
        {
            radio_.Push(std::move(who), std::move(text), std::move(topic), std::move(id), audioSeconds);
        }
        void DropRadio(std::string_view topic) { radio_.Drop(topic); }
        void ClearRadio() { radio_.Clear(); }
        const Ui::FStoryRadio& RadioFeed() const { return radio_; }
        const std::string& LatestNotice() const { return notices_.LatestText(); }

    private:
        int menuRow_ = 0;
        int menuPage_ = 0; // 0 main, 1 the long takes
        int confirmRow_ = 0;
        float menuAge_ = 0.0f;
        bool activateMenu_ = false;
        Ui::FUiAnim anim_;
        Ui::FNotificationFeed notices_;
        Ui::FStoryRadio radio_;
        Ui::FMapConsole console_;
    };
}
