#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/World/HaulWorld.hpp"
#include "Application/Game/NextWandering/World/SurfaceQuery.hpp"

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Runtime/Components/TerrainComponent.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"
#include "Engine/Utilities/FileHelper.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <fmt/format.h>

namespace NextWandering
{
    namespace
    {
        // CN171 hopper in hull space (SCAD local: x forward, z up): 4 slots from the cab backwards.
        constexpr float kBedFloorZ = 1.79f;
        // Structures that are not there yet are parked this far below the map (colliders included).
        constexpr float kHiddenDepth = 400.0f;

        // Sparse road centres in N-017 authoring coordinates (east, north). Only named
        // junctions are shown in the chase view. Unnamed bends shape the map line.
        struct FTurn
        {
            float East;
            float North;
            const char* Label = nullptr;
        };

        // Prefer the tyre/load recommendation at shared endpoints. Once the driver
        // commits to a branch, project onto that road, including after a warp or reload.
        float LaneDistance(glm::vec2 pos, std::span<const FTurn> line)
        {
            float best = 1.e9f;
            for (size_t i = 1; i < line.size(); ++i)
            {
                const glm::vec2 a(line[i-1].East, line[i-1].North);
                const glm::vec2 edge = glm::vec2(line[i].East, line[i].North) - a;
                const float t = glm::clamp(glm::dot(pos-a, edge) / glm::dot(edge, edge), 0.f, 1.f);
                best = std::min(best, glm::length(pos - a - edge*t));
            }
            return best;
        }

        void GuideRoad(FHaulHud& hud, const glm::vec3& ground, std::string_view contract,
                        std::string_view stop, bool bridgeOpen, bool expedition, FTruckSetup setup, float kg)
        {
            const glm::vec2 pos(ground.x, -ground.z);
            hud.GullyWarning = !bridgeOpen && std::abs(pos.x + 301.0f) < 65.0f &&
                               pos.y > -110.0f && pos.y < 132.0f && stop != "bridge_w";
            if (!hud.HasTarget || hud.TargetInRange)
            {
                return;
            }

            static constexpr FTurn east[] = {
                {168,-300}, {222,-284}, {268,-266,"东谷入口 · 向东北"}, {296,-240}, {312,-206},
                {336,-182}, {372,-178}, {398,-166,"谷口 · 沿弯道向北"}, {410,-138}, {392,-72},
                {398,-34}, {430,46,"东线电塔 · 继续向北"}, {444,128}, {430,168,"油罐车岔口 · 向西北"},
                {402,196}, {372,214}, {336,222}, {300,240}, {246,300}, {226,326}, {200,336}
            };
            static constexpr FTurn industry[] = {
                {200,336}, {110,350,"高架传送带 · 向西"}, {-20,352}, {-140,340},
                {-178,322}, {-201,301,"仓库岔口 · 向北"}, {-212,349}
            };
            static constexpr FTurn worksite[] = {
                {-212,349}, {-201,301,"厂区出口 · 向西南"}, {-240,262}, {-258,226}, {-268,184},
                {-276,140}, {-292,99,"西脊岔口 · 直行向南"}, {-300,52}
            };
            static constexpr FTurn returnForBeam[] = {
                {-300,52}, {-292,99,"向北返回仓库"}, {-276,140}, {-268,184}, {-258,226},
                {-240,262}, {-201,301,"仓库岔口 · 向北"}, {-212,349}
            };
            static constexpr FTurn south[] = {
                {-300,52}, {-301,-2,"新钢桥 · 向南过桥"}, {-290,-80}, {-300,-118}, {-296,-160},
                {-270,-232}, {-252,-262,"湖区岔口 · 向东"}, {-222,-282}, {-186,-292},
                {-170,-293,"地表站入口 · 向南"}, {-182,-334}
            };
            static constexpr FTurn ridge[] = {
                {-182,-334}, {-170,-293,"西线入口 · 向西"}, {-222,-282}, {-252,-262}, {-270,-232},
                {-296,-160}, {-300,-118}, {-290,-80}, {-300,-6,"新钢桥 · 向北过桥"},
                {-300,52}, {-291,99,"西脊岔口 · 向西上山"}, {-375,137}, {-423,147},
                {-464,161,"冰河浅滩 · 低挡通过"}, {-500,161}, {-530,199}, {-565,232},
                {-623,254,"山顶回头弯 · 向南"}, {-640,249}, {-635,230}, {-598,196}
            };
            static constexpr FTurn reload[] = {
                {-182,-334}, {-140,-315}, {-30,-315,"堆场南道 · 向东重装火石矿"}, {96,-315}, {168,-300}
            };

            std::span<const FTurn> road;
            if (contract == "patrol" || contract == "recover_light")
            {
                static constexpr FTurn outbound[] = {{-182,-334},{-170,-293,"堆场路 · 向东"},{-45,-292}};
                static constexpr FTurn inbound[] = {{-45,-292},{-170,-293,"升降井入口 · 向南"},{-182,-334}};
                road = stop == "garage" ? std::span<const FTurn>(inbound) : std::span<const FTurn>(outbound);
                hud.RouteHint = stop == "garage" ? "回升降井按 T 领取零件" : "靠近失联轻卡停稳按 T";
            }
            else if (contract == "recover_heavy")
            {
                static constexpr FTurn rescue[] = {{-182,-334},{-140,-315},{96,-315},{168,-300},
                    {222,-284},{268,-266,"东谷入口 · 向东北"},{296,-240},{312,-206},
                    {336,-182},{372,-178},{398,-166,"谷口 · 右转进抢修点"},{452,-146}};
                if (stop == "stranded")
                {
                    road = rescue;
                    hud.RouteHint = "沿东谷送大修组件 · 靠近重卡按 T";
                }
                else
                {
                    static constexpr FTurn backToBase[] = {{200,336},{246,300},{300,240},{372,214},{430,168},
                        {444,128},{430,46},{398,-34},{392,-72},{410,-138},{398,-166},{336,-182},{312,-206},
                        {268,-266},{168,-300},{96,-315},{-140,-315},{-182,-334}};
                    road = backToBase;
                    hud.RouteHint = "回 02 车位按 K · 9 安装维修斗";
                }
            }
            else if (contract == "stranded_core" && stop == "relay3")
            {
                road = std::span<const FTurn>(east).subspan(7);
                hud.RouteHint = "易碎点火芯 · 沿东线向北送至 3 号中继台";
            }
            else if (contract == "first_flint")
            {
                if (stop == "loader")
                {
                    road = reload;
                    hud.RouteHint = "到装车站停稳，按 T 重装火石矿";
                }
                else
                {
                    road = east;
                    hud.RouteHint = "沿东谷绕行，油罐车处转向西北";
                }
            }
            else if (contract == "west_bridge")
            {
                if (stop == "warehouse")
                {
                    if (pos.x < -190 && pos.y > 18 && pos.y < 300)
                    {
                        road = returnForBeam;
                        hud.GullyWarning = false;
                        hud.RouteHint = "向北返回仓库取钢梁";
                    }
                    else
                    {
                        road = industry;
                        hud.RouteHint = "沿矿坑北侧向西，进仓库装钢梁";
                    }
                }
                else
                {
                    road = worksite;
                    hud.RouteHint = "断桥北岸停车交付，切勿下沟";
                }
            }
            else if (contract == "ridge_station")
            {
                if (stop == "garage")
                {
                    road = south;
                    hud.RouteHint = "南下取电池和给养各一件";
                }
                else
                {
                    road = ridge;
                    hud.RouteHint = "沿西脊山路到观测站";
                }
            }
            if (road.empty())
            {
                return;
            }

            std::vector<FTurn> selected;
            const bool west = road.data() == ridge;
            const bool reverse = contract == "recover_heavy" && stop != "stranded";
            if (expedition && (west || road.data() == east || contract == "recover_heavy"))
            {
                static constexpr FTurn snow[] = {{268,-266},{296,-240},{312,-206,"深雪近路 · 提前切低挡"},
                    {336,-182},{372,-178},{398,-166}};
                static constexpr FTurn freight[] = {{268,-266},{320,-270,"黄桩主路 · 蓝桩冰面"},
                    {378,-262},{417,-240,"工业路 · 弯前减速"},{422,-210},{414,-185},{398,-166}};
                static constexpr FTurn ice[] = {{268,-266},{320,-270,"蓝桩冰面 · 提前减速"},
                    {350,-249},{386,-216,"冰面出口 · 轻刹"},{414,-185},{398,-166}};
                static constexpr FTurn climb[] = {{-500,161},{-530,155,"陡坡 · 低挡稳油"},
                    {-564,158},{-598,184},{-598,196}};
                using Lane = std::span<const FTurn>;
                const Lane eastLanes[] = {snow, freight, ice};
                const auto fork = std::find_if(std::begin(ridge), std::end(ridge), [](FTurn turn) { return turn.East == -500.f; });
                const Lane westLanes[] = {Lane(fork, std::end(ridge)), climb};
                const std::span<const Lane> lanes = west ? std::span<const Lane>(westLanes) : std::span<const Lane>(eastLanes);
                const size_t preference = west ? size_t(setup.Heavy && kg < 3000.f) :
                    setup.Tire == ETire::Snow ? 0 : setup.Tire == ETire::Studded ? 2 : 1;
                size_t choice = preference;
                float best = LaneDistance(pos, lanes[choice]) - 2.f;
                for (size_t i = 0; i < lanes.size(); ++i)
                {
                    const float dist = LaneDistance(pos, lanes[i]);
                    if (dist < 22.f && dist < best)
                    {
                        best = dist;
                        choice = i;
                    }
                }
                size_t alt = 0;
                for (size_t i = 0; i < lanes.size(); ++i)
                {
                    if (i == choice) continue;
                    for (auto turn : lanes[i]) hud.Alternatives[alt].emplace_back(turn.East, 0.f, -turn.North);
                    ++alt;
                }
                hud.Branch = west ? (choice ? "西脊陡坡" : "盘山路") :
                    choice == 0 ? "深雪近路" : choice == 1 ? "工业主路" : "冰面近路";
                const auto first = std::find_if(road.begin(), road.end(), [=](FTurn v)
                    { return v.East == (west ? -500.f : reverse ? 398.f : 268.f) && (!reverse || v.North == -166.f); });
                const auto last = std::find_if(first, road.end(), [=](FTurn v)
                    { return v.East == (west ? -598.f : reverse ? 268.f : 398.f) && (west || reverse || v.North == -166.f); });
                if (last != road.end())
                {
                    selected.assign(road.begin(), first);
                    const size_t start = selected.size();
                    const Lane branch = lanes[choice];
                    if (reverse) selected.insert(selected.end(), branch.rbegin(), branch.rend());
                    else selected.insert(selected.end(), branch.begin(), branch.end());
                    selected[start].Label = west ? (choice ? "直上陡坡 · 右转盘山" : "右转盘山 · 直行陡坡") :
                        reverse ? "返程 · 南侧主路 / 西侧深雪" : "左走深雪 · 右走工业路";
                    selected.back().Label = last->Label;
                    selected.insert(selected.end(), last + 1, road.end());
                    road = selected;
                }
            }

            // Project onto the road afresh after a detour, rescue or truck change.
            float nearest = 1.0e9f;
            size_t ahead = 0;
            for (size_t i = 0; i < road.size(); ++i)
            {
                const auto& turn = road[i];
                hud.Route.emplace_back(turn.East, 0.0f, -turn.North);
                if (i == 0)
                {
                    continue;
                }
                const glm::vec2 start(road[i - 1].East, road[i - 1].North);
                const glm::vec2 delta = glm::vec2(turn.East, turn.North) - start;
                const float t = std::clamp(glm::dot(pos - start, delta) / glm::dot(delta, delta), 0.0f, 1.0f);
                const float distance = glm::length(pos - start - t * delta);
                if (distance < nearest)
                {
                    nearest = distance;
                    ahead = i;
                }
            }
            if (nearest > 65.0f)
            {
                hud.RouteHint = "按 M 查看建议路线，可自由绕行";
                return;
            }
            for (size_t i = ahead; i < road.size(); ++i)
            {
                const auto& turn = road[i];
                if (!turn.Label)
                {
                    continue;
                }
                const float dist = glm::length(pos - glm::vec2(turn.East, turn.North));
                if (dist < 10.0f)
                {
                    hud.RouteHint = turn.Label;
                    break;
                }
                if (dist <= 175.0f)
                {
                    hud.Landmark = turn.Label;
                    hud.LandmarkPosition = hud.Route[i];
                    hud.LandmarkDistance = dist;
                    hud.RouteHint = fmt::format("{}  {:.0f} m", turn.Label, dist);
                }
                break;
            }
        }

