#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/HaulBook.hpp"

#include <algorithm>
#include <fmt/format.h>
#include <nlohmann/json.hpp>

namespace NextWandering
{
    namespace
    {
        const std::vector<FBayItem> kEmptyBay;

        std::string JsonString(const nlohmann::json& j, const char* key, const std::string& fallback = {})
        {
            const auto it = j.find(key);
            return (it != j.end() && it->is_string()) ? it->get<std::string>() : fallback;
        }

        std::vector<std::string> JsonStrings(const nlohmann::json& j, const char* key)
        {
            std::vector<std::string> out;
            if (const auto it = j.find(key); it != j.end() && it->is_array())
            {
                for (const auto& v : *it)
                {
                    if (v.is_string()) out.push_back(v.get<std::string>());
                }
            }
            return out;
        }

        // ["老周", "text"] or ["宋知微", "text", "bell_lamp"] or {"who", "text", "if"}.
        std::vector<FStoryLine> JsonLines(const nlohmann::json& j, const char* key)
        {
            std::vector<FStoryLine> out;
            const auto it = j.find(key);
            if (it == j.end() || !it->is_array()) return out;
            for (const auto& v : *it)
            {
                FStoryLine line;
                if (v.is_array() && v.size() >= 2 && v[0].is_string() && v[1].is_string())
                {
                    line.Who = v[0].get<std::string>();
                    line.Text = v[1].get<std::string>();
                    if (v.size() >= 3 && v[2].is_string()) line.If = v[2].get<std::string>();
                }
                else if (v.is_object())
                {
                    line.Id = JsonString(v, "id");
                    line.Who = JsonString(v, "who");
                    line.Text = JsonString(v, "text");
                    line.If = JsonString(v, "if");
                }
                if (!line.Text.empty()) out.push_back(std::move(line));
            }
            return out;
        }

        std::array<float, 3> JsonVec3(const nlohmann::json& j, const char* key)
        {
            std::array<float, 3> out{};
            if (const auto it = j.find(key); it != j.end() && it->is_array())
            {
                for (size_t i = 0; i < 3 && i < it->size(); ++i)
                {
                    if ((*it)[i].is_number()) out[i] = (*it)[i].get<float>();
                }
            }
            return out;
        }

        bool ParseCargo(const nlohmann::json& c, FCargoTypeDef& def)
        {
            def.Id = JsonString(c, "id");
            def.Name = JsonString(c, "name", def.Id);
            def.Slots = std::max(1, c.value("slots", 1));
            def.Fragile = c.value("fragile", false);
            def.Bulk = c.value("bulk", false);
            def.MassKg = c.value("massKg", def.Slots * 1200.f);
            def.Desc = JsonString(c, "desc");
            def.Hand = c.value("hand", false);
            return def.MassKg > 0 && def.MassKg <= 25000 && !(def.Hand && def.Bulk);
        }

        FSiteDef ParseSite(const nlohmann::json& s)
        {
            FSiteDef def{};
            def.Id = JsonString(s, "id");
            def.Name = JsonString(s, "name", def.Id);
            def.Kind = JsonString(s, "kind");
            def.Code = JsonString(s, "code");
            def.Fuel = s.value("fuel", false);
            def.FuelRequires = JsonString(s, "fuelRequires");
            def.Foot = s.value("foot", false);
            def.Parent = JsonString(s, "parent");
            return def;
        }

        FContractDef ParseContract(const nlohmann::json& c)
        {
            FContractDef def{};
            def.Id = JsonString(c, "id");
            def.Title = JsonString(c, "title", def.Id);
            def.Brief = JsonString(c, "brief");
            def.Reward = JsonString(c, "reward");
            def.System = JsonString(c, "system");
            def.Chapter = JsonString(c, "chapter");
            def.Story = JsonString(c, "story");
            def.Requires = JsonStrings(c, "requires");
            for (const auto& t : c.value("tasks", nlohmann::json::array()))
            {
                FTaskDef task{};
                task.Cargo = JsonString(t, "cargo");
                task.Count = std::max(1, t.value("count", 1));
                task.From = JsonString(t, "from");
                task.To = JsonString(t, "to");
                def.Tasks.push_back(std::move(task));
            }
            if (const auto radio = c.find("radio"); radio != c.end() && radio->is_object())
            {
                def.StartRadio = JsonLines(*radio, "start");
                def.DoneRadio = JsonLines(*radio, "done");
            }
            return def;
        }

        template <class T>
        const T* FindById(const std::vector<T>& list, std::string_view id)
        {
            const auto it = std::find_if(list.begin(), list.end(), [&](const T& item) { return item.Id == id; });
            return it == list.end() ? nullptr : &*it;
        }

        // Every reference must resolve: a typo would otherwise leave a contract that can never finish.
        std::string ValidateContracts(const std::vector<FContractDef>& contracts, const std::vector<FCargoTypeDef>& cargo,
                                      const std::vector<FSiteDef>& sites, const std::vector<FSystemDef>& systems)
        {
            for (const FContractDef& c : contracts)
            {
                if (c.Id.empty() || c.Tasks.empty())
                {
                    return fmt::format("contract '{}' needs an id and at least one task", c.Id);
                }
                if (std::count_if(contracts.begin(), contracts.end(), [&](const FContractDef& o) { return o.Id == c.Id; }) > 1)
                {
                    return fmt::format("contract '{}' is defined twice", c.Id);
                }
                if (!c.System.empty() && !FindById(systems, c.System))
                {
                    return fmt::format("contract '{}' belongs to unknown system '{}'", c.Id, c.System);
                }
                for (const std::string& r : c.Requires)
                {
                    if (!FindById(contracts, r))
                    {
                        return fmt::format("contract '{}' requires unknown contract '{}'", c.Id, r);
                    }
                }
                for (const FTaskDef& t : c.Tasks)
                {
                    const FCargoTypeDef* type = FindById(cargo, t.Cargo);
                    if (!type)
                    {
                        return fmt::format("contract '{}' uses unknown cargo '{}'", c.Id, t.Cargo);
                    }
                    const FSiteDef* from = FindById(sites, t.From);
                    const FSiteDef* to = FindById(sites, t.To);
                    if (!from || !to)
                    {
                        return fmt::format("contract '{}' uses unknown site '{}' / '{}'", c.Id, t.From, t.To);
                    }
                    // Doors are walked to with something in the arms; nothing is picked up there.
                    if (from->Foot || (to->Foot && !type->Hand))
                    {
                        return fmt::format("contract '{}': foot site '{}' only takes hand cargo", c.Id, from->Foot ? t.From : t.To);
                    }
                }
            }
            for (const FSiteDef& s : sites)
            {
                if (!s.FuelRequires.empty() && !FindById(contracts, s.FuelRequires))
                {
                    return fmt::format("site '{}' fuel requires unknown contract '{}'", s.Id, s.FuelRequires);
                }
                if (s.Foot && (s.Fuel || (!s.Parent.empty() && !FindById(sites, s.Parent))))
                {
                    return fmt::format("foot site '{}' has fuel or an unknown parent '{}'", s.Id, s.Parent);
                }
            }
            return {};
        }

