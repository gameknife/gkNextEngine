#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Application/Game/NextWandering/Shot/CameraShake.hpp"
#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Subsystems/NextAudio.hpp"
#include "Engine/Utilities/FileHelper.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

// The north story (docs/projects/nextwandering/nextwandering-north-story.md): everything here reads
// contracts.json "story" and the contracts' "radio" lines.

namespace
{
    constexpr float titleSeconds = 3.4f;  // the title card before the first shot's lines
    constexpr float lineLead = 0.7f;      // a cut settles before anyone speaks
    constexpr float cutOut = 0.3f;        // a short dip between shots: out...
    constexpr float cutIn = 0.4f;         // ...and back in
    constexpr float lastOut = 1.1f;       // the last shot fades slowly to the title
    constexpr float titleDrop = 4.6f;     // the game's title on black, closing the film
    constexpr float skipFade = 0.35f;     // a skip fades the film out rather than cutting it
    constexpr float skipPrompt = 3.0f;    // how long a second press counts as "skip"
    constexpr float pushIn = 0.95f;       // every shot closes in a little over its length

    // contracts.json places prologue cameras in SCAD coordinates: x, y on the map, z above the ground.
    glm::vec3 ScadPoint(const std::array<float, 3>& p, const NextWandering::FLevelIndex& level)
    {
        const float x = p[0];
        const float z = -p[1];
        return {x, level.SampleGroundHeight(x, z, 0.0f) + p[2], z};
    }
}

void NextWanderingGameInstance::LoadVoiceManifest()
{
    if (voManifestLoaded_) return;
    voManifestLoaded_ = true;
    voManifest_.clear();

    auto& pkg = Utilities::Package::FPackageFileSystem::GetInstance();
    std::vector<uint8_t> bytes;
    if (!pkg.LoadFile("assets/sounds/nextwandering/vo/manifest.json", bytes))
    {
        return;
    }
    try
    {
        const auto root = nlohmann::json::parse(bytes.begin(), bytes.end());
        const auto it = root.find("lines");
        if (it == root.end() || !it->is_object()) return;
        for (const auto& [id, entry] : it->items())
        {
            if (!entry.is_object()) continue;
            FVoiceEntry ve{};
            if (entry.contains("file") && entry["file"].is_string())
            {
                ve.File = entry["file"].get<std::string>();
            }
            if (entry.contains("seconds") && entry["seconds"].is_number())
            {
                ve.Seconds = entry["seconds"].get<float>();
            }
            voManifest_[id] = std::move(ve);
        }
        SPDLOG_INFO("[NextWandering] voice manifest: {} lines", voManifest_.size());
    }
    catch (const std::exception& e)
    {
        SPDLOG_WARN("[NextWandering] cannot parse voice manifest: {}", e.what());
    }
}

float NextWanderingGameInstance::VoiceDuration(const std::string& id) const
{
    if (id.empty()) return 0.0f;
    const auto it = voManifest_.find(id);
    return it != voManifest_.end() ? it->second.Seconds : 0.0f;
}

std::string NextWanderingGameInstance::VoiceFile(const std::string& id) const
{
    if (id.empty()) return {};
    const auto it = voManifest_.find(id);
    if (it != voManifest_.end() && !it->second.File.empty()) return it->second.File;
    return id + ".mp3";
}

void NextWanderingGameInstance::StopRadioAudio()
{
    if (!voPlayingPath_.empty())
    {
        if (auto* audio = GetEngine().GetAudio())
        {
            audio->PauseSound(voPlayingPath_, true);
        }
        voPlayingPath_.clear();
    }
    voPaused_ = false;
}