        // What the road graph cannot say: the load, the slope, the bed. Shown between junctions.
        const char* RouteNote(std::string_view contract, std::string_view stop)
        {
            if (stop == "depot")
            {
                return contract == "rim_power" ? "回总库取复电物资" :
                       contract == "lining_ring" || contract == "lining_second" ? "前往西翼总库取环片" : "前往西翼总库取货";
            }
            if (stop == "rim_lift") return "沿井沿向东 · 送达吊装台";
            if (stop == "substation" && contract == "rim_power") return "沿外环跨翼 · 给施工车让行";
            if (stop == "loader" && contract == "muck_first") return "东翼装渣 · 需空带框斗";
            if (stop == "dump") return "黑冰前减速 · 满载爬升 79 米";
            if (contract == "pass_clear") return stop == "slide" ? "易碎爆破器材 · 回头弯低挡慢行" : "南麓物资库取爆破器材";
            if (contract == "gully_bridge") return stop == "gully" ? "钢梁占满货斗 · 回头弯别贪快" : "雪谷营地装钢梁";
            if (contract == "crevasse_rescue" && stop == "crevasse") return "裂缝段贴着路肩开 · 别碰深雪";
            if (contract == "glacier_supply" && stop == "glacier_camp") return "满载下冰瀑 · 挂低速挡";
            if (contract == "icefall_poles" && stop == "icefall") return "冰瀑段有裸冰 · 低挡上坡";
            return nullptr;
        }

        std::string RouteDistance(float metres)
        {
            return metres >= 1000.0f ? fmt::format("{:.1f} km", metres / 1000.0f) : fmt::format("{:.0f} m", metres);
        }

        void CollectBodies(const Assets::Scene& scene, const std::shared_ptr<Assets::Node>& node, NextPhysics* physics,
                           std::vector<std::pair<NextBodyID, FNextPhysicsBody>>& out)
        {
            if (!node)
            {
                return;
            }
            if (const NextBodyID bid = scene.FindNodePhysicsBody(*node); !bid.IsInvalid() && physics)
            {
                if (const FNextPhysicsBody* body = physics->GetBody(bid))
                {
                    out.emplace_back(bid, *body);
                }
            }
            for (const std::shared_ptr<Assets::Node>& child : node->Children())
            {
                CollectBodies(scene, child, physics, out);
            }
        }

        void SetWorldPose(const std::shared_ptr<Assets::Node>& node, const glm::vec3& pos, const glm::quat& rot)
        {
            if (const Assets::Node* parent = node->GetParent())
            {
                const glm::quat parentRot = parent->WorldRotation();
                const glm::quat inv = glm::inverse(parentRot);
                node->SetTranslation(inv * (pos - parent->WorldTranslation()));
                node->SetRotation(glm::normalize(inv * rot));
            }
            else
            {
                node->SetTranslation(pos);
                node->SetRotation(rot);
            }
            node->RecalcTransform(true);
        }

        // SCAD local offset (x east/forward, y north/left) -> engine local (x, 0, -y).
        glm::vec3 ScadOffset(float x, float y, float z = 0.0f)
        {
            return {x, z, -y};
        }
    }

