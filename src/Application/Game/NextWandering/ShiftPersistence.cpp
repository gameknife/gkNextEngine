#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Engine/Runtime/Engine.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Runtime/Platform/UserPaths.hpp"
#include <SDL3/SDL.h>
#include <map>
#include <set>

namespace
{
    using ESaveStatus = NextWandering::FShiftStore::EStatus;

    // Per-site parking, independent of the live chassis position, velocity and film clock.
    NextWandering::FConvoyPose StationPose(const NextWandering::FSiteMarker& site, int slot, bool north)
    {
        glm::vec3 offset(0);
        float yaw = 0.0f;
        if (north && site.Id == "loader")
        {
            offset = {34, 0, -12};
            yaw = 10;
        }
        else if (site.Id == "warehouse" || site.Id == "depot")
        {
            // Face the yard exit, clear of the gantry legs and the outdoor stock row.
            offset = {north ? 2.0f : 0.0f, 0, 11};
            yaw = -90;
        }
        else if (north && site.Id == "bridge_w")
        {
            offset = {-0.5f, 0, -10};
            yaw = -90;
        }
        else if (north && site.Id == "ridge_obs")
        {
            offset = {3, 0, 2};
        }
        else if (site.Id == "breakdown")
        {
            offset = {0, 0, 6};
        }
        else if (site.Id == "stranded")
        {
            offset = {0, 0, 12};
        }
        else if (!north && site.Id == "loader")
        {
            offset = {12, 0, 0};
        }
        const auto turn = glm::angleAxis(glm::radians(yaw), glm::vec3(0, 1, 0));
        const float side = (slot % 2 == 0 ? -1.0f : 1.0f) * ((slot + 1) / 2);
        offset += turn * glm::vec3(0, 0, side * 12.0f);
        return {site.Position + site.Rotation * offset, site.Rotation * turn};
    }
}