void NextWanderingGameInstance::UpdateRadioAudio(bool active)
{
    auto* audio = GetEngine().GetAudio();
    if (!audio) return;

    const auto& feed = hud_.RadioFeed();
    if (!feed.OnAir())
    {
        StopRadioAudio();
        return;
    }

    if (!active)
    {
        if (!voPlayingPath_.empty() && !voPaused_)
        {
            audio->PauseSound(voPlayingPath_, true);
            voPaused_ = true;
        }
        return;
    }

    const int serial = feed.AirSerial();
    if (serial != voPlayedSerial_)
    {
        StopRadioAudio();
        voPlayedSerial_ = serial;
        const std::string& id = feed.CurrentId();
        if (!id.empty())
        {
            const std::string path = "assets/sounds/nextwandering/vo/" + VoiceFile(id);
            audio->PlaySound(path, false, 0.90f);
            voPlayingPath_ = path;
            voPaused_ = false;
        }
        return;
    }

    if (!voPlayingPath_.empty() && voPaused_)
    {
        audio->PauseSound(voPlayingPath_, false);
        voPaused_ = false;
    }
}

void NextWanderingGameInstance::QueueRadio(const std::vector<NextWandering::FStoryLine>& lines, const std::string& topic)
{
    LoadVoiceManifest();
    const auto& book = haul_.Book();
    for (const NextWandering::FStoryLine& line : lines)
    {
        if (line.If.empty() || book.IsDone(line.If))
        {
            hud_.Radio(line.Who, line.Text, topic, line.Id, VoiceDuration(line.Id));
        }
    }
}

void NextWanderingGameInstance::PrimeStory()
{
    const auto& book = haul_.Book();
    storyStates_.clear();
    for (int c = 0; c < static_cast<int>(book.Contracts().size()); ++c) storyStates_.push_back(book.State(c));
    storyShiftDone_ = book.ShiftComplete();
    teaAfterReport_ = book.Expedition() && storyShiftDone_ && !reportSeen_;
    storyAllDone_ = book.DoneCount() == static_cast<int>(book.Contracts().size());
    storyTracked_ = -2; // the tracked contract is looked at on the first update
    // A save from before the story knows nothing of what was heard: count every open job as heard.
    if (!resumed_) heard_.clear();
    else if (!heardSaved_)
    {
        for (int c = 0; c < static_cast<int>(book.Contracts().size()); ++c)
            if (book.State(c) != NextWandering::EContractState::Locked) heard_.insert(book.Contracts()[static_cast<size_t>(c)].Id);
    }
    hud_.ClearRadio();
    StopRadioAudio();
    briefOpen_ = false;
    briefAuto_ = false;
    carrying_ = -1;
    carryTruck_ = -1;
    haul_.ClearHeld();
    suitPlayer_.SetCarry(false);
    storyPrimed_ = true;
}

