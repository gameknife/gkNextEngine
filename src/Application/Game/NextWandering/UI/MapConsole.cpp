#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/MapConsole.hpp"

#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"

#include <ThirdParty/fontawesome/IconsFontAwesome6.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

#include <fmt/format.h>

namespace NextWandering
{
    const char* MapTabName(EMapTab tab)
    {
        switch (tab)
        {
        case EMapTab::Fleet: return "fleet";
        case EMapTab::Sites: return "sites";
        case EMapTab::Contracts:
        default:             return "contracts";
        }
    }
}

namespace NextWandering::Ui
{
    namespace
    {
        // Layout, 1080p reference pixels. Helpers carry a Console prefix: the unity build merges
        // the anonymous namespaces of the UI sources.
        constexpr float kConsoleMargin = 24.0f;
        constexpr float kConsoleGap = 12.0f;
        constexpr float kConsoleTopBarH = 66.0f;
        constexpr float kConsoleLeftW = 372.0f;
        constexpr float kConsoleCardW = 384.0f;
        constexpr float kConsoleChart = 196.0f;
        constexpr float kConsoleChartBlockH = kConsoleChart + 60.0f;
        constexpr float kConsoleBeaconM = 28.0f; // site badge height above the ground ring (metres)
        constexpr float kConsoleClickPx = 4.0f;  // press-to-release travel that still counts as a click

        constexpr ImGuiWindowFlags kConsoleWindowFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse;

        struct FConsoleMarker
        {
            std::string Key;
            ImVec2 Pos{};
            float Radius = 0.0f;
        };

        ImU32 ConsoleRoleColour(const std::string& role)
        {
            if (role == "garage") return Col::SiteGarage;
            if (role == "fuel") return Col::SiteFuel;
            if (role == "deliver") return Col::SiteDeliver;
            return Col::SiteLoad;
        }

        const char* ConsoleRoleName(const std::string& role)
        {
            if (role == "garage") return "车库";
            if (role == "fuel") return "加油点";
            if (role == "deliver") return "交付点";
            return "装货点";
        }

        const char* ConsoleCategoryIcon(const std::string& category)
        {
            if (category == "shaft") return ICON_FA_ELEVATOR;
            if (category == "yard") return ICON_FA_CUBES_STACKED;
            if (category == "depot") return ICON_FA_WAREHOUSE;
            if (category == "relay") return ICON_FA_TOWER_BROADCAST;
            if (category == "power") return ICON_FA_BOLT;
            if (category == "bridge") return ICON_FA_BRIDGE;
            if (category == "wreck") return ICON_FA_TRUCK_MONSTER;
            if (category == "observatory") return ICON_FA_TOWER_OBSERVATION;
            if (category == "tanker") return ICON_FA_TRUCK_DROPLET;
            if (category == "town") return ICON_FA_CITY;
            if (category == "camp") return ICON_FA_CAMPGROUND;
            if (category == "glacier") return ICON_FA_MOUNTAIN;
            if (category == "tower") return ICON_FA_TOWER_CELL;
            // S-1 south works (second take)
            if (category == "muck") return ICON_FA_HILL_ROCKSLIDE;
            if (category == "spoil") return ICON_FA_MOUND;
            if (category == "lift") return ICON_FA_RING;
            if (category == "thaw") return ICON_FA_FIRE_BURNER;
            if (category == "survey") return ICON_FA_SATELLITE_DISH;
            return ICON_FA_LOCATION_DOT;
        }

        const char* ConsoleCategoryName(const std::string& category)
        {
            if (category == "shaft") return "升降井地表站";
            if (category == "yard") return "火石装车站";
            if (category == "depot") return "物资仓库";
            if (category == "relay") return "火石中继台";
            if (category == "power") return "电力设施";
            if (category == "bridge") return "桥梁工地";
            if (category == "wreck") return "抛锚车辆";
            if (category == "observatory") return "观测站";
            if (category == "tanker") return "补给油罐车";
            if (category == "town") return "冰封城镇";
            if (category == "camp") return "钻探营地";
            if (category == "glacier") return "冰川观测站";
            if (category == "tower") return "通讯中继塔";
            if (category == "muck") return "出渣装车站";
            if (category == "spoil") return "排土场";
            if (category == "lift") return "井口吊装台";
            if (category == "thaw") return "热融站";
            if (category == "survey") return "井壁监测站";
            return "站点";
        }

        std::string ConsoleDistance(float metres)
        {
            return metres >= 1000.0f ? fmt::format("{:.1f} km", metres / 1000.0f) : fmt::format("{:.0f} m", metres);
        }

        float ConsoleFlatDistance(const glm::vec3& a, const glm::vec3& b)
        {
            return glm::length(glm::vec2(a.x - b.x, a.z - b.z));
        }

        const FHaulHudSite* ConsoleFindSite(const FHaulHud& haul, std::string_view id)
        {
            for (const FHaulHudSite& s : haul.Sites)
            {
                if (s.Id == id) return &s;
            }
            return nullptr;
        }

        const FHaulHudContract* ConsoleFindContract(const FHaulHud& haul, std::string_view id)
        {
            for (const FHaulHudContract& c : haul.Contracts)
            {
                if (c.Id == id) return &c;
            }
            return nullptr;
        }

        const FHaulHudTruck* ConsoleFindTruck(const FHaulHud& haul, std::string_view index)
        {
            for (const FHaulHudTruck& t : haul.Trucks)
            {
                if (std::to_string(t.Index) == index) return &t;
            }
            return nullptr;
        }

        int ConsoleTasksDone(const FHaulHudContract& c)
        {
            return static_cast<int>(std::count_if(c.Tasks.begin(), c.Tasks.end(), [](const FHaulHudTask& t) { return t.Done; }));
        }

        // ---------------------------------------------------------------------------------------
        // ImGui plumbing: bare windows the console draws into itself.

        bool ConsoleBeginWindow(const char* id, ImVec2 min, ImVec2 max)
        {
            ImGui::SetNextWindowPos(min, ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(std::max(8.0f, max.x - min.x), std::max(8.0f, max.y - min.y)), ImGuiCond_Always);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
            const bool open = ImGui::Begin(id, nullptr, kConsoleWindowFlags);
            ImGui::PopStyleVar(3);
            return open;
        }

        // Invisible hit area over a screen rect of the current window; true when clicked.
        bool ConsoleHit(const char* id, ImVec2 min, ImVec2 max, bool* hovered)
        {
            ImGui::SetCursorScreenPos(min);
            const bool clicked = ImGui::InvisibleButton(id, ImVec2(std::max(1.0f, max.x - min.x), std::max(1.0f, max.y - min.y)));
            const bool hot = ImGui::IsItemHovered();
            if (hot)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            if (hovered)
            {
                *hovered = hot;
            }
            return clicked;
        }

        // ---------------------------------------------------------------------------------------
        // Small pieces

        float ConsoleBadge(ImDrawList* dl, float right, float top, std::string_view text, ImU32 col, float a)
        {
            const ImVec2 ts = Measure(EFont::Body, text, 0.86f);
            const ImVec2 min(right - ts.x - Px(14.0f), top);
            const ImVec2 max(right, top + ts.y + Px(4.0f));
            dl->AddCircleFilled(ImVec2(min.x + Px(2.0f), (min.y + max.y) * 0.5f), Px(2.5f), Alpha(col, a));
            Text(dl, EFont::Body, ImVec2(min.x + Px(10.0f), top + Px(2.0f)), col, text, a, false, 0.86f);
            return max.x - min.x;
        }

        void ConsoleRowBack(ImDrawList* dl, ImVec2 min, ImVec2 max, bool selected, bool hovered, float a)
        {
            // Reveal a newly focused row once, leaving subsequent mouse-wheel scrolling alone.
            auto* storage = ImGui::GetStateStorage();
            const auto rowId = ImGui::GetItemID();
            if (selected && !storage->GetBool(rowId) && !ImGui::IsItemVisible()) ImGui::SetScrollHereY(.5f);
            storage->SetBool(rowId, selected);
            if (selected || hovered)
            {
                const ImU32 tint = selected ? Col::Amber : Col::Nav;
                const ImU32 start = Alpha(tint, a * (selected ? 0.24f : 0.14f));
                const ImU32 end = Alpha(tint, 0.0f);
                dl->AddRectFilledMultiColor(min, max, start, end, end, start);
                dl->AddRectFilled(ImVec2(min.x + Px(12.0f), max.y - Px(2.0f)),
                                  ImVec2(min.x + Px(58.0f), max.y), Alpha(tint, a));
            }
        }

        void ConsoleSiteBadge(ImDrawList* dl, ImVec2 c, float r, ImU32 col, const char* icon, float a, bool selected,
                              float pulse)
        {
            if (selected)
            {
                dl->AddCircle(c, r + Px(5.0f) + Px(3.0f) * pulse, Alpha(Col::Amber, a * (1.0f - 0.5f * pulse)), 32,
                              std::max(1.0f, Px(2.0f)));
            }
            dl->AddCircleFilled(c, r, Alpha(Col::Plate, a), 28);
            dl->AddCircle(c, r, Alpha(selected ? Col::Amber : col, a), 28, std::max(1.0f, Px(selected ? 2.4f : 1.6f)));
            Icon(dl, c, icon, col, a, r / Size(EFont::Bold));
        }

        void ConsoleLabel(ImDrawList* dl, ImVec2 pos, EFont font, ImU32 col, std::string_view text, float a)
        {
            const ImVec2 ts = Measure(font, text);
            dl->AddRectFilled(ImVec2(pos.x - Px(5.0f), pos.y - Px(1.0f)), ImVec2(pos.x + ts.x + Px(5.0f), pos.y + ts.y + Px(1.0f)),
                              Alpha(Col::Plate, a * 0.86f));
            Text(dl, font, pos, col, text, a);
        }

        // Label / value line of the detail card; returns the next y.
        float ConsoleInfoRow(ImDrawList* dl, float x, float w, float y, std::string_view label, std::string_view value,
                             ImU32 valueCol, float a)
        {
            Text(dl, EFont::Body, ImVec2(x, y + Px(5.0f)), Col::TextDim, label, a);
            const ImVec2 vs = Measure(EFont::Body, value);
            Text(dl, EFont::Body, ImVec2(x + w - vs.x, y + Px(5.0f)), valueCol, value, a);
            const float bottom = y + Px(32.0f);
            dl->AddLine(ImVec2(x, bottom), ImVec2(x + w, bottom), Alpha(Col::Hairline, a));
            return bottom;
        }