        // The shift's required contracts, each listed after everything it requires.
        std::string ValidateRequired(const std::vector<FContractDef>& contracts, const std::vector<std::string>& ids,
                                     std::vector<int>& out)
        {
            out.clear();
            if (ids.empty())
            {
                return "shift requires a non-empty required list";
            }
            for (const std::string& id : ids)
            {
                const FContractDef* def = FindById(contracts, id);
                const int index = def ? static_cast<int>(def - contracts.data()) : -1;
                if (index < 0 || std::find(out.begin(), out.end(), index) != out.end())
                {
                    return "unknown or repeated shift contract: " + id;
                }
                for (const auto& prerequisite : def->Requires)
                {
                    const FContractDef* pre = FindById(contracts, prerequisite);
                    if (!pre || std::find(out.begin(), out.end(), static_cast<int>(pre - contracts.data())) == out.end())
                    {
                        return "shift must list prerequisite earlier: " + prerequisite;
                    }
                }
                out.push_back(index);
            }
            return {};
        }

        // The base contracts as BeginExpedition rewrites them, followed by the expedition's own.
        std::vector<FContractDef> ExpeditionContracts(std::vector<FContractDef> contracts, const FExpeditionDef& expedition)
        {
            for (FContractDef& contract : contracts)
            {
                const auto it = expedition.Overrides.find(contract.Id);
                const auto& extra = it != expedition.Overrides.end() ? it->second.Requires : expedition.DefaultRequires;
                contract.Requires.insert(contract.Requires.end(), extra.begin(), extra.end());
                if (it != expedition.Overrides.end() && !it->second.Brief.empty())
                {
                    contract.Brief = it->second.Brief;
                }
            }
            contracts.insert(contracts.end(), expedition.Contracts.begin(), expedition.Contracts.end());
            return contracts;
        }
    }

    bool FHaulBook::IsGarage(std::string_view siteId) const
    {
        return std::find(garages_.begin(), garages_.end(), siteId) != garages_.end();
    }

    bool FHaulBook::LoadJson(std::string_view text, std::string* error)
    {
        auto fail = [&](const std::string& msg)
        {
            if (error)
            {
                *error = msg;
            }
            return false;
        };

        nlohmann::json root;
        try
        {
            root = nlohmann::json::parse(text.begin(), text.end());
        }
        catch (const std::exception& e)
        {
            return fail(fmt::format("contracts json parse error: {}", e.what()));
        }

        scout_ = light_ = heavy_ = -1;
        semi_ = -1;
        bedSwap_ = false;
        bayCapacity_ = std::max(1, root.value("bayCapacity", 4));
        garageSite_ = JsonString(root, "garage", "garage");
        roadsPath_ = JsonString(root, "roads");
        garages_ = {garageSite_};
        for (auto& id : JsonStrings(root, "garages"))
            if (std::find(garages_.begin(), garages_.end(), id) == garages_.end()) garages_.push_back(std::move(id));
        convoyCargo_.clear();
        convoyCargoFrom_.clear();
        area_ = {};
        if (const auto it = root.find("area"); it != root.end() && it->is_object())
        {
            area_.Code = JsonString(*it, "code", area_.Code);
            area_.Label = JsonString(*it, "label", area_.Label);
            area_.Caption = JsonString(*it, "caption", area_.Caption);
            area_.Title = JsonString(*it, "title", area_.Title);
            area_.SystemsLabel = JsonString(*it, "systemsLabel", area_.SystemsLabel);
            area_.Finale = JsonString(*it, "finale", area_.Finale);
        }
        if (const auto it = root.find("convoyCargo"); it != root.end() && it->is_object())
        {
            convoyCargo_ = JsonString(*it, "type");
            convoyCargoFrom_ = JsonString(*it, "from");
        }
        beaconContracts_ = JsonStrings(root, "beaconContracts");

        cargoTypes_.clear();
        for (const auto& c : root.value("cargo", nlohmann::json::array()))
        {
            FCargoTypeDef def{};
            if (!ParseCargo(c, def)) return fail("invalid cargo mass or a bulk hand cargo: " + def.Id);
            cargoTypes_.push_back(std::move(def));
        }

        sites_.clear();
        for (const auto& s : root.value("sites", nlohmann::json::array()))
        {
            sites_.push_back(ParseSite(s));
        }

        systems_.clear();
        for (const auto& s : root.value("systems", nlohmann::json::array()))
        {
            FSystemDef def{};
            def.Id = JsonString(s, "id");
            def.Name = JsonString(s, "name", def.Id);
            def.Code = JsonString(s, "code");
            systems_.push_back(std::move(def));
        }

        expedition_ = {};
        const auto expedition = root.find("expedition");
        const bool hasExpedition = expedition != root.end() && expedition->is_object();
        if (hasExpedition)
        {
            expedition_.Required = JsonStrings(*expedition, "required");
            expedition_.DefaultRequires = JsonStrings(*expedition, "defaultRequires");
        }

        contracts_.clear();
        for (const auto& c : root.value("contracts", nlohmann::json::array()))
        {
            contracts_.push_back(ParseContract(c));
            if (const auto it = c.find("expedition"); hasExpedition && it != c.end() && it->is_object())
            {
                FExpeditionDef::FOverride entry;
                entry.Requires = it->contains("requires") ? JsonStrings(*it, "requires") : expedition_.DefaultRequires;
                entry.Brief = JsonString(*it, "brief");
                expedition_.Overrides[contracts_.back().Id] = std::move(entry);
            }
        }
        if (const std::string e = ValidateContracts(contracts_, cargoTypes_, sites_, systems_); !e.empty())
        {
            return fail(e);
        }

        if (hasExpedition)
        {
            for (const auto& c : expedition->value("cargo", nlohmann::json::array()))
            {
                FCargoTypeDef def{};
                if (!ParseCargo(c, def)) return fail("invalid expedition cargo: " + def.Id);
                expedition_.Cargo.push_back(std::move(def));
            }
            for (const auto& s : expedition->value("sites", nlohmann::json::array()))
            {
                expedition_.Sites.push_back(ParseSite(s));
            }
            for (const auto& c : expedition->value("contracts", nlohmann::json::array()))
            {
                expedition_.Contracts.push_back(ParseContract(c));
            }
            // Check the content BeginExpedition would build, so a bad entry fails here and not mid-shift.
            auto cargo = cargoTypes_;
            cargo.insert(cargo.end(), expedition_.Cargo.begin(), expedition_.Cargo.end());
            auto sites = sites_;
            sites.insert(sites.end(), expedition_.Sites.begin(), expedition_.Sites.end());
            const auto contracts = ExpeditionContracts(contracts_, expedition_);
            std::vector<int> required;
            std::string e = ValidateContracts(contracts, cargo, sites, systems_);
            if (e.empty() && expedition_.Enabled()) e = ValidateRequired(contracts, expedition_.Required, required);
            for (const auto& [id, entry] : expedition_.Overrides)
            {
                (void)entry;
                if (e.empty() && FindContract(id) < 0) e = "expedition override for unknown contract " + id;
            }
            if (!e.empty())
            {
                return fail("expedition: " + e);
            }
        }

        story_ = {};
        if (const auto it = root.find("story"); it != root.end() && it->is_object())
        {
            story_.Title = JsonString(*it, "title");
            for (const auto& shot : it->value("prologue", nlohmann::json::array()))
            {
                FStoryShot def;
                def.Eye = JsonVec3(shot, "eye");
                def.Target = JsonVec3(shot, "target");
                def.Drift = JsonVec3(shot, "drift");
                def.FovDeg = std::clamp(shot.value("fov", def.FovDeg), 15.0f, 90.0f);
                def.Aperture = std::clamp(shot.value("aperture", def.Aperture), 0.0f, 1.0f);
                def.Caption = JsonString(shot, "caption");
                def.Kicker = JsonString(shot, "kicker");
                def.CountdownHours = std::clamp(shot.value("countdown", 0.0f), 0.0f, 999.0f);
                def.Seconds = std::clamp(shot.value("seconds", 7.0f), 1.0f, 30.0f);
                def.Lines = JsonLines(shot, "lines");
                story_.Prologue.push_back(std::move(def));
            }
            story_.Finale = JsonLines(*it, "finale");
            story_.Epilogue = JsonLines(*it, "epilogue");
        }

        required_.clear();
        shiftActive_ = false;
        if (const auto shift = root.find("shift"); shift != root.end())
        {
            const auto ids = shift->find("required");
            if (ids != shift->end() && ids->is_array() &&
                std::any_of(ids->begin(), ids->end(), [](const nlohmann::json& id) { return !id.is_string(); }))
            {
                return fail("shift required ids must be strings");
            }
            if (const std::string e = ValidateRequired(contracts_, JsonStrings(*shift, "required"), required_); !e.empty())
            {
                required_.clear();
                return fail(e);
            }
        }
        instances_.clear();
        ResetProgress();
        return true;
    }