    void FHaulWorld::GuideGraph(FHaulHud& hud, const glm::vec3& ground, std::string_view contract, std::string_view stop)
    {
        if (!hud.HasTarget || hud.TargetInRange || !roads_.HasSite(stop))
        {
            return;
        }
        // A bridge or a cleared avalanche only changes at a delivery, so the done count keys the gates.
        const glm::vec2 pos(ground.x, -ground.z);
        int done = 0;
        for (const FContractDef& c : book_.Contracts()) done += book_.IsDone(c.Id) ? 1 : 0;
        const std::string key = fmt::format("{}#{}", stop, done);
        if (key != routeKey_ || glm::length(pos - routeFrom_) > 8.0f)
        {
            routeKey_ = key;
            routeFrom_ = pos;
            routeOk_ = roads_.Route(pos, stop, [this](std::string_view id) { return book_.IsDone(id); }, route_);
        }
        if (!routeOk_)
        {
            hud.RouteHint = "道路未通 · 按 M 查看地图";
            return;
        }

        // The map line: the corners and a point every 60 m are enough.
        const auto& pts = route_.Points;
        hud.Route.emplace_back(pts.front().x, 0.0f, -pts.front().y);
        glm::vec2 kept = pts.front();
        for (size_t i = 1; i < pts.size(); ++i)
        {
            bool keep = i + 1 == pts.size() || glm::length(pts[i] - kept) > 60.0f;
            if (!keep)
            {
                const glm::vec2 a = pts[i] - kept;
                const glm::vec2 b = pts[i + 1] - pts[i];
                const float la = glm::length(a);
                const float lb = glm::length(b);
                keep = la > 1e-3f && lb > 1e-3f && glm::dot(a, b) < 0.978f * la * lb; // > 12 degrees
            }
            if (keep)
            {
                hud.Route.emplace_back(pts[i].x, 0.0f, -pts[i].y);
                kept = pts[i];
            }
        }

        if (route_.StartOffset > 65.0f)
        {
            hud.RouteHint = "按 M 查看建议路线，可自由绕行";
            return;
        }
        const FRoadGraph::FTurn turn = FRoadGraph::NextTurn(route_, roads_);
        if (turn.Index > 0 && turn.Distance <= 175.0f)
        {
            const char* way = std::abs(turn.AngleDeg) < 30.0f ? "直行" : turn.AngleDeg > 0.0f ? "左转" : "右转";
            const glm::vec2 at = pts[turn.Index - 1];
            hud.Landmark = fmt::format("{}进入{}", way, roads_.RoadLabel(turn.Road));
            hud.LandmarkPosition = glm::vec3(at.x, 0.0f, -at.y);
            hud.LandmarkDistance = turn.Distance;
            hud.RouteHint = turn.Distance < 10.0f ? hud.Landmark : fmt::format("{}  {:.0f} m", hud.Landmark, turn.Distance);
            return;
        }
        if (const char* note = RouteNote(contract, stop))
        {
            hud.RouteHint = note;
            return;
        }
        int road = -1;
        for (size_t i = 0; i < route_.Roads.size() && road < 0; ++i) road = route_.Roads[i];
        hud.RouteHint = fmt::format("沿{}行驶 · 全程 {}", roads_.RoadLabel(road), RouteDistance(route_.Length));
    }

    bool FHaulWorld::LoadContracts(const std::string& assetPath)
    {
        std::vector<uint8_t> bytes;
        if (!Utilities::Package::FPackageFileSystem::GetInstance().LoadFile(assetPath, bytes))
        {
            SPDLOG_ERROR("[NextWandering] contracts '{}' not found", assetPath);
            return false;
        }
        contractsJson_.assign(bytes.begin(), bytes.end());
        std::string error;
        if (!book_.LoadJson(contractsJson_, &error))
        {
            SPDLOG_ERROR("[NextWandering] contracts '{}': {}", assetPath, error);
            contractsJson_.clear();
            return false;
        }
        roads_.Clear();
        routeKey_.clear();
        if (const std::string& roads = book_.RoadsPath(); !roads.empty())
        {
            std::vector<uint8_t> graph;
            if (!Utilities::Package::FPackageFileSystem::GetInstance().LoadFile(roads, graph) ||
                !roads_.Load(std::string_view(reinterpret_cast<const char*>(graph.data()), graph.size()), &error))
            {
                SPDLOG_ERROR("[NextWandering] roads '{}': {}", roads, graph.empty() ? "not found" : error);
                roads_.Clear();
            }
        }
        return true;
    }

    void FHaulWorld::Clear()
    {
        Reveal = EReveal::None;
        RevealTime = 0.f;
        sites_.clear();
        cargo_.clear();
        states_.clear();
        semiRoot_ = {};
        trucks_.clear();
        wear_.clear();
        work_ = {};
        ResetShockTracking();
        terrains_.clear();
        relayBeacon_.reset();
        appliedRevision_ = 0;
    }

    void FHaulWorld::Bind(const Assets::Scene& scene, const FLevelIndex& index, NextPhysics* physics)
    {
        Clear();
        if (!contractsJson_.empty())
        {
            book_.LoadJson(contractsJson_, nullptr); // fresh progress for the (re)built scene
        }
        sites_ = index.Sites;
        trucks_ = index.Transporters;
        wear_.resize(trucks_.size());
        for (const auto& node : scene.Nodes())
        {
            if (!node) continue;
            if (node->GetName() == "nw_lifting_block") work_.Sling = node;
            else if (node->GetName() == "nw_case_straps") work_.Straps = node;
            else if (node->GetName() == "nw_field_case") work_.Case = node;
            else if (node->GetName() == "nw_falling_ore") work_.Stones.push_back(node);
            else continue;
            Assets::NodeUtils::SetVisibleRecursive(node, false);
        }
        if (work_.Sling || work_.Case || !work_.Stones.empty())
            SPDLOG_INFO("[NextWandering] work props: sling={} case={} stones={}", !!work_.Sling, !!work_.Case, work_.Stones.size());
        for (int i = 0; i < 2; ++i) semiRoot_[i] = index.Semi[i].Root;
        terrains_ = index.Terrains;
        relayBeacon_ = index.RelayBeaconNode;
        beaconBaseScale_ = relayBeacon_ ? relayBeacon_->Scale() : glm::vec3(1.0f);

        for (const FCargoNode& node : index.Cargo)
        {
            if (!node.Node || !book_.CargoType(node.Type))
            {
                SPDLOG_WARN("[NextWandering] nw_cargo '{}' at '{}' has no cargo definition", node.Type, node.Home);
                continue;
            }
            FCargoBinding binding{};
            binding.Node = node;
            binding.Instance = book_.AddCargoInstance(node.Type, node.Home, node.Index);
            cargo_.push_back(std::move(binding));
        }
        book_.ResetProgress();
        if (!book_.ConvoyCargo().empty())
        {
            for (int t = 0; t < static_cast<int>(trucks_.size()); ++t)
            {
                book_.LoadBulk(t, book_.ConvoyCargo(), book_.ConvoyCargoFrom());
            }
        }
        for (const FSiteDef& def : book_.Sites())
        {
            if (!FindSite(def.Id))
            {
                SPDLOG_WARN("[NextWandering] site '{}' has no nw_site marker in the scene", def.Id);
            }
        }

        for (const FStateNode& state : index.States)
        {
            // BeginExpedition appends the rescue jobs after the common map has bound.
            const bool rescue = state.Contract == "recover_light" || state.Contract == "recover_heavy";
            if (!rescue && book_.FindContract(state.Contract) < 0)
            {
                SPDLOG_WARN("[NextWandering] nw_state refers to unknown contract '{}'", state.Contract);
                continue;
            }
            FStateBinding binding{};
            binding.State = state;
            binding.Home = state.Node->Translation();
            std::vector<std::pair<NextBodyID, FNextPhysicsBody>> bodies;
            CollectBodies(scene, state.Node, physics, bodies);
            for (const auto& [bid, body] : bodies)
            {
                binding.Bodies.push_back({bid, body.position, body.rotation});
            }
            states_.push_back(std::move(binding));
        }
        BuildMinimap();
        size_t stateBodies = 0;
        for (const FStateBinding& binding : states_)
        {
            stateBodies += binding.Bodies.size();
        }
        SPDLOG_INFO("[NextWandering] haul map: {} sites, {} cargo props, {} state nodes ({} colliders), {} contracts",
                    sites_.size(), cargo_.size(), states_.size(), stateBodies, book_.Contracts().size());
    }

    const FSiteMarker* FHaulWorld::FindSite(std::string_view id) const
    {
        for (const FSiteMarker& s : sites_)
        {
            if (s.Id == id)
            {
                return &s;
            }
        }
        return nullptr;
    }

    bool FHaulWorld::FootSite(std::string_view id) const
    {
        const FSiteDef* def = book_.Site(id);
        return def && def->Foot;
    }

    const FSiteMarker* FHaulWorld::FootSiteAt(const glm::vec3& groundPos) const
    {
        const FSiteMarker* best = nullptr;
        float bestRatio = 1.0f;
        for (const FSiteMarker& s : sites_)
        {
            if (!FootSite(s.Id)) continue;
            const float d = glm::length(glm::vec2(groundPos.x - s.Position.x, groundPos.z - s.Position.z));
            const float ratio = d / std::max(0.5f, s.Radius);
            if (ratio <= bestRatio)
            {
                bestRatio = ratio;
                best = &s;
            }
        }
        return best;
    }

