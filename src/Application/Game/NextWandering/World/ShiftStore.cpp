#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/ShiftStore.hpp"
#include "Application/Game/NextWandering/World/HaulBook.hpp"

#include <fstream>
#include <map>
#include <set>

namespace NextWandering
{
    namespace
    {
        using SaveJson = nlohmann::json;
        using SaveStatus = FShiftStore::EStatus;

        SaveJson CargoKey(const FCargoInstance& item)
        {
            return {item.Home, item.Type, item.Index};
        }

        SaveJson TaskKey(const FContractDef& contract, const FTaskDef& task)
        {
            return {contract.Id, task.Cargo, task.From, task.To};
        }

        // Detect partial writes and accidental edits, including to the inactive area.
        uint32_t Checksum(const SaveJson& data)
        {
            uint32_t value = 2166136261u;
            for (unsigned char byte : data.dump())
            {
                value = (value ^ byte) * 16777619u;
            }
            return value;
        }

        SaveStatus ReadShift(const std::filesystem::path& path, SaveJson& data)
        {
            std::error_code ec;
            if (!std::filesystem::exists(path, ec))
            {
                return ec ? SaveStatus::Invalid : SaveStatus::Empty;
            }
            if (std::filesystem::file_size(path, ec) > 4 * 1024 * 1024 || ec)
            {
                return SaveStatus::Invalid;
            }
            std::ifstream file(path, std::ios::binary);
            if (!file) return SaveStatus::Invalid;
            const std::string bytes((std::istreambuf_iterator<char>(file)), {});
            if (file.bad() || bytes.find('\0') != std::string::npos) return SaveStatus::Invalid;
            auto root = SaveJson::parse(bytes, nullptr, false);
            if (!root.is_object() || !root.contains("version") || !root["version"].is_number_integer())
                return SaveStatus::Invalid;
            if (root["version"].is_number_unsigned() && root["version"].get<uint64_t>() > 1)
                return SaveStatus::Newer;
            const auto& payload = root["data"];
            if (root["version"] != 1 || !payload.is_object() || !payload.contains("last") ||
                !payload.at("last").is_string() || !payload.contains("areas") || !payload.at("areas").is_object() ||
                root["checksum"] != Checksum(payload))
                return SaveStatus::Invalid;
            const auto& areas = payload.at("areas");
            if (!areas.contains(payload.at("last").get<std::string>())) return SaveStatus::Invalid;
            for (const auto& [id, area] : areas.items())
            {
                if ((id != "surface" && id != "antarctic") || !area.is_object() ||
                    !area.contains("book") || !area.contains("vehicles") || !area.contains("active"))
                    return SaveStatus::Invalid;
            }
            data = payload;
            return SaveStatus::Ready;
        }
    }

    void FShiftStore::Open(const std::filesystem::path& directory)
    {
        *this = {};
        directory_ = directory;
        if (directory.empty()) return; // In-memory validation session.
        Status = ReadShift(directory / "shift.json", data_);
        if (Status == EStatus::Invalid || Status == EStatus::Empty)
        {
            const auto backup = ReadShift(directory / "shift.bak", data_);
            if (backup == EStatus::Ready)
            {
                useBackup_ = true;
                Status = EStatus::Backup;
            }
            else if (backup != EStatus::Empty)
            {
                Status = backup;
            }
        }
    }

    bool FShiftStore::Reset()
    {
        if (!directory_.empty())
        {
            std::error_code ec;
            for (const char* name : {"shift.json", "shift.bak", "shift.tmp", "backup.tmp"})
            {
                const auto path = directory_ / name;
                ec.clear();
                std::filesystem::remove(path, ec);
                if (ec || std::filesystem::exists(path, ec))
                {
                    Status = EStatus::Failed;
                    return false;
                }
            }
        }
        data_ = SaveJson::object();
        useBackup_ = false;
        Status = EStatus::Empty;
        return true;
    }

