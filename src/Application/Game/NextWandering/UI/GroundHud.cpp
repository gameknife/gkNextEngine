#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
#include "Application/Game/NextWandering/UI/GroundHud.hpp"

#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Application/Game/NextWandering/UI/StoryHud.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"

#include <ThirdParty/fontawesome/IconsFontAwesome6.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <glm/gtc/constants.hpp>

namespace NextWandering::Ui
{
    namespace
    {
        constexpr float kMargin = 28.0f;

        struct FCameraPose
        {
            glm::vec3 Position{0.0f};
            float Heading = 0.0f; // 0 = north (engine -Z), + towards east
        };

        FCameraPose PoseFromView(const glm::mat4& view)
        {
            const glm::mat3 r(view);
            FCameraPose pose;
            pose.Position = -glm::transpose(r) * glm::vec3(view[3]);
            const glm::vec3 fwd = -glm::vec3(view[0][2], view[1][2], view[2][2]);
            pose.Heading = std::atan2(fwd.x, -fwd.z);
            return pose;
        }

        float WrapPi(float a)
        {
            const float twoPi = glm::two_pi<float>();
            a = std::fmod(a + glm::pi<float>(), twoPi);
            return (a < 0.0f ? a + twoPi : a) - glm::pi<float>();
        }

        float Bearing(const glm::vec3& from, const glm::vec3& to)
        {
            return std::atan2(to.x - from.x, -(to.z - from.z));
        }

        ImU32 SiteColour(const std::string& kind)
        {
            if (kind == "garage") return Col::SiteGarage;
            if (kind == "fuel") return Col::SiteFuel;
            if (kind == "deliver") return Col::SiteDeliver;
            return Col::SiteLoad;
        }

        ImU32 SurfaceColour(ESurfaceType surface, float slip)
        {
            if (slip > 1.25f)
            {
                return Col::Danger;
            }
            switch (surface)
            {
            case ESurfaceType::DeepSnow: return IM_COL32(150, 200, 235, 255);
            case ESurfaceType::Mud: return IM_COL32(190, 123, 72, 255);
            case ESurfaceType::Gravel: return IM_COL32(196, 163, 112, 255);
            case ESurfaceType::BareIce: return IM_COL32(101, 215, 235, 255);
            case ESurfaceType::BlackIce: return IM_COL32(168, 150, 255, 255);
            case ESurfaceType::ShallowSnow: return IM_COL32(210, 222, 232, 255);
            case ESurfaceType::PackedRoad:
            default: return IM_COL32(196, 170, 128, 255);
            }
        }

        // "冷却液 ×2 · 燃料芯" from a list with repeats, in first-seen order.
        std::string CountedList(const std::vector<std::string>& items)
        {
            std::vector<std::pair<std::string, int>> counted;
            for (const std::string& it : items)
            {
                auto found = std::find_if(counted.begin(), counted.end(), [&](const auto& p) { return p.first == it; });
                if (found != counted.end())
                {
                    ++found->second;
                }
                else
                {
                    counted.emplace_back(it, 1);
                }
            }
            std::string out;
            for (const auto& [name, n] : counted)
            {
                out += (out.empty() ? "" : " · ") + (n > 1 ? fmt::format("{} ×{}", name, n) : name);
            }
            return out;
        }

        const FHaulHudContract* Tracked(const FHaulHud& haul)
        {
            for (const FHaulHudContract& c : haul.Contracts)
            {
                if (c.Tracked)
                {
                    return &c;
                }
            }
            return nullptr;
        }