    void FHaulWorld::SetHeld(int instance, const glm::vec3& position, const glm::quat& rotation)
    {
        held_ = instance;
        heldPosition_ = position;
        heldRotation_ = rotation;
    }

    const FSiteMarker* FHaulWorld::SiteAt(const glm::vec3& groundPos) const
    {
        const FSiteMarker* best = nullptr;
        float bestRatio = 1.0f;
        for (const FSiteMarker& s : sites_)
        {
            if (FootSite(s.Id)) continue; // doors are walked to; a truck is never "at" one
            const float d = glm::length(glm::vec2(groundPos.x - s.Position.x, groundPos.z - s.Position.z));
            const float ratio = d / std::max(1.0f, s.Radius);
            if (ratio <= bestRatio)
            {
                bestRatio = ratio;
                best = &s;
            }
        }
        return best;
    }

    bool FHaulWorld::GarageSpot(glm::vec3& outPos, glm::quat& outRot) const
    {
        const FSiteMarker* garage = FindSite(book_.GarageSite());
        if (!garage)
        {
            return false;
        }
        outPos = garage->Position;
        outRot = garage->Rotation;
        return true;
    }

    const FSiteMarker* FHaulWorld::NearestGarage(const glm::vec3& pos) const
    {
        const FSiteMarker* best = nullptr;
        float bestDist = 0.0f;
        for (const auto& id : book_.Garages())
        {
            const FSiteMarker* site = FindSite(id);
            if (!site) continue;
            const float d = glm::distance(site->Position, pos);
            if (!best || d < bestDist)
            {
                best = site;
                bestDist = d;
            }
        }
        return best;
    }

    FHaulTickResult FHaulWorld::TickDrive(float deltaSeconds, int truck, const glm::vec3& groundPos,
                                          const glm::vec3& velocity, float speedMs, float fuelFraction)
    {
        FHaulTickResult res{};
        const float dt = std::clamp(deltaSeconds, 1.0e-4f, 0.1f);

        // Include the vertical velocity change on landing. A single impact may
        // span multiple simulation steps; never count its rebound a second time.
        shockCooldown_ = std::max(0.f, shockCooldown_ - dt);
        float damage = 0.f;
        size_t kept = 0;
        for (size_t i = 0; i < shockCount_; ++i)
        {
            auto sample = shocks_[i];
            sample.Age += dt;
            if (sample.Age > 0.125f) continue;
            damage = std::max(damage, FHaulBook::ShockDamage(glm::length(velocity - sample.Velocity), sample.Age));
            if (kept < shocks_.size() - 1) shocks_[kept++] = sample;
        }
        shocks_[kept++] = {velocity, 0.f};
        shockCount_ = kept;
        if (shockCooldown_ <= 0.f && damage >= 0.8f)
        {
            shockCooldown_ = 0.45f;
            // The guard cushions the truck. Fragile cargo still takes the full shock.
            book_.Hit(truck, damage * (book_.Expedition() ? book_.Setup(truck).ImpactScale() : 1.f));
            if (book_.BedSwapEnabled()) res.Toast = fmt::format("撞击 · 车辆损坏 {:.0f}%", book_.Damage(truck));
            if (book_.HasFragile(truck))
            {
                const FHaulResult hit = book_.ApplyShock(truck, damage);
                res.Toast = !hit.Message.empty()
                    ? hit.Message
                    : fmt::format("警告：剧烈撞击！易碎货物完好度 {:.0f}%", book_.FragileIntegrity(truck));
            }
        }


        if (fuelFraction < 0.995f && std::abs(speedMs) < 2.8f)
        {
            if (const FSiteMarker* site = SiteAt(groundPos); site && book_.IsFuelOpen(site->Id))
            {
                res.Refueling = true;
                res.RefuelLiters = 48.0f * dt;
            }
        }
        return res;
    }

    bool FHaulWorld::StateActive(const FStateBinding& binding) const
    {
        const auto& state = binding.State;
        bool done = book_.IsDone(state.Contract);
        if (state.Phase == "occupied" || state.Phase == "relieved")
        {
            if (!book_.Expedition()) return false;
            if (state.Phase == "occupied") return !done;
            // Stand clear of the recovered vehicle until the next dispatch is completed.
            return done && !book_.IsDone(state.Contract == "recover_light" ? "first_flint" : "west_bridge");
        }
        if (state.Contract == "west_bridge")
        {
            const bool launching = Reveal == EReveal::Bridge && RevealTime < closureTime;
            if (state.Phase == "closing") return launching;
            if (state.Phase == "crew")
                return done || book_.Delivered(book_.FindContract(state.Contract), 0) > 0;
            if (state.Phase == "half")
                return launching || (!done && book_.Delivered(book_.FindContract(state.Contract), 0) > 0);
            done &= !launching;
        }
        else if (state.Phase == "half")
        {
            // A two-part delivery (a bridge of two girders): shown once the first part is in.
            return !done && book_.Delivered(book_.FindContract(state.Contract), 0) > 0;
        }
        if (state.Contract == "ridge_station" && Reveal == EReveal::Ridge)
        {
            const float delay = state.Phase == "door" ? 1.1f : state.Phase == "window" ? 2.5f : 4.1f;
            done &= RevealTime >= delay;
        }
        return state.Phase == "pending" ? !done : done;
    }

    bool FHaulWorld::Transferring() const
    {
        return std::any_of(cargo_.begin(), cargo_.end(), [](const auto& c) { return c.Progress < 1.f; });
    }

    void FHaulWorld::UpdateRide(int truck, glm::vec3 acceleration, float speed, ESurfaceType surface, float dt)
    {
        if (truck < 0 || truck >= static_cast<int>(wear_.size())) return;
        movingCarrier_ = book_.Carrier(truck);
        auto& wear = wear_[truck];
        const bool snowy = wear.Snow >= 0.25f;
        const bool dirty = wear.Dirt >= 0.25f;
        dt = std::clamp(dt, 0.f, 0.08f);
        const float distance = dt * std::abs(speed);
        const bool powder = surface == ESurfaceType::DeepSnow;
        const bool crust = surface == ESurfaceType::ShallowSnow;
        const bool dirt = surface == ESurfaceType::Gravel || surface == ESurfaceType::Mud;
        wear.Snow = std::clamp(wear.Snow + distance * (powder ? 0.024f : crust ? 0.009f : -0.0028f), 0.f, 1.f);
        wear.Dirt = std::clamp(wear.Dirt + distance * (dirt ? 0.029f : powder ? -0.007f : -0.001f), 0.f, 1.f);
        if (snowy != (wear.Snow >= 0.25f) || dirty != (wear.Dirt >= 0.25f))
            appliedRevision_ = ~uint64_t(0);
        roadPhase_ = std::fmod(roadPhase_ + distance * 1.9f, 628.3185f);
        const float roughness = (dirt ? 0.027f : powder ? 0.019f : crust ? 0.012f : 0.004f) *
                                glm::smoothstep(0.2f, 6.f, std::abs(speed));
        const float restraint = book_.Flatbed(truck) || book_.Towing(truck) ? 1.f : 0.65f;
        const glm::vec3 target = restraint * glm::vec3(-0.004f * acceleration.x,
            roughness * (1.f + std::sin(roadPhase_)) + 0.003f * std::abs(acceleration.y), -0.004f * acceleration.z);
        // Damped strap motion, bounded independently of frame rate and cargo ownership.
        while (dt > 0.f)
        {
            const float step = std::min(dt, 0.01f);
            cargoSpeed_ += ((target - cargoOffset_) * 430.f - cargoSpeed_ * 23.f) * step;
            cargoOffset_ = glm::clamp(cargoOffset_ + cargoSpeed_ * step, glm::vec3(-0.06f,0,-0.06f), glm::vec3(0.08f));
            dt -= step;
        }
    }

