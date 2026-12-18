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
            constexpr float kScale = 1.25f;
            constexpr float kTitleScale = 1.08f * kScale;
            const FHaulHudContract* c = Tracked(haul);
            const float x0 = vp->Pos.x + Px(kMargin);
            const float y0 = vp->Pos.y + Px(26.0f);
            const float lineBody = Measure(EFont::Body, "国", kScale).y;
            const float lineBold = Measure(EFont::Bold, "国", kTitleScale).y;
            const float textX = x0 + Px(16.0f);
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
            float right = textX + Measure(EFont::Bold, title, kTitleScale).x;
            Text(dl, EFont::Bold, ImVec2(textX, y), Col::Text, title, a, true, kTitleScale);
            y += lineBold + Px(5.0f);
            if (!nav.empty())
            {
                Text(dl, EFont::Body, ImVec2(textX, y), Col::Secondary, nav, a, true, kScale);
                right = std::max(right, textX + Measure(EFont::Body, nav, kScale).x);
                y += lineBody + Px(3.0f);
            }
            // The accent runs beside the job and its destination.
            dl->AddRectFilled(ImVec2(x0, y0 + Px(3.5f)), ImVec2(x0 + Px(3.5f), y - Px(2.0f)), Alpha(complete ? Col::Ok : Col::Brand, a));
            y += Px(10.0f);

            if (haul.GullyWarning && !haul.RouteHint.empty())
            {
                Icon(dl, ImVec2(textX + Px(8.5f), y + lineBody * 0.5f), ICON_FA_TRIANGLE_EXCLAMATION, Col::Danger, a, 0.62f * kScale);
                Text(dl, EFont::Body, ImVec2(textX + Px(26.0f), y), Col::Danger, haul.RouteHint, a, true, kScale);
                right = std::max(right, textX + Px(26.0f) + Measure(EFont::Body, haul.RouteHint, kScale).x);
                y += lineBody + Px(7.0f);
            }
            if (!c)
            {
                KeyHint(dl, ImVec2(textX, y), "M", "选择合同", a, Col::TextDim);
                return ImVec2(std::max(right, textX + KeyHintWidth("M", "选择合同")), y + Px(28.0f));
            }
            if (complete)
            {
                const std::string done = "交班完成";
                Text(dl, EFont::Body, ImVec2(textX, y), Col::Ok, done, a, true, kScale);
                const float kx = textX + Measure(EFont::Body, done, kScale).x + Px(16.0f);
                right = std::max(right, kx + KeyHintWidth("Enter@START", "交班记录"));
                KeyHint(dl, ImVec2(kx, y + (lineBody - Px(24.0f)) * 0.5f), "Enter@START", "交班记录", a * 0.9f, Col::TextDim);
                y += std::max(lineBody, Px(26.0f)) + Px(6.0f);
            }
            // Only the steps still open, a few at most.
            int shown = 0;
            for (const FHaulHudTask& t : c->Tasks)
            {
                if (t.Done || shown == 3) continue;
                ++shown;
                const float bs = Px(8.5f);
                const float by = y + (lineBody - bs) * 0.5f;
                dl->AddRect(ImVec2(textX + Px(1.0f), by), ImVec2(textX + Px(1.0f) + bs, by + bs), Alpha(Col::Secondary, a), 0.0f, 0, Px(1.4f));
                Text(dl, EFont::Body, ImVec2(textX + Px(21.0f), y), Col::Text, t.Text, a * 0.92f, true, kScale);
                right = std::max(right, textX + Px(21.0f) + Measure(EFont::Body, t.Text, kScale).x);
                y += lineBody + Px(5.0f);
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
            const float w = Px(468.0f);
            const float h = Px(156.0f);
            const ImVec2 max(vp->Pos.x + vp->Size.x - Px(kMargin), vp->Pos.y + vp->Size.y - Px(kMargin));
            const ImVec2 min(max.x - w, max.y - h);
            const ImVec2 inner(min.x + Px(20.0f), min.y);
            DrawDashWing(dl, max.x + Px(kMargin), inner, max.y + Px(kMargin), a);
            auto readoutX = [&](float top) { return inner.x - kDashSlope * (top - min.y) + Px(24.0f); };

            // Speed, RPM & surface.
            const std::string speed = fmt::format("{:.0f}", std::abs(s.SpeedKmh));
            const ImVec2 ss = Measure(EFont::Numeral, speed);
            const float sy = min.y + pad - Px(8.0f);
            const float sx = readoutX(sy);
            Text(dl, EFont::Numeral, ImVec2(sx, sy), Col::Text, speed, a, true);
            Caption(dl, ImVec2(sx + ss.x + Px(8.0f), sy + ss.y - Measure(EFont::Caption, "A").y - Px(12.0f)), Col::Secondary, "KM/H", a);
            const float rpmFrac = std::clamp(anim.Follow("rpm", s.Rpm, 0.12f) / 2400.0f, 0.0f, 1.0f);
            const float ry = sy + ss.y - Px(4.0f);
            SegmentMeter(dl, ImVec2(readoutX(ry), ry), ImVec2(min.x + Px(176.0f), ry + Px(6.0f)), rpmFrac, 16, rpmFrac > 0.85f ? Col::Danger : Col::Text, a * 0.8f);
            // Surface under the wheels, once it is anything but the packed road.
            if (!s.SurfaceName.empty())
            {
                const float surfaceY = max.y - pad - Measure(EFont::Body, "国").y;
                Text(dl, EFont::Body, ImVec2(readoutX(surfaceY), surfaceY), Col::Amber, s.SurfaceName, a, true);
            }

            // Compact inline keycap/pad-icon helper for cluster control hints.
            auto miniKey = [&](ImVec2 pos, std::string_view kbLabel, std::string_view padSpec, float boxH = 18.0f)
            {
                if (GamepadHints)
                {
                    if (padSpec.empty()) return 0.0f;
                    return PadPrompt(dl, pos, padSpec, a * 0.92f, boxH);
                }
                if (kbLabel.empty()) return 0.0f;
                const float kh = Px(boxH);
                const float scale = 0.66f;
                const ImVec2 ts = Measure(EFont::Bold, kbLabel, scale);
                const float kw = std::max(kh, ts.x + Px(8.0f));
                const float r = Px(2.5f);
                dl->AddRectFilled(pos, ImVec2(pos.x + kw, pos.y + kh), Alpha(IM_COL32(28, 34, 42, 220), a), r);
                dl->AddRect(pos, ImVec2(pos.x + kw, pos.y + kh), Alpha(IM_COL32(146, 158, 174, 170), a), r, 0, std::max(1.0f, Px(1.0f)));
                Text(dl, EFont::Bold, ImVec2(pos.x + (kw - ts.x) * 0.5f, pos.y + (kh - ts.y) * 0.5f), Col::Text, kbLabel, a * 0.92f, false, scale);
                return kw;
            };

            // Vertical straight-line shifter gate: H (top) -> A -> L -> N -> R (bottom) matching Up / Down shift direction.
            static constexpr const char* kDriveGears[5] = {"H", "A", "L", "N", "R"};
            const bool parked = (s.GearCode == "P");
            const float gateX = min.x + Px(218.0f);
            const float gw = Px(25.0f);
            const float gh = Px(21.0f);
            const float ggap = Px(4.5f);
            const float gateTop = min.y + pad + Px(1.0f);
            const float gateBottom = gateTop + 5.0f * gh + 4.0f * ggap;
            const float railMidX = gateX + gw * 0.5f;

            // Mechanical straight track connecting the 5 gates.
            dl->AddRectFilled(ImVec2(railMidX - Px(1.5f), gateTop + gh * 0.5f),
                              ImVec2(railMidX + Px(1.5f), gateBottom - gh * 0.5f),
                              Alpha(IM_COL32(190, 205, 220, 120), a));
            for (int i = 0; i < 5; ++i)
            {
                const bool on = !parked && (s.GearCode == kDriveGears[i]);
                const ImVec2 g0(gateX, gateTop + static_cast<float>(i) * (gh + ggap));
                const ImVec2 g1(g0.x + gw, g0.y + gh);
                Plate(dl, g0, g1, a,
                      FPlateStyle{.Fill = on ? Col::Amber : IM_COL32(16, 20, 26, parked ? 185 : 215),
                                  .Outline = on ? 0u : Alpha(Col::Hairline, 2.0f),
                                  .Chamfer = 5.0f});
                const ImVec2 ts = Measure(EFont::Bold, kDriveGears[i], 0.90f);
                Text(dl, EFont::Bold, ImVec2(g0.x + (gw - ts.x) * 0.5f, g0.y + (gh - ts.y) * 0.5f),
                     on ? Col::Ink : (parked ? Col::TextDim : Col::Secondary), kDriveGears[i], a, !on, 0.90f);
            }

            // Shift shortcut hint right beside the vertical gate (Up / Down arrows or D-Pad Up/Down).
            const float hintX = gateX - Px(28.0f);
            const float gateMidY = (gateTop + gateBottom) * 0.5f;
            const float brkX = gateX - Px(5.0f);
            const ImU32 brkCol = Alpha(IM_COL32(190, 205, 220, 140), a);
            dl->AddLine(ImVec2(brkX, gateTop + Px(5.0f)), ImVec2(brkX, gateBottom - Px(5.0f)), brkCol, std::max(1.0f, Px(1.1f)));
            dl->AddLine(ImVec2(brkX - Px(3.0f), gateTop + Px(5.0f)), ImVec2(brkX, gateTop + Px(5.0f)), brkCol, std::max(1.0f, Px(1.1f)));
            dl->AddLine(ImVec2(brkX - Px(3.0f), gateBottom - Px(5.0f)), ImVec2(brkX, gateBottom - Px(5.0f)), brkCol, std::max(1.0f, Px(1.1f)));
            if (GamepadHints)
            {
                const float iconW = PadPromptWidth("DPAD_UD", 21.0f);
                PadPrompt(dl, ImVec2(brkX - Px(4.0f) - iconW, gateMidY - Px(10.5f)), "DPAD_UD", a * 0.92f, 21.0f);
            }
            else
            {
                miniKey(ImVec2(hintX, gateTop + Px(2.0f)), ICON_FA_ARROW_UP, "", 18.0f);
                miniKey(ImVec2(hintX, gateBottom - Px(20.0f)), ICON_FA_ARROW_DOWN, "", 18.0f);
            }

            // Park + drivetrain lamps stacked beside the shifter, each paired with its compact key hint.
            struct FLamp
            {
                const char* Label;
                bool On;
                ImU32 Colour;
                const char* KbKey;
                const char* PadKey;
            };
            const FLamp lamps[4] = {
                {"P", parked, Col::Amber, "P", "B"},
                {"AWD", s.Awd, Col::Nav, "Q", "DPAD_LEFT"},
                {"DIFF", s.DiffLock, Col::Amber, "X", "DPAD_RIGHT"},
                {"HB", s.Handbrake, Col::Danger, "Space", ""},
            };
            const float lampX = gateX + gw + Px(16.0f);
            const float lampW = Px(48.0f);
            const float lampH = Px(22.0f);
            const float lampGap = Px(10.5f);
            const float lampTop = gateTop + Px(1.5f);
            const float capH = Measure(EFont::Caption, "A").y;
            for (int i = 0; i < 4; ++i)
            {
                const FLamp& l = lamps[i];
                const float ly = lampTop + static_cast<float>(i) * (lampH + lampGap);
                const ImVec2 l0(lampX, ly);
                const ImVec2 l1(lampX + lampW, ly + lampH);
                if (l.On)
                {
                    dl->AddRectFilled(l0, l1, Alpha(l.Colour, a), Px(2.5f));
                }
                else
                {
                    dl->AddRectFilled(l0, l1, Alpha(Col::Ink, a * 0.42f), Px(2.5f));
                    dl->AddRect(l0, l1, Alpha(Col::Hairline, a * 2.0f), Px(2.5f), 0, Px(1.2f));
                }
                const float cw = CaptionWidth(l.Label);
                Caption(dl, ImVec2(l0.x + (lampW - cw) * 0.5f, l0.y + (lampH - capH) * 0.5f),
                        l.On ? Col::Ink : Col::Secondary, l.Label, a);
                miniKey(ImVec2(l1.x + Px(8.0f), ly + (lampH - Px(18.0f)) * 0.5f), l.KbKey, l.PadKey, 18.0f);
            }

            // Balanced top-down chassis & wheel schematic, proportioned to axle count and cluster weight.
            const int axles = std::max(2, s.Axles);
            const float bodyW = Px(34.0f);
            const float axlePitch = Px(23.5f);
            const float tireW = Px(9.5f);
            const float tireH = Px(16.0f);
            const float tireGap = Px(3.0f);
            const float bodyH = Px(12.0f) + static_cast<float>(axles) * axlePitch;
            const float wx = max.x - pad - bodyW - tireW - tireGap;
            const float wy = (gateTop + gateBottom - bodyH) * 0.5f + Px(2.0f);
            // Axle bars behind the chassis connecting left/right tires.
            for (int axle = 0; axle < axles; ++axle)
            {
                const float cy = wy + Px(6.0f) + (static_cast<float>(axle) + 0.5f) * axlePitch;
                dl->AddLine(ImVec2(wx - tireGap - Px(1.0f), cy), ImVec2(wx + bodyW + tireGap + Px(1.0f), cy),
                            Alpha(Col::Secondary, a * 0.65f), Px(2.0f));
            }
            dl->AddRectFilled(ImVec2(wx, wy), ImVec2(wx + bodyW, wy + bodyH), Alpha(IM_COL32(16, 20, 26, 185), a), Px(5.0f));
            dl->AddRect(ImVec2(wx, wy), ImVec2(wx + bodyW, wy + bodyH), Alpha(Col::Secondary, a * 0.92f), Px(5.0f), 0, Px(1.4f));
            // Cab windshield notch & forward heading chevron.
            dl->AddRectFilled(ImVec2(wx + Px(5.0f), wy + Px(7.0f)), ImVec2(wx + bodyW - Px(5.0f), wy + Px(13.0f)),
                              Alpha(Col::Hairline, a * 2.0f), Px(2.0f));
            dl->AddTriangleFilled(ImVec2(wx + bodyW * 0.5f, wy - Px(7.5f)), ImVec2(wx + Px(9.0f), wy - Px(2.0f)),
                                  ImVec2(wx + bodyW - Px(9.0f), wy - Px(2.0f)), Alpha(Col::Secondary, a));
            for (int axle = 0; axle < axles; ++axle)
            {
                const float cy = wy + Px(6.0f) + (static_cast<float>(axle) + 0.5f) * axlePitch;
                for (int side = 0; side < 2; ++side)
                {
                    const int idx = axle * 2 + side;
                    const float x = side == 0 ? wx - tireW - tireGap : wx + bodyW + tireGap;
                    const float y = cy - tireH * 0.5f;
                    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + tireW, y + tireH),
                                      Alpha(SurfaceColour(s.WheelSurfaces[idx], s.WheelSlips[idx]), a), Px(2.5f));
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
            if (!GamepadHints)
            {
                KeyHint(dl, ImVec2(x, y), "Tab", "换锚点", a, Col::TextDim);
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
                                                  haul.BayCapacity, haul.Workshop ? fmt::format("    {:02} 号车位", haul.GarageLane) : "");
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
                DrawPrompt(dl, vp, haul.SiteName, "T", "车辆改装", haul.ParkedInBay && !haul.BayUsed,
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
        const bool driveCtxPrompt = driving && !s.DriveContextAction.empty();
        const float aDriveCtx = anim.Fade("ground.driveCtxPrompt", driveCtxPrompt);
        if (aDriveCtx > 0.0f && driveCtxPrompt)
        {
            DrawPrompt(dl, vp, s.DriveContextWhere, "T", s.DriveContextAction, s.DriveContextReady, s.DriveContextNote,
                       aDriveCtx, sitePrompt ? 0.60f : 0.70f);
        }
        const float aBoard = anim.Fade("ground.boardPrompt", s.NearTransporter);
        if (aBoard > 0.0f && s.NearTransporter)
        {
            DrawPrompt(dl, vp, fmt::format("{} · 车门 {:.1f} m", s.TruckCode, s.NearTransporterDist), "E", "登车驾驶", true, "", aBoard);
        }
        if (s.FootTarget)
        {
            ImVec2 center;
            if (Project(*s.FootTarget + glm::vec3(0, 0.08f, 0), viewProj, vp, center))
            {
                dl->AddCircle(center, Px(9.f), Col::Plate, 24, Px(4.f));
                dl->AddCircle(center, Px(9.f), Col::Amber, 24, Px(2.f));
                dl->AddCircleFilled(center, Px(2.5f), Col::Amber);
            }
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

    void DrawControlsOverlay(ImDrawList* dl, const ImGuiViewport* vp, float alpha, bool& gamepadTab, bool* closeRequested)
    {
        if (alpha <= 0.f) return;
        const float u = std::min(vp->Size.x / 1920.f, vp->Size.y / 1080.f);
        const float padUnit = u / std::max(0.01f, Scale());
        auto p = [&](float x, float y)
        {
            return ImVec2(vp->Pos.x + vp->Size.x * .5f + (x - 960.f) * u, vp->Pos.y + vp->Size.y * .5f + (y - 540.f) * u);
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

        // Manual device tabs: switching is explicit (click, Left/Right, 1/2, Tab, or LB/RB), never auto-flipped.
        const bool clickable = alpha > 0.5f;
        const bool mouseClick = clickable && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        auto drawTab = [&](float x, float w, std::string_view title, bool isGamepadTab)
        {
            const ImVec2 t0 = p(x, 48.f);
            const ImVec2 t1 = p(x + w, 102.f);
            const bool active = (gamepadTab == isGamepadTab);
            const bool hover = clickable && ImGui::IsMouseHoveringRect(t0, t1, false);
            if (hover)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (mouseClick) gamepadTab = isGamepadTab;
            }
            if (active || hover)
            {
                dl->AddRectFilled(t0, t1, Alpha(active ? Col::Amber : Col::Text, alpha * (active ? 0.14f : 0.08f)), 6.f * u);
            }
            if (active)
            {
                dl->AddRectFilled(ImVec2(t0.x + 18.f * u, t1.y - 3.f * u), ImVec2(t1.x - 18.f * u, t1.y), Alpha(Col::Amber, alpha));
            }
            const float scale = 22.f * u / Size(EFont::Bold);
            const ImVec2 ts = Measure(EFont::Bold, title, scale);
            Text(dl, EFont::Bold, ImVec2((t0.x + t1.x - ts.x) * 0.5f, (t0.y + t1.y - ts.y) * 0.5f),
                 active ? Col::Snow : (hover ? Col::Text : Col::Secondary), title, alpha, false, scale);
        };
        drawTab(304.f, 188.f, "键盘与鼠标", false);
        drawTab(504.f, 136.f, "手柄", true);
        if (GamepadHints)
        {
            const float sw = PadPrompt(dl, p(664.f, 64.f), "LB/RB", alpha * 0.85f, 22.f * padUnit);
            Text(dl, EFont::Body, ImVec2(p(664.f, 64.f).x + sw + 8.f * u, p(664.f, 65.f).y), Col::TextDim, "切换", alpha * 0.85f);
        }
        else
        {
            label(664.f, 65.f, ICON_FA_ARROW_LEFT " / " ICON_FA_ARROW_RIGHT "  切换", Col::TextDim, 19.f);
        }

        // Top-right close button (clickable in addition to Esc / B).
        {
            const ImVec2 b0 = p(1652.f, 52.f);
            const ImVec2 b1 = p(1836.f, 100.f);
            const bool hover = clickable && ImGui::IsMouseHoveringRect(b0, b1, false);
            if (hover)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                dl->AddRectFilled(b0, b1, Alpha(Col::Text, alpha * 0.08f), 6.f * u);
                if (mouseClick && closeRequested) *closeRequested = true;
            }
            const float hw = KeyHintWidth("Esc", "返回");
            KeyHint(dl, ImVec2(b1.x - 14.f * u - hw, (b0.y + b1.y) * 0.5f - Px(12.f)), "Esc", "返回", alpha);
        }
        rect(84, 119, 1752, 2, Col::Hairline);

        const bool showGamepad = gamepadTab;
        if (!showGamepad)
        {
            // Clean keyboard diagram: highlight ONLY everyday core keys so new players are never overwhelmed.
            rect(84, 157, 953, 362, Col::PlateRaised, 18);
            auto key = [&](int row, int col, std::string_view name, std::string_view action, int width = 60)
            {
                const float x = 101.f + col, y = 173.f + row * 67;
                const bool primary = name == "W" || name == "A" || name == "S" || name == "D" || name == "T" || name == "P";
                const auto tint = primary ? Col::Amber : Col::Nav;
                rect(x, y, width, 60, action.empty() ? Col::Plate : Alpha(tint, primary ? .22f : .15f));
                label(x + width * .5f, y + (action.empty() ? 18 : 5), name, action.empty() ? Col::TextDim : Col::Snow, 21, true);
                if (!action.empty()) label(x + width * .5f, y + 31, action, tint, 18, true);
            };
            key(0, 0, "Esc", "暂停", 84);
            key(0, 90, "1", ""); key(0, 156, "2", ""); key(0, 222, "3", "");
            key(0, 288, "4", ""); key(0, 354, "5", "");
            key(1, 0, "Tab", "", 94);
            key(1, 100, "Q", "全驱"); key(1, 166, "W", "油门"); key(1, 232, "E", "上下车");
            key(1, 298, "R", ""); key(1, 364, "T", "互动"); key(1, 430, "Y", "");
            key(1, 496, "U", ""); key(1, 562, "I", ""); key(1, 628, "O", "");
            key(1, 694, "P", "驻车");
            key(2, 0, "Caps", "", 114); key(2, 120, "A", "左转"); key(2, 186, "S", "制动");
            key(2, 252, "D", "右转"); key(2, 318, "F", "绞盘"); key(2, 384, "G", "");
            key(2, 450, "H", ""); key(2, 516, "J", ""); key(2, 582, "K", "");
            key(2, 648, "L", ""); key(2, 714, "Enter", "确认", 136);
            key(3, 0, "Shift", "冲刺", 144); key(3, 150, "Z", ""); key(3, 216, "X", "差速");
            key(3, 282, "C", "视角"); key(3, 348, "V", ""); key(3, 414, "B", "");
            key(3, 480, "N", ""); key(3, 546, "M", "全图"); key(3, 784, "Up", "升挡");
            key(4, 0, "Ctrl", "慢走", 100); key(4, 106, "Alt", "", 78);
            key(4, 190, "Space", "按住手刹  /  步行跳跃", 416);
            key(4, 718, "<", ""); key(4, 784, "Dn", "降挡"); key(4, 850, ">", "");
        }
        else
        {
            // Sculpted Xbox-style controller schematic built from smooth mirrored cubic Beziers.
            const float cx = 562.f;
            const float cy = 352.f;
            const float s = 0.86f;
            auto cp = [&](float lx, float ly) { return p(cx + lx * s, cy + ly * s); };

            struct FCubic { ImVec2 A, B, C, D; };
            auto appendCubic = [](std::vector<ImVec2>& dst, const FCubic& seg, int steps)
            {
                for (int i = 0; i < steps; ++i)
                {
                    const float t = static_cast<float>(i) / static_cast<float>(steps);
                    const float mt = 1.f - t;
                    const float w0 = mt * mt * mt;
                    const float w1 = 3.f * mt * mt * t;
                    const float w2 = 3.f * mt * t * t;
                    const float w3 = t * t * t;
                    dst.emplace_back(w0 * seg.A.x + w1 * seg.B.x + w2 * seg.C.x + w3 * seg.D.x,
                                     w0 * seg.A.y + w1 * seg.B.y + w2 * seg.C.y + w3 * seg.D.y);
                }
            };
            auto buildMirrorPoly = [&](std::initializer_list<FCubic> rightSegs, int steps, bool closedHalf)
            {
                std::vector<ImVec2> local;
                for (const FCubic& seg : rightSegs) appendCubic(local, seg, steps);
                if (closedHalf && rightSegs.size() > 0) local.push_back(std::prev(rightSegs.end())->D);
                const size_t n = local.size();
                for (size_t i = n > 1 ? n - 2 : 0; i >= 1; --i)
                {
                    local.emplace_back(-local[i].x, local[i].y);
                }
                return local;
            };
            auto toScreen = [&](const std::vector<ImVec2>& local, float dyOff = 0.f)
            {
                std::vector<ImVec2> out;
                out.reserve(local.size());
                for (ImVec2 pt : local) out.push_back(p(cx + pt.x * s, cy + pt.y * s + dyOff));
                return out;
            };
            auto mirrorLoopX = [](const std::vector<ImVec2>& right)
            {
                std::vector<ImVec2> left;
                left.reserve(right.size());
                for (auto it = right.rbegin(); it != right.rend(); ++it) left.emplace_back(-it->x, it->y);
                return left;
            };

            // Main sculpted controller body (right half mirrored across x = 0).
            const std::vector<ImVec2> bodyLocal = buildMirrorPoly({
                {{0.f, -114.f}, {46.f, -114.f}, {82.f, -130.f}, {132.f, -124.f}},   // top bridge -> shoulder crown
                {{132.f, -124.f}, {184.f, -118.f}, {214.f, -74.f}, {228.f, -10.f}}, // shoulder dome -> upper flank
                {{228.f, -10.f}, {242.f, 52.f}, {248.f, 114.f}, {226.f, 158.f}},    // outer ergonomic grip flank
                {{226.f, 158.f}, {208.f, 192.f}, {166.f, 190.f}, {144.f, 158.f}},   // grip tip
                {{144.f, 158.f}, {124.f, 130.f}, {112.f, 88.f}, {76.f, 74.f}},      // inner grip curve -> palm arch
                {{76.f, 74.f}, {52.f, 65.f}, {26.f, 67.f}, {0.f, 67.f}},            // bottom center bridge
            }, 12, true);

            // Triggers peeking behind top shoulders.
            std::vector<ImVec2> rtLocal;
            appendCubic(rtLocal, {{102.f, -116.f}, {106.f, -156.f}, {116.f, -170.f}, {140.f, -170.f}}, 10);
            appendCubic(rtLocal, {{140.f, -170.f}, {164.f, -170.f}, {172.f, -150.f}, {174.f, -110.f}}, 10);
            appendCubic(rtLocal, {{174.f, -110.f}, {150.f, -110.f}, {126.f, -112.f}, {102.f, -116.f}}, 4);
            const std::vector<ImVec2> ltLocal = mirrorLoopX(rtLocal);

            // Contoured bumpers hugging the top shoulder rim.
            std::vector<ImVec2> rbLocal;
            appendCubic(rbLocal, {{86.f, -118.f}, {94.f, -138.f}, {112.f, -145.f}, {142.f, -143.f}}, 10);
            appendCubic(rbLocal, {{142.f, -143.f}, {176.f, -140.f}, {194.f, -122.f}, {200.f, -96.f}}, 10);
            appendCubic(rbLocal, {{200.f, -96.f}, {182.f, -108.f}, {160.f, -116.f}, {132.f, -120.f}}, 8);
            appendCubic(rbLocal, {{132.f, -120.f}, {112.f, -122.f}, {98.f, -116.f}, {86.f, -118.f}}, 4);
            const std::vector<ImVec2> lbLocal = mirrorLoopX(rbLocal);

            const std::vector<ImVec2> shadowPts = toScreen(bodyLocal, 9.f);
            dl->AddConcavePolyFilled(shadowPts.data(), static_cast<int>(shadowPts.size()), Alpha(IM_COL32(4, 6, 10, 175), alpha));

            const float rimW = std::max(1.2f, 1.8f * u);
            const std::vector<ImVec2>* triggers[2] = {&ltLocal, &rtLocal};
            for (const std::vector<ImVec2>* trig : triggers)
            {
                const auto pts = toScreen(*trig);
                dl->AddConcavePolyFilled(pts.data(), static_cast<int>(pts.size()), Alpha(IM_COL32(42, 48, 56, 255), alpha));
                dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), Alpha(IM_COL32(124, 134, 148, 220), alpha),
                                ImDrawFlags_Closed, std::max(1.f, 1.4f * u));
            }
            const std::vector<ImVec2>* bumpers[2] = {&lbLocal, &rbLocal};
            for (const std::vector<ImVec2>* bump : bumpers)
            {
                const auto pts = toScreen(*bump);
                dl->AddConcavePolyFilled(pts.data(), static_cast<int>(pts.size()), Alpha(IM_COL32(58, 66, 78, 255), alpha));
                dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), Alpha(IM_COL32(154, 164, 178, 235), alpha),
                                ImDrawFlags_Closed, std::max(1.f, 1.5f * u));
            }

            const std::vector<ImVec2> bodyPts = toScreen(bodyLocal);
            dl->AddConcavePolyFilled(bodyPts.data(), static_cast<int>(bodyPts.size()), Alpha(IM_COL32(34, 41, 50, 255), alpha));
            dl->AddPolyline(bodyPts.data(), static_cast<int>(bodyPts.size()), Alpha(IM_COL32(106, 118, 134, 235), alpha),
                            ImDrawFlags_Closed, rimW);

            // Subtle ergonomic grip seam curves on both handles.
            std::vector<ImVec2> rightSeam;
            appendCubic(rightSeam, {{194.f, 12.f}, {174.f, 48.f}, {164.f, 86.f}, {154.f, 146.f}}, 14);
            rightSeam.emplace_back(154.f, 146.f);
            std::vector<ImVec2> leftSeam;
            for (ImVec2 pt : rightSeam) leftSeam.emplace_back(-pt.x, pt.y);
            const auto rSeamPts = toScreen(rightSeam);
            const auto lSeamPts = toScreen(leftSeam);
            const ImU32 seamCol = Alpha(IM_COL32(66, 76, 90, 180), alpha);
            dl->AddPolyline(rSeamPts.data(), static_cast<int>(rSeamPts.size()), seamCol, ImDrawFlags_None, std::max(1.f, 1.4f * u));
            dl->AddPolyline(lSeamPts.data(), static_cast<int>(lSeamPts.size()), seamCol, ImDrawFlags_None, std::max(1.f, 1.4f * u));

            // Minimal central guide dome (subtle concentric hardware accent).
            const ImVec2 guide = cp(0.f, -74.f);
            dl->AddCircleFilled(guide, 16.f * s * u, Alpha(IM_COL32(23, 28, 35, 255), alpha), 28);
            dl->AddCircle(guide, 16.f * s * u, Alpha(IM_COL32(94, 104, 118, 210), alpha), 28, std::max(1.f, 1.5f * u));
            dl->AddCircle(guide, 7.5f * s * u, Alpha(IM_COL32(138, 150, 166, 175), alpha), 20, std::max(1.f, 1.4f * u));

            // Recessed circular wells behind sticks and D-pad dish.
            for (auto [wx, wy, wr] : std::initializer_list<std::tuple<float, float, float>>{
                     {-132.f, -44.f, 36.f}, {74.f, 22.f, 36.f}, {-74.f, 22.f, 40.f}})
            {
                const ImVec2 c = cp(wx, wy);
                dl->AddCircleFilled(c, wr * s * u, Alpha(IM_COL32(22, 27, 34, 255), alpha), 32);
                dl->AddCircle(c, wr * s * u, Alpha(IM_COL32(66, 76, 90, 185), alpha), 32, std::max(1.f, 1.2f * u));
            }

            // Hardware icons positioned directly on the controller silhouette.
            auto padOn = [&](float lx, float ly, std::string_view token, float h)
            {
                const float refH = h * s * padUnit;
                const float w = PadPromptWidth(token, refH);
                const ImVec2 c = cp(lx, ly);
                PadPrompt(dl, ImVec2(c.x - w * 0.5f, c.y - h * s * 0.5f * u), token, alpha, refH);
            };
            padOn(-132.f, -44.f, "LS", 54.f);
            padOn(74.f, 22.f, "RS", 54.f);
            padOn(-74.f, 22.f, "DPAD", 62.f);
            padOn(-36.f, -32.f, "VIEW", 28.f);
            padOn(36.f, -32.f, "START", 28.f);
            padOn(136.f, -78.f, "Y", 32.f);
            padOn(172.f, -44.f, "B", 32.f);
            padOn(100.f, -44.f, "X", 32.f);
            padOn(136.f, -10.f, "A", 32.f);

            // Clean industrial callout leader lines + icon/label tags (zero crossing lines).
            const ImU32 leaderCol = Alpha(IM_COL32(126, 140, 158, 175), alpha);
            const ImU32 dotCol = Alpha(IM_COL32(184, 198, 214, 220), alpha);
            auto leader = [&](ImVec2 from, ImVec2 elbow, ImVec2 to)
            {
                dl->AddLine(from, elbow, leaderCol, std::max(1.f, 1.2f * u));
                dl->AddLine(elbow, to, leaderCol, std::max(1.f, 1.2f * u));
                dl->AddCircleFilled(from, std::max(2.f, 2.8f * u), dotCol, 12);
            };
            auto calloutLeft = [&](float edgeX, float y, std::string_view iconTok, std::string_view text, ImU32 col = Col::Text)
            {
                const float textScale = 20.f * u / Size(EFont::Bold);
                const ImVec2 ts = Measure(EFont::Bold, text, textScale);
                const float iconH = 24.f * padUnit;
                const float iw = iconTok.empty() ? 0.f : PadPromptWidth(iconTok, iconH) + 8.f * u;
                const ImVec2 anchor = p(edgeX, y);
                const float startX = anchor.x - iw - ts.x - 10.f * u;
                if (!iconTok.empty())
                {
                    PadPrompt(dl, ImVec2(startX, anchor.y - 12.f * u), iconTok, alpha, iconH);
                }
                Text(dl, EFont::Bold, ImVec2(startX + iw, anchor.y - ts.y * 0.5f), col, text, alpha, false, textScale);
            };
            auto calloutRight = [&](float edgeX, float y, std::string_view iconTok, std::string_view text, ImU32 col = Col::Text)
            {
                const float textScale = 20.f * u / Size(EFont::Bold);
                const ImVec2 ts = Measure(EFont::Bold, text, textScale);
                const float iconH = 24.f * padUnit;
                const ImVec2 anchor = p(edgeX, y);
                float x = anchor.x + 10.f * u;
                if (!iconTok.empty())
                {
                    x += PadPrompt(dl, ImVec2(x, anchor.y - 12.f * u), iconTok, alpha, iconH) + 8.f * u;
                }
                Text(dl, EFont::Bold, ImVec2(x, anchor.y - ts.y * 0.5f), col, text, alpha, false, textScale);
            };

            // Left column callouts
            leader(cp(-140.f, -158.f), p(384.f, 174.f), p(318.f, 174.f));
            calloutLeft(318.f, 174.f, "LT", "制动");

            leader(cp(-166.f, -130.f), p(362.f, 224.f), p(318.f, 224.f));
            calloutLeft(318.f, 224.f, "LB", "脱钩 / 切页");

            leader(cp(-168.f, -44.f), p(350.f, 314.f), p(318.f, 314.f));
            calloutLeft(318.f, 314.f, "LS", "转向 / 移动");

            leader(cp(-110.f, 34.f), p(366.f, 396.f), p(318.f, 396.f));
            calloutLeft(318.f, 396.f, "DPAD", "换挡 / 差速");

            // Top-center VIEW / START callouts
            leader(cp(-36.f, -48.f), p(516.f, 174.f), p(494.f, 174.f));
            calloutLeft(494.f, 174.f, "VIEW", "全图", Col::Secondary);

            leader(cp(36.f, -48.f), p(608.f, 174.f), p(630.f, 174.f));
            calloutRight(630.f, 174.f, "START", "暂停", Col::Secondary);

            // Right column callouts
            leader(cp(140.f, -158.f), p(740.f, 174.f), p(806.f, 174.f));
            calloutRight(806.f, 174.f, "RT", "油门");

            leader(cp(166.f, -130.f), p(762.f, 224.f), p(806.f, 224.f));
            calloutRight(806.f, 224.f, "RB", "绞盘");

            // Face cluster bracket -> Y / B / X / A stacked cleanly on the right
            const ImVec2 brkTop = p(796.f, 272.f);
            const ImVec2 brkBot = p(796.f, 404.f);
            dl->AddLine(cp(188.f, -44.f), p(796.f, 314.f), leaderCol, std::max(1.f, 1.2f * u));
            dl->AddCircleFilled(cp(188.f, -44.f), std::max(2.f, 2.8f * u), dotCol, 12);
            dl->AddLine(brkTop, brkBot, leaderCol, std::max(1.f, 1.2f * u));
            dl->AddLine(brkTop, p(804.f, 272.f), leaderCol, std::max(1.f, 1.2f * u));
            dl->AddLine(brkBot, p(804.f, 404.f), leaderCol, std::max(1.f, 1.2f * u));
            calloutRight(806.f, 278.f, "Y", "上下车", IM_COL32(248, 198, 52, 255));
            calloutRight(806.f, 318.f, "B", "驻车", IM_COL32(242, 92, 84, 255));
            calloutRight(806.f, 358.f, "X", "视角", IM_COL32(78, 168, 255, 255));
            calloutRight(806.f, 398.f, "A", "互动", IM_COL32(94, 214, 108, 255));

            // Bottom RS callout
            leader(cp(74.f, 58.f), p(626.f, 492.f), p(648.f, 492.f));
            calloutRight(648.f, 492.f, "RS", "环视", Col::Secondary);
        }

        label(1120, 169, "常用操作", Col::Amber, 28);
        float top = 228;
        auto shortcut = [&](const char* keyboard, const char* pad, const char* action)
        {
            if (showGamepad)
            {
                PadPrompt(dl, p(1120, top - 1), pad, alpha, 28.f * padUnit);
            }
            else
            {
                label(1120, top, keyboard, Col::Nav, 24);
            }
            label(1340, top, action, Col::Text, 24);
            top += 53;
        };
        shortcut("W / S", "RT / LT", "油门 / 制动（倒车）");
        shortcut("A / D", "LS", "转向 / 步行移动");
        shortcut("T", "A", "情境互动（装卸 / 车库 / 挂接）");
        shortcut("E", "Y", "上下车");
        shortcut("M", "VIEW", "全图与合同调度");
        shortcut("Esc", "START", "暂停菜单（车库 / 救援 / 设置）");

        struct FShortcut
        {
            const char* Keyboard;
            const char* Pad;
            const char* Action;
        };
        auto group = [&](float x, float width, const char* title, std::initializer_list<FShortcut> rows)
        {
            rect(x, 568, width, 2, Col::Hairline);
            label(x, 592, title, Col::Amber, 27);
            float y = 656;
            for (const auto& [keyboard, pad, action] : rows)
            {
                if (showGamepad)
                {
                    PadPrompt(dl, p(x, y - 1), pad, alpha, 26.f * padUnit);
                }
                else
                {
                    label(x, y, keyboard, Col::Nav, 22);
                }
                label(x + 210, y, action, Col::Text, 22);
                y += 50;
            }
        };
        group(84, 836, "01   驾驶与步行", {
            {"P / Space", "B", showGamepad ? "驻车挡（再按恢复原挡）" : "驻车挡 / 按住手刹（步行跳跃）"},
            {"方向键上下", "DPAD_UD", "升降挡   R · N · L · A · H"},
            {"Q / X", "DPAD_LEFT / DPAD_RIGHT", "全驱 / 差速锁（低速或倒挡）"},
            {"C / 鼠标", "X / RS", showGamepad ? "切换视角（步行跳跃）/ 环视镜头" : "切换视角（含挂车对位）/ 环视与缩放"},
            {"F / G", "RB / LB", "靠近锚点快挂并按住绞收 / 已挂时脱钩"},
            {"Shift / Ctrl", "RT / LT", "步行冲刺 / 慢走"}});
        group(1000, 836, "02   互动、全图与菜单", {
            {"T", "A", "站点装卸、车库改装、挂接半挂、车队支援与扶正（按屏幕提示）"},
            {"M", "VIEW", "打开全图，管理合同、车队与设施"},
            {"方向键 / Enter", "DPAD_UD / A", "在全图与菜单中选择条目并确认"},
            {"WASD / 滚轮", "LS / LT / RT", showGamepad ? "在全图中平移与缩放（RS 旋转，LB / RB 切页）" : "在全图中平移与缩放（右键旋转，左右键切页）"},
            {"Esc", "START", "暂停菜单：车库改装、呼叫救援、摘挂、退货与设置"}});
    }
}