    bool FShiftStore::UseBackup()
    {
        if (!useBackup_ && !directory_.empty() && Status == EStatus::Ready &&
            ReadShift(directory_ / "shift.bak", data_) == EStatus::Ready)
        {
            useBackup_ = true;
            Status = EStatus::Backup;
            return true;
        }
        Status = EStatus::Invalid;
        return false;
    }

    const SaveJson* FShiftStore::Find(const std::string& take) const
    {
        if (!data_.contains("areas")) return nullptr;
        const auto& areas = data_.at("areas");
        return areas.contains(take) ? &areas.at(take) : nullptr;
    }

    bool FShiftStore::Commit(const std::string& take, const SaveJson& state)
    {
        if (Blocked() || (take != "surface" && take != "antarctic")) return false;
        SaveJson next = data_;
        next["last"] = take;
        next["areas"][take] = state;
        if (!directory_.empty() && (next != data_ || useBackup_ || Status == EStatus::Failed))
        {
            Status = EStatus::Failed;
            std::error_code ec;
            std::filesystem::create_directories(directory_, ec);
            if (ec) return false;
            const auto file = directory_ / "shift.json";
            const auto temp = directory_ / "shift.tmp";
            const auto backup = directory_ / "shift.bak";
            const auto copy = directory_ / "backup.tmp";
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out << SaveJson{{"version", 1}, {"checksum", Checksum(next)}, {"data", next}}.dump(2);
            out.close();
            SaveJson check;
            if (!out || ReadShift(temp, check) != EStatus::Ready || check != next) return false;

            // Never rotate a damaged primary over the only usable backup.
            if (!useBackup_)
            {
                const auto previous = ReadShift(file, check);
                if (previous == EStatus::Ready && check == data_)
                {
                    std::filesystem::copy_file(file, copy, std::filesystem::copy_options::overwrite_existing, ec);
                    if (ec || ReadShift(copy, check) != EStatus::Ready || check != data_) return false;
                    std::filesystem::rename(copy, backup, ec);
                    if (ec) return false;
                }
                else if (previous != EStatus::Empty || !data_.empty()) return false;
            }
            std::filesystem::rename(temp, file, ec);
            if (ec) return false;
        }
        data_ = std::move(next);
        useBackup_ = false;
        Status = EStatus::Ready;
        return true;
    }

    SaveJson FHaulBook::Snapshot(const std::vector<std::string>& trucks) const
    {
        auto fleet = trucks;
        if (semi_ >= 0) fleet.insert(fleet.end(), {"S04", "S05"});
        SaveJson setups = SaveJson::object();
        SaveJson beds = SaveJson::object();
        SaveJson tasks = SaveJson::array(), props = SaveJson::array(), bays = SaveJson::object();
        for (size_t c = 0; c < contracts_.size(); ++c)
        {
            const auto& contract = contracts_[c];
            for (size_t t = 0; t < contract.Tasks.size(); ++t)
                tasks.push_back({TaskKey(contract, contract.Tasks[t]), progress_[c].Delivered[t]});
        }
        for (const auto& item : instances_)
        {
            props.push_back({{"key", CargoKey(item)}, {"integrity", item.Integrity},
                             {"site", item.Site}, {"drop", item.DropIndex},
                             {"truck", item.Truck < 0 ? "" : fleet.at(item.Truck)}});
        }
        for (size_t i = 0; i < fleet.size(); ++i)
        {
            if (fleet[i].empty()) continue;
            const int truck = static_cast<int>(i);
            if (bedSwap_) beds[fleet[i]] = Setup(truck).Bare ? "bare" : Saddle(truck) ? "saddle" : LegacyLoad(truck) ? "legacy" : Flatbed(truck) ? "flat" : "framed";
            if (bedSwap_)
            {
                const auto setup = Setup(truck);
                setups[fleet[i]] = {{"engine", setup.Heavy ? "heavy" : "stock"}, {"tires", setup.TireId()},
                                    {"module", setup.ModuleId()}, {"stock", Stock(truck)}, {"damage", Damage(truck)},
                                    {"lamps", setup.Lamps}, {"guard", setup.Guard}, {"rack", setup.Rack}};
            }
            auto& bay = bays[fleet[i]] = SaveJson::array();
            if (Towing(truck)) continue; // the trailer owns these props
            for (const auto& item : Bay(truck))
            {
                bay.push_back({item.From, item.Type, item.Instance < 0 ? -1 : instances_.at(item.Instance).Index});
            }
        }
        SaveJson snapshot = {{"tasks", tasks}, {"props", props}, {"bays", bays},
                {"tracked", tracked_ < 0 ? "" : contracts_[tracked_].Id}};
        if (resumeTracked_ >= 0) snapshot["resumeTracked"] = contracts_[resumeTracked_].Id;
        if (bedSwap_)
        {
            snapshot["beds"] = std::move(beds);
            snapshot["setups"] = std::move(setups);
        }
        if (semi_ >= 0)
            for (int tow : tow_) snapshot["semiTow"].push_back(tow < 0 ? "" : fleet.at(tow));
        return snapshot;
    }