        // Card button; primary = amber fill. True when clicked (never while disabled).
        bool ConsoleButton(ImDrawList* dl, const char* id, ImVec2 min, ImVec2 max, std::string_view label, std::string_view key,
                           bool primary, bool enabled, float a)
        {
            bool hot = false;
            const bool clicked = ConsoleHit(id, min, max, &hot) && enabled;
            ImU32 fill = Col::PlateRaised;
            ImU32 ink = enabled ? Col::Text : Col::TextDim;
            if (enabled && primary)
            {
                fill = hot ? Mix(Col::Amber, IM_COL32(255, 255, 255, 255), 0.2f) : Col::Amber;
                ink = Col::Ink;
            }
            else if (enabled && hot)
            {
                fill = Mix(Col::PlateRaised, IM_COL32(255, 255, 255, 255), 0.1f);
            }
            Plate(dl, min, max, a, FPlateStyle{.Fill = fill, .Outline = (enabled && !primary) ? Col::Hairline : 0u, .Chamfer = 6.0f});
            const ImVec2 ls = Measure(EFont::Bold, label);
            const float kw = key.empty() ? 0.0f : KeycapWidth(key) + Px(10.0f);
            const float cx = (min.x + max.x) * 0.5f - (ls.x + kw) * 0.5f;
            const float cy = (min.y + max.y) * 0.5f;
            Text(dl, EFont::Bold, ImVec2(cx, cy - ls.y * 0.5f), ink, label, a);
            if (!key.empty())
            {
                Keycap(dl, ImVec2(cx + ls.x + Px(10.0f), cy - Px(12.0f)), key, a);
            }
            return clicked;
        }

        // Card section header: Chinese title, English code, hairline; returns the next y.
        float ConsoleSection(ImDrawList* dl, float x, float w, float y, std::string_view title, std::string_view code, float a)
        {
            y += Px(14.0f);
            const ImVec2 ts = Measure(EFont::Body, title);
            Text(dl, EFont::Body, ImVec2(x, y), Col::TextDim, title, a);
            const float capH = Measure(EFont::Caption, "A").y;
            Caption(dl, ImVec2(x + ts.x + Px(8.0f), y + ts.y - capH - Px(2.0f)), IM_COL32(110, 120, 132, 255), code, a);
            y += ts.y + Px(4.0f);
            dl->AddLine(ImVec2(x, y), ImVec2(x + w, y), Alpha(Col::Hairline, a));
            return y + Px(6.0f);
        }

        ImU32 ConsoleSurfaceColour(uint8_t cell)
        {
            switch (cell)
            {
            case FHaulMinimap::Road: return IM_COL32(204, 170, 118, 255);
            case FHaulMinimap::Ice:  return IM_COL32(132, 118, 222, 255);
            case FHaulMinimap::Deep: return IM_COL32(98, 118, 146, 255);
            case FHaulMinimap::Pit:  return IM_COL32(22, 26, 38, 255);
            case FHaulMinimap::High: return IM_COL32(66, 72, 86, 255);
            case FHaulMinimap::Shallow:
            default:                 return IM_COL32(168, 186, 206, 255);
            }
        }

        // ---------------------------------------------------------------------------------------
        // Map markings (background draw list: under the console windows, over the live terrain)

        void ConsoleWorldLine(ImDrawList* dl, const ImGuiViewport* vp, const glm::mat4& viewProj, const glm::vec3& from,
                              const glm::vec3& to, int pieces, ImU32 col, float thickness)
        {
            ImVec2 prev{};
            bool hasPrev = Project(from, viewProj, vp, prev);
            for (int i = 1; i <= pieces; ++i)
            {
                ImVec2 cur{};
                const bool ok = Project(glm::mix(from, to, static_cast<float>(i) / static_cast<float>(pieces)), viewProj, vp, cur);
                if (ok && hasPrev)
                {
                    dl->AddLine(prev, cur, col, thickness);
                }
                prev = cur;
                hasPrev = ok;
            }
        }

        bool ConsoleGroundRing(const ImGuiViewport* vp, const glm::mat4& viewProj, const glm::vec3& centre, float radius,
                               int pieces, std::vector<ImVec2>& out)
        {
            out.clear();
            for (int i = 0; i < pieces; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(pieces) * 6.2831853f;
                ImVec2 p{};
                if (!Project(centre + glm::vec3(std::cos(t) * radius, 0.0f, std::sin(t) * radius), viewProj, vp, p))
                {
                    return false;
                }
                out.push_back(p);
            }
            return true;
        }

        // One task of the selected contract: a lifted, flowing arc from pickup to drop site with an
        // arrowhead; returns the arc's apex on screen (for the cargo label), or false off screen.
        bool ConsoleTaskArc(ImDrawList* dl, const ImGuiViewport* vp, const glm::mat4& viewProj, const glm::vec3& from,
                            const glm::vec3& to, float lift, ImU32 col, float a, float time, ImVec2& apex, ImVec2& chord)
        {
            constexpr int kPieces = 40;
            ImVec2 pts[kPieces + 1];
            bool ok[kPieces + 1];
            const glm::vec3 base(0.0f, kConsoleBeaconM * 0.5f, 0.0f);
            for (int i = 0; i <= kPieces; ++i)
            {
                const float t = static_cast<float>(i) / kPieces;
                const glm::vec3 p = glm::mix(from, to, t) + base + glm::vec3(0.0f, std::sin(t * 3.1415927f) * lift, 0.0f);
                ok[i] = Project(p, viewProj, vp, pts[i], 1.6f);
            }
            const int shift = static_cast<int>(time * 10.0f);
            const float thick = std::max(1.5f, Px(2.6f));
            for (int i = 0; i < kPieces; ++i)
            {
                if (ok[i] && ok[i + 1] && ((i + 4000 - shift) % 4) != 0)
                {
                    dl->AddLine(pts[i], pts[i + 1], Alpha(col, a), thick);
                }
            }
            if (ok[0])
            {
                dl->AddCircleFilled(pts[0], Px(4.0f), Alpha(col, a), 12);
            }
            if (ok[kPieces] && ok[kPieces - 3])
            {
                glm::vec2 d(pts[kPieces].x - pts[kPieces - 3].x, pts[kPieces].y - pts[kPieces - 3].y);
                d = glm::length(d) > 1.0e-3f ? glm::normalize(d) : glm::vec2(0.0f, 1.0f);
                const glm::vec2 n(-d.y, d.x);
                const float s = Px(10.0f);
                const ImVec2 tip = pts[kPieces];
                dl->AddTriangleFilled(tip, ImVec2(tip.x - d.x * s + n.x * s * 0.6f, tip.y - d.y * s + n.y * s * 0.6f),
                                      ImVec2(tip.x - d.x * s - n.x * s * 0.6f, tip.y - d.y * s - n.y * s * 0.6f), Alpha(col, a));
            }
            apex = pts[kPieces / 2];
            chord = ImVec2(pts[kPieces].x - pts[0].x, pts[kPieces].y - pts[0].y);
            return ok[kPieces / 2];
        }

        std::vector<FConsoleMarker> ConsoleCollectMarkers(const ImGuiViewport* vp, const glm::mat4& viewProj, const FHaulHud& haul)
        {
            std::vector<FConsoleMarker> markers;
            for (const FHaulHudSite& s : haul.Sites)
            {
                ImVec2 p{};
                if (s.Foot && !s.Target) continue; // doors show only as the walk's destination
                if (Project(s.Position + glm::vec3(0.0f, kConsoleBeaconM, 0.0f), viewProj, vp, p))
                {
                    markers.push_back({"site:" + s.Id, p, Px(17.0f)});
                }
            }
            for (const FHaulHudTruck& t : haul.Trucks)
            {
                ImVec2 p{};
                if (Project(t.Position, viewProj, vp, p))
                {
                    markers.push_back({"truck:" + std::to_string(t.Index), p, Px(15.0f)});
                }
            }
            return markers;
        }

        std::string ConsolePick(const std::vector<FConsoleMarker>& markers, ImVec2 mouse)
        {
            std::string best;
            float bestD = FLT_MAX;
            for (const FConsoleMarker& m : markers)
            {
                const float d = std::hypot(mouse.x - m.Pos.x, mouse.y - m.Pos.y);
                if (d <= m.Radius && d < bestD)
                {
                    bestD = d;
                    best = m.Key;
                }
            }
            return best;
        }