        // ---- Top-left: the tracked contract ------------------------------------------------
        ImVec2 DrawTracker(ImDrawList* dl, const ImGuiViewport* vp, const FHaulHud& haul, float a)
        {
            const FHaulHudContract* c = Tracked(haul);
            const float pad = Px(8.0f);
            const float x0 = vp->Pos.x + Px(kMargin);
            const float y0 = vp->Pos.y + Px(24.0f);
            const float lineBody = Measure(EFont::Body, "国").y;
            const float lineBold = Measure(EFont::Bold, "国").y;
            const float lineCap = Measure(EFont::Bold, "A", 0.72f).y;

            const std::string code = fmt::format("CONTRACT {} / {}", haul.ContractsDone, haul.ContractsTotal);
            const bool shift = haul.RequiredCount > 0;
            const bool complete = shift && haul.RequiredDone == haul.RequiredCount;
            const float shiftHeight = shift ? lineBold + Px(9.0f) : 0.0f;
            const float hintHeight = haul.RouteHint.empty() ? 0.0f : lineBody + Px(9.0f);
            std::string title;
            std::string nav;
            std::string dist;
            if (c)
            {
                title = c->Title;
                if (haul.HasTarget)
                {
                    nav = haul.TargetTruck >= 0 ? (haul.TargetCargo.empty() ? "接管 " + haul.TargetName : fmt::format("{}在 {}", haul.TargetCargo, haul.TargetName))
                                                : fmt::format("{} {}", haul.TargetInRange ? "已到达" : "前往", haul.TargetName);
                    dist = haul.TargetInRange ? std::string() : fmt::format("{:.0f} m", haul.TargetDistance);
                }
            }
            else
            {
                title = haul.ContractsDone >= haul.ContractsTotal && haul.ContractsTotal > 0 ? "保障区合同全部完成" : "未追踪合同";
            }

            float w = std::max(Measure(EFont::Bold, code, 0.72f).x, Measure(EFont::Bold, title).x);
            const float navWidth = Measure(EFont::Body, nav).x;
            if (!nav.empty())
            {
                w = std::max(w, Px(44.0f) + navWidth + Measure(EFont::Bold, dist).x);
            }
            if (c)
            {
                for (const FHaulHudTask& t : c->Tasks)
                {
                    w = std::max(w, Px(26.0f) + Measure(EFont::Body, t.Text).x);
                }
            }
            else
            {
                w = std::max(w, KeyHintWidth("J", "选择合同"));
            }
            w = std::max(w, Measure(EFont::Body, haul.RouteHint).x);
            w += pad * 2.0f;
            float h = pad + lineCap + Px(4.0f) + lineBold + Px(8.0f);
            if (!nav.empty())
            {
                h += lineBody + Px(8.0f);
            }
            h += c ? static_cast<float>(c->Tasks.size()) * (lineBody + Px(5.0f)) : Px(30.0f);
            h += pad - Px(4.0f) + shiftHeight + hintHeight;

            float y = y0 + pad;
            if (shift)
            {
                const std::string progress = fmt::format("{}   {} / {}   {}", northSample ? "北风供热" : haul.Area.Code == "S-1" ? "两翼接力" : "西线复通", haul.RequiredDone, haul.RequiredCount,
                                                         complete ? "已交班 · Enter 查看" : "运输中");
                Text(dl, EFont::Bold, ImVec2(x0 + pad, y), complete ? Col::Ok : Col::Text, progress, a, true);
                y += shiftHeight;
            }
            Text(dl, EFont::Bold, ImVec2(x0 + pad, y), Col::Secondary, code, a, true, 0.72f);
            y += lineCap + Px(4.0f);
            Text(dl, EFont::Bold, ImVec2(x0 + pad, y), c ? Col::Amber : Col::Text, title, a, true);
            y += lineBold + Px(8.0f);
            if (!nav.empty())
            {
                Text(dl, EFont::Bold, ImVec2(x0 + pad, y), Col::Nav, ICON_FA_LOCATION_ARROW, a, true, 0.7f);
                Text(dl, EFont::Body, ImVec2(x0 + pad + Px(26.0f), y), Col::Nav, nav, a, true);
                if (!dist.empty())
                {
                    Text(dl, EFont::Bold, ImVec2(x0 + pad + Px(44.0f) + navWidth, y - Px(1.0f)), Col::Text, dist, a, true);
                }
                y += lineBody + Px(8.0f);
            }
            if (!c)
            {
                KeyHint(dl, ImVec2(x0 + pad, y), "J", "选择合同", a, Col::TextDim);
                return ImVec2(x0 + w, y0 + h);
            }
            if (!haul.RouteHint.empty())
            {
                Text(dl, EFont::Body, ImVec2(x0 + pad, y), haul.GullyWarning ? Col::Danger : Col::Amber, haul.RouteHint, a, true);
                y += hintHeight;
            }
            for (const FHaulHudTask& t : c->Tasks)
            {
                const float bx = x0 + pad + Px(2.0f);
                const float bs = Px(12.0f);
                const float by = y + (lineBody - bs) * 0.5f;
                if (t.Done)
                {
                    dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bs, by + bs), Alpha(Col::Ok, a), Px(2.0f));
                    Icon(dl, ImVec2(bx + bs * 0.5f, by + bs * 0.5f), ICON_FA_CHECK, Col::Ink, a, 0.5f);
                }
                else
                {
                    dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bs, by + bs), Alpha(Col::Ink, a * 0.6f), Px(2.0f));
                    dl->AddRect(ImVec2(bx, by), ImVec2(bx + bs, by + bs), Alpha(Col::TextDim, a), Px(2.0f), 0, Px(1.5f));
                }
                Text(dl, EFont::Body, ImVec2(x0 + pad + Px(26.0f), y), t.Done ? Col::Secondary : Col::Text, t.Text, a, true);
                y += lineBody + Px(5.0f);
            }
            return ImVec2(x0 + w, y0 + h);
        }

        // ---- Top centre: compass strip -----------------------------------------------------
        void DrawCompass(ImDrawList* dl, const ImGuiViewport* vp, const FHaulHud& haul, const FCameraPose& cam, float a)
        {
            const float w = Px(560.0f);
            const float h = Px(30.0f);
            const float cx = vp->Pos.x + vp->Size.x * 0.5f;
            const float top = vp->Pos.y + Px(22.0f);
            const float range = glm::radians(80.0f);
            const float k = (w * 0.5f) / range;
            const ImU32 mid = Alpha(Col::Plate, a * 0.92f);
            const ImU32 clear = Alpha(Col::Plate, 0.0f);
            dl->AddRectFilledMultiColor(ImVec2(cx - w * 0.5f, top), ImVec2(cx, top + h), clear, mid, mid, clear);
            dl->AddRectFilledMultiColor(ImVec2(cx, top), ImVec2(cx + w * 0.5f, top + h), mid, clear, clear, mid);

            auto edgeFade = [&](float rel) { return 1.0f - std::clamp((std::abs(rel) / range - 0.7f) / 0.3f, 0.0f, 1.0f); };
            static constexpr const char* kNames[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
            for (int deg = 0; deg < 360; deg += 15)
            {
                const float rel = WrapPi(glm::radians(static_cast<float>(deg)) - cam.Heading);
                if (std::abs(rel) > range)
                {
                    continue;
                }
                const float x = cx + rel * k;
                const float fa = a * edgeFade(rel);
                if (deg % 45 == 0)
                {
                    const char* name = kNames[deg / 45];
                    const bool cardinal = deg % 90 == 0;
                    const ImU32 col = deg == 0 ? Col::Amber : (cardinal ? Col::Text : Col::TextDim);
                    if (cardinal)
                    {
                        const ImVec2 ts = Measure(EFont::Bold, name);
                        Text(dl, EFont::Bold, ImVec2(x - ts.x * 0.5f, top + (h - ts.y) * 0.5f), col, name, fa, true);
                    }
                    else
                    {
                        const float cw = CaptionWidth(name);
                        Caption(dl, ImVec2(x - cw * 0.5f, top + (h - Measure(EFont::Caption, "A").y) * 0.5f), col, name, fa);
                    }
                }
                else
                {
                    dl->AddLine(ImVec2(x, top + h * 0.62f), ImVec2(x, top + h * 0.86f), Alpha(Col::TextDim, fa), Px(1.2f));
                }
            }
            // Sites as coloured pips under the strip; the tracked one as the nav diamond.
            for (const FHaulHudSite& site : haul.Sites)
            {
                const float rel = WrapPi(Bearing(cam.Position, site.Position) - cam.Heading);
                if (site.Target || site.Foot || std::abs(rel) > range)
                {
                    continue;
                }
                const float x = cx + rel * k;
                dl->AddCircleFilled(ImVec2(x, top + h + Px(5.0f)), Px(3.0f), Alpha(SiteColour(site.Kind), a * edgeFade(rel)), 10);
            }
            if (haul.HasTarget)
            {
                const bool turn = !haul.Landmark.empty();
                const ImU32 colour = turn ? Col::Amber : Col::Nav;
                float rel = WrapPi(Bearing(cam.Position, turn ? haul.LandmarkPosition : haul.TargetPosition) - cam.Heading);
                const bool clamped = std::abs(rel) > range * 0.97f;
                rel = std::clamp(rel, -range * 0.97f, range * 0.97f);
                const float x = cx + rel * k;
                const float y = top + h * 0.5f;
                const float d = Px(7.0f);
                if (clamped)
                {
                    const float s = rel > 0.0f ? 1.0f : -1.0f;
                    dl->AddTriangleFilled(ImVec2(x + s * d, y), ImVec2(x - s * d * 0.4f, y - d), ImVec2(x - s * d * 0.4f, y + d), Alpha(colour, a));
                }
                else
                {
                    dl->AddQuadFilled(ImVec2(x, y - d), ImVec2(x + d, y), ImVec2(x, y + d), ImVec2(x - d, y), Alpha(colour, a));
                }
                const std::string dist = fmt::format("{:.0f} M", turn ? haul.LandmarkDistance : haul.TargetDistance);
                const float dw = CaptionWidth(dist);
                Caption(dl, ImVec2(x - dw * 0.5f, top + h + Px(4.0f)), colour, dist, a);
            }
            // Heading caret.
            dl->AddTriangleFilled(ImVec2(cx - Px(5.0f), top - Px(1.0f)), ImVec2(cx + Px(5.0f), top - Px(1.0f)), ImVec2(cx, top + Px(6.0f)),
                                  Alpha(Col::Text, a));
        }

        // ---- World markers -----------------------------------------------------------------
        void DrawObjectiveMarker(ImDrawList* dl, const ImGuiViewport* vp, const glm::mat4& viewProj, const glm::mat4& view,
                                 const FHaulHud& haul, ImVec2 trackerEnd, float a)
        {
            const bool turn = !haul.Landmark.empty();
            const ImU32 colour = turn ? Col::Amber : Col::Nav;
            const auto& name = turn ? haul.Landmark : haul.TargetName;
            const glm::vec3 world = (turn ? haul.LandmarkPosition : haul.TargetPosition) + glm::vec3(0.0f, turn ? 6.0f : 14.0f, 0.0f);
            ImVec2 p{};
            if (Project(world, viewProj, vp, p, 0.92f))
            {
                const float d = Px(10.0f);
                if (turn && p.x < trackerEnd.x + d)
                {
                    p.y = std::max(p.y, trackerEnd.y + d + Px(6.0f));
                }
                dl->AddQuadFilled(ImVec2(p.x, p.y - d), ImVec2(p.x + d, p.y), ImVec2(p.x, p.y + d), ImVec2(p.x - d, p.y), Alpha(Col::Plate, a * 0.7f));
                dl->AddQuad(ImVec2(p.x, p.y - d), ImVec2(p.x + d, p.y), ImVec2(p.x, p.y + d), ImVec2(p.x - d, p.y), Alpha(colour, a), Px(2.2f));
                dl->AddCircleFilled(p, Px(2.5f), Alpha(colour, a), 8);
                const std::string dist = fmt::format("{:.0f} m", turn ? haul.LandmarkDistance : haul.TargetDistance);
                if (turn)
                {
                    const std::string sign = fmt::format("{}  {}", name, dist);
                    const ImVec2 size = Measure(EFont::Bold, sign);
                    const float left = std::clamp(p.x - size.x * 0.5f, vp->Pos.x + Px(10.0f),
                                                  vp->Pos.x + std::max(Px(10.0f), vp->Size.x - size.x - Px(10.0f)));
                    const float above = p.y - d - size.y - Px(10.0f);
                    const bool covered = (left < trackerEnd.x + Px(10.0f) && above < trackerEnd.y + Px(6.0f)) ||
                                         above < vp->Pos.y + Px(78.0f);
                    const float top = covered ? p.y + d + Px(10.0f) : above;
                    dl->AddRectFilled(ImVec2(left - Px(8.0f), top - Px(4.0f)),
                                      ImVec2(left + size.x + Px(8.0f), top + size.y + Px(4.0f)), Alpha(Col::Plate, a), Px(3.0f));
                    Text(dl, EFont::Bold, ImVec2(left, top), colour, sign, a);
                    return;
                }
                const ImVec2 ns = Measure(EFont::Bold, name);
                Text(dl, EFont::Bold, ImVec2(p.x - ns.x * 0.5f, p.y - d - ns.y - Px(4.0f)), Col::Text, name, a, true);
                const ImVec2 ds = Measure(EFont::Body, dist);
                Text(dl, EFont::Body, ImVec2(p.x - ds.x * 0.5f, p.y + d + Px(3.0f)), colour, dist, a, true);
                return;
            }
            // Off screen: an arrow on an inset ellipse pointing the way.
            const glm::vec3 v = glm::vec3(view * glm::vec4(world, 1.0f));
            glm::vec2 dir(v.x, v.z > 0.0f ? 0.0f : v.y * 0.35f);
            if (glm::length(dir) < 1.0e-3f)
            {
                dir = glm::vec2(0.0f, -1.0f);
            }
            dir = glm::normalize(dir);
            const glm::vec2 s(dir.x, -dir.y);
            const ImVec2 c(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f);
            const ImVec2 tip(c.x + s.x * vp->Size.x * 0.40f, c.y + s.y * vp->Size.y * 0.36f);
            const glm::vec2 n(-s.y, s.x);
            const float L = Px(16.0f);
            dl->AddTriangleFilled(tip, ImVec2(tip.x - s.x * L + n.x * L * 0.55f, tip.y - s.y * L + n.y * L * 0.55f),
                                  ImVec2(tip.x - s.x * L - n.x * L * 0.55f, tip.y - s.y * L - n.y * L * 0.55f), Alpha(colour, a));
        }

        void DrawWinchAnchors(ImDrawList* dl, const ImGuiViewport* vp, const glm::mat4& viewProj, const FHudSnapshot& s, float a)
        {
            for (const FWinchAnchorCandidate& cand : s.WinchCandidates)
            {
                ImVec2 p{};
                if (!Project(cand.WorldPos, viewProj, vp, p))
                {
                    continue;
                }
                const bool hi = cand.IsAttached || cand.IsSelected;
                const ImU32 col = cand.IsAttached ? Col::Amber : (cand.IsSelected ? Col::Text : Col::TextDim);
                const float r = Px(cand.IsAttached ? 12.0f : (cand.IsSelected ? 10.0f : 6.0f));
                dl->AddCircle(p, r, Alpha(col, a), 24, Px(hi ? 2.4f : 1.4f));
                dl->AddCircleFilled(p, Px(2.5f), Alpha(col, a), 10);
                if (hi)
                {
                    const std::string tag = fmt::format("{}  {:.0f} m", cand.Label, cand.Distance);
                    Text(dl, EFont::Body, ImVec2(p.x + r + Px(6.0f), p.y - Px(10.0f)), col, tag, a, true);
                }
            }
        }

        // ---- Bottom-left: vehicle status ---------------------------------------------------
        // The inner edges open towards the bottom. Keep the readouts parallel
        // to the cut while the outer columns stay anchored to the screen.
        constexpr float kDashSlope = 0.46f;

        void DrawDashWing(ImDrawList* dl, float outer, ImVec2 inner, float bottom, float a)
        {
            const float slope = outer < inner.x ? kDashSlope : -kDashSlope;
            const float feather = Px(82.0f);
            const float edge = inner.x - slope * feather;
            const int first = dl->VtxBuffer.Size;
            Scrim(dl, ImVec2(std::min(outer, edge), inner.y + Px(38.0f)),
                  ImVec2(std::max(outer, edge), bottom), feather, a * 0.57f);

            // Shear the whole feather band, keeping the screen edge fixed.
            for (int i = first; i < dl->VtxBuffer.Size; ++i)
            {
                ImVec2& p = dl->VtxBuffer[i].pos;
                if ((p.x - edge) * slope >= 0.0f)
                {
                    p.x += slope * (p.y - inner.y);
                }
            }
        }

        void DrawVehiclePanel(ImDrawList* dl, const ImGuiViewport* vp, const FHudSnapshot& s, FUiAnim& anim, float a)
        {
            const FHaulHud& haul = s.Haul;
            const float pad = Px(16.0f);
            const float w = Px(390.0f);
            const float row = Px(34.0f);
            const float itemsH = haul.BayItems.empty() ? 0.0f : Measure(EFont::Body, "国").y + Px(4.0f);
            const float h = pad + Px(26.0f) + row + row + itemsH + (haul.HasFragile ? row : 0.0f) + pad - Px(6.0f);
            const ImVec2 min(vp->Pos.x + Px(kMargin), vp->Pos.y + vp->Size.y - Px(kMargin) - h);
            const ImVec2 max(min.x + w, min.y + h);
            const ImVec2 inner(max.x - Px(20.0f), min.y);
            DrawDashWing(dl, vp->Pos.x, inner, max.y + Px(kMargin), a);
            auto valueRight = [&](float top) { return inner.x + kDashSlope * (top - min.y) - Px(24.0f); };

            float y = min.y + pad;
            const float cw = Caption(dl, ImVec2(min.x + pad, y + Px(4.0f)), Col::Secondary, s.TruckCode, a);
            Text(dl, EFont::Bold, ImVec2(min.x + pad + cw + Px(10.0f), y), Col::Text, haul.Equipment, a, true);
            y += Px(26.0f) + Px(4.0f);

            const float labelX = min.x + pad + Px(28.0f);
            const float meterX = min.x + pad + Px(74.0f);
            const float valueW = Px(86.0f);
            const float meterW = valueRight(y) - valueW - meterX;
            const float lineBody = Measure(EFont::Body, "国").y;

            // Fuel.
            const float fuelFrac = std::clamp(s.FuelLiters / std::max(1.0f, s.FuelCapacity), 0.0f, 1.0f);
            const bool low = fuelFrac < 0.2f;
            const float blink = low ? 0.55f + 0.45f * std::sin(static_cast<float>(ImGui::GetTime()) * 6.0f) : 1.0f;
            const ImU32 fuelCol = s.RefuelingNow ? Col::Ok : (low ? Col::Danger : Col::Amber);
            Icon(dl, ImVec2(min.x + pad + Px(9.0f), y + lineBody * 0.5f), ICON_FA_GAS_PUMP, fuelCol, a, 0.75f);
            Text(dl, EFont::Body, ImVec2(labelX, y), Col::Secondary, "燃料", a, true);
            SegmentMeter(dl, ImVec2(meterX, y + Px(5.0f)), ImVec2(meterX + meterW, y + lineBody - Px(5.0f)),
                         anim.Follow("fuel", fuelFrac), 12, fuelCol, a * blink);
            const std::string litres = fmt::format("{:.0f} L", s.FuelLiters);
            Text(dl, EFont::Bold, ImVec2(valueRight(y) - Measure(EFont::Bold, litres).x, y - Px(2.0f)), Col::Text, litres, a, true);
            const std::string burn = s.RefuelingNow ? "REFUEL" : fmt::format("{:.1f} L/MIN", s.FuelBurnLPerMin);
            Caption(dl, ImVec2(meterX, y + lineBody + Px(1.0f)), s.RefuelingNow ? Col::Ok : Col::Secondary, burn, a);
            y += row;

            // Bay: one box per slot.
            Icon(dl, ImVec2(min.x + pad + Px(9.0f), y + lineBody * 0.5f), ICON_FA_BOXES_STACKED, Col::Text, a, 0.72f);
            Text(dl, EFont::Body, ImVec2(labelX, y), Col::Secondary, haul.BedName, a, true);
            const int cap = std::max(1, haul.BayCapacity);
            const float gap = Px(5.0f);
            const float bw = (valueRight(y) - valueW - meterX - gap * static_cast<float>(cap - 1)) / static_cast<float>(cap);
            for (int i = 0; i < haul.BayCapacity; ++i)
            {
                const float bx = meterX + static_cast<float>(i) * (bw + gap);
                const bool used = i < haul.BayUsed;
                const ImVec2 b0(bx, y + Px(2.0f));
                const ImVec2 b1(bx + bw, y + lineBody - Px(2.0f));
                Plate(dl, b0, b1, a, FPlateStyle{.Fill = used ? Alpha(Col::Amber, 0.85f) : Alpha(Col::Ink, 0.55f), .Chamfer = 5.0f});
            }
            const std::string bay = haul.ServiceStock >= 0 ? fmt::format("{}{}", haul.ServiceStock, haul.RepairBody ? " 件" : " L") :
                                    haul.BayCapacity ? fmt::format("{}/{}", haul.BayUsed, haul.BayCapacity) : "未挂接";
            Text(dl, EFont::Bold, ImVec2(valueRight(y) - Measure(EFont::Bold, bay).x, y - Px(2.0f)), Col::Text, bay, a, true);
            y += row - Px(4.0f);
            if (!haul.BayItems.empty())
            {
                const std::string items = CountedList(haul.BayItems);
                Text(dl, EFont::Body, ImVec2(meterX, y), Col::Secondary, items, a, true);
                y += itemsH;
            }
            y += Px(4.0f);

            if (haul.HasFragile)
            {
                const float integ = std::clamp(haul.FragileIntegrity / 100.0f, 0.0f, 1.0f);
                const ImU32 col = integ < 0.4f ? Col::Danger : Col::Nav;
                Icon(dl, ImVec2(min.x + pad + Px(9.0f), y + lineBody * 0.5f), ICON_FA_TRIANGLE_EXCLAMATION, col, a, 0.7f);
                Text(dl, EFont::Body, ImVec2(labelX, y), Col::Secondary, "易碎", a, true);
                SegmentMeter(dl, ImVec2(meterX, y + Px(5.0f)), ImVec2(valueRight(y) - valueW, y + lineBody - Px(5.0f)),
                             anim.Follow("fragile", integ), 12, col, a);
                const std::string pct = fmt::format("{:.0f}%", haul.FragileIntegrity);
                Text(dl, EFont::Bold, ImVec2(valueRight(y) - Measure(EFont::Bold, pct).x, y - Px(2.0f)), Col::Text, pct, a, true);
            }
        }

        // ---- Bottom-right: drive cluster ---------------------------------------------------
        ImVec2 DrawCluster(ImDrawList* dl, const ImGuiViewport* vp, const FHudSnapshot& s, FUiAnim& anim, float a)
        {
            const float pad = Px(16.0f);
            const float w = Px(420.0f);
            const float h = Px(152.0f);
            const ImVec2 max(vp->Pos.x + vp->Size.x - Px(kMargin), vp->Pos.y + vp->Size.y - Px(kMargin));
            const ImVec2 min(max.x - w, max.y - h);
            const ImVec2 inner(min.x + Px(20.0f), min.y);
            DrawDashWing(dl, max.x + Px(kMargin), inner, max.y + Px(kMargin), a);
            auto readoutX = [&](float top) { return inner.x - kDashSlope * (top - min.y) + Px(24.0f); };

            // Speed.
            const std::string speed = fmt::format("{:.0f}", std::abs(s.SpeedKmh));
            const ImVec2 ss = Measure(EFont::Numeral, speed);
            const float sy = min.y + pad - Px(8.0f);
            const float sx = readoutX(sy);
            Text(dl, EFont::Numeral, ImVec2(sx, sy), Col::Text, speed, a, true);
            Caption(dl, ImVec2(sx + ss.x + Px(8.0f), sy + ss.y - Measure(EFont::Caption, "A").y - Px(12.0f)), Col::Secondary, "KM/H", a);
            const float rpmFrac = std::clamp(anim.Follow("rpm", s.Rpm, 0.12f) / 2400.0f, 0.0f, 1.0f);
            const float ry = sy + ss.y - Px(4.0f);
            SegmentMeter(dl, ImVec2(readoutX(ry), ry), ImVec2(min.x + Px(186.0f), ry + Px(6.0f)), rpmFrac, 16, rpmFrac > 0.85f ? Col::Danger : Col::Text, a * 0.8f);
            Caption(dl, ImVec2(readoutX(ry + Px(10.0f)), ry + Px(10.0f)), Col::Secondary, fmt::format("{:.0f} RPM", s.Rpm), a);
            // Surface under the wheels.
            const float surfaceY = max.y - pad - Measure(EFont::Body, "国").y;
            Text(dl, EFont::Body, ImVec2(readoutX(surfaceY), surfaceY), Col::Text, s.SurfaceName, a, true);

            // Transfer case gate.
            static constexpr const char* kGears[5] = {"R", "N", "L", "A", "H"};
            const float gx0 = min.x + Px(206.0f);
            const float gs = Px(28.0f);
            const float gy = min.y + pad;
            for (int i = 0; i < 5; ++i)
            {
                const bool on = s.GearCode == kGears[i];
                const ImVec2 g0(gx0 + static_cast<float>(i) * (gs + Px(4.0f)), gy);
                Plate(dl, g0, ImVec2(g0.x + gs, g0.y + gs), a,
                      FPlateStyle{.Fill = on ? Col::Amber : Alpha(Col::Ink, 0.38f), .Chamfer = 6.0f});
                const ImVec2 ts = Measure(EFont::Bold, kGears[i]);
                Text(dl, EFont::Bold, ImVec2(g0.x + (gs - ts.x) * 0.5f, g0.y + (gs - ts.y) * 0.5f), on ? Col::Ink : Col::Secondary, kGears[i], a, !on);
            }
            // Lamps.
            struct FLamp
            {
                const char* Label;
                bool On;
                ImU32 Colour;
            };
            const FLamp lamps[3] = {{"AWD", s.Awd, Col::Nav}, {"DIFF", s.DiffLock, Col::Amber}, {"P", s.Handbrake, Col::Danger}};
            float lx = gx0;
            const float ly = gy + gs + Px(12.0f);
            for (const FLamp& l : lamps)
            {
                const float lw = std::max(Px(34.0f), CaptionWidth(l.Label) + Px(16.0f));
                const ImVec2 l0(lx, ly);
                const ImVec2 l1(lx + lw, ly + Px(22.0f));
                if (l.On)
                {
                    dl->AddRectFilled(l0, l1, Alpha(l.Colour, a), Px(2.0f));
                }
                else
                {
                    dl->AddRect(l0, l1, Alpha(Col::Hairline, a * 2.0f), Px(2.0f), 0, Px(1.2f));
                }
                const float cw = CaptionWidth(l.Label);
                Caption(dl, ImVec2(l0.x + (lw - cw) * 0.5f, l0.y + (Px(22.0f) - Measure(EFont::Caption, "A").y) * 0.5f),
                        l.On ? Col::Ink : Col::Secondary, l.Label, a);
                lx += lw + Px(6.0f);
            }
            Caption(dl, ImVec2(gx0, ly + Px(32.0f)), Col::Secondary, s.CameraViewName == "重卡越野视角" ? "CAM / CHASE" : "CAM / CAB", a);

            // 8-wheel top-down schematic.
            const float wx = max.x - pad - Px(34.0f);
            const float wy = min.y + pad + Px(2.0f);
            const float bodyW = Px(20.0f);
            const float bodyH = h - pad * 2.0f - Px(4.0f);
            dl->AddRect(ImVec2(wx, wy), ImVec2(wx + bodyW, wy + bodyH), Alpha(Col::Secondary, a), Px(3.0f), 0, Px(1.2f));
            dl->AddTriangleFilled(ImVec2(wx + bodyW * 0.5f, wy - Px(6.0f)), ImVec2(wx + Px(4.0f), wy - Px(1.0f)),
                                  ImVec2(wx + bodyW - Px(4.0f), wy - Px(1.0f)), Alpha(Col::Secondary, a));
            const float step = bodyH / s.Axles;
            for (int axle = 0; axle < s.Axles; ++axle)
            {
                for (int side = 0; side < 2; ++side)
                {
                    const int idx = axle * 2 + side;
                    const float x = side == 0 ? wx - Px(9.0f) : wx + bodyW + Px(2.0f);
                    const float y = wy + step * static_cast<float>(axle) + Px(3.0f);
                    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + Px(7.0f), y + step - Px(7.0f)),
                                      Alpha(SurfaceColour(s.WheelSurfaces[idx], s.WheelSlips[idx]), a), Px(1.5f));
                }
            }
            return min;
        }

        // Winch status above the cluster when it matters.
        void DrawWinchPanel(ImDrawList* dl, const FHudSnapshot& s, ImVec2 clusterMin, float clusterRight, float a)
        {
            const bool attached = s.WinchAttached;
            const int inRange = static_cast<int>(s.WinchCandidates.size());
            const float pad = Px(14.0f);
            const std::string title = fmt::format("绞盘 · {}", s.WinchHookName);
            std::string status;
            if (attached)
            {
                status = fmt::format("{}  缆长 {:.1f} m", s.WinchTargetLabel, s.WinchLength);
            }
            else
            {
                status = inRange > 0 ? fmt::format("射程内 {} 个锚点", inRange) : "射程内没有锚点";
            }
            const float lineBold = Measure(EFont::Bold, "国").y;
            const float lineBody = Measure(EFont::Body, "国").y;
            const float h = pad * 2.0f + lineBold + lineBody + Px(34.0f);
            const float w = Px(420.0f);
            const ImVec2 max(clusterRight, clusterMin.y - Px(10.0f));
            const ImVec2 min(max.x - w, max.y - h);
            float y = min.y + pad;
            Text(dl, EFont::Bold, ImVec2(min.x + pad, y), attached ? Col::Amber : Col::Text, title, a, true);
            if (attached)
            {
                const char* state = s.WinchReeling ? "绞收中" : "绷紧";
                const float sw = Measure(EFont::Bold, state).x;
                Text(dl, EFont::Bold, ImVec2(max.x - pad - sw, y), s.WinchReeling ? Col::Amber : Col::Secondary, state, a, true);
            }
            y += lineBold + Px(2.0f);
            Text(dl, EFont::Body, ImVec2(min.x + pad, y), Col::Secondary, status, a, true);
            y += lineBody + Px(8.0f);
            float x = min.x + pad;
            if (attached)
            {
                x += KeyHint(dl, ImVec2(x, y), "F", "按住绞收", a) + Px(16.0f);
                KeyHint(dl, ImVec2(x, y), "G", "脱钩", a);
            }
            else
            {
                x += KeyHint(dl, ImVec2(x, y), "F", "挂钩", a, inRange > 0 ? Col::Text : Col::Secondary) + Px(16.0f);
                KeyHint(dl, ImVec2(x, y), "V", "换挂点", a, Col::Secondary);
            }
        }

        // ---- Centre bottom: interaction prompt ---------------------------------------------
        void DrawCargoPrompt(ImDrawList* dl, const ImGuiViewport* vp, const FHaulHud& haul, float a)
        {
            const float cx = vp->Pos.x + vp->Size.x * 0.5f;
            const float cy = vp->Pos.y + vp->Size.y * 0.55f;
            const bool ready = haul.PromptReady;
            const ImU32 accent = ready ? Col::Nav : Col::Amber;
            const std::string header = fmt::format("{}  /  {} {}/{}{}", haul.SiteName, haul.BedName, haul.BayUsed,
                                                  haul.BayCapacity, haul.Workshop ? fmt::format("    {:02} 号车位{}", haul.GarageLane, haul.ParkedInBay && !haul.BayUsed ? " · K 改装" : "") : "");
            const std::string action = ready ? haul.Prompt : "先停稳 · " + haul.Prompt;
            const float actionW = ready ? KeyHintWidth("T", action) : Measure(EFont::Body, action).x;
            const ImVec2 label = Measure(EFont::Bold, header);
            const float half = std::max({Px(145.0f), label.x * 0.5f, actionW * 0.5f}) + Px(18.0f);
            const float h = label.y + Px(70.0f);
            const float y = cy - h * 0.5f;
            Plate(dl, ImVec2(cx - half, y), ImVec2(cx + half, y + h), a,
                  FPlateStyle{.Fill = IM_COL32(13, 17, 22, 232), .Outline = Alpha(accent, 0.8f)});
            Text(dl, EFont::Bold, ImVec2(cx - label.x * 0.5f, y + Px(10.0f)), accent, header, a);
            const float bar = y + label.y + Px(17.0f);
            SegmentMeter(dl, ImVec2(cx - half + Px(18.0f), bar), ImVec2(cx + half - Px(18.0f), bar + Px(6.0f)),
                         static_cast<float>(haul.BayUsed) / std::max(1, haul.BayCapacity), haul.BayCapacity, accent, a);
            const ImVec2 pos(cx - actionW * 0.5f, bar + Px(16.0f));
            if (ready)
            {
                KeyHint(dl, pos, "T", action, a, Col::Text);
            }
            else
            {
                Text(dl, EFont::Body, pos, Col::Text, action, a);
            }
        }

        void DrawPrompt(ImDrawList* dl, const ImGuiViewport* vp, std::string_view where, std::string_view key,
                        std::string_view action, bool ready, std::string_view note, float a, float height = 0.70f)
        {
            const float pad = Px(14.0f);
            const float lineCap = Measure(EFont::Body, "国").y;
            const float actionW = key.empty() ? Measure(EFont::Body, action).x : KeyHintWidth(key, action);
            const float noteW = note.empty() ? 0.0f : Measure(EFont::Body, note).x + Px(14.0f);
            const float w = std::max(Measure(EFont::Body, where).x, actionW + noteW) + pad * 2.0f;
            const float h = pad * 2.0f + lineCap + Px(6.0f) + Px(24.0f);
            const float cx = vp->Pos.x + vp->Size.x * 0.5f;
            const ImVec2 min(cx - w * 0.5f, vp->Pos.y + vp->Size.y * height);
            const ImVec2 max(cx + w * 0.5f, min.y + h);
            Plate(dl, min, max, a, FPlateStyle{.Outline = ready ? Alpha(Col::Amber, 0.8f) : 0});
            Text(dl, EFont::Body, ImVec2(min.x + pad, min.y + pad), Col::TextDim, where, a);
            const float y = min.y + pad + lineCap + Px(6.0f);
            float x = min.x + pad;
            if (key.empty())
            {
                Text(dl, EFont::Body, ImVec2(x, y + (Px(24.0f) - Measure(EFont::Body, "国").y) * 0.5f), Col::TextDim, action, a);
            }
            else
            {
                x += KeyHint(dl, ImVec2(x, y), key, action, a, ready ? Col::Text : Col::TextDim);
            }
            if (!note.empty())
            {
                Text(dl, EFont::Body, ImVec2(x + Px(14.0f), y + (Px(24.0f) - Measure(EFont::Body, "国").y) * 0.5f), Col::Amber, note, a);
            }
        }

        // ---- On foot: where the parked truck is --------------------------------------------
        void DrawParkedTruck(ImDrawList* dl, const ImGuiViewport* vp, const FHudSnapshot& s, const FCameraPose& cam, float a)
        {
            const FHaulHud& haul = s.Haul;
            for (const FHaulHudTruck& t : haul.Trucks)
            {
                if (!t.Player)
                {
                    continue;
                }
                const float dist = glm::length(glm::vec2(t.Position.x - haul.PlayerPosition.x, t.Position.z - haul.PlayerPosition.z));
                if (dist < 15.0f)
                {
                    return;
                }
                const float pad = Px(14.0f);
                const std::string text = s.TruckCode + " 停放处";
                const std::string d = fmt::format("{:.0f} m", dist);
                const float w = pad * 2.0f + Px(30.0f) + Measure(EFont::Body, text).x + Px(16.0f) + Measure(EFont::Bold, d).x;
                const float h = pad * 2.0f + Measure(EFont::Body, "国").y;
                const ImVec2 min(vp->Pos.x + Px(kMargin), vp->Pos.y + vp->Size.y - Px(kMargin) - h);
                const ImVec2 max(min.x + w, min.y + h);
                Plate(dl, min, max, a);
                // Arrow towards the truck, relative to the view.
                const float rel = WrapPi(Bearing(cam.Position, t.Position) - cam.Heading);
                const ImVec2 c(min.x + pad + Px(10.0f), (min.y + max.y) * 0.5f);
                const glm::vec2 dir(std::sin(rel), -std::cos(rel));
                const glm::vec2 n(-dir.y, dir.x);
                const float L = Px(9.0f);
                dl->AddTriangleFilled(ImVec2(c.x + dir.x * L, c.y + dir.y * L), ImVec2(c.x - dir.x * L * 0.6f + n.x * L * 0.7f, c.y - dir.y * L * 0.6f + n.y * L * 0.7f),
                                      ImVec2(c.x - dir.x * L * 0.6f - n.x * L * 0.7f, c.y - dir.y * L * 0.6f - n.y * L * 0.7f), Alpha(Col::Amber, a));
                const float tx = min.x + pad + Px(30.0f);
                Text(dl, EFont::Body, ImVec2(tx, min.y + pad), Col::Text, text, a);
                Text(dl, EFont::Bold, ImVec2(max.x - pad - Measure(EFont::Bold, d).x, min.y + pad - Px(1.0f)), Col::Text, d, a);
                return;
            }
        }
    }

    void DrawGroundHud(ImDrawList* dl, const ImGuiViewport* vp, const FHudSnapshot& s, const glm::mat4& viewProj, FUiAnim& anim)
    {
        const FHaulHud& haul = s.Haul;
        const bool driving = s.Driving;
        const FCameraPose cam = PoseFromView(s.CameraView);

        const float aTracker = anim.Fade("ground.tracker", haul.Roaming, 0.25f);
        const ImVec2 trackerEnd = DrawTracker(dl, vp, haul, aTracker);
        DrawCompass(dl, vp, haul, cam, anim.Fade("ground.compass", s.HasCamera, 0.25f));

        if (haul.HasTarget && !haul.TargetInRange && s.HasCamera)
        {
            DrawObjectiveMarker(dl, vp, viewProj, s.CameraView, haul, trackerEnd, anim.Fade("ground.marker", true));
        }
        if (driving && s.HasCamera)
        {
            DrawWinchAnchors(dl, vp, viewProj, s, 1.0f);
        }

        const float aDrive = anim.Fade("ground.drive", driving, 0.22f);
        if (aDrive > 0.0f)
        {
            const float slide = (1.0f - FUiAnim::EaseOut(aDrive)) * Px(16.0f);
            ImGuiViewport shifted = *vp;
            shifted.Pos.y += slide;
            DrawVehiclePanel(dl, &shifted, s, anim, aDrive);
            const ImVec2 clusterMin = DrawCluster(dl, &shifted, s, anim, aDrive);
            const bool winchUseful = s.WinchAttached || !s.WinchCandidates.empty();
            const float aWinch = anim.Fade("ground.winch", driving && winchUseful);
            if (aWinch > 0.0f)
            {
                DrawWinchPanel(dl, s, clusterMin, shifted.Pos.x + shifted.Size.x - Px(kMargin), aWinch * aDrive);
            }
        }

        // Interaction prompt: the site under the truck, or the truck next to the suit.
        const bool finished = haul.RequiredCount > 0 && haul.RequiredDone == haul.RequiredCount;
        if (driving && !haul.HitchHint.empty())
        {
            const auto size = Measure(EFont::Body, haul.HitchHint);
            const float x = vp->Pos.x + (vp->Size.x - size.x) * 0.5f;
            const float y = vp->Pos.y + vp->Size.y * 0.615f;
            Plate(dl, {x - Px(12), y - Px(6)}, {x + size.x + Px(12), y + size.y + Px(6)}, 1, FPlateStyle{});
            Text(dl, EFont::Body, {x, y}, Col::Amber, haul.HitchHint, 1);
        }
        const bool sitePrompt = driving && !haul.SiteName.empty() && (!finished || haul.Workshop || haul.PromptActionable || haul.BayUsed > 0);
        const float aSite = anim.Fade("ground.sitePrompt", sitePrompt);
        if (aSite > 0.0f && sitePrompt)
        {
            const bool needsStop = haul.PromptActionable && !haul.PromptReady;
            // Once the tracked load is complete the depot may offer cargo for another contract.
            const bool leaving = haul.RequiredCount > 0 && !finished && haul.HasTarget && !haul.TargetInRange;
            const bool extraLoad = leaving && haul.PromptAction == EHaulAction::Load && haul.PromptActionable;
            if (haul.Workshop && leaving && haul.BayUsed > 0 && !haul.PromptActionable)
            {
                DrawPrompt(dl, vp, "下一站 · " + haul.TargetName, "W", "出发", true, "", aSite);
            }
            else if (haul.Workshop && !haul.PromptActionable)
            {
                const auto bay = fmt::format("{:02} 号车位", haul.GarageLane);
                DrawPrompt(dl, vp, haul.SiteName, "K", "车辆改装", haul.ParkedInBay && !haul.BayUsed,
                           haul.BayUsed ? "需空车" : !haul.ParkedInBay ? "请停入 " + bay : "", aSite);
            }
            else if (northSample && leaving && haul.BayUsed > 0)
            {
                DrawPrompt(dl, vp, "满载 · 风标气象站", "W", "沿雪道向东出发", true, "", aSite);
            }
            else if (haul.TargetTruck >= 0 && haul.PromptAction != EHaulAction::Unload)
            {
                DrawPrompt(dl, vp, (haul.TargetCargo.empty() ? "接管 " + haul.TargetName : fmt::format("{}在 {}", haul.TargetCargo, haul.TargetName)), "M", "定位车辆", true, "", aSite);
            }
            else if (extraLoad && !haul.Workshop)
            {
                DrawPrompt(dl, vp, fmt::format("下一站 · {}", haul.TargetName), "T", "可选 · " + haul.Prompt,
                           haul.PromptReady, needsStop ? "先停稳" : "", aSite);
            }
            else if (haul.PromptActionable && (haul.PromptAction == EHaulAction::Load || haul.PromptAction == EHaulAction::Unload))
            {
                DrawCargoPrompt(dl, vp, haul, aSite);
            }
            else if (leaving && !haul.PromptActionable)
            {
                DrawPrompt(dl, vp, haul.SiteName, "", fmt::format("下一站 · {}", haul.TargetName), false, "", aSite);
            }
            else
            {
                DrawPrompt(dl, vp, haul.SiteName, haul.PromptActionable ? "T" : "", haul.Prompt.empty() ? "站点作业圈" : haul.Prompt,
                           haul.PromptReady, needsStop ? "先停稳" : "", aSite);
            }
        }
        const float aBoard = anim.Fade("ground.boardPrompt", s.NearTransporter);
        if (aBoard > 0.0f && s.NearTransporter)
        {
            DrawPrompt(dl, vp, fmt::format("{} · {:.0f} M", s.TruckCode, s.NearTransporterDist), "E", "登车驾驶", true, "", aBoard);
        }
        const bool footPrompt = !driving && !s.FootAction.empty();
        const float aFoot = anim.Fade("ground.footPrompt", footPrompt);
        if (aFoot > 0.0f && footPrompt)
        {
            DrawPrompt(dl, vp, s.FootWhere, s.FootKey, s.FootAction, s.FootReady, s.FootNote, aFoot,
                       s.NearTransporter ? 0.60f : 0.70f);
        }
        const float aBrief = anim.Fade("ground.brief", s.BriefOpen, 0.22f, 0.15f);
        for (const FHaulHudContract& c : haul.Contracts)
        {
            if (aBrief > 0.0f && c.Tracked)
            {
                DrawBriefCard(dl, vp, c, trackerEnd.y + Px(14.0f), aBrief);
                break;
            }
        }
        if (s.ModeName == "foot")
        {
            DrawParkedTruck(dl, vp, s, cam, anim.Fade("ground.parked", !s.NearTransporter));
        }

        const float aEdge = anim.Fade("ground.boundary", s.NearBoundary);
        if (aEdge > 0.0f)
        {
            const char* warn = "警告 · 已接近安全作业边界";
            const ImVec2 ts = Measure(EFont::Bold, warn);
            const float w = ts.x + Px(80.0f);
            const float cx = vp->Pos.x + vp->Size.x * 0.5f;
            const float y = vp->Pos.y + Px(84.0f);
            HazardBanner(dl, ImVec2(cx - w * 0.5f, y), ImVec2(cx + w * 0.5f, y + ts.y + Px(26.0f)), warn, Col::Danger, aEdge);
        }

        // Controls reference hint, quiet.
        const char* helpKey = "Esc";
        const char* helpText = s.CanPause ? "暂停" : "操作说明";
        const bool cabHint = driving && !northSample;
        const float hw = KeyHintWidth(helpKey, helpText) + (cabHint ? Px(18.0f) + KeyHintWidth("E", "下车") : 0.0f);
        const ImVec2 h0(vp->Pos.x + (vp->Size.x - hw) * 0.5f, vp->Pos.y + vp->Size.y - Px(kMargin) - Px(24.0f));
        Plate(dl, ImVec2(h0.x - Px(6.0f), h0.y - Px(5.0f)), ImVec2(h0.x + hw + Px(10.0f), h0.y + Px(29.0f)), 1.0f,
              FPlateStyle{.Chamfer = 6.0f});
        KeyHint(dl, h0, helpKey, helpText, 0.9f, Col::TextDim);
        if (cabHint)
        {
            KeyHint(dl, ImVec2(h0.x + KeyHintWidth(helpKey, helpText) + Px(18.0f), h0.y),
                    "E", "下车", 0.9f, Col::TextDim);
        }
    }

    void DrawControlsOverlay(ImDrawList* dl, const ImGuiViewport* vp, const FHudSnapshot& s, float alpha)
    {
        if (alpha <= 0.0f)
        {
            return;
        }
        using FRow = std::pair<const char*, const char*>;
        std::vector<std::pair<const char*, std::vector<FRow>>> groups;
        if (s.ModeName == "drive")
        {
            groups = {
                {"驾驶", {{"W / S", "油门 / 刹车"}, {"A / D", "转向"}, {"Space", "手刹"}, {"C", "切换视角"}, {"右键拖动", "环视"}, {"滚轮", "相机距离"}, {"R", "原地扶正"}}},
                {"分动箱", {{"1 / 2 / 3", "低速 L / 自动 A / 高速 H"}, {"4 / 5", "倒挡 R / 空挡 N"}, {"Up / Down", "升挡 / 降挡"}, {"Q", "全轮驱动 AWD"}, {"X", "差速锁（L / R 挡）"}}},
                {"绞盘", {{"F", "挂钩，按住绞收"}, {"V", "换挂点"}, {"G", "脱钩"}, {"P", "车队救援"}, {"R", "轻度扶正"}, {"Z", "后视镜"}}},
                {"运输", {{"T", "装货 / 卸货 / 退回"}, {"J", "切换追踪的合同"}, {"M", "轨道全图"}, {"B", "呼叫救援回车库"}, {"E", "下车"}, {"F8", "返回长镜头"}}},
            };
        }
        else
        {
            groups = {
                {"步行", {{"W A S D", "移动（默认慢跑）"}, {"Ctrl", "慢走"}, {"Shift", "冲刺"}, {"Space", "跳跃"}, {"右键拖动", "环视"}, {"滚轮", "相机距离"}}},
                {"运输", {{"E", "登上附近的运载车"}, {"J", "切换追踪的合同"}, {"M", "轨道全图"}, {"F8", "返回长镜头"}}},
            };
        }
        dl->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), Alpha(IM_COL32(4, 6, 10, 150), alpha));
        const float colW = Px(360.0f);
        const float lineH = Px(32.0f);
        const int cols = static_cast<int>(std::min<size_t>(2, groups.size()));
        std::vector<float> colHeights(static_cast<size_t>(cols), 0.0f);
        std::vector<int> colOf(groups.size(), 0);
        for (size_t g = 0; g < groups.size(); ++g)
        {
            const int c = colHeights[0] <= colHeights[static_cast<size_t>(cols - 1)] ? 0 : cols - 1;
            colOf[g] = c;
            colHeights[static_cast<size_t>(c)] += Px(40.0f) + lineH * static_cast<float>(groups[g].second.size()) + Px(18.0f);
        }
        const float totalH = *std::max_element(colHeights.begin(), colHeights.end()) + Px(70.0f);
        const float totalW = colW * static_cast<float>(cols) + Px(40.0f) * static_cast<float>(cols - 1) + Px(64.0f);
        const ImVec2 min(vp->Pos.x + (vp->Size.x - totalW) * 0.5f, vp->Pos.y + (vp->Size.y - totalH) * 0.5f);
        const ImVec2 max(min.x + totalW, min.y + totalH);
        Plate(dl, min, max, alpha, FPlateStyle{.Fill = IM_COL32(13, 17, 22, 236), .Outline = Alpha(Col::Amber, 0.4f), .Chamfer = 16.0f});
        SectionTitle(dl, ImVec2(min.x + Px(32.0f), min.y + Px(22.0f)), "操作说明", "CONTROLS", alpha);
        std::vector<float> colY(static_cast<size_t>(cols), min.y + Px(70.0f));
        for (size_t g = 0; g < groups.size(); ++g)
        {
            const int c = colOf[g];
            const float x = min.x + Px(32.0f) + static_cast<float>(c) * (colW + Px(40.0f));
            float& y = colY[static_cast<size_t>(c)];
            Text(dl, EFont::Bold, ImVec2(x, y), Col::Amber, groups[g].first, alpha);
            y += Px(34.0f);
            for (const auto& [key, action] : groups[g].second)
            {
                Keycap(dl, ImVec2(x, y), key, alpha);
                Text(dl, EFont::Body, ImVec2(x + Px(118.0f), y + (Px(24.0f) - Measure(EFont::Body, "国").y) * 0.5f), Col::Text, action, alpha);
                y += lineH;
            }
            y += Px(18.0f);
        }
        const float hw = KeyHintWidth("Esc", "关闭");
        KeyHint(dl, ImVec2(max.x - Px(28.0f) - hw, min.y + Px(22.0f)), "Esc", "关闭", alpha, Col::TextDim);
    }
}