    glm::vec3 FHaulWorld::ParcelPosition(int instance) const
    {
        const int truck = book_.Instances()[instance].Truck;
        const auto& hull = trucks_[truck].FlintCore;
        int slot = 0;
        for (const auto& item : book_.Bay(truck))
        {
            if (item.Instance == instance) break;
            const auto* type = book_.CargoType(item.Type);
            if (type && type->Hand) ++slot;
        }
        constexpr float lanes[] = {0.f, 0.62f, -0.62f};
        return hull->WorldTranslation() + hull->WorldRotation() *
               glm::vec3(book_.Setup(truck).ParcelX(), 0.95f, lanes[slot % 3]);
    }

    glm::vec3 FHaulWorld::DoorPosition(const FSiteMarker& site, int index) const
    {
        if (index < 0)
        {
            index = 0;
            for (const auto& item : book_.Instances())
                if (item.Where == ECargoLocation::Delivered && item.Site == site.Id)
                    index = std::max(index, item.DropIndex + 1);
        }
        auto pos = site.Position + site.Rotation * ScadOffset(site.Radius * 0.62f - (index / 3) * 0.62f,
                                                              (index % 3 - 1) * 0.62f);
        for (const auto* terrain : terrains_)
        {
            if (terrain && terrain->HasData() && terrain->ContainsWorld(pos.x, pos.z))
            {
                pos.y = terrain->SampleHeight(pos.x, pos.z);
                break;
            }
        }
        return pos;
    }

    void FHaulWorld::PlaceCargo(FCargoBinding& binding, bool film)
    {
        (void)film;
        const FCargoInstance& inst = book_.Instances()[static_cast<size_t>(binding.Instance)];
        const std::shared_ptr<Assets::Node>& node = binding.Node.Node;
        if (binding.Instance == held_ && inst.Where == ECargoLocation::Truck)
        {
            SetWorldPose(node, heldPosition_, heldRotation_);
            return;
        }
        switch (inst.Where)
        {
        case ECargoLocation::Depot:
            SetWorldPose(node, binding.Node.Position, binding.Node.Rotation);
            break;
        case ECargoLocation::Delivered:
        {
            const FSiteMarker* site = FindSite(inst.Site);
            if (!site)
            {
                break;
            }
            if (FootSite(inst.Site))
            {
                SetWorldPose(node, DoorPosition(*site, inst.DropIndex), site->Rotation);
                break;
            }
            const int col = inst.DropIndex % 3;
            const int row = inst.DropIndex / 3;
            glm::vec3 pos = site->Position + site->Rotation *
                ScadOffset(site->Radius * 0.55f + row * 3.4f, (col - 1) * 3.6f);
            for (const Runtime::TerrainComponent* terrain : terrains_)
            {
                if (terrain && terrain->HasData() && terrain->ContainsWorld(pos.x, pos.z))
                {
                    pos.y = terrain->SampleHeight(pos.x, pos.z);
                    break;
                }
            }
            SetWorldPose(node, pos, site->Rotation);
            break;
        }
        case ECargoLocation::Truck:
        {
            const bool trailer = book_.IsSemi(inst.Truck);
            if (!trailer && (inst.Truck < 0 || static_cast<size_t>(inst.Truck) >= trucks_.size()))
            {
                break;
            }
            const std::shared_ptr<Assets::Node>& hull = trailer ? semiRoot_[inst.Truck - book_.Semi()] : trucks_[static_cast<size_t>(inst.Truck)].FlintCore;
            if (!hull)
            {
                break;
            }
            const auto* type = book_.CargoType(inst.Type);
            if (!trailer && type && type->Hand)
            {
                SetWorldPose(node, ParcelPosition(binding.Instance),
                             hull->WorldRotation() * glm::angleAxis(glm::radians(90.f), glm::vec3(0, 1, 0)));
                break;
            }
            // Slot of this prop: walk the bay in load order.
            int slot = 0;
            int slots = 1;
            for (const FBayItem& item : book_.Bay(inst.Truck))
            {
                const FCargoTypeDef* def = book_.CargoType(item.Type);
                const int n = def ? def->Slots : 1;
                if (item.Instance == binding.Instance)
                {
                    slots = n;
                    break;
                }
                slot += n;
            }
            const float centreX = book_.SlotCenter(inst.Truck, slot, slots);
            const glm::quat hullRot = hull->WorldRotation();
            const float floor = trailer ? 0.27f : book_.Setup(inst.Truck).Scout() ? 1.98f : kBedFloorZ;
            const auto shift = inst.Truck == movingCarrier_ ? cargoOffset_ : glm::vec3(0);
            SetWorldPose(node, hull->WorldTranslation() + hullRot * (ScadOffset(centreX, 0.f, floor) + shift), hullRot);
            break;
        }
        }
    }

    void FHaulWorld::SetTruckAppearance(int truck, bool flat, bool saddle, FTruckSetup setup, bool groundVisible)
    {
        if (truck < 0 || truck >= static_cast<int>(trucks_.size())) return;
        auto& rig = trucks_[truck];
        if (rig.Weathering[0]) Assets::NodeUtils::SetVisibleRecursive(rig.Weathering[0], groundVisible && wear_[truck].Snow >= 0.25f);
        if (rig.Weathering[1]) Assets::NodeUtils::SetVisibleRecursive(rig.Weathering[1], groundVisible && wear_[truck].Dirt >= 0.25f);
        if (rig.RescueMarker) Assets::NodeUtils::SetVisibleRecursive(rig.RescueMarker, groundVisible && !book_.Available(truck));
        for (size_t i = 0; i < rig.Modules.size(); ++i)
            if (rig.Modules[i]) Assets::NodeUtils::SetVisibleRecursive(rig.Modules[i],
                groundVisible && setup.Service() && (i == 0) == setup.Repair());
        const bool show[] = {setup.Lamps, setup.Guard, setup.Rack};
        for (size_t i = 0; i < rig.Accessories.size(); ++i)
            if (rig.Accessories[i]) Assets::NodeUtils::SetVisibleRecursive(rig.Accessories[i], groundVisible && show[i]);
        if (rig.Saddle)
        {
            Assets::NodeUtils::SetVisibleRecursive(rig.Saddle, groundVisible && saddle);
            Assets::NodeUtils::SetVisibleRecursive(rig.FlintCore, groundVisible && !saddle && !setup.Bare && !setup.Service());
        }
        for (const auto& node : rig.IceStuds)
            Assets::NodeUtils::SetVisibleRecursive(node, groundVisible && setup.Tire == ETire::Studded);
        for (const auto& node : rig.SnowLugs)
            Assets::NodeUtils::SetVisibleRecursive(node, groundVisible && setup.Tire == ETire::Snow);
        if (book_.BedSwapEnabled())
        {
            const float width = setup.WidthScale();
            for (const auto& wheel : rig.Wheels)
            {
                if (wheel) wheel->SetScale(glm::vec3(1.0f, 1.0f, width));
            }
        }
        if (rig.BedFrame)
            Assets::NodeUtils::SetVisibleRecursive(rig.BedFrame, groundVisible && !saddle && !setup.Bare && !setup.Service() && !flat);
        if (rig.OreLoad && book_.Bay(truck).empty()) Assets::NodeUtils::SetVisibleRecursive(rig.OreLoad, false);
        if (rig.Root) rig.Root->RecalcTransform(true);
    }

    void FHaulWorld::EndService()
    {
        work_.ServiceTruck = -1;
        if (work_.Part)
        {
            work_.Part->SetTranslation(work_.Base);
            work_.Part->RecalcTransform(true);
            work_.Part.reset();
        }
    }

    void FHaulWorld::BeginService(int truck, bool refit)
    {
        if (!book_.Expedition() || truck < 0 || truck >= static_cast<int>(trucks_.size())) return;
        EndService();
        auto& rig = trucks_[truck];
        const auto setup = book_.Setup(truck);
        work_.Part = !refit ? rig.Chassis : setup.Service() ? rig.Modules[setup.Repair() ? 0 : 1] :
            book_.Saddle(truck) ? rig.Saddle : rig.FlintCore;
        if (work_.Part) work_.Base = work_.Part->Translation();
        work_.ServiceTruck = truck;
        work_.Refit = refit;
        work_.Elapsed = 0.f;
    }

