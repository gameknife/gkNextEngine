#pragma once

#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/GameInstance.hpp"

#include "Application/Game/NextWandering/DualSense.hpp"
#include "Application/Game/NextWandering/Level/LevelIndex.hpp"
#include "Application/Game/NextWandering/Level/LiveScadWatcher.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
#include "Application/Game/NextWandering/Player/SuitPlayer.hpp"
#include "Application/Game/NextWandering/Shot/CameraHandoff.hpp"
#include "Application/Game/NextWandering/Shot/CameraRail.hpp"
#include "Application/Game/NextWandering/Shot/FreeCam.hpp"
#include "Application/Game/NextWandering/Shot/OrbitalMap.hpp"
#include "Application/Game/NextWandering/Shot/ShotClock.hpp"
#include "Application/Game/NextWandering/Shot/ShiftReview.hpp"
#include "Application/Game/NextWandering/UI/DevPerfPanel.hpp"
#include "Application/Game/NextWandering/UI/QualityPanel.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"
#include "Application/Game/NextWandering/Vehicle/DriveMix.hpp"
#include "Application/Game/NextWandering/Vehicle/TransporterVehicle.hpp"
#include "Application/Game/NextWandering/Vehicle/VehicleCamera.hpp"
#include "Application/Game/NextWandering/Vehicle/ConvoyFollow.hpp"
#include "Application/Game/NextWandering/Vehicle/WinchSystem.hpp"
#include "Application/Game/NextWandering/World/Atmosphere.hpp"
#include "Application/Game/NextWandering/World/ConvoySystem.hpp"
#include "Application/Game/NextWandering/World/EnginePlume.hpp"
#include "Application/Game/NextWandering/World/HaulWorld.hpp"
#include "Application/Game/NextWandering/World/ShiftStore.hpp"
#include "Application/Game/NextWandering/World/RuntimeLights.hpp"
#include "Application/Game/NextWandering/World/SceneMotion.hpp"
#include "Application/Game/NextWandering/World/Snowfall.hpp"
#include "Application/Game/NextWandering/World/Soundscape.hpp"
#include "Application/Game/NextWandering/World/VehicleAo.hpp"
#include "Application/Game/NextWandering/World/WheelTracks.hpp"

#include <optional>
#include <set>
#include <string>

class NextWanderingGameInstance final : public NextGameInstanceBase
{
public:
    NextWanderingGameInstance(Vulkan::WindowConfig& config, Runtime::Config::Options& options, NextEngine* engine);
    ~NextWanderingGameInstance() override = default;

    void ConfigureCVars(NextCVar::FCVarSystem& cvars) override;
    void RegisterAgentQueries(Runtime::Agent::FAgentQueryRegistry& reg) override;
    void OnInitUI() override;
    void OnInit() override;
    void OnTick(double deltaSeconds) override;
    void OnDestroy() override;
    uint32_t GetFrameRateLimit() const override;
    const NextWandering::FShotPlasma& ShotPlasma() const { return shotPlasma_; }
    const NextWandering::FSnowfall& Snowfall() const { return snowfall_; }
    const NextWandering::FVehicleAoState& VehicleAo() const { return vehicleAo_; }

    void BeforeSceneRebuild(std::vector<std::shared_ptr<Assets::Node>>& nodes, std::vector<Assets::Model>& models,
                            std::vector<Assets::FMaterial>& materials, std::vector<Assets::LightObject>& lights,
                            std::vector<Assets::AnimationTrack>& tracks) override;
    void OnSceneLoaded() override;
    void OnSceneUnloaded() override;

    bool OverrideRenderCamera(Assets::Camera& outRenderCamera) const override;
    Runtime::FUiFrameResult RenderUiFrame(const Runtime::FUiFrameContext& context) override;

    bool OnKey(SDL_Event& event) override;
    bool OnMouseButton(SDL_Event& event) override;
    bool OnCursorPosition(double xpos, double ypos) override;
    bool OnScroll(double xoffset, double yoffset) override;

private:
    enum class EMode : uint8_t
    {
        Shot,
        FreeCam,
        Foot,
        Drive,
    };