        void ConsoleDrawMap(ImDrawList* dl, const ImGuiViewport* vp, const glm::mat4& viewProj, const FHudSnapshot& s,
                            const std::string& hover, const std::string& selected, float a)
        {
            // A selected contract lights up its sites and draws each task's pickup -> drop arc.
            const FHaulHudContract* focus =
                selected.rfind("contract:", 0) == 0 ? ConsoleFindContract(s.Haul, std::string_view(selected).substr(9)) : nullptr;
            auto involved = [focus](const std::string& id)
            {
                if (!focus)
                {
                    return false;
                }
                return std::any_of(focus->Tasks.begin(), focus->Tasks.end(),
                                   [&](const FHaulHudTask& t) { return t.From == id || t.To == id; });
            };
            const FHaulHud& haul = s.Haul;
            const FOrbitalMapHud& map = s.Map;
            const ImVec2 o = vp->Pos;
            const float w = vp->Size.x;
            const float h = vp->Size.y;
            const float time = static_cast<float>(ImGui::GetTime());
            const float pulse = 0.5f + 0.5f * std::sin(time * 4.0f);

            // Console glass: a cold tint and faint scanlines over the live image.
            dl->AddRectFilled(o, ImVec2(o.x + w, o.y + h), Alpha(IM_COL32(6, 16, 30, 72), a));
            for (float y = o.y + std::fmod(time * 18.0f, 3.0f); y < o.y + h; y += 3.0f)
            {
                dl->AddLine(ImVec2(o.x, y), ImVec2(o.x + w, y), Alpha(IM_COL32(150, 210, 255, 7), a));
            }

            // Survey grid every 100 m on the mean ground plane, and the work-area boundary.
            const float gy = map.GroundY;
            const glm::vec2 lo = map.AreaMin;
            const glm::vec2 hi = map.AreaMax;
            const ImU32 gridCol = Alpha(IM_COL32(113, 212, 255, 30), a);
            for (float x = std::ceil(lo.x / 100.0f) * 100.0f; x <= hi.x + 0.1f; x += 100.0f)
            {
                ConsoleWorldLine(dl, vp, viewProj, {x, gy, lo.y}, {x, gy, hi.y}, 24, gridCol, 1.0f);
            }
            for (float z = std::ceil(lo.y / 100.0f) * 100.0f; z <= hi.y + 0.1f; z += 100.0f)
            {
                ConsoleWorldLine(dl, vp, viewProj, {lo.x, gy, z}, {hi.x, gy, z}, 24, gridCol, 1.0f);
            }
            const glm::vec2 blo = map.BoundsMin;
            const glm::vec2 bhi = map.BoundsMax;
            const glm::vec3 corners[4] = {{blo.x, gy, blo.y}, {bhi.x, gy, blo.y}, {bhi.x, gy, bhi.y}, {blo.x, gy, bhi.y}};
            for (int i = 0; i < 4; ++i)
            {
                ConsoleWorldLine(dl, vp, viewProj, corners[i], corners[(i + 1) % 4], 32, Alpha(Col::Nav, a * 0.66f), Px(1.8f));
            }

            // Draw local alternatives below the active road so shared ends stay amber.
            for (const auto& branch : haul.Alternatives)
            {
                for (size_t i = 1; i < branch.size(); ++i)
                {
                    ConsoleWorldLine(dl, vp, viewProj, branch[i-1], branch[i], 4, Alpha(Col::Plate, a), Px(5.f));
                    ConsoleWorldLine(dl, vp, viewProj, branch[i-1], branch[i], 4, Alpha(Col::Text, a * 0.9f), Px(2.f));
                }
            }
            if (!haul.Branch.empty())
            {
                const auto title = fmt::format("黄线  {}    /    白线  备选路", haul.Branch);
                ConsoleLabel(dl, {vp->Pos.x + (vp->Size.x - Measure(EFont::Bold, title).x) * 0.5f,
                                  vp->Pos.y + vp->Size.y - Px(108)}, EFont::Bold, Col::Amber, title, a);
            }
            // Amber follows the road. The animated cyan chord is a bearing only.
            if (haul.Route.size() > 1)
            {
                for (size_t i = 1; i < haul.Route.size(); ++i)
                {
                    const auto& from = haul.Route[i - 1];
                    const auto& to = haul.Route[i];
                    ConsoleWorldLine(dl, vp, viewProj, from, to, 4, Alpha(Col::Plate, a), Px(7.0f));
                    ConsoleWorldLine(dl, vp, viewProj, from, to, 4, Alpha(Col::Amber, a), Px(3.5f));
                }
            }

            glm::vec3 playerPos = haul.PlayerPosition;
            for (const FHaulHudTruck& t : haul.Trucks)
            {
                if (t.Active)
                {
                    playerPos = t.Position;
                }
            }
            if (haul.HasTarget && !haul.TargetInRange)
            {
                ImVec2 p{};
                ImVec2 q{};
                if (Project(playerPos, viewProj, vp, p) && Project(haul.TargetPosition, viewProj, vp, q))
                {
                    const float len = std::hypot(q.x - p.x, q.y - p.y);
                    const int dashes = std::max(1, static_cast<int>(len / Px(16.0f)));
                    const float phase = std::fmod(time * 1.6f, 1.0f);
                    for (int i = 0; i < dashes; ++i)
                    {
                        const float t0 = (static_cast<float>(i) + phase) / static_cast<float>(dashes);
                        const float t1 = std::min(1.0f, t0 + 0.5f / static_cast<float>(dashes));
                        dl->AddLine(ImVec2(p.x + (q.x - p.x) * t0, p.y + (q.y - p.y) * t0),
                                    ImVec2(p.x + (q.x - p.x) * t1, p.y + (q.y - p.y) * t1), Alpha(Col::Nav, a * 0.85f),
                                    Px(2.2f));
                    }
                    // Distance on the route's midpoint, nudged off the line (perpendicular).
                    const float nl = std::max(1.0f, len);
                    const ImVec2 mid((p.x + q.x) * 0.5f + (q.y - p.y) / nl * Px(16.0f), (p.y + q.y) * 0.5f - (q.x - p.x) / nl * Px(16.0f));
                    const std::string dist = (haul.Route.empty() ? "" : "直线 ") + ConsoleDistance(haul.TargetDistance);
                    const ImVec2 ds = Measure(EFont::Bold, dist);
                    if (len > ds.x * 3.0f)
                    {
                        ConsoleLabel(dl, ImVec2(mid.x - ds.x * 0.5f, mid.y - ds.y * 0.5f), EFont::Bold, Col::Nav, dist, a);
                    }
                }
            }

            if (focus)
            {
                for (size_t i = 0; i < focus->Tasks.size(); ++i)
                {
                    const FHaulHudTask& task = focus->Tasks[i];
                    const FHaulHudSite* from = ConsoleFindSite(haul, task.From);
                    const FHaulHudSite* to = ConsoleFindSite(haul, task.To);
                    if (!from || !to || from == to)
                    {
                        continue;
                    }
                    const float dist = ConsoleFlatDistance(from->Position, to->Position);
                    const float lift = std::clamp(dist * 0.22f, 30.0f, 160.0f) * (1.0f + 0.45f * static_cast<float>(i));
                    const ImU32 col = task.Done ? Col::Ok : Col::Amber;
                    ImVec2 apex{};
                    ImVec2 chord{};
                    if (ConsoleTaskArc(dl, vp, viewProj, from->Position, to->Position, lift, col, a * (task.Done ? 0.55f : 1.0f), time,
                                       apex, chord))
                    {
                        // Cargo and count beside the arc's apex: left of a steep arc, above a flat one.
                        const std::string label = fmt::format("{} {}/{}", task.CargoName, task.Delivered, task.Count);
                        const ImVec2 ls = Measure(EFont::Bold, label);
                        const bool steep = std::abs(chord.x) < std::abs(chord.y);
                        const ImVec2 lp = steep ? ImVec2(apex.x - ls.x - Px(14.0f), apex.y - ls.y * 0.5f)
                                                : ImVec2(apex.x - ls.x * 0.5f, apex.y - ls.y - Px(10.0f));
                        ConsoleLabel(dl, lp, EFont::Bold, col, label, a);
                    }
                }
            }

            // Sites: ground ring, beacon line, category badge, name.
            std::vector<ImVec2> ring;
            for (const FHaulHudSite& site : haul.Sites)
            {
                if (site.Foot && !site.Target) continue;
                const std::string key = "site:" + site.Id;
                const bool emph = involved(site.Id);
                const bool hot = (key == hover) || emph;
                const bool sel = (key == selected);
                // Sites the selected contract does not use step back. Dimmed by colour, not alpha:
                // UI blends in linear space and see-through plates wash out over snow.
                const bool dim = focus && !emph && key != hover && !sel;
                const ImU32 col = dim ? Mix(ConsoleRoleColour(site.Kind), IM_COL32(110, 118, 128, 255), 0.7f) : ConsoleRoleColour(site.Kind);
                ImVec2 g{};
                ImVec2 t{};
                if (!Project(site.Position, viewProj, vp, g) ||
                    !Project(site.Position + glm::vec3(0.0f, kConsoleBeaconM, 0.0f), viewProj, vp, t))
                {
                    continue;
                }
                const float radius = std::max(6.0f, site.Radius);
                if (ConsoleGroundRing(vp, viewProj, site.Position, radius, 28, ring))
                {
                    dl->AddConvexPolyFilled(ring.data(), static_cast<int>(ring.size()), Alpha(col, a * (hot || sel ? 0.32f : 0.18f)));
                    dl->AddPolyline(ring.data(), static_cast<int>(ring.size()), Alpha(sel ? Col::Amber : col, a * 0.9f),
                                    ImDrawFlags_Closed, Px(1.6f));
                }
                if (site.Target && !dim && ConsoleGroundRing(vp, viewProj, site.Position, radius * (1.35f + 0.35f * pulse), 32, ring))
                {
                    dl->AddPolyline(ring.data(), static_cast<int>(ring.size()), Alpha(Col::Nav, a * (1.0f - 0.6f * pulse)),
                                    ImDrawFlags_Closed, Px(2.2f));
                }
                dl->AddLine(g, t, Alpha(col, a * 0.75f), Px(1.5f));
                const float r = Px(hot || sel ? 17.0f : (dim ? 10.0f : 13.0f));
                if (emph && !sel)
                {
                    dl->AddCircle(t, r + Px(4.0f), Alpha(Col::Amber, a), 32, std::max(1.0f, Px(2.0f)));
                }
                ConsoleSiteBadge(dl, t, r, col, ConsoleCategoryIcon(site.Category), a, sel, pulse);

                // Names only where the eye is: the target, the selection, the selected contract's sites
                // and whatever is under the cursor. The rest stay icons; the 设施 tab lists them all.
                if (!hot && !sel && !site.Target) continue;
                const float lx = t.x + r + Px(9.0f);
                const EFont nameFont = hot || sel ? EFont::Bold : EFont::Body;
                const float nameH = Measure(nameFont, site.Name).y;
                const float ly = t.y - nameH * 0.5f;
                const ImU32 nameCol = hot || sel ? Col::Text : (dim ? Col::TextDim : IM_COL32(206, 214, 222, 255));
                ConsoleLabel(dl, ImVec2(lx, ly), nameFont, nameCol, site.Name, a);
                float below = ly + nameH + Px(4.0f);
                if ((hot || sel) && !site.Code.empty())
                {
                    Caption(dl, ImVec2(lx, below), Col::TextDim, site.Code, a);
                    below += Measure(EFont::Caption, "A").y + Px(3.0f);
                }
                if (site.Target && !dim)
                {
                    ConsoleLabel(dl, ImVec2(lx, below), EFont::Body, Col::Nav, "当前目标", a);
                }
            }

            for (int i = 0; i < 2; ++i)
            {
                ImVec2 c{};
                if (haul.SemiLabel[i].empty() || !Project(haul.SemiPos[i], viewProj, vp, c)) continue;
                dl->AddCircleFilled(c, Px(5), Alpha(Col::Amber, a));
                const std::string_view label = haul.SemiLabel[i];
                Caption(dl, {c.x + Px(8), c.y + Px(4 + i * 15)}, Col::Amber, label.substr(0, label.find(' ')), a);
            }

            // Trucks: chevrons along their heading, hull code beside.
            for (const FHaulHudTruck& tr : haul.Trucks)
            {
                const std::string key = "truck:" + std::to_string(tr.Index);
                const bool hot = (key == hover);
                const bool sel = (key == selected);
                const glm::vec3 fwd(std::cos(tr.Heading), 0.0f, -std::sin(tr.Heading));
                ImVec2 c{};
                ImVec2 ahead{};
                if (!Project(tr.Position, viewProj, vp, c) || !Project(tr.Position + fwd * 10.0f, viewProj, vp, ahead))
                {
                    continue;
                }
                glm::vec2 dir(ahead.x - c.x, ahead.y - c.y);
                dir = glm::length(dir) > 1.0e-3f ? glm::normalize(dir) : glm::vec2(0.0f, -1.0f);
                const glm::vec2 n(-dir.y, dir.x);
                const float len = Px(tr.Player ? 12.0f : 9.0f) * (hot ? 1.25f : 1.0f);
                const ImU32 col = tr.Player ? Col::Amber : IM_COL32(205, 215, 228, 255);
                const ImVec2 tip(c.x + dir.x * len, c.y + dir.y * len);
                const ImVec2 l(c.x - dir.x * len * 0.7f + n.x * len * 0.7f, c.y - dir.y * len * 0.7f + n.y * len * 0.7f);
                const ImVec2 rr(c.x - dir.x * len * 0.7f - n.x * len * 0.7f, c.y - dir.y * len * 0.7f - n.y * len * 0.7f);
                dl->AddTriangleFilled(tip, l, rr, Alpha(col, a));
                dl->AddTriangle(tip, l, rr, Alpha(IM_COL32(0, 0, 0, 200), a), 1.2f);
                if (sel)
                {
                    dl->AddCircle(c, Px(18.0f) + Px(4.0f) * pulse, Alpha(Col::Amber, a * 0.9f), 28, Px(2.0f));
                }
                else if (tr.Player)
                {
                    dl->AddCircle(c, Px(17.0f) + Px(4.0f) * pulse, Alpha(col, a * 0.5f), 28, Px(1.5f));
                }
                if (tr.Player || hot || sel || tr.Index == haul.TargetTruck)
                {
                    const float capH = Measure(EFont::Caption, "A").y;
                    const ImVec2 lp(c.x + Px(22.0f), c.y - capH * 0.5f);
                    const float cw = CaptionWidth(tr.Code);
                    dl->AddRectFilled(ImVec2(lp.x - Px(5.0f), lp.y - Px(3.0f)), ImVec2(lp.x + cw + Px(5.0f), lp.y + capH + Px(3.0f)),
                                      Alpha(Col::Plate, a * 0.86f));
                    Caption(dl, lp, tr.Player ? Col::Amber : Col::Text, tr.Code, a);
                }
            }
            if (haul.PlayerOnFoot)
            {
                if (ImVec2 c{}; Project(haul.PlayerPosition, viewProj, vp, c))
                {
                    dl->AddCircleFilled(c, Px(4.5f), Alpha(Col::Text, a), 12);
                    dl->AddCircle(c, Px(9.0f) + Px(4.0f) * pulse, Alpha(Col::Text, a * 0.8f), 16, Px(1.5f));
                    ConsoleLabel(dl, ImVec2(c.x + Px(16.0f), c.y - Px(10.0f)), EFont::Bold, Col::Text, "你", a);
                }
            }
        }