    void FHaulWorld::UpdateWorkProps(float dt, bool visible, bool reset)
    {
        auto& w = work_;
        if (!book_.Expedition())
        {
            if (w.Straps && w.Carrier >= 0) Assets::NodeUtils::SetVisibleRecursive(w.Straps, false);
            if (w.Case && w.Carrier >= 0) Assets::NodeUtils::SetVisibleRecursive(w.Case, false);
            if (w.Pouring)
                for (const auto& stone : w.Stones) Assets::NodeUtils::SetVisibleRecursive(stone, false);
            w.Carrier = -1;
            w.Pouring = false;
            return;
        }
        bool pouring = false;
        int carrier = -1;
        for (int i = 0; i < static_cast<int>(trucks_.size()); ++i)
        {
            const auto& hull = trucks_[i].FlintCore;
            if (!hull) continue;
            for (const auto& item : book_.Bay(i))
                if (item.Type == "survey" || item.Type == "spares" || item.Type == "rebuild") carrier = i;
            const float level = wear_[i].Ore;
            if (!visible || reset || !wear_[i].Filled || level < 0.f || level >= 1.f) continue;
            pouring = true;
            const auto rot = hull->WorldRotation();
            for (size_t k = 0; k < w.Stones.size(); ++k)
            {
                const float phase = glm::fract(3.7f * level + float(k) * 0.137f);
                const float height = glm::mix(6.5f, 1.84f + level, phase * phase);
                const auto point = ScadOffset(-2.f + std::sin(11.f * level + k * 2.f),
                                              0.64f * std::cos(k * 4.f), height);
                SetWorldPose(w.Stones[k], hull->WorldTranslation() + rot * point, rot);
            }
        }
        if (pouring != w.Pouring)
        {
            for (const auto& stone : w.Stones) Assets::NodeUtils::SetVisibleRecursive(stone, pouring);
            w.Pouring = pouring;
        }

        if (carrier != w.Carrier)
        {
            w.CaseLift = reset || !visible ? 0.f : 1.f;
            w.Carrier = carrier;
        }
        w.CaseLift = std::max(0.f, w.CaseLift - dt);
        w.Elapsed += dt;
        if (!visible || reset || w.Elapsed >= (w.Refit ? 1.f : 2.8f)) w.ServiceTruck = -1;
        if (w.Part)
        {
            float lift = 0.f;
            if (w.ServiceTruck >= 0)
            {
                if (w.Refit)
                    lift = 1.15f * (1.f - glm::smoothstep(0.f, 0.83f, w.Elapsed))
                         + 0.04f * std::sin(18.f * std::max(0.f, w.Elapsed - 0.83f));
                else
                    lift = 0.038f * std::sin(w.Elapsed * 49.f) * glm::smoothstep(1.2f, 1.55f, w.Elapsed)
                         * (1.f - glm::smoothstep(1.9f, 2.8f, w.Elapsed));
            }
            w.Part->SetTranslation(w.Base + glm::vec3(0.f, lift, 0.f));
            w.Part->RecalcTransform(true);
            if (w.ServiceTruck < 0) w.Part.reset();
        }
        const bool repair = w.ServiceTruck >= 0 && !w.Refit;
        const int target = repair ? w.ServiceTruck : carrier;
        if (w.Case)
        {
            const bool show = visible && target >= 0 && trucks_[target].FlintCore;
            const bool lifting = show && !repair && w.CaseLift > 0.f && w.Straps;
            Assets::NodeUtils::SetVisibleRecursive(w.Case, show);
            if (w.Straps) Assets::NodeUtils::SetVisibleRecursive(w.Straps, lifting);
            if (show)
            {
                const auto& hull = trucks_[target].FlintCore;
                const auto rot = hull->WorldRotation();
                const float lift = glm::smoothstep(0.f, 1.f, w.CaseLift);
                const auto point = repair ? ScadOffset(2.4f, -2.7f, 0.08f + lift) :
                    ScadOffset(-2.f, 0.f, (book_.Setup(target).Scout() ? 1.98f : 3.8f) + 1.4f * lift);
                const auto position = hull->WorldTranslation() + rot * point;
                SetWorldPose(w.Case, position, rot);
                if (lifting) SetWorldPose(w.Straps, position, rot);
            }
        }
    }

    void FHaulWorld::UpdateVisuals(Assets::Scene& scene, NextPhysics* physics, bool film, bool groundVisible,
                                   bool forceVisibility, float deltaSeconds)
    {
        const bool changed = forceVisibility || book_.Revision() != appliedRevision_ || film != appliedFilm_ ||
                             groundVisible != appliedGround_;

        bool sling = false;
        // Props riding on a truck follow it every frame; the rest only move when their state changes.
        for (FCargoBinding& binding : cargo_)
        {
            const FCargoInstance& inst = book_.Instances()[static_cast<size_t>(binding.Instance)];
            const auto& node = binding.Node.Node;
            const bool held = binding.Instance == held_ && inst.Where == ECargoLocation::Truck;
            const bool handed = binding.WasHeld != held; // lifted off the bed, or put back on it
            if (handed) binding.Progress = 1.f; // hand IK owns the entire transfer
            else if (binding.Placed && binding.Previous != inst.Where && !film && !forceVisibility && deltaSeconds > 0.f)
            {
                binding.Start = node->WorldTranslation();
                binding.Facing = node->WorldRotation();
                binding.Progress = 0.f;
                binding.Duration = book_.Expedition() && work_.Sling && inst.Type == "girder" ? 2.35f : 1.25f;
                binding.Lift = 3.6f;
            }
            binding.WasHeld = held;
            binding.Previous = inst.Where;
            binding.Placed = true;
            if (changed || inst.Where == ECargoLocation::Truck || binding.Progress < 1.f)
                PlaceCargo(binding, film);
            if (binding.Progress < 1.f)
            {
                const auto end = node->WorldTranslation();
                const auto facing = node->WorldRotation();
                // Never fly returned cargo across the map on recovery, restore or teleport.
                if (film || forceVisibility || glm::distance(binding.Start, end) > 42.f)
                    binding.Progress = 1.f;
                binding.Progress = std::min(1.f, binding.Progress + deltaSeconds / binding.Duration);
                const float t = binding.Progress;
                const bool crane = book_.Expedition() && work_.Sling && inst.Type == "girder";
                const float travel = crane ? glm::clamp((t - 0.09f) / 0.82f, 0.f, 1.f) : t;
                const float slide = glm::smoothstep(0.22f, 0.78f, travel);
                auto pos = glm::mix(binding.Start, end, slide);
                const float lift = std::max(binding.Start.y, end.y) + binding.Lift;
                pos.y = glm::mix(binding.Start.y, lift, glm::smoothstep(0.f, 0.27f, travel))
                      + (end.y - lift) * glm::smoothstep(0.73f, 1.f, travel);
                const auto rotation = glm::slerp(binding.Facing, facing, slide);
                if (crane && t < 1.f && groundVisible && !film)
                {
                    sling = true;
                    const float tension = glm::smoothstep(0.f, 0.1f, t) - glm::smoothstep(0.9f, 1.f, t);
                    SetWorldPose(work_.Sling, pos + glm::vec3(0, 0.55f * (1.f - tension), 0), rotation);
                }
                SetWorldPose(node, pos, rotation);
            }
        }

        if (sling != work_.SlingVisible)
        {
            Assets::NodeUtils::SetVisibleRecursive(work_.Sling, sling);
            work_.SlingVisible = sling;
        }
        if (changed)
        {
            for (FCargoBinding& binding : cargo_)
            {
                const FCargoInstance& inst = book_.Instances()[static_cast<size_t>(binding.Instance)];
                const bool visible = groundVisible && !(film && inst.Where == ECargoLocation::Truck);
                Assets::NodeUtils::SetVisibleRecursive(binding.Node.Node, visible);
            }
            for (auto& root : semiRoot_)
                if (root) Assets::NodeUtils::SetVisibleRecursive(root, book_.Semi() >= 0 && groundVisible && !film);
            for (size_t t = 0; t < trucks_.size(); ++t)
            {
                const int truck = static_cast<int>(t);
                SetTruckAppearance(truck, book_.Flatbed(truck), book_.Saddle(truck), book_.Setup(truck), groundVisible);
                if (trucks_[t].OreLoad)
                {
                    const auto& bay = book_.Bay(static_cast<int>(t));
                    const bool loaded = film || std::any_of(bay.begin(), bay.end(), [this](const FBayItem& item)
                    {
                        const auto* type = book_.CargoType(item.Type);
                        return type && type->Bulk && (!book_.Expedition() || item.Type == "flint_bulk");
                    });
                    wear_[t].Filled = loaded;
                    if (wear_[t].Ore < 0.f || forceVisibility || film) wear_[t].Ore = loaded ? 1.f : 0.f;
                    Assets::NodeUtils::SetVisibleRecursive(trucks_[t].OreLoad, groundVisible && (loaded || wear_[t].Ore > 0.f));
                }
            }
        }
        if (changed || Reveal != EReveal::None || revealDirty_)
        {
            revealDirty_ = Reveal != EReveal::None;
            for (FStateBinding& binding : states_)
            {
                const bool active = StateActive(binding);
                if (active && binding.State.Phase == "closing")
                {
                    const float slide = 1.f - glm::smoothstep(0.8f, closureTime, RevealTime);
                    binding.State.Node->SetTranslation(binding.Home + glm::vec3(0.f, 0.f, 21.f) * slide);
                    binding.State.Node->RecalcTransform(true);
                    scene.MarkTransformDirty();
                }
                if (!changed && binding.Applied == int(active)) continue;
                Assets::NodeUtils::SetVisibleRecursive(binding.State.Node, groundVisible && active);
                scene.MarkDirty();
                if (binding.Applied != (active ? 1 : 0) && physics)
                {
                    for (const FBodyHome& body : binding.Bodies)
                    {
                        const glm::vec3 pos = active ? body.Position : body.Position - glm::vec3(0.0f, kHiddenDepth, 0.0f);
                        physics->SetBodyTransform(body.Body, pos, body.Rotation, true);
                    }
                }
                binding.Applied = active ? 1 : 0;
            }
            if (changed) scene.MarkDirty();
            appliedRevision_ = book_.Revision();
            appliedFilm_ = film;
            appliedGround_ = groundVisible;
        }

        UpdateWorkProps(deltaSeconds, groundVisible && !film, forceVisibility);
        for (int i = 0; i < static_cast<int>(trucks_.size()); ++i)
        {
            auto& wear = wear_[i];
            const auto& ore = trucks_[i].OreLoad;
            if (!ore || !trucks_[i].Saddle) continue;
            const float level = std::clamp(wear.Ore + deltaSeconds * (wear.Filled ? (book_.Expedition() ? 0.62f : 1.1f) : -1.35f), 0.f, 1.f);
            if (!changed && level == wear.Ore) continue;
            wear.Ore = level;
            const float scale = std::max(0.01f, level);
            ore->SetScale({1.f, scale, 1.f});
            ore->SetTranslation({0.f, 1.79f * (1.f - scale), 0.f});
            ore->RecalcTransform(true);
            const auto setup = book_.Setup(i);
            Assets::NodeUtils::SetVisibleRecursive(ore, groundVisible && level > 0.f &&
                !book_.Saddle(i) && !setup.Bare && !setup.Service());
        }
        if (relayBeacon_)
        {
            int level = 0;
            for (const std::string& id : book_.BeaconContracts())
            {
                level += book_.IsDone(id) ? 1 : 0;
            }
            const glm::vec3 target = beaconBaseScale_ * (glm::vec3(1.0f) + static_cast<float>(level) * glm::vec3(0.65f, 2.8f, 0.65f));
            const glm::vec3 current = relayBeacon_->Scale();
            if (glm::length(current - target) > 1.0e-3f)
            {
                relayBeacon_->SetScale(glm::mix(current, target, std::min(1.0f, deltaSeconds * 3.0f)));
                relayBeacon_->RecalcTransform(true);
            }
        }
    }