    const char* ModeName() const;
    void PushToast(std::string message, float seconds = 2.6f);
    std::string TruckCode(int index) const;
    int RelayTruck(std::string* station = nullptr) const;
    // Playable truck (not a film-only one): boardable, on the fleet page and the HUD.
    bool IsFleetTruck(int index) const;
    bool CinemaUiVisible() const;
    enum class EBreak { None, Menu, Workshop, Controls, Settings, Graphics, Areas, Rescue, Quit, SaveError, Discard, LoadError };
    void SetBreak(EBreak page);
    void BreakKey(SDL_Keycode key);
    void DrawBreak();
    bool CanPause() const;
    bool Checkpoint();
    EBreak break_ = EBreak::None;
    int breakRow_ = -1;                  // the highlighted row of the break page (-1: its default)
    std::vector<SDL_Keycode> breakRows_; // the keys behind the rows drawn last frame
    bool breakOwnsPhysics_ = false;
    std::string testPad_;
    bool testFocusLost_ = false;
    struct FDriveProbe
    {
        glm::vec3 Start{};
        float Time = 0, Fuel = 0, StartSpeed = 0;
        int Input = 0;
        int NextMark = 20;
    } driveProbe_;
    bool testSaveError_ = false;
    std::string testTrack_;
    std::string testComplete_;
    bool rescueFromMenu_ = false;
    glm::vec3 breakPosition_{};
    float breakFuel_ = 0;
    uint64_t breakSteps_ = 0;
    void ClearInputState();
    bool WantsDriveMouseLook() const;
    void UpdateDriveMouseMode();
    bool HandleKey(SDL_Event& event);

    void EnterFootRoam();
    void TryBoardNearestTransporter();
    std::optional<float> CameraObstacle(glm::vec3 origin, glm::vec3 direction, float range, int ignoredTruck);
    void BeginCabAccess(int truck, bool boarding);
    NextWandering::FCameraSample TickCabAccess(float dt);
    struct FCabAccess
    {
        int truck = -1;
        bool boarding = false;
        float elapsed = 0;
        float side = -1;
        float startYaw = 0;
        glm::vec3 start{0};
        glm::vec3 corner{0};
        float firstLeg = 0;
        float distance = 0;
        glm::vec3 viewOffset{0};
        float ladderX = 0;
        float ladderZ = 0;
        float launchHeight = 0;
        float landingY = 0;
        float flightSeconds = 0;
        const Assets::FRigClip* climb = nullptr;
        const Assets::FRigClip* approach = nullptr;
    };
    FCabAccess access_;
    float cabSide_ = -1.0f;
    void ReturnToShotLossless();
    bool IsShotPlaying() const;
    void UpdateShotStageVisuals(float shotTime, float dt);
    // Second take (NextWanderingTakes.cpp): layers, light and plasma for the antarctic long take.
    void UpdateAntarcticStageVisuals(float shotTime, bool inShot, bool useLocalClouds);
    bool IsAntarcticTake() const { return config_.TakeId() == "antarctic"; }
    float EarthSwapTime() const;
    void LoadTake(int index, const std::string& sceneOverride = {}, bool startShift = false);
    // Contracts and map area of the selected take, for the next scene load.
    void LoadTakeHaul();
    void OpenStore();
    void StartNewGame();
    void StartWork();
    void SelectFleet();
    void ServiceFleet();
    bool expedition_ = false;
    bool classicFleet_ = false;
    bool RestoreWork(const nlohmann::json& data);
    bool SaveWork(bool force);
    void UpdateStation();
    std::string SaveLabel() const;
    void RecoverSuitToGarage();
    void ResolveShotMusic();
    void UpdateSnowfall(float shotTime, float dt, bool resetMotion);
    void UpdateVehicleAo();
    void UpdateShotMusic(bool playing);
    void PlayMechanism(std::string_view cue, float gain);
    void BeginHoist(float seconds);
    void UpdateDriveAudio(float dt, bool driving);
    // Polar ambience and the music director (ShiftSoundscape.cpp); runs every frame, paused or not.
    void UpdateSoundscape(float dt);
    void StopSoundscape(); // silence now (scene unload); the next scene fades its own in
    NextWandering::ESoundContext SoundContext() const;
    void LoadVoiceManifest();
    float VoiceDuration(const std::string& id) const;
    std::string VoiceFile(const std::string& id) const;
    void UpdateRadioAudio(bool active);
    void StopRadioAudio();
    void OpenReview();
    void CloseReview();
    void TickReview(float dt);