        // Where north is on screen.
        void ConsoleCompass(ImDrawList* dl, ImVec2 cc, const glm::mat4& viewProj, const ImGuiViewport* vp,
                            const FOrbitalMapHud& map, float a)
        {
            const float r = Px(26.0f);
            dl->AddCircleFilled(cc, r, Alpha(Col::Plate, a), 32);
            dl->AddCircle(cc, r, Alpha(Col::Hairline, a), 32, Px(1.4f));
            glm::vec2 dir(0.0f, -1.0f);
            ImVec2 f{};
            ImVec2 nth{};
            if (Project(map.Focus, viewProj, vp, f, 4.0f) && Project(map.Focus + glm::vec3(0.0f, 0.0f, -60.0f), viewProj, vp, nth, 4.0f))
            {
                const glm::vec2 v(nth.x - f.x, nth.y - f.y);
                if (glm::length(v) > 1.0e-3f)
                {
                    dir = glm::normalize(v);
                }
            }
            const glm::vec2 n(-dir.y, dir.x);
            const float arm = r * 0.76f;
            const float half = r * 0.22f;
            dl->AddTriangleFilled(ImVec2(cc.x + dir.x * arm, cc.y + dir.y * arm), ImVec2(cc.x + n.x * half, cc.y + n.y * half),
                                  ImVec2(cc.x - n.x * half, cc.y - n.y * half), Alpha(Col::Danger, a));
            dl->AddTriangleFilled(ImVec2(cc.x - dir.x * arm, cc.y - dir.y * arm), ImVec2(cc.x - n.x * half, cc.y - n.y * half),
                                  ImVec2(cc.x + n.x * half, cc.y + n.y * half), Alpha(Col::TextDim, a));
            const float capH = Measure(EFont::Caption, "N").y;
            Caption(dl, ImVec2(cc.x + dir.x * (r + Px(10.0f)) - CaptionWidth("N") * 0.5f, cc.y + dir.y * (r + Px(10.0f)) - capH * 0.5f),
                    Col::Text, "N", a);
        }

        // ---------------------------------------------------------------------------------------
        // Console panels

        void ConsoleTopBar(ImVec2 min, ImVec2 max, const FHudSnapshot& s, float a, FHudActions& out)
        {
            if (ConsoleBeginWindow("##nw_console_top", min, max))
            {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const float midY = (min.y + max.y) * 0.5f;

                // Title: the same red bar as the film's station title card.
                const float tx = min.x + Px(18.0f);
                const float titleScale = 0.8f;
                const char* title = "领航员空间站 · 地表调度";
                const float titleH = Measure(EFont::Heading, title, titleScale).y;
                const float ty = midY - titleH * 0.5f;
                dl->AddRectFilled(ImVec2(tx, ty + Px(4.0f)), ImVec2(tx + Px(4.0f), ty + titleH - Px(4.0f)), Alpha(Col::Brand, a));
                Text(dl, EFont::Heading, ImVec2(tx + Px(16.0f), ty), Col::Text, title, a, false, titleScale);

                // Tabs, centred.
                struct FTab
                {
                    EMapTab Tab;
                    const char* Key;
                    const char* Label;
                    const char* Id;
                };
                static constexpr FTab kTabs[] = {
                    {EMapTab::Contracts, "1", "合同", "##tab_contracts"},
                    {EMapTab::Fleet, "2", "车队", "##tab_fleet"},
                    {EMapTab::Sites, "3", "设施", "##tab_sites"},
                };
                const float tabW = Px(148.0f);
                float x = (min.x + max.x) * 0.5f - tabW * 1.5f;
                for (const FTab& tab : kTabs)
                {
                    const bool active = (s.Console.Tab == tab.Tab);
                    const ImVec2 t0(x + Px(3.0f), min.y + Px(9.0f));
                    const ImVec2 t1(x + tabW - Px(3.0f), max.y - Px(9.0f));
                    bool hot = false;
                    if (ConsoleHit(tab.Id, t0, t1, &hot) && !active)
                    {
                        out.SelectTab = tab.Tab;
                    }
                    if (active || hot)
                    {
                        dl->AddRectFilled(t0, t1, Alpha(Col::Amber, a * (active ? 0.11f : 0.06f)));
                    }
                    if (active)
                    {
                        dl->AddRectFilled(ImVec2(t0.x + Px(32.0f), t1.y - Px(3.0f)), ImVec2(t1.x - Px(32.0f), t1.y), Alpha(Col::Amber, a));
                    }
                    const float kw = KeycapWidth(tab.Key);
                    const float offset = kw > 0.f ? kw + Px(10.f) : 0.f;
                    const ImVec2 ls = Measure(EFont::Bold, tab.Label);
                    const float cx = (t0.x + t1.x) * 0.5f - (offset + ls.x) * 0.5f;
                    Keycap(dl, ImVec2(cx, midY - Px(12.0f)), tab.Key, a, active);
                    Text(dl, EFont::Bold, ImVec2(cx + offset, midY - ls.y * 0.5f), active || hot ? Col::Text : Col::Secondary,
                         tab.Label, a);
                    x += tabW;
                }

                // Right: N-017 progress ring.
                const float frac = s.Haul.ContractsTotal > 0
                    ? static_cast<float>(s.Haul.ContractsDone) / static_cast<float>(s.Haul.ContractsTotal)
                    : 0.0f;
                const ImVec2 rc(max.x - Px(42.0f), midY);
                const float rr = Px(19.0f);
                const std::string pct = s.Haul.RequiredCount > 0
                    ? fmt::format("关键 {}/{}", s.Haul.RequiredDone, s.Haul.RequiredCount)
                    : fmt::format("{:.0f}%", frac * 100.0f);
                const ImVec2 ps = Measure(EFont::Bold, pct);
                const ImVec2 ls = Measure(EFont::Bold, s.Haul.Area.Label);
                const float px = rc.x - rr - Px(14.0f);
                const float blockW = ps.x + Px(10.0f) + ls.x;
                {
                    // The whole progress block opens the N-017 card (key N).
                    const bool open = s.Console.Selected == "n017";
                    const ImVec2 b0(px - blockW - Px(12.0f), min.y + Px(9.0f));
                    const ImVec2 b1(max.x - Px(10.0f), max.y - Px(9.0f));
                    bool hot = false;
                    if (ConsoleHit("##n017", b0, b1, &hot))
                    {
                        out.Select = open ? std::string() : std::string("n017");
                    }
                    if (open || hot)
                    {
                        dl->AddRectFilled(b0, b1, Alpha(Col::Amber, a * (open ? 0.11f : 0.06f)));
                    }
                    if (open)
                    {
                        dl->AddRectFilled(ImVec2(b0.x, b1.y - Px(3.0f)), b1, Alpha(Col::Amber, a));
                    }
                }
                dl->AddCircle(rc, rr, Alpha(IM_COL32(255, 255, 255, 40), a), 48, Px(4.0f));
                if (frac > 0.0f)
                {
                    const float a0 = -1.5707963f;
                    dl->PathArcTo(rc, rr, a0, a0 + 6.2831853f * frac, 48);
                    dl->PathStroke(Alpha(Col::Amber, a), ImDrawFlags_None, Px(4.0f));
                }
                Icon(dl, rc, ICON_FA_FIRE_FLAME_CURVED, Col::Amber, a, 0.66f);
                const float py = midY - ps.y * 0.5f;
                Text(dl, EFont::Bold, ImVec2(px - ps.x, py), Col::Text, pct, a);
                Text(dl, EFont::Bold, ImVec2(px - ps.x - Px(10.0f) - ls.x, py), Col::Secondary, s.Haul.Area.Label, a);
            }
            ImGui::End();
        }