    const FSiteMarker* FHaulWorld::FreightSite(int truck, const glm::vec3& ground) const
    {
        if (const auto* here = SiteAt(ground)) return here;
        const auto* trailer = book_.Towing(truck) ? semiRoot_[book_.TrailerOf(truck)].get() : nullptr;
        if (trailer)
        {
            for (float x : {2.05f, 6.4f, -2.3f})
                if (const auto* site = SiteAt(trailer->WorldTranslation() + trailer->WorldRotation() * glm::vec3(x, 0, 0)))
                    return site;
        }
        return nullptr;
    }

    FHaulDestination FHaulWorld::Destination(int truck, const glm::vec3& groundPos) const
    {
        const auto* here = FreightSite(truck, groundPos);
        return book_.Destination(truck, here ? here->Id : std::string_view{});
    }

    void FHaulWorld::BuildHud(FHaulHud& out, int truck, const glm::vec3& playerGround, bool driving, float speedMs,
                              float maxHaulSpeedMs)
    {
        out.Roaming = true;
        out.Area = book_.Area();
        out.ContractsDone = book_.DoneCount();
        out.ContractsTotal = static_cast<int>(book_.Contracts().size());
        out.RequiredCount = book_.RequiredCount();
        out.RequiredDone = book_.RequiredDone();
        out.Contracts.clear();
        for (int c = 0; c < static_cast<int>(book_.Contracts().size()); ++c)
        {
            const FContractDef& def = book_.Contracts()[static_cast<size_t>(c)];
            FHaulHudContract hc{};
            hc.Id = def.Id;
            hc.Title = def.Title;
            hc.Brief = def.Brief;
            hc.Reward = def.Reward;
            hc.Chapter = def.Chapter;
            hc.Story = def.Story;
            hc.State = book_.State(c);
            hc.Tracked = (c == book_.Tracked());
            for (const FSystemDef& sys : book_.Systems())
            {
                if (sys.Id == def.System)
                {
                    hc.SystemName = sys.Name;
                }
            }
            for (const std::string& req : def.Requires)
            {
                const int r = book_.FindContract(req);
                hc.Requires += (hc.Requires.empty() ? "" : "、") +
                               (r >= 0 ? book_.Contracts()[static_cast<size_t>(r)].Title : req);
            }
            for (size_t t = 0; t < def.Tasks.size(); ++t)
            {
                const FTaskDef& task = def.Tasks[t];
                const int done = std::min(book_.Delivered(c, static_cast<int>(t)), task.Count);
                FHaulHudTask ht{};
                ht.CargoName = book_.CargoName(task.Cargo);
                ht.From = task.From;
                ht.To = task.To;
                ht.FromName = book_.SiteName(task.From);
                ht.ToName = book_.SiteName(task.To);
                ht.Delivered = done;
                ht.Count = task.Count;
                ht.Done = done >= task.Count;
                if (const FCargoTypeDef* type = book_.CargoType(task.Cargo))
                {
                    ht.CargoDesc = type->Desc;
                    ht.Hand = type->Hand;
                    ht.Fragile = type->Fragile;
                }
                ht.Text = fmt::format("{} {}/{}  {} 至 {}", ht.CargoName, done, task.Count, ht.FromName, ht.ToName);
                hc.Tasks.push_back(std::move(ht));
            }
            out.Contracts.push_back(std::move(hc));
        }

        out.Systems.clear();
        for (const FSystemDef& sys : book_.Systems())
        {
            FHaulHudSystem hs{sys.Name, sys.Code};
            for (int c = 0; c < static_cast<int>(book_.Contracts().size()); ++c)
            {
                if (book_.Contracts()[static_cast<size_t>(c)].System != sys.Id)
                {
                    continue;
                }
                ++hs.Total;
                hs.Done += book_.State(c) == EContractState::Done ? 1 : 0;
                hs.Started |= book_.State(c) != EContractState::Locked;
            }
            out.Systems.push_back(std::move(hs));
        }

        out.BayCapacity = book_.BayCapacity(truck);
        out.BedName = book_.BedName(truck);
        const auto setup = book_.Setup(truck);
        out.Equipment = book_.BedSwapEnabled() ? fmt::format("{} · {}", setup.EngineName(), setup.TireName()) : "重型 8×8 运载车";
        if (setup.Service())
            out.Equipment = fmt::format("{} {}{} · O 支援", book_.BedName(truck), book_.Stock(truck), setup.Repair() ? " 件" : " L");
        if (book_.Damage(truck) > 0)
            out.Equipment = fmt::format("损坏 {:.0f}% · {}", book_.Damage(truck), setup.Service() ? "O 支援" : "靠近维修斗按 O");
        out.ServiceStock = setup.Service() ? book_.Stock(truck) : -1;
        out.RepairBody = setup.Repair();
        out.Workshop = false;
        out.BayUsed = book_.BayUsedSlots(truck);
        out.BayItems.clear();
        for (const FBayItem& item : book_.Bay(truck))
        {
            out.BayItems.push_back(book_.CargoName(item.Type));
        }
        out.HasFragile = book_.HasFragile(truck);
        out.FragileIntegrity = book_.FragileIntegrity(truck);

        out.SiteName.clear();
        out.Prompt.clear();
        out.PromptAction = EHaulAction::None;
        out.PromptReady = false;
        out.PromptActionable = false;
        if (const FSiteMarker* site = FreightSite(truck, playerGround))
        {
            out.SiteName = book_.SiteName(site->Id);
            out.Workshop = book_.BedSwapEnabled() && site->Id == book_.GarageSite();
            if (driving && truck >= 0)
            {
                const FHaulResult preview = book_.Interact(truck, site->Id, true);
                const bool stopped = std::abs(speedMs) <= maxHaulSpeedMs;
                out.PromptReady = preview.Ok && stopped;
                std::string message = preview.Message;
                if (message.rfind(out.SiteName + " ", 0) == 0)
                {
                    message.erase(0, out.SiteName.size() + 1); // the banner already names the site
                }
                out.PromptAction = preview.Action;
                out.Prompt = message;
                out.PromptActionable = preview.Ok;
            }
        }

        out.HasTarget = false;
        out.TargetInRange = false;
        out.TargetFoot = false;
        const auto destination = Destination(truck, playerGround);
        const auto& stop = destination.Site;
        out.NeedsFrame = destination.NeedsFrame;
        out.TargetTruck = destination.Carrier;
        out.TargetCargo = destination.Carrier >= 0 && book_.BayHas(destination.Carrier, destination.Cargo)
            ? book_.CargoName(destination.Cargo) : std::string{};
        if (const FSiteMarker* target = stop.empty() ? nullptr : FindSite(stop))
        {
            out.HasTarget = true;
            out.TargetName = book_.SiteName(stop);
            out.TargetPosition = target->Position;
            out.TargetDistance = glm::length(glm::vec2(target->Position.x - playerGround.x, target->Position.z - playerGround.z));
            out.TargetInRange = out.TargetDistance <= target->Radius;
            out.TargetFoot = FootSite(stop);
        }

        out.RouteHint.clear();
        out.Route.clear();
        for (auto& alt : out.Alternatives) alt.clear();
        out.Branch.clear();
        out.Landmark.clear();
        out.GullyWarning = false;
        if (out.RequiredCount > 0 && !book_.ShiftComplete() && book_.Tracked() >= 0)
        {
            if (destination.NeedsFrame)
            {
                out.RouteHint = "回站按 K 改装带框斗";
            }
            else if (book_.Expedition() && destination.Carrier >= 0 && !book_.IsSemi(destination.Carrier))
                out.RouteHint = "按 M 再按 Enter 接管任务车辆";
            else if (destination.TopUp)
            {
                out.RouteHint = "按 T 再装一件，可一趟送齐";
            }
            else
            {
                const std::string& contract = book_.Contracts()[book_.Tracked()].Id;
                if (!roads_.Empty()) GuideGraph(out, playerGround, contract, stop);
                else GuideRoad(out, playerGround, contract, stop, book_.IsDone("west_bridge"),
                               book_.Expedition(), setup, book_.Towing(truck) ? 3000.f : book_.Payload(truck).Kg);
                if (out.GullyWarning)
                {
                    out.RouteHint = "西桥已断 · 沟深坡陡，建议绕行东谷";
                    out.Landmark.clear();
                }
            }
        }

        // Doors are walked to: near one, say where to stop and what to do instead of steering on.
        if (out.TargetFoot && driving && out.TargetDistance < 60.0f)
        {
            out.RouteHint = "车开不进去 · 就近停车，E 下车，到车尾按 T 抱货";
            out.Landmark.clear();
        }

        out.Sites.clear();
        for (const FSiteMarker& s : sites_)
        {
            if (s.Id == "breakdown" && !book_.Expedition()) continue;
            FHaulHudSite hs{};
            hs.Id = s.Id;
            hs.Name = book_.SiteName(s.Id);
            hs.Kind = s.Kind;
            if (const FSiteDef* def = book_.Site(s.Id))
            {
                hs.Category = def->Kind;
                hs.Code = def->Code;
                hs.HasFuel = def->Fuel;
                if (const int req = book_.FindContract(def->FuelRequires); req >= 0)
                {
                    hs.FuelRequires = book_.Contracts()[static_cast<size_t>(req)].Title;
                }
            }
            for (int c = 0; c < static_cast<int>(book_.Contracts().size()); ++c)
            {
                const FContractDef& def = book_.Contracts()[static_cast<size_t>(c)];
                const EContractState state = book_.State(c);
                bool dropsHere = false;
                for (size_t ti = 0; ti < def.Tasks.size(); ++ti)
                {
                    const FTaskDef& task = def.Tasks[ti];
                    if (task.From == s.Id && state != EContractState::Done &&
                        std::none_of(hs.Supplies.begin(), hs.Supplies.end(),
                                     [&](const FHaulHudSupply& x) { return x.CargoName == book_.CargoName(task.Cargo); }))
                    {
                        const FCargoTypeDef* type = book_.CargoType(task.Cargo);
                        hs.Supplies.push_back({book_.CargoName(task.Cargo), book_.DepotStock(s.Id, task.Cargo), type && type->Fragile});
                    }
                    if (task.To == s.Id)
                    {
                        dropsHere = true;
                        hs.Demands.push_back({def.Title, book_.CargoName(task.Cargo),
                                              std::min(book_.Delivered(c, static_cast<int>(ti)), task.Count), task.Count, state});
                    }
                }
                if (dropsHere && !def.Reward.empty())
                {
                    hs.Changes.push_back({def.Reward, state == EContractState::Done});
                }
            }
            if (const int c = book_.ContractForSite(s.Id); c >= 0)
            {
                hs.TargetContract = book_.Contracts()[static_cast<size_t>(c)].Id;
                hs.TargetTracked = (c == book_.Tracked());
            }
            hs.Position = s.Position;
            hs.Radius = s.Radius;
            hs.FuelOpen = book_.IsFuelOpen(s.Id);
            hs.Target = (s.Id == stop);
            hs.Foot = FootSite(s.Id);
            out.Sites.push_back(std::move(hs));
        }
        out.Minimap = &minimap_;
        out.PlayerPosition = playerGround;
    }

