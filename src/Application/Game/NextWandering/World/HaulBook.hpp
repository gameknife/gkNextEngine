#pragma once

#include "Engine/Common/CoreMinimal.hpp"

#include "Application/Game/NextWandering/Vehicle/TruckSetup.hpp"

#include <nlohmann/json_fwd.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace NextWandering
{
    struct FCargoTypeDef
    {
        std::string Id;
        std::string Name;
        int Slots = 1;
        bool Fragile = false;
        // Bulk cargo has no scene prop: unlimited at its source, shown as the hopper ore load.
        bool Bulk = false;
        float MassKg = 0.f;
        // What the cargo is and whose it is: the contract card and the load notice read it.
        std::string Desc;
        // Small enough to carry: it rides in the bay like any prop, and the suit takes it off the
        // truck to walk it to a foot-only site (a door the trucks cannot reach).
        bool Hand = false;
    };

    struct FSiteDef
    {
        std::string Id;
        std::string Name;
        std::string Kind; // map icon category: shaft, yard, depot, relay, power, bridge, wreck, observatory, tanker, town, camp, glacier, tower; S-1: muck, spoil, lift, thaw, survey
        std::string Code; // short English code shown beside the name (RELAY-3)
        bool Fuel = false;
        // Contract that must be done before the fuel point opens (empty = always open).
        std::string FuelRequires;
        // A door reached on foot only: trucks never stand in its ring, the suit delivers hand cargo there.
        bool Foot = false;
        std::string Parent; // the truck site the door belongs to (map grouping and hints)
    };

    // One line of the story: a radio call, a subtitle, a finale report. If names a contract that must be
    // done for the line to be said (finale lines about side work).
    struct FStoryLine
    {
        std::string Id;  // voice-over clip id (assets/sounds/nextwandering/vo/<Id>.wav)
        std::string Who; // empty = narration
        std::string Text;
        std::string If;
    };

    // One shot of the opening exposition: SCAD coordinates (x east, y north) with z above the ground
    // there (or above 0 outside the terrain); the eye moves by Drift over the shot.
    struct FStoryShot
    {
        std::array<float, 3> Eye{};
        std::array<float, 3> Target{};
        std::array<float, 3> Drift{};
        std::string Caption;      // the place card
        std::string Kicker;       // the small line above the card
        float CountdownHours = 0; // a clock counting down on the card instead (0: none)
        float Seconds = 7.0f;
        float FovDeg = 42.0f;
        float Aperture = 0.0f;
        std::vector<FStoryLine> Lines;
    };

    // contracts.json "story": what frames the contracts of the work area.
    struct FStoryDef
    {
        std::string Title;
        std::vector<FStoryShot> Prologue; // first time a new shift starts
        std::vector<FStoryLine> Finale;   // the shift's required contracts are done
        std::vector<FStoryLine> Epilogue; // every contract is done
    };

    // The work area the contracts belong to, as the map console names it (contracts.json "area").
    struct FAreaDef
    {
        std::string Code = "N-017";                  // progress block: "<Label>" + percent
        std::string Label = "N-017 保障";
        std::string Caption = "N-017 STAGING AREA";  // area card caption
        std::string Title = "N-017 行星发动机保障区";
        std::string SystemsLabel = "保障区系统";
        std::string Finale = "全部系统恢复后，N-017 转入点火准备。";
    };

    // A system of the work area (fuel supply, east grid...) that contracts restore.
    struct FSystemDef
    {
        std::string Id;
        std::string Name;
        std::string Code; // FLINT SUPPLY
    };

    struct FTaskDef
    {
        std::string Cargo;
        int Count = 1;
        std::string From;
        std::string To;
    };

    struct FContractDef
    {
        std::string Id;
        std::string Title;
        std::string Brief;
        std::string Reward;
        std::string System; // FSystemDef id; empty = none
        std::vector<std::string> Requires;
        std::vector<FTaskDef> Tasks;
        std::string Chapter; // "第一章 · 雪线"
        std::string Story;   // the short read: why this run matters and to whom
        std::vector<FStoryLine> StartRadio; // when the contract first opens
        std::vector<FStoryLine> DoneRadio;  // when it is delivered
    };

    // contracts.json "expedition": the scout-first fleet's extra content (BeginExpedition).
    struct FExpeditionDef
    {
        std::vector<FCargoTypeDef> Cargo;
        std::vector<FSiteDef> Sites;
        std::vector<FContractDef> Contracts;
        std::vector<std::string> Required;
        std::vector<std::string> DefaultRequires; // added to every base contract without its own entry
        struct FOverride
        {
            std::vector<std::string> Requires;
            std::string Brief;
        };
        std::map<std::string, FOverride> Overrides; // by base contract id
        bool Enabled() const { return !Required.empty(); }
    };

    enum class EContractState : uint8_t
    {
        Locked,
        Active,
        Done,
    };

    enum class ECargoLocation : uint8_t
    {
        Depot,
        Truck,
        Delivered,
    };

    // One cargo prop placed in the scene (nw_cargo). Bulk cargo has none.
    struct FCargoInstance
    {
        std::string Type;
        std::string Home;
        int Index = 0;
        ECargoLocation Where = ECargoLocation::Depot;
        int Truck = -1;
        std::string Site;
        int DropIndex = 0;
        float Integrity = 100.0f;
    };

    struct FBayItem
    {
        std::string Type;
        int Instance = -1; // index into Instances(); -1 for bulk
        std::string From;
    };

    enum class EHaulAction : uint8_t
    {
        None,
        Load,
        Unload,
        Return,
    };

    struct FHaulDestination
    {
        std::string Site;
        int Carrier = -1; // instead of a site when another truck holds the remaining stock
        bool TopUp = false;
        std::string Cargo; // cargo id aboard Carrier
        bool NeedsFrame = false;
    };

    struct FHaulResult
    {
        bool Ok = false;
        EHaulAction Action = EHaulAction::None;
        std::string Message;
        std::vector<std::string> Completed; // contract ids completed by this action
        std::string Cargo; // the (first) cargo type loaded or unloaded
    };

    // Contract, cargo and truck-bay bookkeeping for a haul map (one contracts.json per long take). Pure logic (no engine types)
    // so the rules are unit tested directly; FHaulWorld binds it to scene nodes.
    class FHaulBook
    {
    public:
        bool LoadJson(std::string_view text, std::string* error = nullptr);

        int AddCargoInstance(const std::string& type, const std::string& home, int index);
        // Contracts back to their initial state, every prop home, every bay empty.
        void ResetProgress();
        void LoadBulk(int truck, const std::string& type, const std::string& from);

        // Empty truck IDs denote non-playable scene vehicles. Import commits only after all checks pass.
        nlohmann::json Snapshot(const std::vector<std::string>& fleet) const;
        bool Restore(const nlohmann::json& data, const std::vector<std::string>& fleet);

        // ---- definitions ----
        void EnableBedSwap() { bedSwap_ = true; }
        void BeginExpedition(int scout, int light, int heavy);
        bool Expedition() const { return scout_ >= 0; }
        bool Available(int truck) const;
        int Scout() const { return scout_; }
        int Light() const { return light_; }
        int Heavy() const { return heavy_; }
        float Damage(int truck) const;
        int Stock(int truck) const;
        void Hit(int truck, float amount);
        int Supply(int source, int target, int liters);
        void Restock(int truck);
        bool BedSwapEnabled() const { return bedSwap_; }
        void EnableSemi(int index) { semi_ = index; }
        int Semi(int i = 0) const { return semi_ < 0 ? -1 : semi_ + i; }
        bool IsSemi(int id) const { return semi_ >= 0 && id >= semi_ && id < semi_ + 2; }
        int Tow(int i) const { return tow_[i]; }
        int TrailerOf(int truck) const
        {
            if (truck < 0) return -1;
            return truck == tow_[0] ? 0 : truck == tow_[1] ? 1 : -1;
        }
        static constexpr float TrailerTare(int index) { return 5200.f + 900.f * index; }
        bool Towing(int truck) const { return TrailerOf(truck) >= 0; }
        int Carrier(int truck) const { return Towing(truck) ? Semi(TrailerOf(truck)) : truck; }
        bool Saddle(int truck) const;
        bool Couple(int truck, int i = 0);
        bool Uncouple(int truck);
        bool Flatbed(int truck) const;
        const char* BedName(int truck) const
        {
            if (!bedSwap_) return "货舱";
            if (Towing(truck) || IsSemi(truck)) return "半挂";
            if (Setup(truck).Scout()) return "侦察箱";
            if (Setup(truck).Service()) return Setup(truck).Repair() ? "维修斗" : "油罐斗";
            if (Setup(truck).Bare) return "裸车架";
            if (Saddle(truck)) return "牵引";
            return LegacyLoad(truck) ? "旧斗" : Flatbed(truck) ? "平板" : "带框";
        }
        bool LegacyLoad(int truck) const;
        FTruckSetup Setup(int truck) const;
        bool FitSetup(int truck, bool flat, FTruckSetup setup, bool saddle = false);
        bool FitBed(int truck, bool flat) { auto setup = Setup(truck); setup.Bare = false; return FitSetup(truck, flat, setup); }
        int BayCapacity(int truck) const
        {
            if (IsSemi(Carrier(truck))) return 4 + Carrier(truck) - semi_;
            if (Setup(truck).Scout() || Setup(truck).Repair()) return 1;
            if (Setup(truck).Service() || Setup(truck).Bare || Saddle(truck)) return 0;
            return bedSwap_ && !LegacyLoad(truck) ? 2 : bayCapacity_;
        }
        FPayload Payload(int carrier) const;
        float SlotCenter(int carrier, int slot, int slots) const;
        int CargoSlots(int truck, const FCargoTypeDef& cargo) const;
        bool Fits(int truck, const FCargoTypeDef& cargo) const;
        FHaulResult ReturnAt(int truck, const std::string& siteId);
        bool CanReturnAt(int truck, const std::string& siteId) { return TryReturn(truck, siteId, true).Ok; }
        // Tests only (nw.testComplete): finish an active contract at once, its cargo moved from the
        // depot straight to the drop site, as if every task were delivered.
        FHaulResult CompleteForTest(std::string_view id);
        // The main garage: fleet bays, workshop (K) and the default station.
        const std::string& GarageSite() const { return garageSite_; }
        // Every site a rescue can bring a truck or the suit back to, main garage first.
        const std::vector<std::string>& Garages() const { return garages_; }
        // The map's road network for route guidance (asset path); empty = the hand-made turn tables.
        const std::string& RoadsPath() const { return roadsPath_; }
        bool IsGarage(std::string_view siteId) const;
        const std::string& ConvoyCargo() const { return convoyCargo_; }
        const std::string& ConvoyCargoFrom() const { return convoyCargoFrom_; }
        const std::vector<std::string>& BeaconContracts() const { return beaconContracts_; }
        const FAreaDef& Area() const { return area_; }
        const std::vector<FContractDef>& Contracts() const { return contracts_; }
        const std::vector<FSiteDef>& Sites() const { return sites_; }
        const std::vector<FSystemDef>& Systems() const { return systems_; }
        const FStoryDef& Story() const { return story_; }
        const FCargoTypeDef* CargoType(std::string_view id) const;
        const FSiteDef* Site(std::string_view id) const;
        std::string SiteName(std::string_view id) const;
        std::string CargoName(std::string_view id) const;
        int FindContract(std::string_view id) const;

        // ---- contract state ----
        EContractState State(int contract) const;
        int Delivered(int contract, int task) const;
        bool IsDone(std::string_view id) const;
        int DoneCount() const;
        bool BeginShift();
        int RequiredCount() const { return shiftActive_ ? static_cast<int>(required_.size()) : 0; }
        int RequiredDone() const;
        // The contract is on this shift's main line (shift.required).
        bool IsRequired(int contract) const
        {
            return shiftActive_ && std::find(required_.begin(), required_.end(), contract) != required_.end();
        }
        bool ShiftComplete() const { return shiftActive_ && RequiredDone() == RequiredCount(); }
        bool CanTopUp(int truck, std::string_view site) const;
        bool IsFuelOpen(std::string_view siteId) const;
        // Contract the map's "设为目标" tracks for a site: the tracked one if it still needs the site
        // (as pickup or drop), else the first active contract that does; -1 when none.
        int ContractForSite(std::string_view siteId) const;
        // Props of this cargo type waiting at their home depot (bulk: -1, unlimited).
        int DepotStock(std::string_view siteId, std::string_view cargo) const;

        int Tracked() const { return tracked_; }
        void CycleTracked();
        void SetTracked(int contract);
        FHaulDestination Destination(int truck, std::string_view here = {}) const;
        std::string NextStop(int truck) const { return Destination(truck).Site; }

        // ---- cargo ----
        const std::vector<FCargoInstance>& Instances() const { return instances_; }
        const std::vector<FBayItem>& Bay(int truck) const;
        int BayUsedSlots(int truck) const;
        float BayLoadFactor(int truck) const;
        bool BayHas(int truck, std::string_view type) const;
        // Lowest integrity of the fragile cargo on the truck; 100 when it carries none.
        float FragileIntegrity(int truck) const;
        bool HasFragile(int truck) const;

        // T delivers first, then loads. Only demo mode allows implicit return at the depot.
        // dryRun only describes what would happen (HUD prompt).
        FHaulResult Interact(int truck, const std::string& siteId, bool dryRun = false);
        // ---- hand cargo (the suit carries it from a parked truck to a foot-only site) ----
        // Prop the suit would take off this truck: a hand item an active contract sends to a foot site
        // (the tracked contract first); -1 when none.
        int HandItem(int truck) const;
        // Foot site the hand prop is going to (empty when no active contract wants it).
        std::string HandTarget(int truck, int instance) const;
        // Deliver one carried prop at a foot site; it leaves the truck's bay only here.
        FHaulResult HandDeliver(int truck, int instance, const std::string& siteId, bool dryRun = false);
        // Hand items in the truck's bay that only a walk can deliver.
        int HandPending(int truck) const;

        // Recovery to the garage: props go back to their depots, bulk is dumped.
        int ReturnTruckCargo(int truck);
        // Hard impact on the truck: chips fragile cargo; a destroyed item goes back to its depot.
        FHaulResult ApplyShock(int truck, float damage);
        // Integrity damage of one frame's velocity change: only hard knocks (> 28 m/s^2 and > 3.5 m/s) count.
        static float ShockDamage(float deltaV, float deltaSeconds);

        // Bumped on every state change so the scene only re-applies visibility when needed.
        uint64_t Revision() const { return revision_; }

    private:
        struct FContractProgress
        {
            EContractState State = EContractState::Locked;
            std::vector<int> Delivered;
        };

        std::vector<FBayItem>& MutableBay(int truck);
        void RefreshStates(std::vector<std::string>* newlyDone);
        void RecommendNext();
        bool IsComplete(int contract) const;
        int CountInBay(int truck, std::string_view type, std::string_view from = {}) const;
        std::vector<int> ContractOrder() const;
        FHaulResult TryUnload(int truck, const std::string& siteId, bool dryRun, int onlyInstance = -2);
        bool ScoutCargo(const FCargoTypeDef& cargo) const;
        FHaulResult TryReturn(int truck, const std::string& siteId, bool dryRun);
        FHaulResult TryLoad(int truck, const std::string& siteId, bool dryRun, bool* outFull);
        void SendHome(FCargoInstance& inst);

        int bayCapacity_ = 4;
        std::string garageSite_ = "garage";
        std::vector<std::string> garages_{"garage"};
        std::string roadsPath_;
        std::string convoyCargo_;
        std::string convoyCargoFrom_;
        std::vector<std::string> beaconContracts_;
        FAreaDef area_{};
        std::vector<FCargoTypeDef> cargoTypes_;
        std::vector<FSiteDef> sites_;
        std::vector<FContractDef> contracts_;
        std::vector<FSystemDef> systems_;
        FStoryDef story_{};
        FExpeditionDef expedition_{};

        std::vector<FContractProgress> progress_;
        std::vector<FCargoInstance> instances_;
        std::vector<std::vector<FBayItem>> bays_;
        std::vector<int> siteDrops_; // delivered-prop count per site (parallel to sites_)
        int tracked_ = -1;
        int resumeTracked_ = -1;
        void FinishDetour();
        std::vector<int> required_;
        int scout_ = -1, light_ = -1, heavy_ = -1;
        std::vector<float> damage_;
        std::vector<int> stock_;
        bool bedSwap_ = false;
        int semi_ = -1;
        std::array<int, 2> tow_{-1, -1};
        enum class EBed { Framed, Flat, Legacy, Saddle };
        std::vector<EBed> beds_;
        std::vector<FTruckSetup> setups_;
        bool shiftActive_ = false;
        uint64_t revision_ = 1;
    };
}