void NextWanderingGameInstance::UpdateStory(float dt)
{
    auto& book = haul_.Book();
    const auto& contracts = book.Contracts();
    if (storyStates_.size() != contracts.size()) PrimeStory();

    // Hold the completion call until the visible result, including the foreman's
    // "bridge open". Don't announce another job over the station's first report.
    if ((haul_.Reveal == EReveal::Bridge && haul_.RevealTime < haul_.closureTime) ||
        (haul_.Reveal == EReveal::Ridge && haul_.RevealTime < 4.1f)) return;

    // Finished jobs close on their own lines; newly opened side work is announced, not forced.
    for (int c = 0; c < static_cast<int>(contracts.size()); ++c)
    {
        const auto state = book.State(c);
        const auto before = storyStates_[static_cast<size_t>(c)];
        const NextWandering::FContractDef& def = contracts[static_cast<size_t>(c)];
        if (state == NextWandering::EContractState::Done && before != state)
        {
            hud_.DropRadio(def.Id); // the job is done: its opening lines, if still waiting, are stale
            QueueRadio(def.DoneRadio, def.Id + "/done");
            // A sting for every finished job (a bigger one on the main line); story beats may also
            // bring in a track under the closing lines (soundscape.json "done:<id>").
            soundscape_.Cue(book.IsRequired(c) ? "mainContract" : "contract");
            soundscape_.Cue("done:" + def.Id);
        }
        else if (state == NextWandering::EContractState::Active && before == NextWandering::EContractState::Locked &&
                 haul_.Reveal == EReveal::None && c != book.Tracked() && !heard_.contains(def.Id))
        {
            std::string where = def.Chapter;
            for (const auto& system : book.Systems())
                if (where.empty() && system.Id == def.System) where = system.Name;
            hud_.Notify(NextWandering::Ui::ENoticeKind::Info, "新委托 · " + def.Title, where + " · 按 M 查看，J 切换追踪", 7.0f);
        }
        storyStates_[static_cast<size_t>(c)] = state;
    }
    if (!storyShiftDone_ && book.ShiftComplete())
    {
        storyShiftDone_ = true;
        QueueRadio(book.Story().Finale);
        soundscape_.Cue("finale");
    }
    if (!storyAllDone_ && book.DoneCount() == static_cast<int>(contracts.size()))
    {
        storyAllDone_ = true;
        QueueRadio(book.Story().Epilogue);
        soundscape_.Cue("epilogue");
    }

    if (haul_.Reveal != EReveal::None) return;

    if (teaAfterReport_ && reportSeen_ && !hud_.RadioFeed().Busy())
    {
        teaAfterReport_ = false;
        const int tea = book.FindContract("ridge_tea");
        if (book.State(tea) == NextWandering::EContractState::Active && book.Tracked() < 0)
            hud_.Notify(NextWandering::Ui::ENoticeKind::Info, "新委托 · 一壶热茶", "按 M 查看调度台", 7.f);
    }
    // Tracking a job for the first time is taking it: its opening lines, and its page to read.
    const int tracked = book.Tracked();
    if (tracked != storyTracked_)
    {
        storyTracked_ = tracked;
        if (tracked >= 0 && book.State(tracked) == NextWandering::EContractState::Active)
        {
            const NextWandering::FContractDef& def = contracts[static_cast<size_t>(tracked)];
            if (heard_.insert(def.Id).second)
            {
                QueueRadio(def.StartRadio, def.Id);
                saveDirty_ = true;
                if (!def.Story.empty())
                {
                    briefOpen_ = true;
                    briefAuto_ = true;
                    briefAge_ = 0.0f;
                }
            }
        }
        else if (briefOpen_ && tracked < 0)
        {
            briefOpen_ = false;
        }
    }

    // An auto-opened page folds away once the player is under way; one opened with L stays.
    if (briefOpen_)
    {
        briefAge_ += dt;
        const bool underWay = (mode_ == EMode::Drive && vehicle_.SpeedKmh() > 18.0f) ||
                              (mode_ == EMode::Foot && suitPlayer_.Speed() > 2.0f && briefAge_ > 4.0f);
        if (briefAuto_ && (briefAge_ > 40.0f || (underWay && briefAge_ > 2.5f))) briefOpen_ = false;
    }
}

bool NextWanderingGameInstance::StartsWithFilm() const
{
    return prologueEnabled_ && !resumed_ && expedition_ && !haul_.Book().Story().Prologue.empty();
}

void NextWanderingGameInstance::BeginPrologue()
{
    LoadVoiceManifest();
    const auto& shots = haul_.Book().Story().Prologue;
    prologue_ = {};
    if (shots.empty()) return;
    prologue_.Active = true;
    prologue_.Total = 0.0f;
    for (size_t i = 0; i < shots.size(); ++i)
    {
        float talk = (i == 0 ? titleSeconds : lineLead) + 0.4f;
        for (const auto& line : shots[i].Lines)
            talk += NextWandering::Ui::FStoryRadio::LineSeconds(line.Text, VoiceDuration(line.Id)) + NextWandering::Ui::FStoryRadio::gapSeconds;
        prologue_.Lengths.push_back(std::max(shots[i].Seconds, talk));
        prologue_.Total += prologue_.Lengths.back();
    }
    ClearInputState();
    hud_.ClearNotices();
    hud_.ClearRadio();
    StopRadioAudio();
    showControls_ = false;
    GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
    SPDLOG_INFO("[NextWandering] prologue: {} shots, {:.1f} s", shots.size(), prologue_.Total);
    soundscape_.Cue("prologue");
}