    // Haul play: the truck the player drove last stays physical (handbrake on) while they walk;
    // switching trucks parks the old one where it stands.
    int ActiveTruck() const { return vehicle_.IsActive() ? vehicle_.TransporterIndex() : -1; }
    int NearbyAccess(bool rear, float& distance) const;
    int FindNearestTruck(const glm::vec3& worldPos, float maxDistance, float& outDistance) const;
    bool BoardTruck(int index);
    void ParkActiveTruck();
    void ReleaseWinch();
    void DrawWinchPicker(const NextWandering::FHudSnapshot& snap);
    void ConnectWinch(const NextWandering::FWinchAnchorCandidate& anchor, int truck, int hook);
    void TickTow(float dt, const NextWandering::FDriveInput& input);
    bool CanDriveTogether() const;
    void UpdateStation(const NextWandering::FTransporterVehicle& truck);
    NextWandering::FTransporterVehicle towVehicle_;
    NextWandering::FConvoyFollow follow_;
    int towHook_ = 0;
    bool driveTogether_ = false;
    bool winchPicker_ = false;
    bool hookPicked_ = false;
    bool draggingHook_ = false;
    struct FGaragePreset
    {
        NextWandering::FTruckSetup Setup;
        bool Flat = false;
        bool Saddle = false;
        bool Saved = false;
    };
    std::vector<FGaragePreset> garagePresets_;
    int garageTarget_ = -1;
    std::vector<SDL_Keycode> garageKeys_;
    int garageRow_ = 0;
    bool garageFleet_ = false;
    float garageYaw_ = 0.96f;
    float garagePitch_ = 0.34f;
    float garageZoom_ = 1.0f;
    std::string garageNotice_;
    struct FDisplayPose
    {
        std::shared_ptr<Assets::Node> Root;
        glm::vec3 Position;
        glm::quat Rotation;
        int Index;
        int Bay;
    };
    float garageCameraX_ = 0;
    float garageSlideFrom_ = 0;
    float garageSlideTo_ = 0;
    float garageSlideTime_ = 1;
    std::vector<FDisplayPose> garagePoses_;
    std::function<void()> restoreGarageLighting_;
    int GarageLane(int truck) const;
    // A truck's bay at the main garage, or at `site` when given (any garage with an nw_garage hall).
    NextWandering::FConvoyPose GaragePose(int truck, bool apron = false,
                                          const NextWandering::FSiteMarker* site = nullptr) const;
    bool InGarageBay(int truck) const;
    std::vector<bool> apronParking_;
    void OpenGarage();
    void SelectGarageTruck(const FDisplayPose& pose, bool immediate);
    void SlideGarageCamera(float dt);
    void CloseGarage();
    void GarageAppearance(bool preview);
    void GarageKey(SDL_Keycode key);
    std::string DepartureAdvice() const;
    void DrawGarage();
    NextWandering::FCameraSample GarageCamera() const;
    NextWandering::FTruckSetup previewSetup_;
    bool previewFlat_ = false;
    bool previewSaddle_ = false;
    struct FSemi
    {
        glm::vec3 Pos{};
        glm::quat Rot{1, 0, 0, 0};
        glm::quat Tractor{1, 0, 0, 0};
        NextVehicleID Body = invalidNextVehicleId;
        NextBodyID Parked{};
        NextWandering::FLoadTransfer Load;
        float LegExtension = -1.f;
        glm::vec3 Home{};
        glm::quat Facing{1, 0, 0, 0};
        std::array<int, 4> Wheels{};
    };
    std::array<FSemi, 2> semis_{};
    int focus_ = 0;
    int rescueSemi_ = -1;
    bool semiCamera_ = false;
    int64_t uprightCount_ = 0;
    void RecoverUpright();
    bool NeedsSupport(int index) const;
    void RigSupport();
    std::vector<bool> bogged_;
    float tractionLogTime_ = 0.f;
    void SelectSemi();
    void StopSemi(int index);
    void ParkSemi(int index);
    bool ResetSemi(int index);
    bool StartSemi();
    void MoveSemi();
    void TickSemi(int index, float dt);
    void ToggleSemi();
    float PinDistance() const;
    float PinAngle() const;
    std::string HitchProblem();
    void SemiHud(NextWandering::FHaulHud& hud);
    void SemiCamera(NextWandering::FCameraSample& camera) const;
    void RestoreSemiPose(int index);
    void HaulInteract(bool returnCargo = false);
    enum class EDriveContext : uint8_t
    {
        None,
        Cargo,
        Garage,
        HitchSemi,
        RigSupport,
        ServiceFleet,
        Upright,
    };
    bool HasSupportPartner(int* outPartner = nullptr) const;
    bool CanServiceHere() const;
    bool CanReturnCargoHere();
    EDriveContext EvaluateDriveContext(std::string* outWhere = nullptr, std::string* outAction = nullptr,
                                       std::string* outNote = nullptr, bool* outReady = nullptr);
    void TryDriveContextInteract();
    void CycleDriveCamera();
    // Notices after a load, a delivery or a finished contract (truck or on foot).
    void AnnounceHaul(const NextWandering::FHaulResult& res, int truck, int previous, bool wasComplete);