        float ConsoleContractRows(ImDrawList* dl, float x0, float x1, float y, const FHaulHud& haul, const std::string& selected,
                                  float a, FHudActions& out)
        {
            int i = 0;
            int lockedCount = 0;
            for (const FHaulHudContract& c : haul.Contracts)
            {
                if (c.State == EContractState::Locked && selected != "contract:" + c.Id)
                {
                    ++lockedCount;
                    continue;
                }
                const std::string key = "contract:" + c.Id;
                const float h = Px(62.0f);
                const ImVec2 rmin(x0, y);
                const ImVec2 rmax(x1, y + h);
                bool hot = false;
                if (ConsoleHit(fmt::format("##contract{}", i++).c_str(), rmin, rmax, &hot))
                {
                    out.Select = key;
                }
                ConsoleRowBack(dl, rmin, rmax, key == selected, hot, a);
                if (c.Tracked)
                {
                    dl->AddRectFilled(ImVec2(rmin.x, rmin.y + Px(6.0f)), ImVec2(rmin.x + Px(3.0f), rmax.y - Px(6.0f)), Alpha(Col::Amber, a));
                }
                const bool locked = c.State == EContractState::Locked;
                const bool doneState = c.State == EContractState::Done;
                const char* badge = doneState ? "已完成" : (locked ? "未解锁" : (c.Tracked ? "追踪中" : "进行中"));
                const ImU32 badgeCol = doneState ? Col::Ok : (locked ? Col::Secondary : (c.Tracked ? Col::Amber : Col::Text));
                const float bw = ConsoleBadge(dl, rmax.x - Px(12.0f), y + Px(9.0f), badge, badgeCol, a);
                dl->PushClipRect(rmin, ImVec2(rmax.x - Px(16.0f) - bw, rmax.y), true);
                Text(dl, EFont::Bold, ImVec2(x0 + Px(16.0f), y + Px(8.0f)), locked ? Col::Secondary : Col::Text, c.Title, a);
                dl->PopClipRect();
                std::string line;
                if (locked)
                {
                    line = "需先完成：" + c.Requires;
                }
                else if (doneState)
                {
                    line = c.Reward;
                }
                else
                {
                    line = fmt::format("任务 {}/{}", ConsoleTasksDone(c), c.Tasks.size());
                    for (const FHaulHudTask& t : c.Tasks)
                    {
                        if (!t.Done)
                        {
                            line += fmt::format(" · {} 送往 {}", t.CargoName, t.ToName);
                            break;
                        }
                    }
                }
                dl->PushClipRect(rmin, ImVec2(rmax.x - Px(12.0f), rmax.y), true);
                Text(dl, EFont::Body, ImVec2(x0 + Px(16.0f), y + Px(35.0f)), Col::Secondary, line, a);
                dl->PopClipRect();
                y += h + Px(4.0f);
            }
            if (lockedCount > 0)
            {
                Icon(dl, ImVec2(x0 + Px(22.0f), y + Px(22.0f)), ICON_FA_LOCK, Col::TextDim, a, 0.62f);
                Text(dl, EFont::Body, ImVec2(x0 + Px(40.0f), y + Px(11.0f)), Col::TextDim,
                     fmt::format("另有 {} 项合同待解锁", lockedCount), a);
                y += Px(46.0f);
            }
            return y;
        }

        float ConsoleFleetRows(ImDrawList* dl, float x0, float x1, float y, const FHaulHud& haul, const std::string& selected,
                               float a, FHudActions& out)
        {
            for (const FHaulHudTruck& t : haul.Trucks)
            {
                const std::string key = "truck:" + std::to_string(t.Index);
                const float h = Px(66.0f);
                const ImVec2 rmin(x0, y);
                const ImVec2 rmax(x1, y + h);
                bool hot = false;
                if (ConsoleHit(fmt::format("##truck{}", t.Index).c_str(), rmin, rmax, &hot))
                {
                    out.Select = key;
                    out.FocusTruck = t.Index;
                }
                ConsoleRowBack(dl, rmin, rmax, key == selected, hot, a);
                const ImU32 iconCol = t.Player ? Col::Amber : Col::Secondary;
                Icon(dl, ImVec2(x0 + Px(26.0f), y + Px(21.0f)), ICON_FA_TRUCK, iconCol, a, 0.8f);
                Text(dl, EFont::Bold, ImVec2(x0 + Px(50.0f), y + Px(9.0f)), Col::Text, t.Code, a);
                const char* status = t.Active ? "驾驶中" : (t.Player ? "本车 · 停放" : "待命");
                ConsoleBadge(dl, rmax.x - Px(12.0f), y + Px(10.0f), status, t.Active ? Col::Amber : (t.Player ? Col::Text : Col::Secondary), a);

                const float ly = y + Px(40.0f);
                const float capH = Measure(EFont::Caption, "A").y;
                const float fw = Caption(dl, ImVec2(x0 + Px(50.0f), ly + Px(2.0f)), Col::Secondary, "FUEL", a);
                const float mx = x0 + Px(50.0f) + fw + Px(8.0f);
                SegmentMeter(dl, ImVec2(mx, ly + Px(2.0f) + capH * 0.5f - Px(4.0f)), ImVec2(mx + Px(80.0f), ly + Px(2.0f) + capH * 0.5f + Px(4.0f)),
                             t.FuelFraction, 10, t.FuelFraction < 0.2f ? Col::Danger : Col::Text, a);
                const std::string bay = fmt::format("{} {}/{}", t.BedName, t.BayUsed, t.BayCapacity);
                const float bodyH = Measure(EFont::Body, bay).y;
                Text(dl, EFont::Body, ImVec2(mx + Px(96.0f), ly + Px(2.0f) + capH * 0.5f - bodyH * 0.5f), Col::Secondary, bay, a);
                if (!t.Active)
                {
                    const std::string dist = ConsoleDistance(ConsoleFlatDistance(t.Position, haul.PlayerPosition));
                    const ImVec2 ds = Measure(EFont::Body, dist);
                    Text(dl, EFont::Body, ImVec2(rmax.x - Px(12.0f) - ds.x, ly + Px(2.0f) + capH * 0.5f - ds.y * 0.5f), Col::Secondary, dist, a);
                }
                y += h + Px(4.0f);
            }
            return y;
        }

        float ConsoleSiteRows(ImDrawList* dl, float x0, float x1, float y, const FHaulHud& haul, const std::string& selected,
                              float a, FHudActions& out)
        {
            static constexpr const char* kRoles[] = {"garage", "load", "deliver", "fuel"};
            for (const char* role : kRoles)
            {
                bool header = false;
                for (const FHaulHudSite& site : haul.Sites)
                {
                    if (site.Kind != role)
                    {
                        continue;
                    }
                    if (!header)
                    {
                        header = true;
                        Text(dl, EFont::Body, ImVec2(x0 + Px(8.0f), y + Px(8.0f)), ConsoleRoleColour(role), ConsoleRoleName(role), a);
                        y += Px(34.0f);
                    }
                    const std::string key = "site:" + site.Id;
                    const float h = Px(50.0f);
                    const ImVec2 rmin(x0, y);
                    const ImVec2 rmax(x1, y + h);
                    bool hot = false;
                    if (ConsoleHit(("##" + key).c_str(), rmin, rmax, &hot))
                    {
                        out.Select = key;
                        out.FocusSite = site.Id;
                    }
                    ConsoleRowBack(dl, rmin, rmax, key == selected, hot, a);
                    ConsoleSiteBadge(dl, ImVec2(x0 + Px(24.0f), y + h * 0.5f), Px(14.0f), ConsoleRoleColour(site.Kind),
                                     ConsoleCategoryIcon(site.Category), a, false, 0.0f);
                    Text(dl, EFont::Bold, ImVec2(x0 + Px(48.0f), y + Px(5.0f)), Col::Text, site.Name, a);
                    Caption(dl, ImVec2(x0 + Px(49.0f), y + Px(30.0f)), Col::Secondary, site.Code, a);

                    const std::string dist = ConsoleDistance(ConsoleFlatDistance(site.Position, haul.PlayerPosition));
                    const ImVec2 ds = Measure(EFont::Body, dist);
                    float rx = rmax.x - Px(12.0f) - ds.x;
                    Text(dl, EFont::Body, ImVec2(rx, y + (h - ds.y) * 0.5f), Col::Secondary, dist, a);
                    if (site.FuelOpen)
                    {
                        rx -= Px(22.0f);
                        Icon(dl, ImVec2(rx + Px(8.0f), y + h * 0.5f), ICON_FA_GAS_PUMP, Col::SiteFuel, a, 0.7f);
                    }
                    if (site.Target)
                    {
                        rx -= Px(22.0f);
                        Icon(dl, ImVec2(rx + Px(8.0f), y + h * 0.5f), ICON_FA_CROSSHAIRS, Col::Nav, a, 0.7f);
                    }
                    y += h + Px(2.0f);
                }
            }
            return y;
        }

        void ConsoleLeftPanel(ImVec2 min, ImVec2 max, const FHudSnapshot& s, float a, FHudActions& out)
        {
            if (ConsoleBeginWindow("##nw_console_left", min, max))
            {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const FHaulHud& haul = s.Haul;
                const char* title = "合同板";
                const char* code = "";
                std::string summary = fmt::format("{}/{} 完成", haul.ContractsDone, haul.ContractsTotal);
                if (s.Console.Tab == EMapTab::Fleet)
                {
                    title = "车队";
                    code = "";
                    summary = fmt::format("{} 台", haul.Trucks.size());
                }
                else if (s.Console.Tab == EMapTab::Sites)
                {
                    title = "设施";
                    code = "";
                    summary = fmt::format("{} 处", std::count_if(haul.Sites.begin(), haul.Sites.end(),
                                                               [](const FHaulHudSite& site) { return !site.Foot; }));
                }
                const float hx = min.x + Px(18.0f);
                const float hy = min.y + Px(14.0f);
                dl->AddRectFilled(ImVec2(min.x, hy + Px(2.0f)), ImVec2(min.x + Px(3.0f), hy + Px(24.0f)), Alpha(Col::Amber, a));
                SectionTitle(dl, ImVec2(hx, hy), title, code, a);
                const ImVec2 ss = Measure(EFont::Body, summary);
                Text(dl, EFont::Body, ImVec2(max.x - Px(18.0f) - ss.x, hy + Px(3.0f)), Col::Secondary, summary, a);
                const float listTop = min.y + Px(52.0f);
                dl->AddLine(ImVec2(min.x + Px(12.0f), listTop - Px(2.0f)), ImVec2(max.x - Px(12.0f), listTop - Px(2.0f)), Alpha(Col::Hairline, a));

                ImGui::SetCursorScreenPos(ImVec2(min.x, listTop));
                const ImVec2 listSize(max.x - min.x, std::max(Px(40.0f), max.y - Px(8.0f) - listTop));
                if (ImGui::BeginChild("##rows", listSize, ImGuiChildFlags_None,
                                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav))
                {
                    ImDrawList* cl = ImGui::GetWindowDrawList();
                    const ImVec2 origin = ImGui::GetCursorScreenPos();
                    const float x0 = origin.x + Px(10.0f);
                    const float x1 = origin.x + listSize.x - Px(10.0f);
                    float y = origin.y + Px(4.0f);
                    switch (s.Console.Tab)
                    {
                    case EMapTab::Fleet: y = ConsoleFleetRows(cl, x0, x1, y, haul, s.Console.Selected, a, out); break;
                    case EMapTab::Sites: y = ConsoleSiteRows(cl, x0, x1, y, haul, s.Console.Selected, a, out); break;
                    case EMapTab::Contracts:
                    default:             y = ConsoleContractRows(cl, x0, x1, y, haul, s.Console.Selected, a, out); break;
                    }
                    ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
                    ImGui::Dummy(ImVec2(1.0f, Px(8.0f)));
                }
                ImGui::EndChild();
            }
            ImGui::End();
        }