std::optional<NextWandering::FCameraSample> NextWanderingGameInstance::TickPrologue(float dt)
{
    const auto& shots = haul_.Book().Story().Prologue;
    auto& film = prologue_;
    if (!film.Active || film.Shot >= shots.size())
    {
        EndPrologue();
        return std::nullopt;
    }
    film.Time += dt;
    film.Elapsed += dt;
    film.SkipPrompt = std::max(0.0f, film.SkipPrompt - dt);
    const bool last = film.Shot + 1 == shots.size();
    if (film.Skipping >= 0.0f)
    {
        film.Skipping += dt;
        if (film.Skipping >= skipFade)
        {
            EndPrologue();
            return std::nullopt;
        }
    }
    else if (film.TitleDrop >= 0.0f)
    {
        film.TitleDrop += dt;
        if (film.TitleDrop >= titleDrop)
        {
            EndPrologue();
            return std::nullopt;
        }
    }
    else
    {
        if (!film.Queued && film.Time >= (film.Shot == 0 ? titleSeconds : lineLead))
        {
            film.Queued = true;
            QueueRadio(shots[film.Shot].Lines);
        }
        // Fade out once the shot has run its length and everyone in it has finished talking.
        const float length = film.Lengths[film.Shot];
        if (film.Closing >= 0.0f)
            film.Closing += dt;
        else if (film.Time >= length && film.Queued && (!hud_.RadioFeed().Busy() || film.Time > length + 4.0f))
            film.Closing = 0.0f;
        if (film.Closing >= (last ? lastOut : cutOut))
        {
            film.Closing = -1.0f;
            if (last)
            {
                // The film closes on the game's title; the camera holds underneath the black.
                film.TitleDrop = 0.0f;
            }
            else
            {
                ++film.Shot;
                film.Time = 0.0f;
                film.Queued = false;
                GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
            }
        }
    }

    const auto& shot = shots[film.Shot];
    const float length = film.Lengths[film.Shot] + (film.Shot + 1 == shots.size() ? lastOut : cutOut);
    const float phase = std::clamp(film.Time / length, 0.f, 1.f);
    // Carry some dolly speed through the cuts instead of stopping at each end.
    const float t = glm::mix(phase, glm::smoothstep(0.f, 1.f, phase), 0.45f);
    const glm::vec3 eye = ScadPoint(shot.Eye, levelIndex_) + glm::vec3(shot.Drift[0], shot.Drift[2], -shot.Drift[1]) * t;
    glm::vec3 target = ScadPoint(shot.Target, levelIndex_);
    float focus = glm::distance(eye, target);
    if (film.Shot + 1 == shots.size() && vehicle_.IsActive())
    {
        // Settle on the player's scout as the radio hands over to the drive.
        const glm::vec3 scout = vehicle_.RenderBodyPosition() + glm::vec3(0.f, 0.5f, 0.f);
        target = glm::mix(target, scout, 0.85f * t);
        const float depth = glm::dot(scout - eye, glm::normalize(target - eye));
        if (depth > 0.f)
            focus = glm::mix(glm::distance(eye, target), depth, glm::smoothstep(0.12f, 0.72f, phase));
    }
    NextWandering::FCameraSample camera{};
    camera.Position = eye;
    camera.Rotation = glm::quatLookAtRH(glm::normalize(target - eye), glm::vec3(0.f, 1.f, 0.f));
    camera.FovDeg = shot.FovDeg * glm::mix(1.0f, pushIn, phase);
    camera.FocalDistance = focus;
    camera.Aperture = autoFocus_ ? shot.Aperture : 0.f;
    if (film.Shot != 0 && cameraShake_ > 0.f && !GetEngine().GetOptions().ReferenceMode)
    {
        const auto sway = NextWandering::FCameraShake::EvaluateHandheld(film.Elapsed, 0.55f * cameraShake_);
        camera.Rotation = sway.ApplyToRotation(camera.Rotation);
    }
    return camera;
}

