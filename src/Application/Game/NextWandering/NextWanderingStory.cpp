#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Engine/Rendering/VulkanBaseRenderer.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Subsystems/NextAudio.hpp"
#include "Engine/Utilities/FileHelper.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

// The north story (docs/projects/nextwandering/nextwandering-north-story.md): everything here reads
// contracts.json "story" and the contracts' "radio" lines; nothing in this file names a contract.

namespace
{
    constexpr float titleSeconds = 3.4f;  // the title card before the first shot's lines
    constexpr float lineLead = 0.7f;      // a cut settles before anyone speaks
    constexpr float cutSeconds = 0.55f;   // black between shots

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
                 c != book.Tracked() && !heard_.contains(def.Id))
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
    const auto& shot = shots[film.Shot];
    if (!film.Queued && film.Time >= (film.Shot == 0 ? titleSeconds : lineLead))
    {
        film.Queued = true;
        QueueRadio(shot.Lines);
    }
    // Cut when the shot has run its length and everyone in it has finished talking.
    const float length = film.Lengths[film.Shot];
    if (film.Time >= length && film.Queued && (!hud_.RadioFeed().Busy() || film.Time > length + 4.0f))
    {
        ++film.Shot;
        film.Time = 0.0f;
        film.Queued = false;
        if (film.Shot >= shots.size())
        {
            EndPrologue();
            return std::nullopt;
        }
        GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
        return TickPrologue(0.0f);
    }

    const auto& now = shots[film.Shot];
    const float t = glm::smoothstep(0.0f, film.Lengths[film.Shot], film.Time);
    const glm::vec3 eye = ScadPoint(now.Eye, levelIndex_) + glm::vec3(now.Drift[0], now.Drift[2], -now.Drift[1]) * t;
    const glm::vec3 target = ScadPoint(now.Target, levelIndex_);
    NextWandering::FCameraSample camera{};
    camera.Position = eye;
    const glm::vec3 delta = target - eye;
    camera.Rotation = glm::quatLookAtRH(glm::normalize(delta), glm::vec3(0.0f, 1.0f, 0.0f));
    camera.FovDeg = 42.0f;
    camera.FocalDistance = glm::length(delta);
    return camera;
}

void NextWanderingGameInstance::EndPrologue()
{
    if (!prologue_.Active) return;
    prologue_ = {};
    hud_.ClearRadio();
    StopRadioAudio();
    ClearInputState();
    GetEngine().GetRenderer().PrimaryView().InvalidateTemporalHistory();
    hud_.Notify(NextWandering::Ui::ENoticeKind::Info, "南堆场失联 · 侦察车出发", "沿路找到轻卡，停车按 T 检测故障 · L 阅读委托", 9.0f);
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