        // Bottom-left: the drivability chart (what the rendered ground does not show: road, ice,
        // deep snow) with the orbital view's footprint on it.
        void ConsoleSurfaceChart(ImVec2 min, ImVec2 max, const FHaulHud& haul, const FOrbitalMapHud& map, float a)
        {
            if (ConsoleBeginWindow("##nw_console_chart", min, max))
            {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                SectionTitle(dl, ImVec2(min.x + Px(18.0f), min.y + Px(12.0f)), "路况图", "", a);
                const float size = Px(kConsoleChart);
                const ImVec2 m0(min.x + Px(16.0f), min.y + Px(46.0f));
                const ImVec2 m1(m0.x + size, m0.y + size);
                glm::vec2 mmMin = map.AreaMin;
                glm::vec2 mmSize = map.AreaMax - map.AreaMin;
                if (haul.Minimap && haul.Minimap->Resolution > 0)
                {
                    const FHaulMinimap& mm = *haul.Minimap;
                    mmMin = mm.Min;
                    mmSize = mm.Max - mm.Min;
                    const int res = mm.Resolution;
                    const float cell = size / static_cast<float>(res);
                    for (int r = 0; r < res; ++r)
                    {
                        int c0 = 0;
                        for (int c = 1; c <= res; ++c)
                        {
                            const uint8_t v0 = mm.Cells[static_cast<size_t>(r * res + c0)];
                            if (c < res && mm.Cells[static_cast<size_t>(r * res + c)] == v0)
                            {
                                continue;
                            }
                            dl->AddRectFilled(ImVec2(m0.x + c0 * cell, m0.y + r * cell),
                                              ImVec2(m0.x + c * cell + 0.5f, m0.y + (r + 1) * cell + 0.5f),
                                              Alpha(ConsoleSurfaceColour(v0), a * 0.92f));
                            c0 = c;
                        }
                    }
                }
                auto toMap = [&](const glm::vec3& p)
                {
                    return ImVec2(m0.x + (p.x - mmMin.x) / std::max(1.0f, mmSize.x) * size,
                                  m0.y + (p.z - mmMin.y) / std::max(1.0f, mmSize.y) * size);
                };
                dl->AddRect(m0, m1, Alpha(Col::Hairline, a), 0.0f, 0, 1.0f);
                for (const FHaulHudSite& site : haul.Sites)
                {
                    if (site.Foot && !site.Target) continue;
                    dl->AddCircleFilled(toMap(site.Position), Px(site.Target ? 4.0f : 3.0f),
                                        Alpha(site.Target ? Col::Nav : ConsoleRoleColour(site.Kind), a), 10);
                }
                for (const FHaulHudTruck& t : haul.Trucks)
                {
                    if (t.Player)
                    {
                        dl->AddCircleFilled(toMap(t.Position), Px(3.6f), Alpha(Col::Amber, a), 10);
                    }
                }
                if (haul.PlayerOnFoot)
                {
                    dl->AddCircleFilled(toMap(haul.PlayerPosition), Px(3.2f), Alpha(Col::Text, a), 10);
                }
                // View footprint: the orbital camera's focus and heading.
                const ImVec2 f = toMap(map.Focus);
                auto ray = [&](float off, float len)
                {
                    return ImVec2(f.x + std::sin(map.Yaw + off) * len, f.y - std::cos(map.Yaw + off) * len);
                };
                const float fl = Px(30.0f);
                dl->AddTriangleFilled(f, ray(-0.42f, fl), ray(0.42f, fl), Alpha(IM_COL32(113, 212, 255, 60), a));
                dl->AddLine(f, ray(-0.42f, fl), Alpha(Col::Nav, a * 0.8f), 1.2f);
                dl->AddLine(f, ray(0.42f, fl), Alpha(Col::Nav, a * 0.8f), 1.2f);

                static constexpr std::pair<uint8_t, const char*> kLegend[] = {
                    {FHaulMinimap::Road, "压实路"}, {FHaulMinimap::Shallow, "浅雪"}, {FHaulMinimap::Deep, "深雪"},
                    {FHaulMinimap::Ice, "黑冰"},    {FHaulMinimap::Pit, "坑谷"},    {FHaulMinimap::High, "高地"},
                };
                const float lx = m1.x + Px(16.0f);
                float ly = m0.y + Px(2.0f);
                for (const auto& [cell, name] : kLegend)
                {
                    const float th = Measure(EFont::Body, name).y;
                    dl->AddRectFilled(ImVec2(lx, ly + th * 0.5f - Px(6.0f)), ImVec2(lx + Px(12.0f), ly + th * 0.5f + Px(6.0f)),
                                      Alpha(ConsoleSurfaceColour(cell), a));
                    Text(dl, EFont::Body, ImVec2(lx + Px(20.0f), ly), Col::Secondary, name, a);
                    ly += th + Px(10.0f);
                }
            }
            ImGui::End();
        }