    // North story (NextWanderingStory.cpp): radio lines, the brief card, the opening film and hand
    // cargo walked from a parked truck to a door.
    void PrimeStory();
    void UpdateStory(float dt);
    void QueueRadio(const std::vector<NextWandering::FStoryLine>& lines, const std::string& topic = {});
    bool StartsWithFilm() const;
    void BeginPrologue();
    std::optional<NextWandering::FCameraSample> TickPrologue(float dt);
    void PressSkipPrologue(); // the first press shows the prompt, the second fades out
    void FillPrologueHud(NextWandering::Ui::FPrologueHud& film) const;
    void EndPrologue();
    void TickHandCarry();
    void HandAction();
    void TickHandAction(float dt);
    void DeliverParcel(const std::string& site);
    enum class EHandAction { Idle, Pickup, Return, Deliver };
    struct FHandAction
    {
        EHandAction action = EHandAction::Idle;
        int truck = -1;
        int item = -1;
        std::string site;
        glm::vec3 target{0};
        glm::vec3 stance{0};
        float wait = 0.f;
        float elapsed = 0.f;
        bool transferred = false;
    } hand_;
    void FillFootPrompt(NextWandering::FHudSnapshot& snap) const;
    struct FPrologue
    {
        bool Active = false;
        size_t Shot = 0;
        float Time = 0.0f;    // seconds into the current shot
        float Elapsed = 0.0f;
        float Total = 1.0f;
        bool Queued = false;  // the shot's lines are on the radio
        std::vector<float> Lengths;
        float Closing = -1.0f;   // seconds into the current shot's fade out
        float TitleDrop = -1.0f; // seconds into the game's title, after the last shot
        float Skipping = -1.0f;  // seconds into a skip's fade to black
        float SkipPrompt = 0.0f; // seconds the skip prompt stays up
    } prologue_;
    float filmCurtain_ = -1.0f; // seconds since the film handed over to play (< 0: done)
    bool prologueEnabled_ = true;
    bool briefOpen_ = false;
    bool briefAuto_ = false; // opened by taking a job; folds away once the player gets going
    float briefAge_ = 0.0f;
    std::set<std::string> heard_; // contracts whose opening lines have played (saved)
    bool heardSaved_ = false;     // the save carried that list (older saves did not)
    std::vector<NextWandering::EContractState> storyStates_;
    bool storyPrimed_ = false;
    int storyTracked_ = -2;
    using EReveal = NextWandering::FHaulWorld::EReveal;
    void TickReveal(float dt, NextWandering::FCameraSample& camera);
    void EndReveal();
    bool teaAfterReport_ = false;
    bool storyShiftDone_ = false;
    bool storyAllDone_ = false;
    struct FVoiceEntry
    {
        std::string File;
        float Seconds = 0.0f;
    };
    std::unordered_map<std::string, FVoiceEntry> voManifest_;
    bool voManifestLoaded_ = false;
    std::string voPlayingPath_;
    int voPlayedSerial_ = 0;
    bool voPaused_ = false;
    int carrying_ = -1; // hand cargo instance in the suit's arms (it stays in its truck's bay)
    int carryTruck_ = -1;
    void RecoverToGarage();
    void CycleTrackedContract();
    void UpdateTruckBounds();
    // M: lift the camera to the orbital overview of the work area, or drop it back.
    void ToggleOrbitalMap();
    // Keys while the map is up: the player stands still and WASD/QE fly the map instead.
    bool OnMapKey(SDL_Keycode key, bool down, bool repeat);
    // Requests from the map console (tab, selection, camera focus), applied after the HUD draws.
    void ApplyHudActions(const NextWandering::FHudActions& actions);
    // Enter on the map: the selection's main action (track the contract, drive the truck).
    void MapPrimaryAction();
    void TrackContractFromMap(const std::string& id);
    // Board a truck from the console: the map closes and the camera descends onto its chase view.
    void DriveTruckFromMap(int index);
    void SyncCargoLoad();
    void SyncCargoLoad(NextWandering::FTransporterVehicle& rig);
    // Truck whose bay the HUD and queries show: the one in play, else the one driven last.
    int HaulTruck() const;
    // Ground position of the player: the truck while driving, the suit on foot.
    glm::vec3 PlayerGround() const;
    void FillHaulHud(NextWandering::FHaulHud& out);
    // nw.debugWarp: truck (Drive) or suit (Foot) to a site; from the film, an overview camera;
    // "#x,y,z>tx,ty,tz" puts the free camera anywhere (SCAD coordinates).
    void ApplyDebugWarp(const std::string& siteId);