    void FHaulWorld::BuildMinimap()
    {
        constexpr int kRes = 200;
        minimap_ = {};
        minimap_.Min = mapArea_.Min;
        minimap_.Max = mapArea_.Max;
        minimap_.Resolution = kRes;
        minimap_.Cells.assign(static_cast<size_t>(kRes * kRes), FHaulMinimap::Shallow);
        const glm::vec2 size = minimap_.Max - minimap_.Min;
        for (int r = 0; r < kRes; ++r)
        {
            for (int c = 0; c < kRes; ++c)
            {
                const float x = minimap_.Min.x + (static_cast<float>(c) + 0.5f) * size.x / kRes;
                const float z = minimap_.Min.y + (static_cast<float>(r) + 0.5f) * size.y / kRes;
                const Runtime::TerrainComponent* terrain = nullptr;
                for (const Runtime::TerrainComponent* t : terrains_)
                {
                    if (t && t->HasData() && t->ContainsWorld(x, z))
                    {
                        terrain = t;
                        break;
                    }
                }
                if (!terrain)
                {
                    minimap_.Cells[static_cast<size_t>(r * kRes + c)] = FHaulMinimap::High;
                    continue;
                }
                const float h = terrain->SampleHeight(x, z);
                const ESurfaceType surface = FSurfaceQuery::SampleTerrain(*terrain, x, z);
                uint8_t cell = FHaulMinimap::Shallow;
                if (surface == ESurfaceType::PackedRoad)
                {
                    cell = FHaulMinimap::Road;
                }
                else if (h < mapArea_.PitBelowY &&
                         glm::length(glm::vec2(x, z) - mapArea_.PitCenter) < mapArea_.PitRadius)
                {
                    cell = FHaulMinimap::Pit;
                }
                else if (surface == ESurfaceType::BlackIce)
                {
                    cell = FHaulMinimap::Ice;
                }
                else if (surface == ESurfaceType::DeepSnow)
                {
                    cell = FHaulMinimap::Deep;
                }
                else if (terrain->SampleSlopeDegrees(x, z) > 24.0f)
                {
                    cell = FHaulMinimap::High;
                }
                minimap_.Cells[static_cast<size_t>(r * kRes + c)] = cell;
            }
        }
    }
}