        // Detail card body; returns its height.
        float ConsoleCardBody(ImDrawList* dl, ImVec2 min, float width, const FHudSnapshot& s, const std::string& key, float a,
                              FHudActions& out)
        {
            const float bh = Px(42.0f);
            const FHaulHud& haul = s.Haul;
            const float pad = Px(20.0f);
            const float x = min.x + pad;
            const float w = width - pad * 2.0f;
            float y = min.y + Px(18.0f);
            const float headW = w - Px(34.0f); // leave the close button clear

            if (key.rfind("site:", 0) == 0)
            {
                const FHaulHudSite* site = ConsoleFindSite(haul, std::string_view(key).substr(5));
                if (!site)
                {
                    return 0.0f;
                }
                const ImU32 col = ConsoleRoleColour(site->Kind);
                ConsoleSiteBadge(dl, ImVec2(x + Px(22.0f), y + Px(22.0f)), Px(22.0f), col, ConsoleCategoryIcon(site->Category), a,
                                 false, 0.0f);
                dl->PushClipRect(ImVec2(x, y - Px(4.0f)), ImVec2(x + headW, y + Px(60.0f)), true);
                Text(dl, EFont::Bold, ImVec2(x + Px(56.0f), y - Px(1.0f)), Col::Text, site->Name, a, false, 1.15f);
                dl->PopClipRect();
                Caption(dl, ImVec2(x + Px(57.0f), y + Px(30.0f)), Col::Secondary, site->Code, a);
                y += Px(58.0f);
                const std::string kind = fmt::format("{} · {}", ConsoleCategoryName(site->Category), ConsoleRoleName(site->Kind));
                Text(dl, EFont::Body, ImVec2(x, y), col, kind, a);
                y += Measure(EFont::Body, kind).y + Px(10.0f);
                dl->AddLine(ImVec2(x, y), ImVec2(x + w, y), Alpha(Col::Hairline, a));
                y = ConsoleInfoRow(dl, x, w, y, "距离", ConsoleDistance(ConsoleFlatDistance(site->Position, haul.PlayerPosition)), Col::Text, a);
                std::string fuel = "无";
                ImU32 fuelCol = Col::Secondary;
                if (site->HasFuel)
                {
                    fuel = site->FuelOpen ? "开放" : (site->FuelRequires.empty() ? "尚未开放" : "完成「" + site->FuelRequires + "」后开放");
                    fuelCol = site->FuelOpen ? Col::Ok : Col::Secondary;
                }
                y = ConsoleInfoRow(dl, x, w, y, "加油", fuel, fuelCol, a);

                const float lineH = Measure(EFont::Body, "国").y;
                if (!site->Supplies.empty())
                {
                    y = ConsoleSection(dl, x, w, y, "供应", "SUPPLY", a);
                    for (const FHaulHudSupply& sup : site->Supplies)
                    {
                        const float nw = Text(dl, EFont::Body, ImVec2(x, y), Col::Text, sup.CargoName, a);
                        if (sup.Fragile)
                        {
                            Text(dl, EFont::Body, ImVec2(x + nw + Px(8.0f), y), Col::Danger, "易碎", a);
                        }
                        const std::string stock = sup.Stock < 0 ? std::string("不限量")
                                                : sup.Stock == 0 ? std::string("已运空")
                                                                 : fmt::format("库存 {}", sup.Stock);
                        const ImVec2 ss = Measure(EFont::Body, stock);
                        Text(dl, EFont::Body, ImVec2(x + w - ss.x, y), sup.Stock == 0 ? Col::Secondary : Col::Text, stock, a);
                        y += lineH + Px(8.0f);
                    }
                }
                if (!site->Demands.empty())
                {
                    y = ConsoleSection(dl, x, w, y, "需求", "DEMAND", a);
                    for (const FHaulHudDemand& d : site->Demands)
                    {
                        const bool done = d.Delivered >= d.Count;
                        const bool locked = d.State == EContractState::Locked;
                        Icon(dl, ImVec2(x + Px(8.0f), y + lineH * 0.5f), done ? ICON_FA_SQUARE_CHECK : ICON_FA_SQUARE,
                             done ? Col::Ok : Col::Secondary, a, 0.7f);
                        Text(dl, EFont::Body, ImVec2(x + Px(24.0f), y), locked ? Col::Secondary : Col::Text, d.CargoName, a);
                        const std::string count = fmt::format("{}/{}", d.Delivered, d.Count);
                        const ImVec2 cs = Measure(EFont::Bold, count);
                        Text(dl, EFont::Bold, ImVec2(x + w - cs.x, y - Px(1.0f)), done ? Col::Ok : (locked ? Col::Secondary : Col::Text), count, a);
                        y += lineH + Px(2.0f);
                        const std::string from = locked ? d.ContractTitle + " · 未解锁" : d.ContractTitle;
                        Text(dl, EFont::Body, ImVec2(x + Px(24.0f), y), IM_COL32(110, 120, 132, 255), from, a, false, 0.86f);
                        y += lineH * 0.86f + Px(8.0f);
                    }
                }
                if (!site->Changes.empty())
                {
                    y = ConsoleSection(dl, x, w, y, "完成后", "WORLD", a);
                    for (const FHaulHudChange& c : site->Changes)
                    {
                        Icon(dl, ImVec2(x + Px(8.0f), y + lineH * 0.5f), c.Done ? ICON_FA_CIRCLE_CHECK : ICON_FA_CARET_RIGHT,
                             c.Done ? Col::Ok : Col::Nav, a, 0.7f);
                        y += TextWrapped(dl, EFont::Body, ImVec2(x + Px(24.0f), y), c.Done ? Col::Secondary : Col::Nav, c.Text, w - Px(24.0f), a) +
                             Px(6.0f);
                    }
                }

                y += Px(16.0f);
                const float pw = std::floor(w * 0.62f);
                const bool canTarget = !site->TargetContract.empty() && !site->TargetTracked;
                const char* targetLabel = site->TargetContract.empty() ? "暂无任务" : (site->TargetTracked ? "已在追踪路线上" : "设为目标");
                if (ConsoleButton(dl, "##card_site_target", ImVec2(x, y), ImVec2(x + pw - Px(4.0f), y + bh), targetLabel,
                                  canTarget ? "Enter" : "", true, canTarget, a))
                {
                    out.TrackContract = site->TargetContract;
                }
                if (ConsoleButton(dl, "##card_site_locate", ImVec2(x + pw + Px(4.0f), y), ImVec2(x + w, y + bh), "镜头定位", "", false, true, a))
                {
                    out.FocusSite = site->Id;
                }
                y += bh;
                return y + Px(18.0f) - min.y;
            }

            if (key == "n017")
            {
                const float capH = Measure(EFont::Caption, "A").y;
                Caption(dl, ImVec2(x, y), Col::Secondary, haul.Area.Caption, a);
                y += capH + Px(6.0f);
                y += TextWrapped(dl, EFont::Bold, ImVec2(x, y), Col::Text, haul.Area.Title, headW, a) + Px(10.0f);
                const float frac = haul.ContractsTotal > 0 ? static_cast<float>(haul.ContractsDone) / static_cast<float>(haul.ContractsTotal) : 0.0f;
                const std::string pct = fmt::format("{:.0f}%", frac * 100.0f);
                const ImVec2 ps = Measure(EFont::Heading, pct);
                Text(dl, EFont::Heading, ImVec2(x, y), Col::Amber, pct, a);
                const std::string sub = fmt::format("已完成合同 {} / {}", haul.ContractsDone, haul.ContractsTotal);
                const ImVec2 ss = Measure(EFont::Body, sub);
                Text(dl, EFont::Body, ImVec2(x + ps.x + Px(14.0f), y + (ps.y - ss.y) * 0.5f), Col::Secondary, sub, a);
                y += ps.y + Px(6.0f);
                SegmentMeter(dl, ImVec2(x, y), ImVec2(x + w, y + Px(10.0f)), frac, std::max(1, haul.ContractsTotal), Col::Amber, a);
                y += Px(12.0f);

                if (haul.RequiredCount > 0 && haul.RequiredDone == haul.RequiredCount)
                {
                    if (ConsoleButton(dl, "##shift_report", ImVec2(x, y), ImVec2(x + w, y + bh),
                                      "查看交班记录", "Enter", true, true, a))
                    {
                        out.Review = true;
                    }
                    y += bh + Px(8.0f);
                }
                y = ConsoleSection(dl, x, w, y, haul.Area.SystemsLabel, "SYSTEMS", a);
                for (const FHaulHudSystem& sys : haul.Systems)
                {
                    const bool restored = sys.Total > 0 && sys.Done >= sys.Total;
                    const float nw = Text(dl, EFont::Bold, ImVec2(x, y), sys.Started ? Col::Text : Col::Secondary, sys.Name, a);
                    const float nh = Measure(EFont::Bold, sys.Name).y;
                    Caption(dl, ImVec2(x + nw + Px(8.0f), y + nh - capH - Px(3.0f)), IM_COL32(110, 120, 132, 255), sys.Code, a);
                    const char* state = restored ? "已恢复" : (sys.Started ? "抢修中" : "待启动");
                    ConsoleBadge(dl, x + w, y + Px(1.0f), state, restored ? Col::Ok : (sys.Started ? Col::Text : Col::Secondary), a);
                    y += nh + Px(6.0f);
                    SegmentMeter(dl, ImVec2(x, y), ImVec2(x + w, y + Px(6.0f)),
                                 sys.Total > 0 ? static_cast<float>(sys.Done) / static_cast<float>(sys.Total) : 0.0f,
                                 std::max(1, sys.Total), restored ? Col::Ok : Col::Text, a);
                    y += Px(18.0f);
                }
                y += Px(4.0f);
                const auto& finale = haul.RequiredCount > 0
                    ? (haul.RequiredDone == haul.RequiredCount ? "已交班，可继续接单。" : "完成关键合同即可交班，其余委托可选做。")
                    : haul.Area.Finale;
                y += TextWrapped(dl, EFont::Body, ImVec2(x, y), Col::Secondary, finale, w, a);
                return y + Px(18.0f) - min.y;
            }

            if (key.rfind("contract:", 0) == 0)
            {
                const FHaulHudContract* c = ConsoleFindContract(haul, std::string_view(key).substr(9));
                if (!c)
                {
                    return 0.0f;
                }
                const bool locked = c->State == EContractState::Locked;
                const bool doneState = c->State == EContractState::Done;
                Caption(dl, ImVec2(x, y), Col::Secondary, "CONTRACT", a);
                y += Measure(EFont::Caption, "A").y + Px(6.0f);
                if (!c->Chapter.empty())
                {
                    y += TextWrapped(dl, EFont::Body, ImVec2(x, y), Col::Amber, c->Chapter, headW, a) + Px(2.0f);
                }
                y += TextWrapped(dl, EFont::Bold, ImVec2(x, y), Col::Text, c->Title, headW, a) + Px(8.0f);
                const char* badge = doneState ? "已完成" : (locked ? "未解锁" : (c->Tracked ? "追踪中" : "进行中"));
                const ImU32 badgeCol = doneState ? Col::Ok : (locked ? Col::Secondary : (c->Tracked ? Col::Amber : Col::Text));
                ConsoleBadge(dl, x + Measure(EFont::Body, badge, 0.86f).x + Px(14.0f), y, badge, badgeCol, a); // right-aligned
                y +=Measure(EFont::Body, badge, 0.86f).y + Px(14.0f);
                if (!c->Story.empty())
                {
                    // The read: warm paper tone, set apart from the instruction below it.
                    dl->AddRectFilled(ImVec2(x - Px(10.0f), y + Px(2.0f)), ImVec2(x - Px(7.0f), y + Px(22.0f)), Alpha(Col::Amber, a * 0.7f));
                    y += TextWrapped(dl, EFont::Body, ImVec2(x, y), IM_COL32(226, 216, 196, 255), c->Story, w, a) + Px(12.0f);
                }
                if (!c->Brief.empty())
                {
                    y += TextWrapped(dl, EFont::Body, ImVec2(x, y), IM_COL32(170, 182, 194, 255), c->Brief, w, a) + Px(14.0f);
                }
                Caption(dl, ImVec2(x, y), Col::Secondary, "TASKS", a);
                y += Measure(EFont::Caption, "A").y + Px(8.0f);
                std::vector<std::string_view> described;
                for (const FHaulHudTask& t : c->Tasks)
                {
                    const float lineH = Measure(EFont::Body, "国").y;
                    Icon(dl, ImVec2(x + Px(8.0f), y + lineH * 0.5f), t.Done ? ICON_FA_SQUARE_CHECK : ICON_FA_SQUARE,
                         t.Done ? Col::Ok : Col::Secondary, a, 0.7f);
                    y += TextWrapped(dl, EFont::Body, ImVec2(x + Px(24.0f), y), t.Done ? Col::Secondary : Col::Text, t.Text, w - Px(24.0f), a) +
                         Px(6.0f);
                    if (t.Hand && !t.Done)
                    {
                        y += TextWrapped(dl, EFont::Body, ImVec2(x + Px(24.0f), y), Col::Amber, GamepadHints ? "手提件 · 车停路口，到车尾按 A 取货，抱到门口" : "手提件 · 车停路口，到车尾按 T 取货，抱到门口", w - Px(24.0f), a) + Px(4.0f);
                    }
                    if (!t.Done && !t.CargoDesc.empty() &&
                        std::find(described.begin(), described.end(), t.CargoName) == described.end())
                    {
                        described.push_back(t.CargoName);
                        y += TextWrapped(dl, EFont::Body, ImVec2(x + Px(24.0f), y), IM_COL32(150, 160, 172, 255), t.CargoDesc, w - Px(24.0f), a) +
                             Px(8.0f);
                    }
                }
                y += Px(8.0f);
                if (locked && !c->Requires.empty())
                {
                    y += TextWrapped(dl, EFont::Body, ImVec2(x, y), Col::Danger, "需先完成：" + c->Requires, w, a) + Px(8.0f);
                }
                if (!c->Reward.empty())
                {
                    y += TextWrapped(dl, EFont::Body, ImVec2(x, y), Col::Nav, "完成后：" + c->Reward, w, a) + Px(4.0f);
                }
                if (c->State == EContractState::Active)
                {
                    y += Px(14.0f);
                    if (ConsoleButton(dl, "##card_track", ImVec2(x, y), ImVec2(x + w, y + bh), c->Tracked ? "正在追踪" : "追踪此合同",
                                      c->Tracked ? "" : "Enter", true, !c->Tracked, a))
                    {
                        out.TrackContract = c->Id;
                    }
                    y += bh;
                }
                return y + Px(18.0f) - min.y;
            }

            if (key.rfind("truck:", 0) == 0)
            {
                const FHaulHudTruck* t = ConsoleFindTruck(haul, std::string_view(key).substr(6));
                if (!t)
                {
                    return 0.0f;
                }
                Icon(dl, ImVec2(x + Px(18.0f), y + Px(16.0f)), ICON_FA_TRUCK, t->Player ? Col::Amber : Col::Text, a, 1.0f);
                Text(dl, EFont::Bold, ImVec2(x + Px(48.0f), y), Col::Text, t->Code, a, false, 1.15f);
                Caption(dl, ImVec2(x + Px(49.0f), y + Px(30.0f)), Col::Secondary, t->ChassisLabel, a);
                y += Px(58.0f);
                dl->AddLine(ImVec2(x, y), ImVec2(x + w, y), Alpha(Col::Hairline, a));
                const char* status = t->Active ? "驾驶中" : (t->Player ? "本车 · 停放" : "车队待命");
                y = ConsoleInfoRow(dl, x, w, y, "状态", status, t->Active ? Col::Amber : Col::Text, a);
                y = ConsoleInfoRow(dl, x, w, y, "燃料", fmt::format("{:.0f}%", t->FuelFraction * 100.0f),
                                   t->FuelFraction < 0.2f ? Col::Danger : Col::Text, a);
                y = ConsoleInfoRow(dl, x, w, y, t->BedName, fmt::format("{}/{}", t->BayUsed, t->BayCapacity), Col::Text, a);
                if (t->Tyres)
                    y = ConsoleInfoRow(dl, x, w, y, "轮胎", t->Tyres, Col::Text, a);
                if (!t->Equipment.empty())
                    y = ConsoleInfoRow(dl, x, w, y, "配置", t->Equipment, Col::Text, a);
                if (!t->RelayStation.empty())
                    y = ConsoleInfoRow(dl, x, w, y, "接力推荐", t->RelayStation, Col::Nav, a);
                if (t->Index == haul.TargetTruck && !haul.TargetCargo.empty())
                {
                    y = ConsoleInfoRow(dl, x, w, y, "任务货物", haul.TargetCargo, Col::Nav, a);
                }
                if (!t->Active)
                {
                    y = ConsoleInfoRow(dl, x, w, y, "距离", ConsoleDistance(ConsoleFlatDistance(t->Position, haul.PlayerPosition)),
                                       Col::Text, a);
                }
                y += Px(16.0f);
                const float pw = std::floor(w * 0.62f);
                if (ConsoleButton(dl, "##card_drive", ImVec2(x, y), ImVec2(x + pw - Px(4.0f), y + bh), t->Active ? "正在驾驶" : "驾驶这台",
                                  t->Active ? "" : "Enter", true, !t->Active, a))
                {
                    out.DriveTruck = t->Index;
                }
                if (ConsoleButton(dl, "##card_truck_locate", ImVec2(x + pw + Px(4.0f), y), ImVec2(x + w, y + bh), "镜头定位", "", false,
                                  true, a))
                {
                    out.FocusTruck = t->Index;
                }
                y += bh;
                return y + Px(18.0f) - min.y;
            }
            return 0.0f;
        }
    }