    int FHaulBook::AddCargoInstance(const std::string& type, const std::string& home, int index)
    {
        FCargoInstance inst{};
        inst.Type = type;
        inst.Home = home;
        inst.Index = index;
        instances_.push_back(std::move(inst));
        ++revision_;
        return static_cast<int>(instances_.size()) - 1;
    }

    void FHaulBook::ResetProgress()
    {
        progress_.assign(contracts_.size(), FContractProgress{});
        for (size_t i = 0; i < contracts_.size(); ++i)
        {
            progress_[i].Delivered.assign(contracts_[i].Tasks.size(), 0);
        }
        for (FCargoInstance& inst : instances_)
        {
            SendHome(inst);
        }
        bays_.clear();
        tow_.fill(-1);
        beds_.clear();
        setups_.clear();
        damage_.clear();
        stock_.clear();
        siteDrops_.assign(sites_.size(), 0);
        RefreshStates(nullptr);
        if (Expedition())
        {
            LoadBulk(scout_, "survey", garageSite_);
            Hit(light_, 100);
            Hit(heavy_, 100);
        }
        resumeTracked_ = tracked_ = -1;
        RecommendNext();
        ++revision_;
    }

    void FHaulBook::LoadBulk(int truck, const std::string& type, const std::string& from)
    {
        const FCargoTypeDef* def = CargoType(type);
        if (!def || !def->Bulk || !Fits(truck, *def))
        {
            return;
        }
        MutableBay(truck).push_back({type, -1, from});
        ++revision_;
    }

    const FCargoTypeDef* FHaulBook::CargoType(std::string_view id) const
    {
        for (const FCargoTypeDef& c : cargoTypes_)
        {
            if (c.Id == id)
            {
                return &c;
            }
        }
        return nullptr;
    }

    const FSiteDef* FHaulBook::Site(std::string_view id) const
    {
        for (const FSiteDef& s : sites_)
        {
            if (s.Id == id)
            {
                return &s;
            }
        }
        return nullptr;
    }

    std::string FHaulBook::SiteName(std::string_view id) const
    {
        const FSiteDef* s = Site(id);
        return s ? s->Name : std::string(id);
    }

    std::string FHaulBook::CargoName(std::string_view id) const
    {
        const FCargoTypeDef* c = CargoType(id);
        return c ? c->Name : std::string(id);
    }