void NextWanderingGameInstance::PressSkipPrologue()
{
    auto& film = prologue_;
    if (!film.Active || film.Skipping >= 0.0f) return;
    if (film.SkipPrompt > 0.0f)
        film.Skipping = 0.0f;
    else
        film.SkipPrompt = skipPrompt;
}

void NextWanderingGameInstance::FillPrologueHud(NextWandering::Ui::FPrologueHud& out) const
{
    const auto& film = prologue_;
    const auto& story = haul_.Book().Story();
    if (!film.Active || film.Shot >= story.Prologue.size() || film.Shot >= film.Lengths.size()) return;
    const auto& shot = story.Prologue[film.Shot];
    const bool last = film.Shot + 1 == story.Prologue.size();
    const float open = film.Shot == 0 ? 1.0f - glm::smoothstep(0.4f, 2.0f, film.Time)
                                      : 1.0f - glm::smoothstep(0.0f, cutIn, film.Time);
    const float close = film.TitleDrop >= 0.0f ? 1.0f
                        : film.Closing >= 0.0f ? glm::smoothstep(0.0f, last ? lastOut : cutOut, film.Closing)
                                               : 0.0f;
    const float skip = film.Skipping >= 0.0f ? glm::smoothstep(0.0f, skipFade, film.Skipping) : 0.0f;
    out.Black = std::max({open, close, skip});
    out.Opening = film.Shot == 0;
    out.Title = film.Shot == 0 ? story.Title : shot.Caption;
    out.Kicker = film.Shot == 0 ? std::string() : shot.Kicker;
    out.Countdown = shot.CountdownHours > 0.0f ? std::max(0.0f, shot.CountdownHours * 3600.0f - film.Time) : -1.0f;
    const bool card = !out.Title.empty() || out.Countdown >= 0.0f;
    out.TitleAlpha = !card || film.TitleDrop >= 0.0f ? 0.0f
                     : film.Shot == 0 ? glm::smoothstep(0.9f, 2.0f, film.Time) * (1.0f - glm::smoothstep(5.4f, 6.6f, film.Time))
                                      : glm::smoothstep(0.6f, 1.4f, film.Time) * (1.0f - glm::smoothstep(4.8f, 5.8f, film.Time));
    out.GameTitle = film.TitleDrop >= 0.0f
                        ? glm::smoothstep(0.5f, 1.6f, film.TitleDrop) * (1.0f - glm::smoothstep(3.6f, 4.4f, film.TitleDrop))
                        : 0.0f;
    out.SkipHint = std::clamp(film.SkipPrompt / 0.4f, 0.0f, 1.0f) * (film.Skipping >= 0.0f ? 0.0f : 1.0f);
    out.Progress = film.Elapsed / std::max(1.0f, film.Total + titleDrop);
}

void NextWanderingGameInstance::TickReveal(float dt, NextWandering::FCameraSample& camera)
{
    const bool bridge = haul_.Reveal == EReveal::Bridge;
    const auto* site = haul_.FindSite(bridge ? "bridge_w" : "ridge_obs");
    haul_.RevealTime += dt;
    const float time = haul_.RevealTime;
    const float duration = bridge ? 8.f : 12.f;
    if (!site || time >= duration)
    {
        EndReveal();
        return;
    }
    const float t = glm::smoothstep(0.f, duration, time);
    const auto origin = site->Position;
    const float rise = glm::smoothstep(5.f, duration, time);
    const auto target = origin + (bridge ? glm::vec3(0, 2, 27) :
        site->Rotation * glm::mix(glm::vec3(-5, 3.1f, -1.5f), glm::vec3(-1, 8, -4), rise));
    camera.Position = origin + (bridge ? glm::vec3(49.f - 9.f * t, 16.f - 6.f * t, 3.f + 22.f * t) :
        site->Rotation * glm::mix(glm::vec3(-3, 8, 9), glm::vec3(12, 14, 24), rise));
    camera.Rotation = glm::quatLookAtRH(glm::normalize(target - camera.Position), glm::vec3(0,1,0));
    camera.FocalDistance = glm::length(target - camera.Position);
    camera.FovDeg = bridge ? 47.f : 44.f;
    camera.Aperture = 0.f;
}