    NextWandering::FConfig config_{};
    NextWandering::FLiveScadWatcher liveWatcher_;
    NextWandering::FLevelIndex levelIndex_{};
    NextWandering::FShotClock shotClock_;
    NextWandering::FCameraRail cameraRail_;
    NextWandering::FCameraHandoff cameraHandoff_;
    NextWandering::FFreeCam freeCam_;
    NextWandering::FConvoySystem convoy_;
    NextWandering::FEnginePlume plume_;
    NextWandering::FShotPlasma shotPlasma_{};
    // Bloom the Antarctic take adds on top of the user's setting for the sun glare (removed again each frame).
    float glareBloomAdded_ = 0.0f;
    float glareStreakAdded_ = 0.0f;
    NextWandering::FSnowfall snowfall_{};
    // What each wheel of the driven truck threw last frame (None when it threw nothing).
    std::array<NextWandering::ESprayLook, 8> sprayLooks_{};
    NextWandering::FWheelTracks wheelTracks_;
    NextWandering::FHeightFog handoffFog_{};
    float weatherHandoffSeconds_ = 0.0f;
    float handoffSnowStrength_ = 0.0f;
    bool weatherWasInShot_ = true;
    NextWandering::FSuitPlayer suitPlayer_;
    NextWandering::FTransporterVehicle vehicle_;
    NextWandering::FVehicleCamera vehicleCamera_;
    NextWandering::FWinchSystem winch_;
    NextWandering::FHaulWorld haul_;
    NextWandering::FRuntimeLights runtimeLights_;
    NextWandering::FSceneMotion motion_;
    NextWandering::FWanderingHud hud_;
    NextWandering::FQualityPanel qualityPanel_;
    NextWandering::FDevPerfPanel devPerfPanel_;
    void DrawDevPerfPanel();
    NextWandering::FShiftReview review_;
    NextWandering::FCameraSample reviewReturnCamera_;
    bool resumePhysics_ = false;
    bool driveAudio_ = true;
    struct FDriveSoundState
    {
        std::string Bank;
        int Truck = -1;
        NextWandering::FDrivetrainState Drive{};
        bool Hand = false;
        bool Powered = false;
        bool Braking = false;
        float BumpCooldown = 0.f;
        float ShiftDip = 0.f;
        float Hoist = 0.f;
    } driveSound_;
    std::array<std::string, NextWandering::FDriveMix::Count> drivePaths_{};
    std::array<float, NextWandering::FDriveMix::Count> driveGains_{};
    std::array<float, NextWandering::FDriveMix::Count> drivePitch_{};
    NextWandering::FSoundscape soundscape_;
    bool soundscapeLoaded_ = false;
    bool musicEnabled_ = true;
    bool ambienceEnabled_ = true;
    float musicVolume_ = 1.0f;
    float ambienceVolume_ = 1.0f;
    float troubleSeconds_ = 0.0f; // the truck in play has needed support this long
    float clearSeconds_ = 0.0f;   // ... and has been free this long since
    bool siteSpanKnown_ = false;  // station heights of this scene, for the wind on high ground
    float siteLow_ = 0.0f;
    float siteHigh_ = 0.0f;
    NextWandering::FOrbitalMap orbitalMap_;
    NextWandering::FMapConsoleState mapConsole_; // tab and selection; kept while the map is closed
    std::string mapHover_;                       // marker under the cursor on the map