    bool FHaulBook::Restore(const SaveJson& data, const std::vector<std::string>& trucks)
    {
        try
        {
            FHaulBook next = *this;
            next.ResetProgress();
            // Restore cargo exclusively from the snapshot, including the patrol starter kit.
            next.bays_.clear();
            auto fleet = trucks;
            if (data.contains("semiTow"))
            {
                if (semi_ < 0 || semi_ != static_cast<int>(fleet.size()) || !data.contains("beds")) return false;
                fleet.insert(fleet.end(), {"S04", "S05"});
            }
            std::map<SaveJson, int> counts, expected, actual;
            std::set<SaveJson> sources, savedSources;
            // Contracts the save has never heard of (added to contracts.json after it was written) start
            // fresh, and their props stay at home; a contract the save knows only in part is corruption.
            bool fresh = false;
            const auto& tasks = data.at("tasks");
            if (!tasks.is_array()) return false;
            for (const auto& entry : tasks)
            {
                if (!entry.is_array() || entry.size() != 2 || !entry.at(1).is_number_integer() ||
                    entry.at(1) < 0 || entry.at(1) > INT_MAX || !counts.emplace(entry.at(0), entry.at(1).get<int>()).second)
                    return false;
            }
            for (size_t c = 0; c < contracts_.size(); ++c)
            {
                const auto& contract = contracts_[c];
                const auto known = std::count_if(contract.Tasks.begin(), contract.Tasks.end(),
                    [&](const FTaskDef& task) { return counts.contains(TaskKey(contract, task)); });
                if (known == 0)
                {
                    fresh = true;
                    for (const auto& task : contract.Tasks) sources.insert(SaveJson::array({task.From, task.Cargo}));
                    continue;
                }
                for (size_t t = 0; t < contract.Tasks.size(); ++t)
                {
                    const auto& task = contract.Tasks[t];
                    auto it = counts.find(TaskKey(contract, task));
                    if (it == counts.end() || it->second > task.Count) return false;
                    savedSources.insert(SaveJson::array({task.From, task.Cargo}));
                    next.progress_[c].Delivered[t] = it->second;
                    if (!CargoType(task.Cargo)->Bulk && it->second)
                        expected[{task.From, task.Cargo, task.To}] += it->second;
                    sources.insert(SaveJson::array({task.From, task.Cargo}));
                    counts.erase(it);
                }
            }
            if (!counts.empty()) return false;
            next.RefreshStates(nullptr);
            for (const auto& p : next.progress_)
                if (p.State == EContractState::Locked && std::any_of(p.Delivered.begin(), p.Delivered.end(), [](int n) { return n > 0; }))
                    return false;
            const auto tracked = data.at("tracked").get<std::string>();
            next.tracked_ = FindContract(tracked);
            next.resumeTracked_ = tracked == "stranded_core" ? FindContract(data.value("resumeTracked", "")) : -1;
            if (next.State(next.resumeTracked_) != EContractState::Active) next.resumeTracked_ = -1;
            if (tracked.empty() ? !(next.Expedition() && next.ShiftComplete()) && next.DoneCount() != static_cast<int>(contracts_.size()) && !fresh
                                : next.State(next.tracked_) != EContractState::Active)
                return false;
            if (tracked.empty()) next.RecommendNext(); // a finished save with new contracts to offer

            const auto& bays = data.at("bays");
            if (!bays.is_object()) return false;
            const bool oldSave = !data.contains("beds");
            if (!oldSave && (!bedSwap_ || !data.at("beds").is_object() || data.at("beds").size() != bays.size()))
                return false;
            if (bedSwap_) next.beds_.resize(fleet.size());
            if (data.contains("setups"))
            {
                const auto& setups = data.at("setups");
                if (oldSave || !setups.is_object() || setups.size() != bays.size()) return false;
                next.setups_.resize(fleet.size());
                next.stock_.resize(fleet.size());
                next.damage_.resize(fleet.size());
                for (size_t i = 0; i < fleet.size(); ++i)
                {
                    if (fleet[i].empty()) continue;
                    const auto& parts = setups.at(fleet[i]);
                    auto& setup = next.setups_[i];
                    if (parts.at("engine") == "heavy") setup.Heavy = true;
                    else if (parts.at("engine") != "stock") return false;
                    const auto module = parts.value("module", "none");
                    if (module == "repair") setup.Module = EModule::Repair;
                    else if (module == "tank") setup.Module = EModule::Tank;
                    else if (module != "none") return false;
                    next.damage_[i] = parts.value("damage", 0.f);
                    next.stock_[i] = parts.value("stock", 0);
                    if (!(next.damage_[i] >= 0 && next.damage_[i] <= 100) || next.stock_[i] < 0 ||
                        next.stock_[i] > (setup.Repair() ? 100 : setup.Service() ? 600 : 0)) return false;
                    if (setup.Service() && (IsSemi(static_cast<int>(i)) || next.Setup(static_cast<int>(i)).Scout())) return false;
                    setup.Lamps = parts.value("lamps", false);
                    setup.Guard = parts.value("guard", false);
                    setup.Rack = parts.value("rack", false);
                    if (parts.at("tires") == "snow") setup.Tire = ETire::Snow;
                    else if (parts.at("tires") == "studded") setup.Tire = ETire::Studded;
                    else if (parts.at("tires") != "road") return false;
                }
            }
            std::map<SaveJson, int> props;
            for (size_t i = 0; i < instances_.size(); ++i)
                if (!props.emplace(CargoKey(instances_[i]), static_cast<int>(i)).second) return false;
            std::set<std::string> ids;
            for (int truck = 0; truck < static_cast<int>(fleet.size()); ++truck)
            {
                const auto& id = fleet[truck];
                if (id.empty()) continue;
                if (!ids.insert(id).second) return false;
                const auto& bay = bays.at(id);
                if (!bay.is_array() || bay.size() > static_cast<size_t>(IsSemi(truck) ? BayCapacity(truck) : bayCapacity_)) return false;
                for (const auto& key : bay)
                {
                    if (!key.is_array() || key.size() != 3 || !key.at(2).is_number_integer()) return false;
                    const auto from = key.at(0).get<std::string>();
                    const auto type = key.at(1).get<std::string>();
                    const auto* def = CargoType(type);
                    if (!def || !sources.contains(SaveJson::array({from, type}))) return false;
                    int index = -1;
                    if (def->Bulk)
                    {
                        if (key.at(2) != -1) return false;
                    }
                    else
                    {
                        auto it = props.find(key);
                        if (it == props.end()) return false;
                        index = it->second;
                        auto& item = next.instances_[index];
                        if (item.Truck != -1) return false;
                        item.Where = ECargoLocation::Truck;
                        item.Truck = truck;
                    }
                    next.MutableBay(truck).push_back({type, index, from});
                }
                if (bedSwap_)
                {
                    const int used = next.BayUsedSlots(truck);
                    const auto bed = oldSave ? std::string(used > 2 ? "legacy" : "framed")
                                             : data.at("beds").at(id).get<std::string>();
                    const auto setup = next.Setup(truck);
                    if ((IsSemi(truck) || setup.Service() || setup.Scout()) && bed != "framed") return false;
                    if (!next.Available(truck) && !bay.empty()) return false;
                    for (const auto& item : next.Bay(truck))
                    {
                        if (item.Type == "rebuild" && (!setup.Repair() || next.Stock(truck) < 60)) return false;
                        if (setup.Service() && item.Type != "rebuild") return false;
                        if (setup.Scout() && item.Instance < 0 && item.Type != "survey" && item.Type != "spares") return false;
                    }
                    if (bed == "bare" && bay.empty() && data.contains("setups"))
                        next.setups_.at(truck).Bare = true;
                    else if (bed == "saddle" && !IsSemi(truck) && data.contains("semiTow") && bay.empty())
                        next.beds_[truck] = EBed::Saddle;
                    else if (bed == "legacy" && !bay.empty()) next.beds_[truck] = EBed::Legacy;
                    else if (bed == "flat") next.beds_[truck] = EBed::Flat;
                    else if (bed != "framed") return false;
                    for (const auto& item : next.Bay(truck))
                        if (item.Instance < 0 && (IsSemi(truck) || bed != "framed" || bay.size() != 1)) return false;
                }
                if (next.BayUsedSlots(truck) > next.BayCapacity(truck)) return false;
            }
            if (ids.size() != bays.size() || ids.empty()) return false;
            std::map<std::string, std::set<int>> drops;
            const auto& list = data.at("props");
            if (!list.is_array()) return false;
            for (const auto& saved : list)
            {
                auto it = props.find(saved.at("key"));
                if (it == props.end()) return false;
                auto& item = next.instances_[it->second];
                props.erase(it);
                if (saved.at("truck") != (item.Truck < 0 ? "" : fleet[item.Truck])) return false;
                item.Integrity = saved.at("integrity").get<float>();
                item.Site = saved.at("site").get<std::string>();
                if (!saved.at("drop").is_number_integer() || saved.at("drop") < 0 || saved.at("drop") > INT_MAX)
                    return false;
                item.DropIndex = saved.at("drop").get<int>();
                const auto* def = CargoType(item.Type);
                if (!def || def->Bulk || !(item.Integrity > 0 && item.Integrity <= 100) ||
                    (!def->Fragile && item.Integrity != 100)) return false;
                if (item.Site.empty())
                {
                    if (item.DropIndex || (item.Truck < 0 && item.Integrity != 100)) return false;
                    continue;
                }
                if (item.Truck >= 0 || !drops[item.Site].insert(item.DropIndex).second) return false;
                item.Where = ECargoLocation::Delivered;
                ++actual[{item.Home, item.Type, item.Site}];
            }
            for (const auto& [key, index] : props)
            {
                // Unsaved props must belong to new content only; they wait at home.
                const auto& item = next.instances_[index];
                if (savedSources.contains(SaveJson::array({item.Home, item.Type})) || item.Truck >= 0) return false;
            }
            if (expected != actual) return false;
            for (size_t s = 0; s < sites_.size(); ++s)
            {
                const auto& stack = drops[sites_[s].Id];
                next.siteDrops_[s] = static_cast<int>(stack.size());
                if (!stack.empty() && *stack.rbegin() != next.siteDrops_[s] - 1) return false;
            }
            if (data.contains("semiTow"))
            {
                const auto& tow = data.at("semiTow");
                if (!tow.is_array() || tow.size() != 2) return false;
                for (int i = 0; i < 2; ++i)
                {
                    const auto id = tow.at(i).get<std::string>();
                    if (id.empty()) continue;
                    const auto it = std::find(trucks.begin(), trucks.end(), id);
                    if (it == trucks.end() || !next.Couple(static_cast<int>(it - trucks.begin()), i)) return false;
                }
            }
            *this = std::move(next);
            return true;
        }
        catch (const SaveJson::exception&)
        {
            return false;
        }
    }
}