    void FMapConsole::DrawUplink(ImDrawList* dl, const ImGuiViewport* vp, float alpha, float progress)
    {
        const ImVec2 c(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.42f);
        const char* line1 = "正在接入领航员空间站轨道影像";
        const char* line2 = "ORBITAL UPLINK / NAVIGATION PLATFORM";
        const ImVec2 s1 = Measure(EFont::Bold, line1);
        const float capH = Measure(EFont::Caption, "A").y;
        const float bw = std::max(Px(360.0f), s1.x);
        const ImVec2 p0(c.x - bw * 0.5f - Px(24.0f), c.y - Px(18.0f));
        const ImVec2 p1(c.x + bw * 0.5f + Px(24.0f), c.y + s1.y + capH + Px(44.0f));
        Plate(dl, p0, p1, alpha, FPlateStyle{.AccentBar = Col::Nav});
        Text(dl, EFont::Bold, ImVec2(c.x - s1.x * 0.5f, c.y - Px(6.0f)), Col::Text, line1, alpha);
        Caption(dl, ImVec2(c.x - CaptionWidth(line2) * 0.5f, c.y + s1.y), Col::TextDim, line2, alpha);
        const float by = c.y + s1.y + capH + Px(16.0f);
        const float fill = std::clamp(progress / 0.9f, 0.0f, 1.0f);
        SegmentMeter(dl, ImVec2(c.x - bw * 0.5f, by), ImVec2(c.x + bw * 0.5f, by + Px(6.0f)), fill, 24, Col::Nav, alpha);
    }

    void FMapConsole::Draw(const ImGuiViewport* vp, const FHudSnapshot& s, const glm::mat4& viewProj, FUiAnim& anim,
                           FHudActions& out)
    {
        rightInset_ = 0.0f;
        const float a = std::clamp(s.Map.Overlay, 0.0f, 1.0f);
        if (a <= 0.01f)
        {
            return;
        }
        ImGuiViewport* mvp = const_cast<ImGuiViewport*>(vp);
        ImDrawList* bg = ImGui::GetBackgroundDrawList(mvp);
        ImDrawList* fg = ImGui::GetForegroundDrawList(mvp);
        const ImGuiIO& io = ImGui::GetIO();

        // Picking: only where no console window is under the cursor, and not mid-drag.
        std::string hover;
        if (a > 0.6f && !io.WantCaptureMouse)
        {
            const float click2 = kConsoleClickPx * kConsoleClickPx;
            const bool dragging = (ImGui::IsMouseDown(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] > click2) ||
                                  ImGui::IsMouseDown(ImGuiMouseButton_Right);
            if (!dragging)
            {
                hover = ConsolePick(ConsoleCollectMarkers(vp, viewProj, s.Haul), io.MousePos);
            }
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !io.MouseDownOwned[0] && io.MouseDragMaxDistanceSqr[0] <= click2)
            {
                out.Select = hover; // empty ground clears the selection
            }
            if (!hover.empty())
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
        }
        out.Hover = hover;

        ConsoleDrawMap(bg, vp, viewProj, s, hover, s.Console.Selected, a);

        // Panels.
        const float m = Px(kConsoleMargin);
        const float gap = Px(kConsoleGap);
        const ImVec2 o = vp->Pos;
        const float W = vp->Size.x;
        const float H = vp->Size.y;
        const float slide = (1.0f - FUiAnim::EaseOut(a)) * Px(10.0f);
        const ImVec2 top0(o.x + m, o.y + m - slide);
        const ImVec2 top1(o.x + W - m, top0.y + Px(kConsoleTopBarH));
        Scrim(bg, o, ImVec2(o.x + W, top1.y - Px(36.0f)), Px(110.0f), a * 0.78f);
        ConsoleTopBar(top0, top1, s, a, out);

        const float leftW = Px(kConsoleLeftW);
        const bool chart = s.Console.Tab == EMapTab::Sites;
        const ImVec2 chart0(o.x + m - slide, o.y + H - m - Px(kConsoleChartBlockH));
        const ImVec2 chart1(chart0.x + leftW, o.y + H - m);
        const ImVec2 left0(o.x + m - slide, top1.y + gap);
        const ImVec2 left1(left0.x + leftW, chart ? chart0.y - gap : o.y + H - m - Px(70.0f));
        // One continuous left edge behind the list (and the road chart).
        Scrim(bg, ImVec2(o.x, left0.y), ImVec2(chart1.x - Px(62.0f), o.y + H), Px(146.0f), a * 0.76f);
        ConsoleLeftPanel(left0, left1, s, a, out);
        if (chart) ConsoleSurfaceChart(chart0, chart1, s.Haul, s.Map, a);

        // Right: detail card for the selection (a click this frame shows at once).
        const std::string& want = out.Select ? *out.Select : s.Console.Selected;
        if (!want.empty())
        {
            cardKey_ = want;
        }
        const float ca = a * anim.Fade("console.card", !want.empty(), 0.18f, 0.12f);
        if (ca > 0.01f && !cardKey_.empty())
        {
            const float cw = Px(kConsoleCardW);
            const float cslide = (1.0f - FUiAnim::EaseOut(ca)) * Px(16.0f);
            const ImVec2 c0(o.x + W - m - cw + cslide, top1.y + gap);
            const float maxH = o.y + H - m - Px(90.0f) - c0.y;
            const float h = std::clamp(cardHeight_ > 0.0f ? cardHeight_ : Px(220.0f), Px(80.0f), maxH);
            if (ConsoleBeginWindow("##nw_console_card", c0, ImVec2(c0.x + cw, c0.y + h)))
            {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const float bodyH = ConsoleCardBody(dl, c0, cw, s, cardKey_, ca, out);
                bool hot = false;
                const ImVec2 x0(c0.x + cw - Px(44.0f), c0.y + Px(10.0f));
                const ImVec2 x1(x0.x + Px(32.0f), x0.y + Px(32.0f));
                if (ConsoleHit("##card_close", x0, x1, &hot))
                {
                    out.Select = std::string();
                }
                if (hot)
                {
                    dl->AddRectFilled(x0, x1, Alpha(Col::PlateRaised, ca));
                }
                Icon(dl, ImVec2((x0.x + x1.x) * 0.5f, (x0.y + x1.y) * 0.5f), ICON_FA_XMARK, hot ? Col::Text : Col::TextDim, ca, 0.8f);
                const float shown = std::min(bodyH, maxH);
                if (shown > 0.0f)
                {
                    Scrim(bg, ImVec2(c0.x + Px(42.0f), c0.y), ImVec2(o.x + W + cslide, c0.y + shown - Px(24.0f)),
                          Px(112.0f), ca * 0.82f);
                    dl->AddRectFilled(ImVec2(c0.x, c0.y + Px(16.0f)), ImVec2(c0.x + Px(3.0f), c0.y + Px(42.0f)),
                                      Alpha(Col::Amber, ca));
                }
                cardHeight_ = bodyH;
            }
            ImGui::End();
            rightInset_ = (cw + m + gap) * ca;
        }
        else if (want.empty())
        {
            cardKey_.clear();
        }

        ConsoleCompass(bg, ImVec2(o.x + W - m - Px(40.0f), o.y + H - m - Px(40.0f)), viewProj, vp, s.Map, a);

        static constexpr FKeyHintItem kMapKeys[] = {
            {"WASD@LS", "平移"}, {"右键@RS", "旋转"}, {"滚轮@LT/RT", "缩放"}, {"左右@LB/RB", "切页"},
            {"上下@DPAD_UD", "选项"}, {"Enter", "确认"}, {"N@Y", "进度"}, {"F@L3", "定位"},
            {"Backspace@R3", "收起"}, {"Esc", "返回"},
        };
        KeyStrip(fg, o.x + W * 0.5f, o.y + H - Px(52.0f), kMapKeys, std::clamp((a - 0.3f) / 0.7f, 0.0f, 1.0f), true);
    }
}
