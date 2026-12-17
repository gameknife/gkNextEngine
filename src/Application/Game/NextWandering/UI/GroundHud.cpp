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
        // The job and where it leads, and the steps still open. Distances live on the compass and the
        // marker; counters and codes stay in the map and the shift review.
        ImVec2 DrawTracker(ImDrawList* dl, const ImGuiViewport* vp, const FHaulHud& haul, float a)
        {
            const FHaulHudContract* c = Tracked(haul);
            const float x0 = vp->Pos.x + Px(kMargin);
            const float y0 = vp->Pos.y + Px(26.0f);
            const float lineBody = Measure(EFont::Body, "国").y;
            const float lineBold = Measure(EFont::Bold, "国", 1.08f).y;
            const float textX = x0 + Px(14.0f);
            const bool shift = haul.RequiredCount > 0;
            const bool complete = shift && haul.RequiredDone == haul.RequiredCount;

            std::string title;
            std::string nav;
            if (c)
            {
                title = c->Title;
                if (haul.HasTarget)
                {
                    nav = haul.TargetTruck >= 0 ? (haul.TargetCargo.empty() ? "接管 " + haul.TargetName : fmt::format("{}在 {}", haul.TargetCargo, haul.TargetName))
                                                : fmt::format("{} {}", haul.TargetInRange ? "已到达" : "前往", haul.TargetName);
                }
            }
            else
            {
                title = haul.ContractsDone >= haul.ContractsTotal && haul.ContractsTotal > 0 ? "保障区合同全部完成" : complete ? "自由驾驶" : "未追踪合同";
            }

            float y = y0;
            float right = textX + Measure(EFont::Bold, title, 1.08f).x;
            Text(dl, EFont::Bold, ImVec2(textX, y), Col::Text, title, a, true, 1.08f);
            y += lineBold + Px(4.0f);
            if (!nav.empty())
            {
                Text(dl, EFont::Body, ImVec2(textX, y), Col::Secondary, nav, a, true);
                right = std::max(right, textX + Measure(EFont::Body, nav).x);
                y += lineBody + Px(2.0f);
            }
            // The accent runs beside the job and its destination.
            dl->AddRectFilled(ImVec2(x0, y0 + Px(3.0f)), ImVec2(x0 + Px(3.0f), y - Px(2.0f)), Alpha(complete ? Col::Ok : Col::Brand, a));
            y += Px(8.0f);

            if (haul.GullyWarning && !haul.RouteHint.empty())
            {
                Icon(dl, ImVec2(textX + Px(7.0f), y + lineBody * 0.5f), ICON_FA_TRIANGLE_EXCLAMATION, Col::Danger, a, 0.62f);
                Text(dl, EFont::Body, ImVec2(textX + Px(22.0f), y), Col::Danger, haul.RouteHint, a, true);
                right = std::max(right, textX + Px(22.0f) + Measure(EFont::Body, haul.RouteHint).x);
                y += lineBody + Px(6.0f);
            }
            if (!c)
            {
                KeyHint(dl, ImVec2(textX, y), "J", "选择合同", a, Col::TextDim);
                return ImVec2(std::max(right, textX + KeyHintWidth("J", "选择合同")), y + Px(28.0f));
            }
            if (complete)
            {
                const std::string done = "交班完成";
                Text(dl, EFont::Body, ImVec2(textX, y), Col::Ok, done, a, true);
                const float kx = textX + Measure(EFont::Body, done).x + Px(14.0f);
                right = std::max(right, kx + KeyHintWidth("Enter@LB+R3", "交班记录"));
                KeyHint(dl, ImVec2(kx, y - Px(2.0f)), "Enter@LB+R3", "交班记录", a * 0.85f, Col::TextDim);
                y += Px(30.0f);
            }
            // Only the steps still open, a few at most.
            int shown = 0;
            for (const FHaulHudTask& t : c->Tasks)
            {
                if (t.Done || shown == 3) continue;
                ++shown;
                const float bs = Px(7.0f);
                const float by = y + (lineBody - bs) * 0.5f;
                dl->AddRect(ImVec2(textX + Px(1.0f), by), ImVec2(textX + Px(1.0f) + bs, by + bs), Alpha(Col::TextDim, a), 0.0f, 0, Px(1.2f));
                Text(dl, EFont::Body, ImVec2(textX + Px(18.0f), y), Col::Text, t.Text, a * 0.82f, true);
                right = std::max(right, textX + Px(18.0f) + Measure(EFont::Body, t.Text).x);
                y += lineBody + Px(4.0f);
            }
            return ImVec2(right, y);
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
                    Text(dl, EFont::Bold, ImVec2(left, top), colour, sign, a, true);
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
            Caption(dl, ImVec2(min.x + pad, y + Px(4.0f)), Col::Secondary, s.TruckCode, a);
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
            if (s.RefuelingNow) Caption(dl, ImVec2(meterX, y + lineBody + Px(1.0f)), Col::Ok, "REFUEL", a);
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
            // Surface under the wheels, once it is anything but the packed road.
            if (!s.SurfaceName.empty())
            {
                const float surfaceY = max.y - pad - Measure(EFont::Body, "国").y;
                Text(dl, EFont::Body, ImVec2(readoutX(surfaceY), surfaceY), Col::Amber, s.SurfaceName, a, true);
            }

            // Transfer case gate.
            static constexpr const char* kGears[6] = {"P", "R", "N", "L", "A", "H"};
            const float gx0 = min.x + Px(206.0f);
            const float gs = Px(22.5f);
            const float gy = min.y + pad;
            for (int i = 0; i < 6; ++i)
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
            const FLamp lamps[3] = {{"AWD", s.Awd, Col::Nav}, {"DIFF", s.DiffLock, Col::Amber}, {"HB", s.Handbrake, Col::Danger}};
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

        // Winch status above the cluster when it matters: hooked, or stopped with an anchor in reach.
        void DrawWinchPanel(ImDrawList* dl, const FHudSnapshot& s, ImVec2 clusterMin, float clusterRight, float a)
        {
            const bool attached = s.WinchAttached;
            const float pad = Px(14.0f);
            const float lineBold = Measure(EFont::Bold, "国").y;
            if (!attached)
            {
                const float w = KeyHintWidth("F", "挂绞盘") + (GamepadHints ? 0.f : Px(16.f) + KeyHintWidth("Tab", "选锚点"));
                float x = clusterRight - pad - w;
                const float y = clusterMin.y - Px(10.0f) - Px(28.0f);
                x += KeyHint(dl, ImVec2(x, y), "F", "挂绞盘", a) + Px(16.0f);
                KeyHint(dl, ImVec2(x, y), "Tab", "选锚点", a, Col::TextDim);
                return;
            }
            const std::string status = fmt::format("{}  缆长 {:.1f} m", s.WinchTargetLabel, s.WinchLength);
            const float lineBody = Measure(EFont::Body, "国").y;
            const float h = pad * 2.0f + lineBold + lineBody + Px(34.0f);
            const float w = Px(420.0f);
            const ImVec2 max(clusterRight, clusterMin.y - Px(10.0f));
            const ImVec2 min(max.x - w, max.y - h);
            float y = min.y + pad;
            Text(dl, EFont::Bold, ImVec2(min.x + pad, y), Col::Amber, "绞盘已挂", a, true);
            const char* state = s.WinchReeling ? "绞收中" : "绷紧";
            const float sw = Measure(EFont::Bold, state).x;
            Text(dl, EFont::Bold, ImVec2(max.x - pad - sw, y), s.WinchReeling ? Col::Amber : Col::Secondary, state, a, true);
            y += lineBold + Px(2.0f);
            Text(dl, EFont::Body, ImVec2(min.x + pad, y), Col::Secondary, status, a, true);
            y += lineBody + Px(8.0f);
            float x = min.x + pad;
            x += KeyHint(dl, ImVec2(x, y), "F", "按住绞收", a) + Px(16.0f);
            x += KeyHint(dl, ImVec2(x, y), "G", "脱钩", a) + Px(16.0f);
            KeyHint(dl, ImVec2(x, y), "Tab@LB+RB", GamepadHints ? "换挂点" : "换锚点", a, Col::TextDim);
        }

        // ---- Centre bottom: interaction prompt ---------------------------------------------
        void DrawCargoPrompt(ImDrawList* dl, const ImGuiViewport* vp, const FHaulHud& haul, float a)
        {
            const float cx = vp->Pos.x + vp->Size.x * 0.5f;
            const float cy = vp->Pos.y + vp->Size.y * 0.55f;
            const bool ready = haul.PromptReady;
            const ImU32 accent = ready ? Col::Nav : Col::Amber;
            const std::string header = fmt::format("{}  /  {} {}/{}{}", haul.SiteName, haul.BedName, haul.BayUsed,
                                                  haul.BayCapacity, haul.Workshop ? fmt::format("    {:02} 号车位{}", haul.GarageLane, haul.ParkedInBay && !haul.BayUsed ? (GamepadHints ? " · LB+右 改装" : " · K 改装") : "") : "");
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
        // A soft shade behind the tracker keeps it legible over bright snow; drawn underneath once
        // the text has said how far it reaches.
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);
        const ImVec2 trackerEnd = DrawTracker(dl, vp, haul, aTracker);
        dl->ChannelsSetCurrent(0);
        Scrim(dl, ImVec2(vp->Pos.x + Px(kMargin), vp->Pos.y + Px(26.0f)), trackerEnd, Px(70.0f), 0.42f * aTracker);
        dl->ChannelsMerge();
        DrawCompass(dl, vp, haul, cam, anim.Fade("ground.compass", s.HasCamera, 0.25f));

        if (haul.HasTarget && !haul.TargetInRange && s.HasCamera)
        {
            DrawObjectiveMarker(dl, vp, viewProj, s.CameraView, haul, trackerEnd, anim.Fade("ground.marker", true));
        }
        // Anchors and the winch keys show up once the truck is hooked, or stopped with an anchor in reach.
        const bool winchMatters = driving && (s.WinchAttached || (!s.WinchCandidates.empty() && std::abs(s.SpeedKmh) < 4.0f));
        const float aAnchors = anim.Fade("ground.anchors", winchMatters, 0.3f, 0.3f);
        if (driving && s.HasCamera && aAnchors > 0.0f)
        {
            DrawWinchAnchors(dl, vp, viewProj, s, aAnchors);
        }

        const float aDrive = anim.Fade("ground.drive", driving, 0.22f);
        if (aDrive > 0.0f)
        {
            const float slide = (1.0f - FUiAnim::EaseOut(aDrive)) * Px(16.0f);
            ImGuiViewport shifted = *vp;
            shifted.Pos.y += slide;
            DrawVehiclePanel(dl, &shifted, s, anim, aDrive);
            const ImVec2 clusterMin = DrawCluster(dl, &shifted, s, anim, aDrive);
            const float aWinch = anim.Fade("ground.winch", winchMatters, 0.3f, 0.3f);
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

        // Controls reference hint: up while the truck stands still, gone once it is under way.
        const float aHelp = anim.Fade("ground.help", !driving || std::abs(s.SpeedKmh) < 2.0f, 0.6f, 0.35f);
        if (aHelp > 0.0f)
        {
            const char* helpKey = "Esc@START";
            const char* helpText = s.CanPause ? "暂停" : "操作说明";
            const bool cabHint = driving && !northSample;
            const float hw = KeyHintWidth(helpKey, helpText) + (cabHint ? Px(18.0f) + KeyHintWidth("E", "下车") : 0.0f);
            const ImVec2 h0(vp->Pos.x + (vp->Size.x - hw) * 0.5f, vp->Pos.y + vp->Size.y - Px(kMargin) - Px(24.0f));
            KeyHint(dl, {h0.x, h0.y - Px(36)}, "M", "全图", aHelp, Col::TextDim);
            if (driving) KeyHint(dl, {h0.x + KeyHintWidth("M", "全图") + Px(16), h0.y - Px(36)}, "P", s.GearCode == "P" ? "解除驻车" : "驻车", aHelp);
            KeyHint(dl, h0, helpKey, helpText, 0.8f * aHelp, Col::TextDim);
            if (cabHint)
            {
                KeyHint(dl, ImVec2(h0.x + KeyHintWidth(helpKey, helpText) + Px(18.0f), h0.y),
                        "E", "下车", 0.8f * aHelp, Col::TextDim);
            }
        }
    }

    void DrawControlsOverlay(ImDrawList* dl, const ImGuiViewport* vp, float alpha)
    {
        if (alpha <= 0.f) return;
        const float u = std::min(vp->Size.x / 1920.f, vp->Size.y / 1080.f);
        float offsetX = 0.f;
        auto p = [&](float x, float y)
        {
            return ImVec2(vp->Pos.x + vp->Size.x * .5f + (x + offsetX - 960) * u, vp->Pos.y + vp->Size.y * .5f + (y - 540) * u);
        };
        auto label = [&](float x, float y, std::string_view str, ImU32 col, float size = 23.f, bool center = false)
        {
            const float scale = size * u / Size(EFont::Bold);
            auto pos = p(x, y);
            if (center) pos.x -= Measure(EFont::Bold, str, scale).x * .5f;
            Text(dl, EFont::Bold, pos, col, str, alpha, false, scale);
        };
        auto rect = [&](float x, float y, float w, float h, ImU32 col, float r = 6.f)
        {
            dl->AddRectFilled(p(x, y), p(x + w, y + h), Alpha(col, alpha), r * u);
        };
        dl->AddRectFilled(vp->Pos, {vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y}, Alpha(Col::Ink, alpha * .97f));
        label(84, 48, "操作说明", Col::Snow, 43);
        label(320, 63, GamepadHints ? "手柄" : "键盘与鼠标", Col::Secondary);
        KeyHint(dl, p(1660, 64), "Esc", "返回", alpha);
        rect(84, 119, 1752, 2, Col::Hairline);
        if (!GamepadHints)
        {
            // Staggered keyboard. Each highlighted key carries its action directly below the legend.
            rect(84, 157, 953, 362, Col::PlateRaised, 18);
            auto key = [&](int row, int col, std::string_view name, std::string_view action, int width = 60)
            {
                const float x = 101.f + col, y = 173.f + row * 67;
                const auto tint = name == "P" ? Col::Amber : Col::Nav;
                rect(x, y, width, 60, action.empty() ? Col::Plate : Alpha(tint, .17f));
                label(x + width * .5f, y + 5, name, action.empty() ? Col::TextDim : Col::Snow, 21, true);
                label(x + width * .5f, y + 31, action, tint, 18, true);
            };
            key(0, 0, "Esc", "暂停", 84);
            key(0, 90, "1", "低速"); key(0, 156, "2", "自动"); key(0, 222, "3", "高速");
            key(0, 288, "4", "倒挡"); key(0, 354, "5", "空挡"); key(0, 750, "F6", "保存", 100);
            key(1, 0, "Tab", "选锚点", 94);
            key(1, 100, "Q", "全驱"); key(1, 166, "W", "油门"); key(1, 232, "E", "乘降");
            key(1, 298, "R", "扶正"); key(1, 364, "T", "装卸"); key(1, 430, "Y", "挂接");
            key(1, 496, "U", "退货"); key(1, 562, "I", "对位"); key(1, 628, "O", "支援");
            key(1, 694, "P", "驻车");
            key(2, 0, "Caps", "", 114); key(2, 120, "A", "左转"); key(2, 186, "S", "制动");
            key(2, 252, "D", "右转"); key(2, 318, "F", "绞收"); key(2, 384, "G", "脱钩");
            key(2, 450, "H", "界面"); key(2, 516, "J", "合同"); key(2, 582, "K", "车库");
            key(2, 648, "L", "详情"); key(2, 714, "Enter", "确认", 136);
            key(3, 0, "Shift", "冲刺", 144); key(3, 150, "Z", "救援"); key(3, 216, "X", "差速");
            key(3, 282, "C", "视角"); key(3, 348, "V", "挂点"); key(3, 414, "B", "回库");
            key(3, 480, "N", "进度"); key(3, 546, "M", "全图"); key(3, 784, "Up", "升挡");
            key(4, 0, "Ctrl", "慢走", 100); key(4, 106, "Alt", "", 78);
            key(4, 190, "Space", "按住手刹  /  步行跳跃", 416);
            key(4, 718, "<", "上页"); key(4, 784, "Dn", "降挡"); key(4, 850, ">", "下页");
        }
        else
        {
            offsetX = -900.f;
            // Controller shell, grips, shoulder keys, sticks and face cluster.
            const auto shell = IM_COL32(47, 61, 75, 255);
            rect(1225, 219, 482, 210, shell, 98);
            for (int side : {-1, 1})
            {
                const float x = 1466.f + side * 159;
                dl->AddLine(p(x, 309), p(x + side * 55, 460), Alpha(shell, alpha), 110 * u);
                dl->AddCircleFilled(p(x + side * 55, 460), 55 * u, Alpha(shell, alpha));
                rect(x - 51, 196, 102, 38, Col::Secondary, 17);
                label(x, 202, side < 0 ? "LB" : "RB", Col::Ink, 21, true);
                label(x, 154, side < 0 ? "LT   制动" : "RT   油门", Col::Nav, 23, true);
                label(x + side * 132, 204, side < 0 ? "组合键" : "绞盘", Col::Secondary, 21, true);
            }
            auto button = [&](float x, float y, float radius, std::string_view name, ImU32 tint)
            {
                dl->AddCircleFilled(p(x, y), radius * u, Alpha(Col::Ink, alpha));
                dl->AddCircle(p(x, y), radius * u, Alpha(tint, alpha), 32, 2 * u);
                label(x, y - 12, name, tint, 21, true);
            };
            button(1305, 300, 36, "LS", Col::Nav);
            button(1532, 385, 36, "RS", Col::Nav);
            rect(1377, 341, 28, 86, Col::Ink);
            rect(1348, 370, 86, 28, Col::Ink);
            label(1391, 350, "+", Col::Nav, 18, true);
            label(1391, 397, "-", Col::Nav, 18, true);
            label(1419, 272, "VIEW", Col::Snow, 17, true);
            label(1513, 272, "START", Col::Snow, 17, true);
            label(1419, 297, "全图", Col::Nav, 18, true);
            label(1513, 297, "暂停", Col::Nav, 18, true);
            button(1627, 263, 19, "Y", Col::Amber);
            button(1669, 305, 19, "B", IM_COL32(255,132,113,255));
            button(1585, 305, 19, "X", Col::Nav);
            button(1627, 347, 19, "A", Col::Ok);
            label(1100, 287, "转向 / 移动", Col::Nav);
            label(1724, 245, "Y  乘降", Col::Amber);
            label(1724, 282, "B  驻车", IM_COL32(255,132,113,255));
            label(1724, 319, "X  视角", Col::Nav);
            label(1724, 356, "A  装卸", Col::Ok);
            label(1382, 454, "换挡", Col::Secondary, 22, true);
            label(1532, 454, "环视", Col::Secondary, 22, true);
            offsetX = 0.f;
        }

        label(1120, 169, "常用操作", Col::Amber, 28);
        float top = 228;
        auto shortcut = [&](const char* keyboard, const char* pad, const char* action)
        {
            label(1120, top, GamepadHints ? pad : keyboard, Col::Nav, 24);
            label(1360, top, action, Col::Text, 24);
            top += 53;
        };
        shortcut("W / S", "RT / LT", "油门 / 制动");
        shortcut("A / D", "左摇杆", "转向");
        shortcut("E", "Y", "上下车");
        shortcut("C", "X", "切换驾驶视角");
        shortcut("Esc", "START", "暂停与设置");
        shortcut("M", "VIEW", "打开全图");

        struct FShortcut
        {
            const char* Keyboard;
            const char* Pad;
            const char* Action;
        };
        auto group = [&](float x, const char* title, std::initializer_list<FShortcut> rows)
        {
            rect(x, 563, 550, 2, Col::Hairline);
            label(x, 584, title, Col::Amber, 27);
            float y = 646;
            for (const auto& [keyboard, pad, action] : rows)
            {
                label(x, y, GamepadHints ? pad : keyboard, Col::Nav, 22);
                label(x + 190, y, action, Col::Text, 22);
                y += 44;
            }
        };
        group(84, "01   驾驶与步行", {
            {"P", "B", "按一次驻车，再按恢复原挡"},
            {"方向键上下", "十字键上下", "升降挡   R · N · L · A · H"},
            {"Q / X", "十字键左 / 右", "全驱 / 差速锁（低速或倒挡）"},
            {"鼠标", "右摇杆", GamepadHints ? "环视" : "环视，步行时按住鼠标右键"},
            {"滚轮", "LB + 右摇杆", "拉近或拉远镜头"},
            {"WASD / 空格", "左摇杆 / X", "步行移动 / 跳跃"},
            {"Shift / Ctrl", "RT / LT", "步行冲刺 / 慢走"},
            {"J / L", "L3 / R3", "切换合同 / 展开或收起详情"}});
        group(686, "02   运输与救援", {
            {"T", "A", "在站点停稳装卸，步行取送"},
            {"F", "RB", "快挂绞盘，按住持续收缆"},
            {"G / V", "LB + B / RB", "脱钩 / 切换挂点"},
            {"I / Y", "LB + X / Y", "挂车对位 / 挂接或摘挂"},
            {"U", "LB + A", "在原站退货"},
            {"R / Z", "LB + 上 / 下", "原地扶正 / 车队救援"},
            {"O / K", "LB + 左 / 右", "车队补给 / 车库改装"},
            {"H / Enter", "LB + L3 / R3", "显示界面 / 查看交班记录"}});
        group(1288, "03   全图与菜单", {
            {"M", "VIEW", "打开全图，再按返回"},
            {"方向键左右", "LB / RB", "切换合同、车队、设施"},
            {"方向键上下", "十字键上下", "选择条目，自动定位车辆与设施"},
            {"Enter", "A", "确认追踪、设为目标或换车"},
            {"N", "Y", "查看工区进度，再确认交班"},
            {"WASD / 右键", "LS / RS", "平移 / 旋转地图"},
            {"滚轮", "LT / RT", "缩小 / 放大地图"},
            {"F / Backspace", "L3 / R3", "重新定位 / 关闭详情卡"},
            {"Esc", "B", "返回或取消"}});
    }
}