    int FHaulBook::FindContract(std::string_view id) const
    {
        for (size_t i = 0; i < contracts_.size(); ++i)
        {
            if (contracts_[i].Id == id)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    EContractState FHaulBook::State(int contract) const
    {
        return (contract >= 0 && static_cast<size_t>(contract) < progress_.size())
            ? progress_[static_cast<size_t>(contract)].State
            : EContractState::Locked;
    }

    int FHaulBook::Delivered(int contract, int task) const
    {
        if (contract < 0 || static_cast<size_t>(contract) >= progress_.size())
        {
            return 0;
        }
        const std::vector<int>& d = progress_[static_cast<size_t>(contract)].Delivered;
        return (task >= 0 && static_cast<size_t>(task) < d.size()) ? d[static_cast<size_t>(task)] : 0;
    }

    bool FHaulBook::IsDone(std::string_view id) const
    {
        return State(FindContract(id)) == EContractState::Done;
    }

    int FHaulBook::DoneCount() const
    {
        return static_cast<int>(std::count_if(progress_.begin(), progress_.end(),
                                              [](const FContractProgress& p) { return p.State == EContractState::Done; }));
    }

    bool FHaulBook::IsFuelOpen(std::string_view siteId) const
    {
        const FSiteDef* s = Site(siteId);
        return s && s->Fuel && (s->FuelRequires.empty() || IsDone(s->FuelRequires));
    }

    int FHaulBook::ContractForSite(std::string_view siteId) const
    {
        for (int c : ContractOrder()) // tracked first, then the rest in order
        {
            const FContractDef& def = contracts_[static_cast<size_t>(c)];
            for (size_t t = 0; t < def.Tasks.size(); ++t)
            {
                const FTaskDef& task = def.Tasks[t];
                if ((task.From == siteId || task.To == siteId) && Delivered(c, static_cast<int>(t)) < task.Count)
                {
                    return c;
                }
            }
        }
        return -1;
    }

    int FHaulBook::DepotStock(std::string_view siteId, std::string_view cargo) const
    {
        const FCargoTypeDef* type = CargoType(cargo);
        if (type && type->Bulk)
        {
            return -1;
        }
        return static_cast<int>(std::count_if(instances_.begin(), instances_.end(), [&](const FCargoInstance& inst)
        {
            return inst.Type == cargo && inst.Home == siteId && inst.Where == ECargoLocation::Depot;
        }));
    }

    void FHaulBook::BeginExpedition(int scout, int light, int heavy)
    {
        if (Expedition() || scout < 0 || light < 0 || heavy < 0 || required_.empty() || !expedition_.Enabled()) return;
        scout_ = scout;
        light_ = light;
        heavy_ = heavy;
        cargoTypes_.insert(cargoTypes_.end(), expedition_.Cargo.begin(), expedition_.Cargo.end());
        sites_.insert(sites_.end(), expedition_.Sites.begin(), expedition_.Sites.end());
        contracts_ = ExpeditionContracts(std::move(contracts_), expedition_);
        ValidateRequired(contracts_, expedition_.Required, required_); // checked by LoadJson
        ResetProgress();
    }

    bool FHaulBook::Available(int truck) const
    {
        if (!Expedition()) return true;
        return truck == scout_ || (truck == light_ && IsDone("recover_light")) ||
               (truck == heavy_ && IsDone("recover_heavy")) || IsSemi(truck);
    }

    float FHaulBook::Damage(int truck) const
    {
        return truck >= 0 && truck < static_cast<int>(damage_.size()) ? damage_[truck] : 0.f;
    }

    int FHaulBook::Stock(int truck) const
    {
        return truck >= 0 && truck < static_cast<int>(stock_.size()) ? stock_[truck] : 0;
    }

    void FHaulBook::Hit(int truck, float amount)
    {
        if (truck < 0 || !bedSwap_ || amount <= 0.f) return;
        if (truck >= static_cast<int>(damage_.size())) damage_.resize(truck + 1);
        damage_[truck] = std::min(100.f, damage_[truck] + amount);
        ++revision_;
    }

    void FHaulBook::Restock(int truck)
    {
        if (truck < 0) return;
        if (truck >= static_cast<int>(stock_.size())) stock_.resize(truck + 1);
        stock_[truck] = Setup(truck).Repair() ? 100 : Setup(truck).Service() ? 600 : 0;
        ++revision_;
    }

    int FHaulBook::Supply(int source, int target, int liters)
    {
        if (source < 0 || target < 0 || !Available(source) || !Available(target) || !Setup(source).Service()) return 0;
        const bool repair = Setup(source).Repair();
        const int reserve = repair && !Bay(source).empty() ? 60 : 0;
        const int need = repair ? static_cast<int>(std::ceil(Damage(target))) : liters;
        const int used = std::min(Stock(source) - reserve, need);
        if (used <= 0) return 0;
        stock_[source] -= used;
        if (repair) damage_[target] = std::max(0.f, Damage(target) - used);
        ++revision_;
        return used;
    }

    bool FHaulBook::BeginShift()
    {
        shiftActive_ = !required_.empty();
        if (shiftActive_)
        {
            RecommendNext();
        }
        return shiftActive_;
    }

    int FHaulBook::RequiredDone() const
    {
        return shiftActive_ ? static_cast<int>(std::count_if(required_.begin(), required_.end(),
            [this](int index) { return State(index) == EContractState::Done; })) : 0;
    }

    void FHaulBook::RecommendNext()
    {
        if (Expedition() && ShiftComplete())
        {
            tracked_ = -1; // Leave the report clear until the player chooses another job.
            return;
        }
        if (shiftActive_)
        {
            for (int index : required_)
            {
                if (State(index) == EContractState::Active)
                {
                    tracked_ = index;
                    return;
                }
            }
        }
        CycleTracked();
    }

    bool FHaulBook::CanTopUp(int truck, std::string_view site) const
    {
        if (!shiftActive_ || State(tracked_) != EContractState::Active)
        {
            return false;
        }
        const auto& tasks = contracts_[tracked_].Tasks;
        for (size_t i = 0; i < tasks.size(); ++i)
        {
            const auto& task = tasks[i];
            if (task.From == site && Delivered(tracked_, static_cast<int>(i)) + CountInBay(truck, task.Cargo, site) < task.Count &&
                DepotStock(site, task.Cargo) != 0 && Fits(truck, *CargoType(task.Cargo)))
            {
                return true;
            }
        }
        return false;
    }

    void FHaulBook::FinishDetour()
    {
        if (resumeTracked_ < 0) return;
        tracked_ = resumeTracked_;
        resumeTracked_ = -1;
        if (State(tracked_) != EContractState::Active) RecommendNext();
    }

    void FHaulBook::CycleTracked()
    {
        resumeTracked_ = -1;
        const int n = static_cast<int>(contracts_.size());
        for (int step = 1; step <= n; ++step)
        {
            const int idx = ((tracked_ < 0 ? -1 : tracked_) + step + n) % n;
            if (State(idx) == EContractState::Active)
            {
                tracked_ = idx;
                return;
            }
        }
        tracked_ = -1;
    }

    void FHaulBook::SetTracked(int contract)
    {
        if (State(contract) == EContractState::Active)
        {
            resumeTracked_ = -1;
            tracked_ = contract;
        }
    }

    FHaulDestination FHaulBook::Destination(int truck, std::string_view here) const
    {
        if (State(tracked_) != EContractState::Active)
        {
            return {};
        }
        const auto& tasks = contracts_[static_cast<size_t>(tracked_)].Tasks;
        const FCargoTypeDef* front = CargoType(tasks.front().Cargo);
        const bool hand = front && front->Hand;
        if (Expedition() && truck == scout_ && IsDone("recover_light") && !IsDone("recover_heavy") && !hand)
            return {"", light_, false, tasks.front().Cargo};
        if (Setup(truck).Service() && tasks.front().Cargo != "rebuild")
        {
            if (Expedition() && truck != heavy_ && Available(heavy_) && !Setup(heavy_).Service())
                return {"", heavy_, false, tasks.front().Cargo};
            return {garageSite_, -1, false, {}, true};
        }
        if (Setup(truck).Scout() && front && !ScoutCargo(*front) && Available(heavy_))
            return {"", heavy_, false, tasks.front().Cargo};
        FHaulDestination pickup;
        for (size_t i = 0; i < tasks.size(); ++i)
        {
            const auto& task = tasks[i];
            if (Delivered(tracked_, static_cast<int>(i)) >= task.Count)
            {
                continue;
            }
            // Finish loading this stop before sending a partially loaded truck away.
            if (CountInBay(truck, task.Cargo, task.From) > 0)
            {
                if (!here.empty() && here != task.To && CanTopUp(truck, here))
                {
                    return {std::string(here), -1, true};
                }
                return {task.To};
            }
            if (!pickup.Site.empty() || pickup.Carrier >= 0)
            {
                continue;
            }
            if ((shiftActive_ || semi_ >= 0) && DepotStock(task.From, task.Cargo) == 0)
            {
                for (const auto& item : instances_)
                {
                    if (item.Where == ECargoLocation::Truck && item.Truck != Carrier(truck) &&
                        item.Home == task.From && item.Type == task.Cargo)
                    {
                        pickup.Carrier = IsSemi(item.Truck) && Tow(item.Truck - semi_) >= 0 ? Tow(item.Truck - semi_) : item.Truck;
                        pickup.Cargo = task.Cargo;
                        break;
                    }
                }
            }
            if (pickup.Carrier < 0)
            {
                pickup.NeedsFrame = (Setup(truck).Bare || Flatbed(truck) || Saddle(truck)) && CargoType(task.Cargo)->Bulk;
                pickup.Site = pickup.NeedsFrame ? garageSite_ : task.From;
            }
        }
        return pickup;
    }

    const std::vector<FBayItem>& FHaulBook::Bay(int truck) const
    {
        truck = Carrier(truck);
        return (truck >= 0 && static_cast<size_t>(truck) < bays_.size()) ? bays_[static_cast<size_t>(truck)] : kEmptyBay;
    }

    std::vector<FBayItem>& FHaulBook::MutableBay(int truck)
    {
        const size_t idx = static_cast<size_t>(std::max(0, Carrier(truck)));
        if (bays_.size() <= idx)
        {
            bays_.resize(idx + 1);
        }
        if (bays_[idx].empty() && idx < beds_.size() && beds_[idx] == EBed::Legacy)
            beds_[idx] = EBed::Framed;
        return bays_[idx];
    }

    bool FHaulBook::Saddle(int truck) const
    {
        return truck >= 0 && static_cast<size_t>(truck) < beds_.size() && beds_[truck] == EBed::Saddle;
    }

    bool FHaulBook::Couple(int truck, int i)
    {
        if (semi_ < 0 || i < 0 || i > 1 || Tow(i) >= 0 || Towing(truck) || !Saddle(truck) || !Bay(truck).empty()) return false;
        tow_[i] = truck;
        ++revision_;
        return true;
    }

    bool FHaulBook::Uncouple(int truck)
    {
        if (!Towing(truck)) return false;
        tow_[TrailerOf(truck)] = -1;
        ++revision_;
        return true;
    }

    bool FHaulBook::Flatbed(int truck) const
    {
        return truck >= 0 && static_cast<size_t>(truck) < beds_.size() && beds_[truck] == EBed::Flat;
    }

    bool FHaulBook::LegacyLoad(int truck) const
    {
        return truck >= 0 && static_cast<size_t>(truck) < beds_.size() &&
               beds_[truck] == EBed::Legacy && !Bay(truck).empty();
    }

    FTruckSetup FHaulBook::Setup(int truck) const
    {
        auto setup = truck >= 0 && static_cast<size_t>(truck) < setups_.size() ? setups_[truck] : FTruckSetup{};
        if (truck >= 0 && truck == scout_) setup.Chassis = EChassis::Scout;
        if (truck >= 0 && truck == light_) setup.Chassis = EChassis::Light;
        return setup;
    }

    bool FHaulBook::FitSetup(int truck, bool flat, FTruckSetup setup, bool saddle)
    {
        setup.Chassis = Setup(truck).Chassis;
        if (!Available(truck) || (setup.Scout() && (flat || saddle || setup.Bare || setup.Service()))) return false;
        if (setup.Service() && (flat || saddle || setup.Bare)) return false;
        if (setup.Bare && (flat || saddle)) return false;
        if (IsSemi(truck) || Towing(truck) || (saddle && (semi_ < 0 || flat))) return false;
        if (!bedSwap_ || truck < 0 || !Bay(truck).empty()) return false;
        if (static_cast<size_t>(truck) >= beds_.size()) beds_.resize(truck + 1);
        if (static_cast<size_t>(truck) >= setups_.size()) setups_.resize(truck + 1);
        const bool changed = setups_[truck].Module != setup.Module;
        setups_[truck] = setup;
        if (changed) Restock(truck);
        beds_[truck] = saddle ? EBed::Saddle : flat ? EBed::Flat : EBed::Framed;
        ++revision_;
        return true;
    }

    int FHaulBook::CargoSlots(int truck, const FCargoTypeDef& cargo) const
    {
        return cargo.Bulk ? BayCapacity(truck) : cargo.Slots;
    }

    bool FHaulBook::ScoutCargo(const FCargoTypeDef& cargo) const
    {
        // The scout's roof box takes the patrol kit, instruments and anything carried by hand.
        return cargo.Hand || cargo.Id == "survey" || cargo.Id == "spares" || cargo.Id == "survey_kit";
    }

    bool FHaulBook::Fits(int truck, const FCargoTypeDef& cargo) const
    {
        const auto setup = Setup(truck);
        if (!Available(truck)) return false;
        if (cargo.Id == "rebuild") return setup.Repair() && Stock(truck) >= 60 && Bay(truck).empty();
        if (setup.Service() || (setup.Scout() && !ScoutCargo(cargo)))
            return false;
        return !setup.Bare && !LegacyLoad(truck) && !(cargo.Bulk && (Flatbed(truck) || Saddle(truck) || IsSemi(truck))) &&
               BayUsedSlots(truck) + CargoSlots(truck, cargo) <= BayCapacity(truck);
    }

    int FHaulBook::BayUsedSlots(int truck) const
    {
        int used = 0;
        for (const FBayItem& item : Bay(truck))
        {
            const FCargoTypeDef* def = CargoType(item.Type);
            used += def ? CargoSlots(truck, *def) : 1;
        }
        return used;
    }

    float FHaulBook::SlotCenter(int carrier, int slot, int slots) const
    {
        if (Setup(carrier).Scout()) return -2.f;
        const bool trailer = IsSemi(carrier);
        const float pitch = trailer ? 2.7f : 5.48f / std::max(1, BayCapacity(carrier));
        const float front = trailer ? 7.45f + 2.7f * (carrier - Semi()) : 0.62f;
        return front - pitch * (slot + 0.5f * slots);
    }

    FPayload FHaulBook::Payload(int carrier) const
    {
        FPayload load;
        // A hitched tractor carries the pin reaction through the joint, never a second copy of the cargo.
        if (carrier < 0 || Towing(carrier)) return load;
        const auto setup = Setup(carrier);
        if (setup.Service())
        {
            // Reserved rebuild parts are already counted in the service inventory.
            load.Add(setup.Repair() ? 1480.f + Stock(carrier) * 8.f : 970.f + Stock(carrier) * 0.84f, -1.94f, 1.04f);
            return load;
        }
        int slot = 0;
        for (const auto& item : Bay(carrier))
        {
            const auto* cargo = CargoType(item.Type);
            if (!cargo) continue;
            const int span = CargoSlots(carrier, *cargo);
            const float offset = IsSemi(carrier) ? (carrier - Semi()) * 1.35f : 0.f;
            load.Add(cargo->MassKg, SlotCenter(carrier, slot, span) - offset,
                     cargo->Bulk && !setup.Scout() ? 1.28f : span > 1 ? 0.78f : 0.97f);
            slot += span;
        }
        return load;
    }

    float FHaulBook::BayLoadFactor(int truck) const
    {
        // Original four-slot truck is the payload reference, independent of fitted deck.
        float load = Flatbed(truck) ? -0.10f : 0.0f;
        for (const auto& item : Bay(truck))
        {
            if (const auto* cargo = CargoType(item.Type))
                load += Setup(truck).Scout() ? 0.12f : cargo->Bulk ? 1.0f : static_cast<float>(cargo->Slots) / bayCapacity_;
        }
        return std::clamp(load, -0.10f, 1.0f);
    }

    bool FHaulBook::BayHas(int truck, std::string_view type) const
    {
        return CountInBay(truck, type) > 0;
    }

    int FHaulBook::CountInBay(int truck, std::string_view type, std::string_view from) const
    {
        const std::vector<FBayItem>& bay = Bay(truck);
        return static_cast<int>(std::count_if(bay.begin(), bay.end(), [&](const FBayItem& item)
        {
            return item.Type == type && (from.empty() || item.From == from);
        }));
    }

    float FHaulBook::FragileIntegrity(int truck) const
    {
        float worst = 100.0f;
        for (const FBayItem& item : Bay(truck))
        {
            const FCargoTypeDef* def = CargoType(item.Type);
            if (def && def->Fragile && item.Instance >= 0)
            {
                worst = std::min(worst, instances_[static_cast<size_t>(item.Instance)].Integrity);
            }
        }
        return worst;
    }

    bool FHaulBook::HasFragile(int truck) const
    {
        for (const FBayItem& item : Bay(truck))
        {
            const FCargoTypeDef* def = CargoType(item.Type);
            if (def && def->Fragile)
            {
                return true;
            }
        }
        return false;
    }

    bool FHaulBook::IsComplete(int contract) const
    {
        const FContractDef& def = contracts_[static_cast<size_t>(contract)];
        for (size_t t = 0; t < def.Tasks.size(); ++t)
        {
            if (Delivered(contract, static_cast<int>(t)) < def.Tasks[t].Count)
            {
                return false;
            }
        }
        return true;
    }

    void FHaulBook::RefreshStates(std::vector<std::string>* newlyDone)
    {
        // Iterate to a fixed point: finishing one contract can unlock the next.
        bool changed = true;
        while (changed)
        {
            changed = false;
            for (size_t i = 0; i < contracts_.size(); ++i)
            {
                FContractProgress& p = progress_[i];
                if (p.State == EContractState::Locked)
                {
                    const bool ready = std::all_of(contracts_[i].Requires.begin(), contracts_[i].Requires.end(),
                                                   [&](const std::string& r) { return IsDone(r); });
                    if (ready)
                    {
                        p.State = EContractState::Active;
                        changed = true;
                    }
                }
                if (p.State == EContractState::Active && IsComplete(static_cast<int>(i)))
                {
                    p.State = EContractState::Done;
                    if (newlyDone)
                    {
                        newlyDone->push_back(contracts_[i].Id);
                    }
                    changed = true;
                }
            }
        }
    }

    std::vector<int> FHaulBook::ContractOrder() const
    {
        std::vector<int> order;
        if (State(tracked_) == EContractState::Active)
        {
            order.push_back(tracked_);
        }
        for (int i = 0; i < static_cast<int>(contracts_.size()); ++i)
        {
            if (i != tracked_ && State(i) == EContractState::Active)
            {
                order.push_back(i);
            }
        }
        return order;
    }

    void FHaulBook::SendHome(FCargoInstance& inst)
    {
        inst.Where = ECargoLocation::Depot;
        inst.Truck = -1;
        inst.Site.clear();
        inst.DropIndex = 0;
        inst.Integrity = 100.0f;
    }

    FHaulResult FHaulBook::Interact(int truck, const std::string& siteId, bool dryRun)
    {
        if (!Available(truck)) return {};
        if (const FSiteDef* site = Site(siteId); site && site->Foot)
        {
            FHaulResult result{};
            result.Message = "门口只能步行送达 · E 下车，到车尾按 T 取货";
            return result;
        }
        if (Setup(truck).Bare)
        {
            FHaulResult result{};
            result.Message = "裸车架没有货位 · 请先安装货斗或牵引座";
            return result;
        }
        if (semi_ >= 0 && (IsSemi(truck) || (Saddle(truck) && !Towing(truck))))
        {
            FHaulResult result{};
            result.Message = "牵引座没有货位 · 请先挂接半挂车";
            return result;
        }
        // Deliver first, then load one more item; only when this depot has nothing left to hand out does
        // T give the truck's cargo back (a full bay just says so, so a double press never undoes a load).
        if (FHaulResult r = TryUnload(truck, siteId, dryRun); r.Ok)
        {
            return r;
        }
        bool full = false;
        FHaulResult load = TryLoad(truck, siteId, dryRun, &full);
        if (load.Ok || full)
        {
            return load;
        }
        // Nothing to hand over here, but something aboard only a walk can deliver: say how.
        if (const int item = HandItem(truck); item >= 0)
        {
            load.Message = fmt::format("{}要步行送到{} · E 下车，到车尾按 T 取货",
                                       CargoName(instances_[static_cast<size_t>(item)].Type),
                                       SiteName(HandTarget(truck, item)));
            return load;
        }
        if (bedSwap_) return load;
        if (FHaulResult r = TryReturn(truck, siteId, dryRun); r.Ok)
        {
            return r;
        }
        return load;
    }

    FHaulResult FHaulBook::TryUnload(int truck, const std::string& siteId, bool dryRun, int onlyInstance)
    {
        FHaulResult res{};
        res.Action = EHaulAction::Unload;
        std::vector<std::string> names;
        std::vector<FBayItem> keep;
        std::vector<FContractProgress> progress = progress_; // deliver against a copy so dry runs stay pure
        const std::vector<int> order = ContractOrder();

        std::string partial;
        for (const FBayItem& item : Bay(truck))
        {
            bool delivered = false;
            if (onlyInstance != -2 && item.Instance != onlyInstance)
            {
                keep.push_back(item);
                continue;
            }
            for (int c : order)
            {
                const FContractDef& def = contracts_[static_cast<size_t>(c)];
                for (size_t t = 0; t < def.Tasks.size() && !delivered; ++t)
                {
                    const FTaskDef& task = def.Tasks[t];
                    int& done = progress[static_cast<size_t>(c)].Delivered[t];
                    if (task.Cargo == item.Type && task.From == item.From && task.To == siteId && done < task.Count)
                    {
                        ++done;
                        if (bedSwap_ && task.Count > 1)
                            partial = fmt::format(" · {}/{}", done, task.Count);
                        delivered = true;
                    }
                }
                if (delivered)
                {
                    break;
                }
            }
            if (!delivered)
            {
                keep.push_back(item);
                continue;
            }
            names.push_back(CargoName(item.Type));
            if (res.Cargo.empty()) res.Cargo = item.Type;
            if (!dryRun && item.Instance >= 0)
            {
                FCargoInstance& inst = instances_[static_cast<size_t>(item.Instance)];
                inst.Where = ECargoLocation::Delivered;
                inst.Truck = -1;
                inst.Site = siteId;
                for (size_t s = 0; s < sites_.size(); ++s)
                {
                    if (sites_[s].Id == siteId)
                    {
                        inst.DropIndex = siteDrops_[s]++;
                    }
                }
            }
        }
        if (names.empty())
        {
            res.Message = fmt::format("{} 不收本车的货", SiteName(siteId));
            return res;
        }

        res.Ok = true;
        std::string list;
        for (const std::string& n : names)
        {
            list += (list.empty() ? "" : "、") + n;
        }
        res.Message = fmt::format("卸货：{}，交付{}{}", list, SiteName(siteId), partial);
        if (!dryRun)
        {
            if (Setup(truck).Repair() && Stock(truck) >= 60) stock_[truck] -= 60;
            progress_ = std::move(progress);
            MutableBay(truck) = std::move(keep);
            RefreshStates(&res.Completed);
            for (const auto& id : res.Completed)
            {
                if (Expedition() && id == "recover_light") damage_[light_] = 0.f;
                if (Expedition() && id == "recover_heavy") damage_[heavy_] = 0.f;
            }
            if (State(tracked_) != EContractState::Active)
            {
                if (resumeTracked_ >= 0) FinishDetour();
                else RecommendNext();
            }
            ++revision_;
        }
        return res;
    }

    FHaulResult FHaulBook::CompleteForTest(std::string_view id)
    {
        FHaulResult res{};
        const int c = FindContract(id);
        if (State(c) != EContractState::Active)
        {
            res.Message = fmt::format("合同 {} 不在进行中", id);
            return res;
        }
        const FContractDef& def = contracts_[static_cast<size_t>(c)];
        FContractProgress& p = progress_[static_cast<size_t>(c)];
        for (size_t t = 0; t < def.Tasks.size(); ++t)
        {
            const FTaskDef& task = def.Tasks[t];
            int missing = task.Count - p.Delivered[t];
            for (FCargoInstance& inst : instances_)
            {
                if (missing <= 0) break;
                if (inst.Where != ECargoLocation::Depot || inst.Type != task.Cargo || inst.Home != task.From) continue;
                inst.Where = ECargoLocation::Delivered;
                inst.Site = task.To;
                for (size_t s = 0; s < sites_.size(); ++s)
                {
                    if (sites_[s].Id == task.To) inst.DropIndex = siteDrops_[s]++;
                }
                --missing;
            }
            p.Delivered[t] = task.Count;
        }
        RefreshStates(&res.Completed);
        if (State(tracked_) != EContractState::Active)
        {
            if (resumeTracked_ >= 0) FinishDetour();
            else RecommendNext();
        }
        ++revision_;
        res.Ok = true;
        res.Action = EHaulAction::Unload;
        res.Message = fmt::format("[test] 完成合同 {}", def.Title);
        return res;
    }

    FHaulResult FHaulBook::ReturnAt(int truck, const std::string& siteId)
    {
        auto result = TryReturn(truck, siteId, false);
        if (!result.Ok) result.Message = "请回原装货站退货";
        return result;
    }

    FHaulResult FHaulBook::TryReturn(int truck, const std::string& siteId, bool dryRun)
    {
        FHaulResult res{};
        res.Action = EHaulAction::Return;
        std::vector<FBayItem> keep;
        std::string list;
        for (const FBayItem& item : Bay(truck))
        {
            const bool home = item.Instance >= 0 ? instances_[static_cast<size_t>(item.Instance)].Home == siteId
                                                 : item.From == siteId;
            if (!home)
            {
                keep.push_back(item);
                continue;
            }
            list += (list.empty() ? "" : "、") + CargoName(item.Type);
            if (!dryRun && item.Instance >= 0)
            {
                SendHome(instances_[static_cast<size_t>(item.Instance)]);
            }
        }
        if (list.empty())
        {
            return res;
        }
        res.Ok = true;
        res.Message = fmt::format("退回仓库：{}", list);
        if (!dryRun)
        {
            MutableBay(truck) = std::move(keep);
            if (siteId == "stranded") FinishDetour();
            ++revision_;
        }
        return res;
    }

    FHaulResult FHaulBook::TryLoad(int truck, const std::string& siteId, bool dryRun, bool* outFull)
    {
        FHaulResult res{};
        res.Action = EHaulAction::Load;
        bool full = false;
        bool wrongBed = false;
        bool outOfStock = false;
        bool handWaiting = false;
        for (int c : ContractOrder())
        {
            const FContractDef& def = contracts_[static_cast<size_t>(c)];
            for (size_t t = 0; t < def.Tasks.size(); ++t)
            {
                const FTaskDef& task = def.Tasks[t];
                if (task.From != siteId)
                {
                    continue;
                }
                // A parcel for someone's door is an errand the player takes on: it rides only with its
                // contract tracked, so loading supplies here never fills the bay with other people's post.
                if (CargoType(task.Cargo)->Hand && c != tracked_)
                {
                    handWaiting = handWaiting || task.Count > Delivered(c, static_cast<int>(t));
                    continue;
                }
                const int need = task.Count - Delivered(c, static_cast<int>(t)) - CountInBay(truck, task.Cargo, task.From);
                if (need <= 0)
                {
                    continue;
                }
                const FCargoTypeDef* type = CargoType(task.Cargo);
                if (type->Bulk && (Flatbed(truck) || Saddle(truck)))
                {
                    wrongBed = true;
                    continue;
                }
                if (task.Cargo == "rebuild" && !Fits(truck, *type))
                {
                    res.Message = "轻卡驶入 02 车位 · K 改装维修斗 · O 补满零件";
                    return res;
                }
                if (!Fits(truck, *type))
                {
                    full = true;
                    continue;
                }
                int instance = -1;
                if (!type->Bulk)
                {
                    for (size_t i = 0; i < instances_.size(); ++i)
                    {
                        const FCargoInstance& inst = instances_[i];
                        if (inst.Type == task.Cargo && inst.Home == siteId && inst.Where == ECargoLocation::Depot)
                        {
                            instance = static_cast<int>(i);
                            break;
                        }
                    }
                    if (instance < 0)
                    {
                        outOfStock = true;
                        continue;
                    }
                }
                res.Ok = true;
                res.Cargo = task.Cargo;
                res.Message = fmt::format("装货：{}（{}，送往{}）", type->Name, def.Title, SiteName(task.To));
                if (!dryRun)
                {
                    MutableBay(truck).push_back({task.Cargo, instance, siteId});
                    // A deliberate pickup at the rescue site takes a detour. Never
                    // change navigation during the HUD's dry-run or a shared depot load.
                    if (Expedition() && def.Id == "stranded_core" && tracked_ != c)
                    {
                        resumeTracked_ = tracked_;
                        tracked_ = c;
                    }
                    if (instance >= 0)
                    {
                        FCargoInstance& inst = instances_[static_cast<size_t>(instance)];
                        inst.Where = ECargoLocation::Truck;
                        inst.Truck = Carrier(truck);
                    }
                    ++revision_;
                }
                return res;
            }
        }
        if (outFull)
        {
            *outFull = full;
        }
        res.Message = LegacyLoad(truck) ? "旧货斗仅可交付或按 U 退货"
                      : wrongBed ? "散料需带框斗 · 前往" + SiteName(garageSite_) + "按 K 改装"
                      : full ? fmt::format("余位不足（{}/{}）", BayUsedSlots(truck), BayCapacity(truck))
                      : outOfStock ? std::string("仓库里暂时没有这批货")
                      : handWaiting ? fmt::format("{}有待送的手提件 · J 或 M 追踪那份委托后再装", SiteName(siteId))
                                    : fmt::format("{} 没有进行中合同要取的货", SiteName(siteId));
        return res;
    }

    std::string FHaulBook::HandTarget(int truck, int instance) const
    {
        const auto& bay = Bay(truck);
        const auto item = std::find_if(bay.begin(), bay.end(), [&](const FBayItem& b) { return b.Instance == instance; });
        const FCargoTypeDef* type = item == bay.end() || instance < 0 ? nullptr : CargoType(item->Type);
        if (!type || !type->Hand)
        {
            return {};
        }
        for (int c : ContractOrder())
        {
            const FContractDef& def = contracts_[static_cast<size_t>(c)];
            for (size_t t = 0; t < def.Tasks.size(); ++t)
            {
                const FTaskDef& task = def.Tasks[t];
                const FSiteDef* to = Site(task.To);
                if (task.Cargo == item->Type && task.From == item->From && to && to->Foot &&
                    Delivered(c, static_cast<int>(t)) < task.Count)
                {
                    return task.To;
                }
            }
        }
        return {};
    }

    int FHaulBook::HandItem(int truck) const
    {
        for (int c : ContractOrder()) // the tracked contract's parcel first
        {
            const FContractDef& def = contracts_[static_cast<size_t>(c)];
            for (const FTaskDef& task : def.Tasks)
            {
                for (const FBayItem& item : Bay(truck))
                {
                    if (item.Instance >= 0 && item.Type == task.Cargo && item.From == task.From &&
                        HandTarget(truck, item.Instance) == task.To)
                    {
                        return item.Instance;
                    }
                }
            }
        }
        return -1;
    }

    int FHaulBook::HandPending(int truck) const
    {
        const auto& bay = Bay(truck);
        return static_cast<int>(std::count_if(bay.begin(), bay.end(), [&](const FBayItem& item)
        {
            return !HandTarget(truck, item.Instance).empty();
        }));
    }

    FHaulResult FHaulBook::HandDeliver(int truck, int instance, const std::string& siteId, bool dryRun)
    {
        const FSiteDef* site = Site(siteId);
        if (!Available(truck) || instance < 0 || !site || !site->Foot || HandTarget(truck, instance) != siteId)
        {
            FHaulResult res{};
            res.Action = EHaulAction::Unload;
            res.Message = fmt::format("{} 不收这件货", SiteName(siteId));
            return res;
        }
        FHaulResult res = TryUnload(truck, siteId, dryRun, instance);
        if (res.Ok)
        {
            res.Message = fmt::format("送达：{}，交到{}", CargoName(res.Cargo), SiteName(siteId));
        }
        return res;
    }

    int FHaulBook::ReturnTruckCargo(int truck)
    {
        std::vector<FBayItem>& bay = MutableBay(truck);
        const int count = static_cast<int>(bay.size());
        for (const FBayItem& item : bay)
        {
            if (item.Instance >= 0)
            {
                SendHome(instances_[static_cast<size_t>(item.Instance)]);
            }
        }
        bay.clear();
        if (count > 0)
        {
            ++revision_;
        }
        return count;
    }

    float FHaulBook::ShockDamage(float deltaV, float deltaSeconds)
    {
        const float accel = deltaV / std::max(1.0e-4f, deltaSeconds);
        if (accel <= 28.0f || deltaV <= 3.5f)
        {
            return 0.0f;
        }
        return std::min(12.0f, (accel - 28.0f) * 0.35f);
    }

    FHaulResult FHaulBook::ApplyShock(int truck, float damage)
    {
        FHaulResult res{};
        if (damage <= 0.0f)
        {
            return res;
        }
        std::vector<FBayItem>& bay = MutableBay(truck);
        std::vector<FBayItem> keep;
        for (const FBayItem& item : bay)
        {
            const FCargoTypeDef* def = CargoType(item.Type);
            if (!def || !def->Fragile || item.Instance < 0)
            {
                keep.push_back(item);
                continue;
            }
            FCargoInstance& inst = instances_[static_cast<size_t>(item.Instance)];
            inst.Integrity = std::max(0.0f, inst.Integrity - damage * ((Flatbed(truck) || Towing(truck)) ? 1.25f : 1.0f));
            res.Ok = true;
            if (inst.Integrity <= 0.0f)
            {
                res.Message = fmt::format("{} 撞毁了！{} 已重新备货", def->Name, SiteName(inst.Home));
                if (item.Type == "flint_core") FinishDetour();
                SendHome(inst);
                continue;
            }
            keep.push_back(item);
        }
        if (res.Ok)
        {
            bay = std::move(keep);
            ++revision_;
        }
        return res;
    }
}