void NextWanderingGameInstance::EndReveal()
{
    const bool bridge = haul_.Reveal == EReveal::Bridge;
    // Skipping the camera must still consume the contract transition exactly once.
    haul_.RevealTime = bridge ? 8.f : 12.f;
    if (storyPrimed_) UpdateStory(0.f);
    if (!bridge) teaAfterReport_ = true;
    haul_.Reveal = EReveal::None;
    ClearInputState();
    cameraHandoff_.Begin(activeCamera_, 0.8f);
    if (bridge)
        hud_.Notify(NextWandering::Ui::ENoticeKind::Milestone, "西线钢桥已通车", "向南过桥 · 回地表站取电池和给养", 6.f);
    else
        hud_.Notify(NextWandering::Ui::ENoticeKind::Milestone, "西线复通 · 交班完成", "西脊已恢复值守 · 停车按 Enter 查看交班记录", 9.f);
}

void NextWanderingGameInstance::EndPrologue()
{
    if (!prologue_.Active) return;
    prologue_ = {};
    hud_.ClearRadio();
    StopRadioAudio();
    ClearInputState();
    GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
    filmCurtain_ = 0.0f; // play comes up out of black, the bars drawing back
    hud_.Notify(NextWandering::Ui::ENoticeKind::Info, "侦察车出发", "沿路寻找南堆场的轻卡 LT-06", 8.0f);
    soundscape_.Cue("shiftStart"); // quiet when the film's track carries on into the drive
}

void NextWanderingGameInstance::TickHandCarry()
{
    if (carrying_ < 0) return;
    const auto& book = haul_.Book();
    const auto& items = book.Instances();
    const bool held = mode_ == EMode::Foot && carrying_ < static_cast<int>(items.size()) &&
                      items[static_cast<size_t>(carrying_)].Where == NextWandering::ECargoLocation::Truck &&
                      items[static_cast<size_t>(carrying_)].Truck == carryTruck_;
    if (!held)
    {
        carrying_ = -1;
        carryTruck_ = -1;
        haul_.ClearHeld();
        suitPlayer_.SetCarry(false);
        return;
    }
    suitPlayer_.SetCarry(true); // a respawned suit (recovery, a debug warp) picks the pose up again
    haul_.SetHeld(carrying_, suitPlayer_.CarryPosition(), suitPlayer_.CarryRotation());
}

void NextWanderingGameInstance::PutCargoBack(bool quiet)
{
    if (carrying_ < 0) return;
    const std::string name = haul_.Book().CargoName(haul_.Book().Instances()[static_cast<size_t>(carrying_)].Type);
    carrying_ = -1;
    carryTruck_ = -1;
    haul_.ClearHeld();
    suitPlayer_.SetCarry(false);
    if (!quiet) PushToast(name + " 放回车上");
}