    EMode mode_ = EMode::Shot;
    NextWandering::FCameraSample activeCamera_{};
    std::string shotMusicPath_;
    float previousShotTime_ = 0.0f;
    // Seconds since the last key / mouse input; the cinema timeline shows for kCinemaUiSeconds after it.
    static constexpr float kCinemaUiSeconds = 3.0f;
    float cinemaInputAge_ = 1.0e6f;
    glm::dvec2 lastShotMouse_{0.0};
    bool sceneReady_ = false;
    NextWandering::FShiftStore store_;
    std::vector<std::string> fleetIds_;
    std::vector<std::string> stations_;
    bool workLive_ = false;
    bool saveDirty_ = false;
    bool reportSeen_ = false;
    bool resumed_ = false;
    bool seedReadTest_ = false;
    int savedTracked_ = -1;
    int savedTruck_ = -1;
    uint64_t savedRevision_ = 0;
    float saveNotice_ = 0;
    bool northDispatch_ = false;
    bool northLaunchAssist_ = true;
    bool startShift_ = false;
    bool menuConfirmNewGame_ = false;
    void LoadMenuScene();
    void UpdateMenuScene(float dt);
    bool startupSplash_ = false;
    bool menuPending_ = false;
    bool menuLive_ = false;
    bool loadingTake_ = false;
    bool showHud_ = true;
    bool showControls_ = false; // Esc key reference
    bool controlsGamepadTab_ = false; // manual tab inside Controls overlay (false = KB/M, true = Gamepad)
    int nearTransporterIdx_ = -1;
    float nearTransporterDist_ = 999.0f;
    uint32_t lastStageMask_ = 0xFFFFFFFFu;
    std::vector<std::pair<std::shared_ptr<Assets::Node>, glm::vec3>> orbitLayers_;
    glm::vec3 stationOrigin_{0.0f};
    bool orbitRebased_ = false;
    int playerTruckIdx_ = -1;            // last truck the player drove (spawn point when roaming starts)
    std::vector<float> truckFuel_;       // litres per convoy truck; < 0 = full tank
    bool refuelingNow_ = false;
    float driftSeconds_ = 0.f;
    float exitSnowSeconds_ = 0.f;
    float slippingSeconds_ = 0.0f;
    bool truckNearBoundary_ = false;     // the driven truck is inside the work area's warning band
    std::string debugWarp_;
    std::string takeId_;
    bool takeRequested_ = false;
    // Second take: where the ignition wave starts (planet centre -> the camera's nadir at ignition)
    // and the pole the engine array surrounds, both engine space.
    glm::vec3 antarcticIgniteDir_{0.0f, 1.0f, 0.0f};
    glm::vec3 earthPoleAxis_{0.0f, 1.0f, 0.0f};
    std::string suitColor_ = "red";
    std::string pendingWarp_;
    bool hasPendingWarp_ = false;

    // CVars
    float forcedShotTime_ = -1.0f;
    bool letterboxEnabled_ = true;
    bool plumeLockToShot_ = false;
    bool volumetricClouds_ = true;
    bool snowEnabled_ = true;
    bool wheelSprayEnabled_ = true;
    bool wheelTrackGeometry_ = true;
    float vehicleAoStrength_ = 1.0f;
    NextWandering::FVehicleAoState vehicleAo_{};
    bool cinemaGrade_ = true;
    bool autoFocus_ = true;
    bool runtimeLightsEnabled_ = true;
    float cameraShake_ = 1.0f;
    bool lock24fps_ = true;
    bool infiniteFuel_ = false;
    bool debugHud_ = false;
    bool devPanelEnabled_ = true;
    bool devPanelExpanded_ = false;
    float letterboxAlpha_ = 1.0f;
    glm::vec3 prevCamForward_{0.0f, 0.0f, -1.0f};
    bool hasPrevCamForward_ = false;

    void PollController(float dt);
    void UpdateRumble(float dt);
    void StopRumble();
    glm::vec2 rumble_{};
    uint64_t nextRumbleMs_ = 0;
    bool rumbleSupported_ = false;
    bool HandleZoom(double yoffset);
    bool padHints_ = false;
    void MoveMapSelection(int step);
    std::shared_ptr<struct SDL_Gamepad> controller_;
    NextWandering::FDualSense dualSense_;
    uint32_t buttons_ = 0;
    glm::vec2 stick_{};
    float throttle_ = 0.f;
    float brake_ = 0.f;
    bool sprint_ = false;
    bool walk_ = false;
    bool reel_ = false;

    // Shared directional & driving input state
    bool keyForward_ = false;
    bool keyBack_ = false;
    bool keyLeft_ = false;
    bool keyRight_ = false;
    bool keyUp_ = false;
    bool keyDown_ = false;
    bool keyFast_ = false;
    bool keyWalk_ = false; // Ctrl on foot
    bool keySpace_ = false;
    bool keyWinchReel_ = false;
    bool jumpQueued_ = false;
    bool driveMouseLook_ = false;
    bool rmbDown_ = false;
    bool lmbDown_ = false;
    glm::dvec2 lastMouse_{0.0, 0.0};
    bool hasLastMouse_ = false;

};