void NextWanderingGameInstance::OpenStore()
{
    if (GetEngine().GetOptions().AgentValidation)
    {
        // Only an explicit alphanumeric test run ID can share a disk slot across processes.
        const char* value = SDL_getenv("NW_TEST_SAVE_SLOT");
        const std::string slot = value ? value : "";
        if (slot.empty() || slot.size() > 64 ||
            slot.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_") != std::string::npos)
        {
            store_.Open({});
            return;
        }
        store_.Open(std::filesystem::temp_directory_path() / "NextWandering-validation" / slot);
        return;
    }
    // A manually launched trial can replay construction without resetting the player's work.
    const char* trial = SDL_getenv("NW_TRIAL");
    const std::string_view mode = trial ? trial : "";
    const char* slot = mode == "load" ? "load-trial" : mode == "fleet" ? "fleet-trial" : mode == "semi" ? "semi-trial" : mode == "garage" ? "garage-trial" : mode == "1" ? "trial" : "work";
    store_.Open(NextPlatform::UserPaths::GetUserDataDir("NextWandering") / slot);
}

void NextWanderingGameInstance::StartNewGame()
{
    menuConfirmNewGame_ = false;
    const int area = config_.FindTake("surface");
    if (area < 0) return;
    if (!store_.Reset())
    {
        SPDLOG_ERROR("[NextWandering] failed to reset save store for new game");
        return;
    }
    LoadTake(area, {}, true);
}

std::string NextWanderingGameInstance::SaveLabel() const
{
    switch (store_.Status)
    {
    case ESaveStatus::Newer: return "存档版本较新，已保护原件。本次试驾不保存";
    case ESaveStatus::Invalid: return "存档无法恢复，已保护原件。本次试驾不保存";
    case ESaveStatus::Backup: return "将从上一次有效备份恢复";
    case ESaveStatus::Failed: return "保存失败  F6 重试  /  Ctrl+F7 放弃未存更改并停止保存";
    default: break;
    }
    if (!sceneReady_)
    {
        if (store_.Status == ESaveStatus::Empty)
            return "驾驶吉普巡线，救援轻卡和重卡，重建车队。按站保存，PgDn 切换工区。";
        if (const auto* north = store_.Find("surface"); north && north->contains("vehicles") &&
            !north->at("vehicles").contains("scout_04"))
            return "Enter 继续原班次 · N 进入独立的北区救援存档";
        return store_.LastTake() == "antarctic" ? "S-1 南工区  /  按站恢复车辆和货物，PgUp 返回北区"
                                                : "N-017 北区  /  按站恢复车辆和货物，PgDn 切换工区";
    }
    if (!workLive_) return "自由运输 · 本次不保存";
    if (playerTruckIdx_ >= 0 && playerTruckIdx_ < static_cast<int>(stations_.size()))
    {
        const auto& station = stations_[playerTruckIdx_];
        if (haul_.Book().Site(station)) return "已保存 · 续玩停车点 " + haul_.Book().SiteName(station);
    }
    return "已保存 · 货物随车保留";
}

void NextWanderingGameInstance::UpdateStation()
{
    UpdateStation(vehicle_);
    if (towVehicle_.IsActive() && IsFleetTruck(towVehicle_.TransporterIndex())) UpdateStation(towVehicle_);
}

void NextWanderingGameInstance::UpdateStation(const NextWandering::FTransporterVehicle& rig)
{
    const int truck = rig.TransporterIndex();
    if (truck < 0) return;
    if (stations_[truck] == "@spawn")
    {
        // A truck first driven from its scene spot belongs to the garage it started next to.
        const auto* garage = haul_.NearestGarage(rig.GroundPosition());
        stations_[truck] = garage ? garage->Id : haul_.Book().GarageSite();
        saveDirty_ = true;
    }
    const bool apron = stations_[truck] == haul_.Book().GarageSite() && !InGarageBay(truck);
    if (apronParking_[truck] != apron)
    {
        apronParking_[truck] = apron;
        saveDirty_ = true;
    }
    // A drive-through should not move the next spawn away from the last stop.
    if (rig.SpeedKmh() > 2.0f) return;
    const auto* site = haul_.SiteAt(rig.GroundPosition());
    if (site && stations_[truck] != site->Id)
    {
        stations_[truck] = site->Id;
        saveDirty_ = true;
    }
}

bool NextWanderingGameInstance::SaveWork(bool force)
{
    if (!workLive_) return true;
    const auto& book = haul_.Book();
    if (!force && (store_.Status == ESaveStatus::Failed ||
        (!saveDirty_ && savedRevision_ == book.Revision() && savedTracked_ == book.Tracked() &&
         savedTruck_ == playerTruckIdx_))) return true;

    nlohmann::json vehicles = nlohmann::json::object();
    for (int i = 0; i < static_cast<int>(fleetIds_.size()); ++i)
    {
        if (fleetIds_[i].empty()) continue;
        const float fuel = i == ActiveTruck() ? vehicle_.FuelLiters() :
            (truckFuel_[i] < 0 ? vehicle_.FuelCapacity() : truckFuel_[i]);
        auto& car = vehicles[fleetIds_[i]];
        car = {{"fuel", fuel}, {"station", stations_[i]}};
        if (stations_[i] == book.GarageSite() && !InGarageBay(i)) car["apron"] = true;
        const auto& preset = garagePresets_[i];
        if (preset.Saved)
            car["preset"] = {{"heavy", preset.Setup.Heavy}, {"tires", preset.Setup.TireId()},
                             {"module", preset.Setup.ModuleId()}, {"lamps", preset.Setup.Lamps}, {"guard", preset.Setup.Guard}, {"rack", preset.Setup.Rack},
                             {"bed", preset.Setup.Bare ? "bare" : preset.Saddle ? "saddle" : preset.Flat ? "flat" : "framed"}};
    }
    nlohmann::json state = {{"book", book.Snapshot(fleetIds_)}, {"vehicles", vehicles},
                            {"active", fleetIds_.at(playerTruckIdx_)}, {"reportSeen", reportSeen_},
                            {"heard", heard_}};
    for (int i = 0; book.Semi() >= 0 && i < 2; ++i)
    {
        const auto& p = semis_[i].Pos;
        const auto& q = semis_[i].Rot;
        auto& parked = state[i ? "S05" : "S04"];
        parked["pose"] = {p.x, p.y, p.z, q.w, q.x, q.y, q.z};
        parked["legs"] = book.Tow(i) < 0;
        if (book.Tow(i) >= 0)
        {
            const auto r = book.Tow(i) == ActiveTruck() ? vehicle_.BodyRotation() : convoy_.CurrentPose(book.Tow(i)).Rotation;
            parked["tractor"] = {r.w, r.x, r.y, r.z};
        }
    }
    if (testSaveError_) store_.Status = ESaveStatus::Failed;
    if (testSaveError_ || !store_.Commit(config_.TakeId(), state))
    {
        if (!testSaveError_) SPDLOG_ERROR("[NextWandering] checkpoint failed for {}", config_.TakeId());
        return false;
    }
    savedTracked_ = book.Tracked();
    savedRevision_ = book.Revision();
    savedTruck_ = playerTruckIdx_;
    saveDirty_ = false;
    saveNotice_ = 2.5f;
    return true;
}

bool NextWanderingGameInstance::RestoreWork(const nlohmann::json& data)
{
    try
    {
        const auto& cars = data.at("vehicles");
        if (!cars.is_object()) return false;
        int active = -1;
        size_t count = 0;
        auto fuel = truckFuel_;
        auto stations = stations_;
        auto apron = apronParking_;
        auto presets = garagePresets_;
        for (int i = 0; i < static_cast<int>(fleetIds_.size()); ++i)
        {
            const auto& id = fleetIds_[i];
            if (id.empty()) continue;
            ++count;
            if (data.at("active") == id) active = i;
            const auto& car = cars.at(id);
            apron[i] = car.value("apron", false);
            if (car.contains("preset"))
            {
                const auto& saved = car.at("preset");
                const auto& tires = saved.at("tires");
                const auto& bed = saved.at("bed");
                if (tires != "snow" && tires != "road" && tires != "studded") return false;
                if (bed != "bare" && bed != "flat" && bed != "framed" && bed != "saddle") return false;
                using Tire = NextWandering::ETire;
                presets[i] = {{saved.at("heavy").get<bool>(), tires == "snow" ? Tire::Snow :
                               tires == "studded" ? Tire::Studded : Tire::Road, bed == "bare",
                               saved.value("lamps", false), saved.value("guard", false), saved.value("rack", false)}, bed == "flat", bed == "saddle", true};
                auto& setup = presets[i].Setup;
                setup.Chassis = haul_.Book().Setup(i).Chassis;
                const auto module = saved.value("module", "none");
                if (module == "repair") setup.Module = NextWandering::EModule::Repair;
                else if (module == "tank") setup.Module = NextWandering::EModule::Tank;
                else if (module != "none") return false;
                if ((setup.Scout() && setup.Service()) || ((setup.Service() || setup.Scout()) && bed != "framed")) return false;
            }
            fuel[i] = car.at("fuel").get<float>();
            if (!(fuel[i] >= 0 && fuel[i] <= std::max(50.0f, config_.Vehicle.FuelCapacityL))) return false;
            auto& station = stations[i];
            station = car.contains("station") && car.at("station").is_string() ?
                car.at("station").get<std::string>() : haul_.Book().GarageSite();
            if (!haul_.FindSite(station) && station != "@spawn") station = haul_.Book().GarageSite();
        }
        const bool seen = data.at("reportSeen").get<bool>();
        // Contracts whose opening radio already played; saves from before the story have none.
        std::set<std::string> heard;
        const bool heardSaved = data.contains("heard");
        if (heardSaved)
        {
            if (!data.at("heard").is_array()) return false;
            for (const auto& id : data.at("heard")) heard.insert(id.get<std::string>());
        }
        auto restored = haul_.Book();
        auto trailers = semis_;
        if (active < 0 || count != cars.size() || !restored.Restore(data.at("book"), fleetIds_) || !restored.Available(active)) return false;
        for (int i = 0; i < 2; ++i)
        {
            const char* id = i ? "S05" : "S04";
            if (data.at("book").contains("semiTow") != data.contains(id)) return false;
            if (!data.contains(id)) continue;
            const auto& parked = data.at(id);
            const auto& pose = parked.at("pose");
            if (restored.Semi() < 0 || parked.at("legs") != (restored.Tow(i) < 0) || !pose.is_array() || pose.size() != 7)
                return false;
            const glm::vec3 pos(pose.at(0).get<float>(), pose.at(1).get<float>(), pose.at(2).get<float>());
            auto rotation = [](const auto& a, int i)
            {
                return glm::quat(a.at(i).template get<float>(), a.at(i+1).template get<float>(),
                                 a.at(i+2).template get<float>(), a.at(i+3).template get<float>());
            };
            const auto rot = rotation(pose, 3);
            if (!(glm::length(pos) < 12000 && std::abs(glm::length(rot) - 1) < 0.01f)) return false;
            if (restored.Tow(i) >= 0)
            {
                const auto tractor = rotation(parked.at("tractor"), 0);
                if (!(std::abs(glm::length(tractor) - 1) < 0.01f)) return false;
                trailers[i].Tractor = glm::normalize(tractor);
            }
            trailers[i].Pos = pos;
            trailers[i].Rot = glm::normalize(rot);
        }
        semis_ = trailers;
        haul_.Book() = std::move(restored);
        reportSeen_ = seen;
        heard_ = std::move(heard);
        heardSaved_ = heardSaved;
        truckFuel_ = std::move(fuel);
        garagePresets_ = std::move(presets);
        stations_ = std::move(stations);
        apronParking_ = std::move(apron);
        playerTruckIdx_ = active;
        return true;
    }
    catch (const nlohmann::json::exception&)
    {
        return false;
    }
}

void NextWanderingGameInstance::SelectFleet()
{
    expedition_ = false;
    if (IsAntarcticTake() || NextWandering::northSample) return;
    if (startShift_)
    {
        const auto* saved = store_.Find(config_.TakeId());
        expedition_ = saved ? saved->contains("vehicles") && saved->at("vehicles").contains("scout_04") : !classicFleet_;
    }
    if (!expedition_) std::erase_if(levelIndex_.Sites, [](const auto& site) { return site.Id == "breakdown"; });
    auto& rigs = levelIndex_.Transporters;
    std::erase_if(rigs, [this](const auto& rig)
    {
        const bool extra = rig.Id == "scout_04" || rig.Id == "light_06";
        if (expedition_ ? extra || rig.Id == "cn171_stranded" : !extra) return false;
        rig.Root->SetTranslation({0, -900, 0});
        rig.Root->RecalcTransform(true);
        return true;
    });
    if (expedition_)
    {
        for (auto& rig : rigs) rig.ConvoyIndex = rig.Id == "scout_04" ? 0 : rig.Id == "light_06" ? 1 : 2;
        std::sort(rigs.begin(), rigs.end(), [](const auto& a, const auto& b) { return a.ConvoyIndex < b.ConvoyIndex; });
    }
}

void NextWanderingGameInstance::StartWork()
{
    auto& book = haul_.Book();
    book.EnableBedSwap();
    semis_ = {};
    focus_ = 0;
    semiCamera_ = false;
    bool ready = true;
    for (int i = 0; i < 2; ++i)
    {
        const auto& rig = levelIndex_.Semi[i];
        if (!rig.Root || !levelIndex_.Legs[i] || rig.Wheels.size() != 4)
        {
            ready = false;
            SPDLOG_ERROR("[NextWandering] S0{} root {} legs {} wheels {}", 4+i, !!rig.Root, !!levelIndex_.Legs[i], rig.Wheels.size());
            continue;
        }
        auto& semi = semis_[i];
        for (int w = 0; w < 4; ++w)
        {
            const auto p = rig.Wheels[w]->Translation();
            semi.Wheels[w] = (p.x < -1.3f ? 0 : 2) + (p.z > 0 ? 1 : 0);
        }
        semi.Pos = rig.Root->WorldTranslation();
        semi.Pos.y = levelIndex_.SampleGroundHeight(semi.Pos.x, semi.Pos.z) + 1.84f;
        semi.Home = semi.Pos;
        semi.Facing = semi.Rot = rig.Root->WorldRotation();
    }
    if (ready) book.EnableSemi(static_cast<int>(convoy_.Count()));
    if (expedition_)
    {
        if (convoy_.Count() != 3) throw std::runtime_error("Missing N-017 rescue vehicle");
        book.BeginExpedition(0, 1, 2);
    }
    book.BeginShift();
    fleetIds_.assign(convoy_.Count(), {});
    garagePresets_.assign(convoy_.Count(), {});
    stations_.assign(convoy_.Count(), "@spawn");
    apronParking_.assign(convoy_.Count(), false);
    resumed_ = false;
    reportSeen_ = false;
    heard_.clear();
    heardSaved_ = false;
    std::set<std::string> unique;
    int first = -1;
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (!convoy_.GetTransporter(i)->Fleet) continue;
        const auto* rig = convoy_.GetTransporter(i);
        if (!rig->ExplicitId || !unique.insert(rig->Id).second)
        {
            PushToast("车辆编号异常，无法恢复班次", 6.0f);
            return;
        }
        fleetIds_[i] = rig->Id;
        if (first < 0) first = i;
    }
    if (first < 0 || !haul_.FindSite(book.GarageSite()))
    {
        PushToast("车队或调度站缺失，原存档未修改", 6.0f);
        return;
    }
    // A stand-alone reader uses the same manifest and inventory as the writer. A paired
    // run must read the actual file and must never repair a missing checkpoint with this fixture.
    if (seedReadTest_ && GetEngine().GetOptions().AgentValidation && !SDL_getenv("NW_TEST_SAVE_SLOT") &&
        !IsAntarcticTake() && store_.Status == ESaveStatus::Empty)
    {
        auto fixture = book;
        fixture.EnableSemi(-1); // Exercise migration from a pre-trailer snapshot.
        for (const char* site : {"relay3", "warehouse", "bridge_w", "warehouse"})
        {
            if (!fixture.Interact(first, site).Ok) return;
        }
        nlohmann::json cars = nlohmann::json::object();
        for (const auto& id : fleetIds_)
        {
            if (!id.empty()) cars[id] = {{"fuel", 315.0f}, {"station", id == fleetIds_[first] ? "warehouse" : "@spawn"}};
        }
        store_.Commit(config_.TakeId(), {{"book", fixture.Snapshot(fleetIds_)}, {"vehicles", cars},
                                       {"active", fleetIds_[first]}, {"reportSeen", false}});
    }
    bool recovered = store_.Status == ESaveStatus::Backup;
    if (const auto* data = store_.Find(config_.TakeId()))
    {
        resumed_ = RestoreWork(*data);
        if (!resumed_ && store_.UseBackup())
        {
            recovered = true;
            if (const auto* previous = store_.Find(config_.TakeId()))
                resumed_ = RestoreWork(*previous);
            if (!resumed_) store_.Status = ESaveStatus::Invalid;
        }
    }
    if (!resumed_)
    {
        playerTruckIdx_ = first;
        if (expedition_)
        {
            stations_[first] = book.GarageSite();
            apronParking_[first] = true;
        }
        else if (!IsAntarcticTake()) stations_[first] = book.ConvoyCargoFrom();
    }

    // Rebuild construction and collision before creating the live truck.
    haul_.UpdateVisuals(GetEngine().GetScene(), GetEngine().GetPhysicsEngine(), false, true, true, 0.0f);
    std::map<std::string, int> slots;
    for (int n = 0; n < static_cast<int>(fleetIds_.size()); ++n)
    {
        const int i = (playerTruckIdx_ + n) % static_cast<int>(fleetIds_.size());
        if (fleetIds_[i].empty() || stations_[i] == "@spawn") continue;
        const auto* marker = haul_.FindSite(stations_[i]);
        if (!marker) continue;
        auto pose = book.IsGarage(marker->Id) && book.BedSwapEnabled()
            ? GaragePose(i, apronParking_[i], marker)
            : StationPose(*marker, slots[marker->Id]++, !IsAntarcticTake());
        pose.Position.y = levelIndex_.SampleGroundHeight(pose.Position.x, pose.Position.z, pose.Position.y);
        convoy_.Park(i, pose);
    }
    if (book.Semi() >= 0)
        for (int i = 0; i < 2; ++i) RestoreSemiPose(i);
    if (!BoardTruck(playerTruckIdx_)) return;
    showControls_ = false;
    cameraHandoff_.Cancel();
    PrimeStory();
    const bool film = StartsWithFilm();
    if (!film) soundscape_.Cue("shiftStart");
    workLive_ = !store_.Blocked();
    if (workLive_)
    {
        UpdateStation();
        SaveWork(true);
    }
    if (!workLive_ || store_.Status == ESaveStatus::Failed)
        PushToast(SaveLabel(), 8.0f);
    else if (recovered)
        PushToast("已从备份恢复班次", 6.0f);
    else if (resumed_)
        PushToast("已恢复班次 · " + (stations_[playerTruckIdx_] == "@spawn" ?
            TruckCode(playerTruckIdx_) : book.SiteName(stations_[playerTruckIdx_])), 4.0f);
    else if (film)
        BeginPrologue(); // its last cut hands over to the scout with the first job's notice
    else if (expedition_)
        hud_.Notify(NextWandering::Ui::ENoticeKind::Info, "南堆场失联 · 侦察车出发", "沿路找到轻卡，停车按 T 检测故障", 8.f);
    else if (IsAntarcticTake())
        PushToast("两翼接力 · 去西翼总库分两趟运环片，按 M 查看路线", 5.0f);
    else
        hud_.Notify(NextWandering::Ui::ENoticeKind::Info, "西桥已断 · 沿东谷绕行",
                    "W 前进  A / D 转向  S 制动  M 全图", 8.0f);
}