void NextWanderingGameInstance::HandAction()
{
    auto& book = haul_.Book();
    const glm::vec3 pos = suitPlayer_.Position();
    if (carrying_ >= 0)
    {
        const std::string target = book.HandTarget(carryTruck_, carrying_);
        const NextWandering::FSiteMarker* door = haul_.FootSiteAt(pos);
        if (door && door->Id == target)
        {
            const int truck = carryTruck_;
            const int previous = book.Tracked();
            const bool wasComplete = book.ShiftComplete();
            const NextWandering::FHaulResult res = book.HandDeliver(truck, carrying_, door->Id);
            if (!res.Ok)
            {
                hud_.Notify(NextWandering::Ui::ENoticeKind::Warning, res.Message);
                return;
            }
            carrying_ = -1;
            carryTruck_ = -1;
            haul_.ClearHeld();
            suitPlayer_.SetCarry(false);
            if (workLive_)
            {
                saveDirty_ = true;
                if (!wasComplete && book.ShiftComplete()) Checkpoint();
            }
            SyncCargoLoad();
            if (driveAudio_)
            {
                if (auto* audio = GetEngine().GetAudio()) audio->PlaySfx("assets/sounds/nextwandering/received.wav", 0.55f);
            }
            AnnounceHaul(res, truck, previous, wasComplete);
            return;
        }
        if (nearTransporterIdx_ == carryTruck_)
        {
            PutCargoBack(false);
            return;
        }
        PushToast(door ? "不是这扇门 · 送到" + book.SiteName(target) : "抱着货 · 走到" + book.SiteName(target) + "门口再按 T");
        return;
    }
    const int truck = nearTransporterIdx_;
    const int item = truck >= 0 ? book.HandItem(truck) : -1;
    if (item < 0)
    {
        PushToast(truck >= 0 ? "车上没有要步行送的货" : "走到停着的车旁边取货");
        return;
    }
    carrying_ = item;
    carryTruck_ = truck;
    suitPlayer_.SetCarry(true);
    const auto& type = book.Instances()[static_cast<size_t>(item)].Type;
    const NextWandering::FCargoTypeDef* def = book.CargoType(type);
    hud_.Notify(NextWandering::Ui::ENoticeKind::Info, "抱起 " + book.CargoName(type) + " · 送到" + book.SiteName(book.HandTarget(truck, item)),
                def ? def->Desc : std::string{}, 7.0f);
}

void NextWanderingGameInstance::FillFootPrompt(NextWandering::FHudSnapshot& snap) const
{
    if (mode_ != EMode::Foot || !sceneReady_) return;
    const auto& book = haul_.Book();
    const glm::vec3 pos = suitPlayer_.Position();
    if (carrying_ >= 0)
    {
        const std::string& type = book.Instances()[static_cast<size_t>(carrying_)].Type;
        const std::string name = book.CargoName(type);
        const std::string target = book.HandTarget(carryTruck_, carrying_);
        const NextWandering::FSiteMarker* door = haul_.FootSiteAt(pos);
        if (door && door->Id == target)
        {
            snap.FootWhere = book.SiteName(target);
            snap.FootKey = "T";
            snap.FootAction = "放下" + name + "，敲门";
            snap.FootReady = true;
        }
        else if (nearTransporterIdx_ == carryTruck_)
        {
            snap.FootWhere = "抱着 " + name;
            snap.FootKey = "T";
            snap.FootAction = "放回车上";
            snap.FootReady = true;
            snap.FootNote = "送到" + book.SiteName(target);
        }
        else
        {
            snap.FootWhere = "抱着 " + name;
            snap.FootAction = door ? "这不是要送的门" : "送到" + book.SiteName(target);
            snap.FootNote = door ? book.SiteName(target) : "";
        }
        return;
    }
    if (nearTransporterIdx_ >= 0)
    {
        const int item = book.HandItem(nearTransporterIdx_);
        if (item >= 0)
        {
            const std::string& type = book.Instances()[static_cast<size_t>(item)].Type;
            snap.FootWhere = fmt::format("{} · 车上的手提件", TruckCode(nearTransporterIdx_));
            snap.FootKey = "T";
            snap.FootAction = "抱起" + book.CargoName(type);
            snap.FootReady = true;
            snap.FootNote = "送到" + book.SiteName(book.HandTarget(nearTransporterIdx_, item));
        }
    }
}
