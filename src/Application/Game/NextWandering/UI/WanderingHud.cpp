#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <utility>
#include <fmt/format.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

namespace NextWandering
{
    namespace
    {
        ImU32 WheelColorFor(ESurfaceType surface, float slip)
        {
            if (slip > 1.25f)
            {
                return IM_COL32(255, 118, 66, 240);
            }
            switch (surface)
            {
            case ESurfaceType::DeepSnow:    return IM_COL32(130, 210, 255, 240);
            case ESurfaceType::BlackIce:    return IM_COL32(160, 140, 255, 240);
            case ESurfaceType::ShallowSnow: return IM_COL32(195, 215, 232, 220);
            case ESurfaceType::PackedRoad:
            default:                        return IM_COL32(120, 224, 156, 230);
            }
        }

        bool ProjectToViewport(const glm::vec3& worldPos, const glm::mat4& viewProj,
                               const ImGuiViewport* vp, ImVec2& outScreen)
        {
            const glm::vec4 clip = viewProj * glm::vec4(worldPos, 1.0f);
            if (clip.w <= 0.25f)
            {
                return false;
            }
            const glm::vec3 ndc = glm::vec3(clip) / clip.w;
            if (ndc.x < -1.05f || ndc.x > 1.05f || ndc.y < -1.05f || ndc.y > 1.05f)
            {
                return false;
            }
            outScreen.x = vp->Pos.x + (ndc.x * 0.5f + 0.5f) * vp->Size.x;
            outScreen.y = vp->Pos.y + (0.5f - ndc.y * 0.5f) * vp->Size.y;
            return true;
        }

        constexpr ImU32 kPanelBg = IM_COL32(10, 16, 26, 208);
        constexpr ImU32 kPanelBorder = IM_COL32(82, 168, 255, 150);
        constexpr ImU32 kTextMain = IM_COL32(222, 236, 252, 255);
        constexpr ImU32 kTextDim = IM_COL32(150, 172, 196, 230);
        constexpr ImU32 kDoneGreen = IM_COL32(120, 240, 170, 255);
        constexpr ImU32 kTargetCyan = IM_COL32(92, 224, 255, 245);
        constexpr ImU32 kAmber = IM_COL32(255, 196, 72, 240);

        ImU32 SiteKindColor(const std::string& kind)
        {
            if (kind == "garage") return IM_COL32(96, 255, 150, 255);
            if (kind == "fuel") return IM_COL32(255, 206, 60, 255);
            if (kind == "deliver") return IM_COL32(255, 140, 48, 255);
            return IM_COL32(110, 205, 255, 255);
        }

        ImU32 MinimapColor(uint8_t cell)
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

        std::string JoinCounted(const std::vector<std::string>& items)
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
                out += (out.empty() ? "" : "、") + (n > 1 ? fmt::format("{} x{}", name, n) : name);
            }
            return out;
        }

        void DrawBox(ImDrawList* dl, ImVec2 p0, ImVec2 p1, ImU32 border, float rounding = 6.0f)
        {
            dl->AddRectFilled(p0, p1, kPanelBg, rounding);
            dl->AddRect(p0, p1, border, rounding);
        }

        // Objective diamond above the tracked site, or an arrow on the screen edge pointing the way.
        void DrawObjectiveMarker(ImDrawList* fg, const ImGuiViewport* vp, const glm::mat4& viewProj,
                                 const glm::mat4& view, const FHaulHud& haul)
        {
            const glm::vec3 world = haul.TargetPosition + glm::vec3(0.0f, 14.0f, 0.0f);
            const std::string label = fmt::format("{}  {:.0f} m", haul.TargetName, haul.TargetDistance);
            ImVec2 scr{};
            if (ProjectToViewport(world, viewProj, vp, scr))
            {
                fg->AddQuadFilled(ImVec2(scr.x, scr.y - 11.0f), ImVec2(scr.x + 11.0f, scr.y), ImVec2(scr.x, scr.y + 11.0f),
                                  ImVec2(scr.x - 11.0f, scr.y), IM_COL32(20, 60, 80, 150));
                fg->AddQuad(ImVec2(scr.x, scr.y - 11.0f), ImVec2(scr.x + 11.0f, scr.y), ImVec2(scr.x, scr.y + 11.0f),
                            ImVec2(scr.x - 11.0f, scr.y), kTargetCyan, 2.2f);
                fg->AddLine(ImVec2(scr.x, scr.y + 12.0f), ImVec2(scr.x, scr.y + 34.0f), IM_COL32(92, 224, 255, 120), 1.5f);
                fg->AddText(ImVec2(scr.x + 16.0f, scr.y - 8.0f), kTargetCyan, label.c_str());
                return;
            }
            const glm::vec3 v = glm::vec3(view * glm::vec4(world, 1.0f)); // view space: +x right, +y up, -z ahead
            glm::vec2 dir(v.x, v.z > 0.0f ? 0.0f : v.y * 0.35f);
            if (glm::length(dir) < 1.0e-3f)
            {
                dir = glm::vec2(0.0f, -1.0f);
            }
            dir = glm::normalize(dir);
            const ImVec2 centre(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f);
            const float hx = vp->Size.x * 0.5f - 46.0f;
            const float hy = vp->Size.y * 0.5f - 90.0f;
            const float t = std::min(std::abs(dir.x) > 1.0e-4f ? hx / std::abs(dir.x) : 1.0e6f,
                                     std::abs(dir.y) > 1.0e-4f ? hy / std::abs(dir.y) : 1.0e6f);
            const glm::vec2 s(dir.x, -dir.y); // screen y grows downwards
            const ImVec2 tip(centre.x + s.x * t, centre.y + s.y * t);
            const glm::vec2 perp(-s.y, s.x);
            fg->AddTriangleFilled(tip, ImVec2(tip.x - s.x * 16.0f + perp.x * 9.0f, tip.y - s.y * 16.0f + perp.y * 9.0f),
                                  ImVec2(tip.x - s.x * 16.0f - perp.x * 9.0f, tip.y - s.y * 16.0f - perp.y * 9.0f), kTargetCyan);
            const ImVec2 lsz = ImGui::CalcTextSize(label.c_str());
            // Label centre inward of the arrow, far enough that the text clears the arrow body.
            const float back = 26.0f + std::abs(s.x) * lsz.x * 0.5f + std::abs(s.y) * lsz.y * 0.5f;
            const float lx = std::clamp(tip.x - s.x * back - lsz.x * 0.5f, vp->Pos.x + 8.0f, vp->Pos.x + vp->Size.x - lsz.x - 8.0f);
            const float ly = std::clamp(tip.y - s.y * back - lsz.y * 0.5f, vp->Pos.y + 8.0f, vp->Pos.y + vp->Size.y - lsz.y - 8.0f);
            fg->AddText(ImVec2(lx, ly), kTargetCyan, label.c_str());
        }

        // Top-right: the tracked contract and its tasks.
        void DrawContractPanel(ImDrawList* fg, const ImGuiViewport* vp, float pad, const FHaulHud& haul)
        {
            struct FLine
            {
                std::string Text;
                ImU32 Color;
            };
            std::vector<FLine> lines;
            lines.push_back({fmt::format("运输合同 {}/{}      [J] 切换  [M] 全图", haul.ContractsDone, haul.ContractsTotal), kTextDim});
            const FHaulHudContract* tracked = nullptr;
            for (const FHaulHudContract& c : haul.Contracts)
            {
                if (c.Tracked)
                {
                    tracked = &c;
                }
            }
            if (tracked)
            {
                lines.push_back({fmt::format("> {}", tracked->Title), kAmber});
                for (const FHaulHudTask& task : tracked->Tasks)
                {
                    lines.push_back({fmt::format("   {}{}", task.Text, task.Done ? "  完成" : ""), task.Done ? kDoneGreen : kTextMain});
                }
                if (haul.HasTarget)
                {
                    lines.push_back({haul.TargetInRange ? fmt::format("   已到达：{}", haul.TargetName)
                                                        : fmt::format("   前往：{}  {:.0f} m", haul.TargetName, haul.TargetDistance),
                                     kTargetCyan});
                }
            }
            else
            {
                lines.push_back({haul.ContractsDone >= haul.ContractsTotal ? "N-017 全部合同已完成" : "没有追踪中的合同",
                                 haul.ContractsDone >= haul.ContractsTotal ? kDoneGreen : kTextMain});
            }
            float w = 0.0f;
            const float lh = ImGui::GetTextLineHeight() + 5.0f;
            for (const FLine& l : lines)
            {
                w = std::max(w, ImGui::CalcTextSize(l.Text.c_str()).x);
            }
            const ImVec2 p1(vp->Pos.x + vp->Size.x - pad, vp->Pos.y + pad + 14.0f + lh * static_cast<float>(lines.size()));
            const ImVec2 p0(p1.x - w - 26.0f, vp->Pos.y + pad);
            DrawBox(fg, p0, p1, tracked ? kAmber : kPanelBorder, 5.0f);
            float y = p0.y + 8.0f;
            for (const FLine& l : lines)
            {
                fg->AddText(ImVec2(p0.x + 13.0f, y), l.Color, l.Text.c_str());
                y += lh;
            }
        }

        ImU32 WithAlpha(ImU32 col, float alpha)
        {
            const float a = static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFFu) * std::clamp(alpha, 0.0f, 1.0f);
            return (col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a + 0.5f) << IM_COL32_A_SHIFT);
        }

        void ShadowText(ImDrawList* dl, ImVec2 p, ImU32 col, const char* text, float alpha)
        {
            dl->AddText(ImVec2(p.x + 1.0f, p.y + 1.0f), WithAlpha(IM_COL32(0, 0, 0, 220), alpha), text);
            dl->AddText(p, WithAlpha(col, alpha), text);
        }

        // Map label on a dark pill, so it reads over bright snow.
        void LabelPill(ImDrawList* dl, ImVec2 p, ImU32 col, const char* text, float alpha)
        {
            const ImVec2 sz = ImGui::CalcTextSize(text);
            dl->AddRectFilled(ImVec2(p.x - 4.0f, p.y - 1.0f), ImVec2(p.x + sz.x + 4.0f, p.y + sz.y + 1.0f),
                              WithAlpha(IM_COL32(6, 12, 22, 178), alpha), 3.0f);
            dl->AddText(p, WithAlpha(col, alpha), text);
        }

        // World polyline drawn segment by segment; a segment with an end off screen or behind the
        // camera is dropped, so long lines must be subdivided by the caller.
        void DrawWorldPolyline(ImDrawList* dl, const ImGuiViewport* vp, const glm::mat4& viewProj,
                               const std::vector<glm::vec3>& pts, ImU32 col, float thickness, bool closed)
        {
            const size_t n = pts.size();
            if (n < 2)
            {
                return;
            }
            const size_t segs = closed ? n : n - 1;
            for (size_t i = 0; i < segs; ++i)
            {
                ImVec2 a{};
                ImVec2 b{};
                if (ProjectToViewport(pts[i], viewProj, vp, a) && ProjectToViewport(pts[(i + 1) % n], viewProj, vp, b))
                {
                    dl->AddLine(a, b, col, thickness);
                }
            }
        }

        std::vector<glm::vec3> WorldSegment(const glm::vec3& from, const glm::vec3& to, int pieces)
        {
            std::vector<glm::vec3> pts;
            pts.reserve(static_cast<size_t>(pieces) + 1);
            for (int i = 0; i <= pieces; ++i)
            {
                pts.push_back(glm::mix(from, to, static_cast<float>(i) / static_cast<float>(pieces)));
            }
            return pts;
        }

        std::vector<glm::vec3> GroundCircle(const glm::vec3& centre, float radius, int pieces)
        {
            std::vector<glm::vec3> pts;
            pts.reserve(static_cast<size_t>(pieces));
            for (int i = 0; i < pieces; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(pieces) * 6.2831853f;
                pts.push_back(centre + glm::vec3(std::cos(t) * radius, 0.0f, std::sin(t) * radius));
            }
            return pts;
        }

        // Wrapped text; returns the height it took.
        float AddWrapped(ImDrawList* dl, ImVec2 p, ImU32 col, const std::string& text, float wrap)
        {
            ImFont* font = ImGui::GetFont();
            const float fs = ImGui::GetFontSize();
            dl->AddText(font, fs, p, col, text.c_str(), nullptr, wrap);
            return font->CalcTextSizeA(fs, FLT_MAX, wrap, text.c_str()).y;
        }

        // Every contract, for the console's right-hand column.
        void DrawContractList(ImDrawList* fg, ImVec2 p0, ImVec2 p1, const FHaulHud& haul, float a)
        {
            // Content first on the upper channel, then the panel behind it sized to what was drawn.
            fg->ChannelsSplit(2);
            fg->ChannelsSetCurrent(1);
            const float wrap = p1.x - p0.x - 28.0f;
            const float fs = ImGui::GetFontSize();
            const float x = p0.x + 14.0f;
            float y = p0.y + 10.0f;
            fg->AddText(ImVec2(x, y), WithAlpha(kTextMain, a),
                        fmt::format("运输合同  {}/{} 完成", haul.ContractsDone, haul.ContractsTotal).c_str());
            y += fs + 4.0f;
            fg->AddLine(ImVec2(x, y), ImVec2(p1.x - 14.0f, y), WithAlpha(kPanelBorder, a * 0.6f));
            y += 8.0f;
            for (const FHaulHudContract& c : haul.Contracts)
            {
                if (y > p1.y - fs - 8.0f)
                {
                    break;
                }
                const char* state = c.State == EContractState::Done ? "已完成" : (c.State == EContractState::Active ? "进行中" : "未解锁");
                const ImU32 titleCol = c.State == EContractState::Done ? kDoneGreen
                                     : (c.State == EContractState::Active ? (c.Tracked ? kAmber : kTextMain) : kTextDim);
                const std::string title = fmt::format("{}{}  [{}]", c.Tracked ? "> " : "", c.Title, state);
                y += AddWrapped(fg, ImVec2(x, y), WithAlpha(titleCol, a), title, wrap) + 3.0f;
                if (c.State != EContractState::Active)
                {
                    y += 4.0f;
                    continue;
                }
                if (c.Tracked && !c.Brief.empty())
                {
                    y += AddWrapped(fg, ImVec2(x + 14.0f, y), WithAlpha(kTextDim, a), c.Brief, wrap - 14.0f) + 3.0f;
                }
                if (c.Tracked && !c.Reward.empty())
                {
                    y += AddWrapped(fg, ImVec2(x + 14.0f, y), WithAlpha(IM_COL32(150, 214, 255, 230), a),
                                    "完成后：" + c.Reward, wrap - 14.0f) + 3.0f;
                }
                for (const FHaulHudTask& task : c.Tasks)
                {
                    y += AddWrapped(fg, ImVec2(x + 14.0f, y), WithAlpha(task.Done ? kDoneGreen : kTextMain, a),
                                    task.Done ? task.Text + "  完成" : task.Text, wrap - 14.0f) + 2.0f;
                }
                y += 6.0f;
            }
            fg->ChannelsSetCurrent(0);
            const ImVec2 end(p1.x, std::min(p1.y, y + 4.0f));
            fg->AddRectFilled(p0, end, WithAlpha(IM_COL32(8, 16, 28, 200), a), 4.0f);
            fg->AddRect(p0, end, WithAlpha(kPanelBorder, a), 4.0f);
            fg->ChannelsMerge();
        }

        // Bottom-left: the drivability chart (what the rendered ground does not show: road, ice,
        // deep snow) with the orbital view's footprint on it.
        void DrawSurfaceInset(ImDrawList* fg, ImVec2 m0, float size, const FHaulHud& haul, const FOrbitalMapHud& map, float a)
        {
            const ImVec2 m1(m0.x + size, m0.y + size);
            fg->AddRectFilled(ImVec2(m0.x - 8.0f, m0.y - 26.0f), ImVec2(m1.x + 8.0f, m1.y + 50.0f),
                              WithAlpha(IM_COL32(8, 16, 28, 196), a), 4.0f);
            fg->AddRect(ImVec2(m0.x - 8.0f, m0.y - 26.0f), ImVec2(m1.x + 8.0f, m1.y + 50.0f), WithAlpha(kPanelBorder, a), 4.0f);
            fg->AddText(ImVec2(m0.x, m0.y - 21.0f), WithAlpha(kTextDim, a), "路况图  ·  北向上");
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
                        fg->AddRectFilled(ImVec2(m0.x + c0 * cell, m0.y + r * cell),
                                          ImVec2(m0.x + c * cell + 0.5f, m0.y + (r + 1) * cell + 0.5f),
                                          WithAlpha(MinimapColor(v0), a * 0.92f));
                        c0 = c;
                    }
                }
            }
            auto toMap = [&](const glm::vec3& p)
            {
                return ImVec2(m0.x + (p.x - mmMin.x) / std::max(1.0f, mmSize.x) * size,
                              m0.y + (p.z - mmMin.y) / std::max(1.0f, mmSize.y) * size);
            };
            fg->AddRect(m0, m1, WithAlpha(kPanelBorder, a), 0.0f, 0, 1.2f);
            for (const FHaulHudSite& s : haul.Sites)
            {
                const ImVec2 c = toMap(s.Position);
                fg->AddCircleFilled(c, s.Target ? 4.0f : 2.8f, WithAlpha(s.Target ? kTargetCyan : SiteKindColor(s.Kind), a), 10);
            }
            for (const FHaulHudTruck& t : haul.Trucks)
            {
                if (t.Player)
                {
                    fg->AddCircleFilled(toMap(t.Position), 3.6f, WithAlpha(IM_COL32(255, 214, 64, 255), a), 10);
                }
            }
            if (haul.PlayerOnFoot)
            {
                fg->AddCircleFilled(toMap(haul.PlayerPosition), 3.2f, WithAlpha(IM_COL32(255, 255, 255, 255), a), 10);
            }
            // View footprint: the orbital camera's focus and heading.
            const ImVec2 f = toMap(map.Focus);
            const float yaw = map.Yaw;
            auto ray = [&](float off, float len)
            {
                return ImVec2(f.x + std::sin(yaw + off) * len, f.y - std::cos(yaw + off) * len);
            };
            fg->AddTriangleFilled(f, ray(-0.42f, 26.0f), ray(0.42f, 26.0f), WithAlpha(IM_COL32(120, 220, 255, 60), a));
            fg->AddLine(f, ray(-0.42f, 26.0f), WithAlpha(kTargetCyan, a * 0.8f), 1.2f);
            fg->AddLine(f, ray(0.42f, 26.0f), WithAlpha(kTargetCyan, a * 0.8f), 1.2f);
            fg->AddRect(ImVec2(f.x - 2.5f, f.y - 2.5f), ImVec2(f.x + 2.5f, f.y + 2.5f), WithAlpha(kTargetCyan, a));

            static constexpr std::pair<uint8_t, const char*> kLegend[] = {
                {FHaulMinimap::Road, "压实路"}, {FHaulMinimap::Shallow, "浅雪"}, {FHaulMinimap::Deep, "深雪"},
                {FHaulMinimap::Ice, "黑冰"},    {FHaulMinimap::Pit, "坑谷"},    {FHaulMinimap::High, "高地"},
            };
            float lx = m0.x;
            float ly = m1.y + 8.0f;
            for (const auto& [cell, name] : kLegend)
            {
                const float w = 22.0f + ImGui::CalcTextSize(name).x;
                if (lx + w > m1.x + 4.0f)
                {
                    lx = m0.x;
                    ly += 19.0f;
                }
                fg->AddRectFilled(ImVec2(lx, ly + 2.0f), ImVec2(lx + 11.0f, ly + 13.0f), WithAlpha(MinimapColor(cell), a), 2.0f);
                fg->AddText(ImVec2(lx + 15.0f, ly), WithAlpha(kTextDim, a), name);
                lx += w + 8.0f;
            }
        }

        // M: the orbital map. The camera is already over the work area; this marks up the live
        // image and frames it as the navigation platform's surface-operations console.
        void DrawOrbitalMap(ImDrawList* fg, const ImGuiViewport* vp, const glm::mat4& viewProj, const FHaulHud& haul,
                            const FOrbitalMapHud& map)
        {
            const float a = std::clamp(map.Overlay, 0.0f, 1.0f);
            const ImVec2 o = vp->Pos;
            const float w = vp->Size.x;
            const float h = vp->Size.y;
            const float time = static_cast<float>(ImGui::GetTime());
            const float pulse = 0.5f + 0.5f * std::sin(time * 4.0f);

            // Console glass: a cold tint and faint scanlines over the live image.
            fg->AddRectFilled(o, ImVec2(o.x + w, o.y + h), WithAlpha(IM_COL32(6, 16, 30, 72), a));
            for (float y = o.y + std::fmod(time * 18.0f, 3.0f); y < o.y + h; y += 3.0f)
            {
                fg->AddLine(ImVec2(o.x, y), ImVec2(o.x + w, y), WithAlpha(IM_COL32(150, 210, 255, 8), a));
            }

            // Survey grid every 100 m on the mean ground plane, and the 1 km work-area boundary.
            const float gy = map.GroundY;
            const glm::vec2 lo = map.AreaMin;
            const glm::vec2 hi = map.AreaMax;
            const ImU32 gridCol = WithAlpha(IM_COL32(120, 200, 255, 34), a);
            for (float x = std::ceil(lo.x / 100.0f) * 100.0f; x <= hi.x + 0.1f; x += 100.0f)
            {
                DrawWorldPolyline(fg, vp, viewProj, WorldSegment({x, gy, lo.y}, {x, gy, hi.y}, 24), gridCol, 1.0f, false);
            }
            for (float z = std::ceil(lo.y / 100.0f) * 100.0f; z <= hi.y + 0.1f; z += 100.0f)
            {
                DrawWorldPolyline(fg, vp, viewProj, WorldSegment({lo.x, gy, z}, {hi.x, gy, z}, 24), gridCol, 1.0f, false);
            }
            const glm::vec3 corners[4] = {{lo.x, gy, lo.y}, {hi.x, gy, lo.y}, {hi.x, gy, hi.y}, {lo.x, gy, hi.y}};
            const ImU32 edgeCol = WithAlpha(IM_COL32(110, 214, 255, 170), a);
            for (int i = 0; i < 4; ++i)
            {
                DrawWorldPolyline(fg, vp, viewProj, WorldSegment(corners[i], corners[(i + 1) % 4], 32), edgeCol, 1.8f, false);
            }
            {
                ImVec2 c{};
                if (ProjectToViewport(corners[3], viewProj, vp, c))
                {
                    ShadowText(fg, ImVec2(c.x + 6.0f, c.y + 4.0f), IM_COL32(110, 214, 255, 230), "安全作业边界", a);
                }
            }

            // Route from the player to the tracked site (straight line, dashed).
            const glm::vec3 playerPos = [&]()
            {
                for (const FHaulHudTruck& t : haul.Trucks)
                {
                    if (t.Player && !haul.PlayerOnFoot)
                    {
                        return t.Position;
                    }
                }
                return haul.PlayerPosition;
            }();
            if (haul.HasTarget && !haul.TargetInRange)
            {
                ImVec2 p{};
                ImVec2 q{};
                if (ProjectToViewport(playerPos, viewProj, vp, p) && ProjectToViewport(haul.TargetPosition, viewProj, vp, q))
                {
                    const float len = std::hypot(q.x - p.x, q.y - p.y);
                    const int dashes = std::max(1, static_cast<int>(len / 14.0f));
                    const float phase = std::fmod(time * 1.6f, 1.0f);
                    for (int i = 0; i < dashes; ++i)
                    {
                        const float t0 = (static_cast<float>(i) + phase) / static_cast<float>(dashes);
                        const float t1 = std::min(1.0f, t0 + 0.5f / static_cast<float>(dashes));
                        fg->AddLine(ImVec2(p.x + (q.x - p.x) * t0, p.y + (q.y - p.y) * t0),
                                    ImVec2(p.x + (q.x - p.x) * t1, p.y + (q.y - p.y) * t1),
                                    WithAlpha(kTargetCyan, a * 0.85f), 2.0f);
                    }
                    const ImVec2 mid((p.x + q.x) * 0.5f, (p.y + q.y) * 0.5f);
                    LabelPill(fg, ImVec2(mid.x + 8.0f, mid.y - 18.0f), kTargetCyan,
                              fmt::format("{:.0f} m", haul.TargetDistance).c_str(), a);
                }
            }

            // Sites: a ring on the ground, a beacon line and the name on top.
            for (const FHaulHudSite& s : haul.Sites)
            {
                const ImU32 col = SiteKindColor(s.Kind);
                const glm::vec3 top = s.Position + glm::vec3(0.0f, 28.0f, 0.0f);
                ImVec2 g{};
                ImVec2 t{};
                if (!ProjectToViewport(s.Position, viewProj, vp, g) || !ProjectToViewport(top, viewProj, vp, t))
                {
                    continue;
                }
                std::vector<ImVec2> ring;
                for (const glm::vec3& p : GroundCircle(s.Position, std::max(6.0f, s.Radius), 28))
                {
                    ImVec2 sp{};
                    if (ProjectToViewport(p, viewProj, vp, sp))
                    {
                        ring.push_back(sp);
                    }
                }
                if (ring.size() == 28)
                {
                    fg->AddConvexPolyFilled(ring.data(), static_cast<int>(ring.size()), WithAlpha(col, a * 0.22f));
                    fg->AddPolyline(ring.data(), static_cast<int>(ring.size()), WithAlpha(col, a * 0.9f), ImDrawFlags_Closed, 1.6f);
                }
                if (s.Target)
                {
                    std::vector<ImVec2> outer;
                    for (const glm::vec3& p : GroundCircle(s.Position, std::max(6.0f, s.Radius) * (1.35f + 0.35f * pulse), 32))
                    {
                        ImVec2 sp{};
                        if (ProjectToViewport(p, viewProj, vp, sp))
                        {
                            outer.push_back(sp);
                        }
                    }
                    if (outer.size() == 32)
                    {
                        fg->AddPolyline(outer.data(), 32, WithAlpha(kTargetCyan, a * (1.0f - 0.6f * pulse)), ImDrawFlags_Closed, 2.2f);
                    }
                }
                fg->AddLine(g, t, WithAlpha(col, a * 0.75f), 1.5f);
                const float d = s.Target ? 8.0f : 6.0f;
                fg->AddQuadFilled(ImVec2(t.x, t.y - d), ImVec2(t.x + d, t.y), ImVec2(t.x, t.y + d), ImVec2(t.x - d, t.y),
                                  WithAlpha(s.Target ? kTargetCyan : col, a));
                const std::string label = s.FuelOpen ? s.Name + " · 加油" : s.Name;
                LabelPill(fg, ImVec2(t.x + d + 6.0f, t.y - 8.0f), s.Target ? kTargetCyan : kTextMain, label.c_str(), a);
                if (s.Target)
                {
                    LabelPill(fg, ImVec2(t.x + d + 6.0f, t.y + 10.0f), kAmber, "追踪目标", a);
                }
            }

            // Trucks: chevrons along their heading; the player's own one is labelled.
            for (const FHaulHudTruck& tr : haul.Trucks)
            {
                const glm::vec3 fwd(std::cos(tr.Heading), 0.0f, -std::sin(tr.Heading));
                ImVec2 c{};
                ImVec2 ahead{};
                if (!ProjectToViewport(tr.Position, viewProj, vp, c) ||
                    !ProjectToViewport(tr.Position + fwd * 10.0f, viewProj, vp, ahead))
                {
                    continue;
                }
                glm::vec2 dir(ahead.x - c.x, ahead.y - c.y);
                dir = glm::length(dir) > 1.0e-3f ? glm::normalize(dir) : glm::vec2(0.0f, -1.0f);
                const glm::vec2 n(-dir.y, dir.x);
                const float len = tr.Player ? 11.0f : 7.0f;
                const ImU32 col = tr.Player ? IM_COL32(255, 214, 64, 255) : IM_COL32(205, 215, 228, 235);
                const ImVec2 tip(c.x + dir.x * len, c.y + dir.y * len);
                const ImVec2 l(c.x - dir.x * len * 0.7f + n.x * len * 0.7f, c.y - dir.y * len * 0.7f + n.y * len * 0.7f);
                const ImVec2 r(c.x - dir.x * len * 0.7f - n.x * len * 0.7f, c.y - dir.y * len * 0.7f - n.y * len * 0.7f);
                fg->AddTriangleFilled(tip, l, r, WithAlpha(col, a));
                fg->AddTriangle(tip, l, r, WithAlpha(IM_COL32(0, 0, 0, 200), a), 1.2f);
                if (tr.Player)
                {
                    fg->AddCircle(c, 16.0f + 4.0f * pulse, WithAlpha(col, a * 0.6f), 24, 1.5f);
                    LabelPill(fg, ImVec2(c.x + 20.0f, c.y - 7.0f), col, haul.PlayerOnFoot ? "CN171 · 停放" : "CN171 · 本车", a);
                }
            }
            if (haul.PlayerOnFoot)
            {
                ImVec2 c{};
                if (ProjectToViewport(haul.PlayerPosition, viewProj, vp, c))
                {
                    fg->AddCircleFilled(c, 4.5f, WithAlpha(IM_COL32(255, 255, 255, 255), a), 12);
                    fg->AddCircle(c, 9.0f + 4.0f * pulse, WithAlpha(IM_COL32(255, 255, 255, 200), a), 16, 1.5f);
                    LabelPill(fg, ImVec2(c.x + 16.0f, c.y - 7.0f), IM_COL32(255, 255, 255, 255), "你", a);
                }
            }

            // Frame: corner brackets.
            const ImU32 frameCol = WithAlpha(IM_COL32(110, 200, 255, 190), a);
            const float in = 12.0f;
            const float arm = 38.0f;
            const ImVec2 fc[4] = {{o.x + in, o.y + in}, {o.x + w - in, o.y + in}, {o.x + w - in, o.y + h - in}, {o.x + in, o.y + h - in}};
            const float sx[4] = {1.0f, -1.0f, -1.0f, 1.0f};
            const float sy[4] = {1.0f, 1.0f, -1.0f, -1.0f};
            for (int i = 0; i < 4; ++i)
            {
                fg->AddLine(fc[i], ImVec2(fc[i].x + sx[i] * arm, fc[i].y), frameCol, 2.0f);
                fg->AddLine(fc[i], ImVec2(fc[i].x, fc[i].y + sy[i] * arm), frameCol, 2.0f);
            }

            // Title: the navigation platform's surface-operations console (same red bar as the film's title card).
            ImFont* font = ImGui::GetFont();
            const float titleSize = std::max(22.0f, h * 0.032f);
            const float subSize = std::max(12.0f, h * 0.0165f);
            const ImVec2 t0(o.x + 34.0f, o.y + 28.0f);
            {
                const float tw = std::max(font->CalcTextSizeA(titleSize, FLT_MAX, 0.0f, "领航员空间站 · 地表调度").x,
                                          ImGui::CalcTextSize("轨道实时影像   视高 0.00 km   焦点 E+000 N+000").x);
                const float bottom = t0.y + titleSize + subSize + 20.0f + 26.0f + 22.0f;
                fg->AddRectFilled(ImVec2(t0.x - 10.0f, t0.y - 10.0f), ImVec2(t0.x + tw + 34.0f, bottom),
                                  WithAlpha(IM_COL32(6, 12, 22, 170), a), 4.0f);
            }
            fg->AddRectFilled(t0, ImVec2(t0.x + 5.0f, t0.y + titleSize + subSize + 8.0f), WithAlpha(IM_COL32(236, 40, 32, 250), a));
            fg->AddText(font, titleSize, ImVec2(t0.x + 15.0f, t0.y - 2.0f), WithAlpha(IM_COL32(246, 250, 255, 255), a),
                        "领航员空间站 · 地表调度");
            fg->AddText(font, subSize, ImVec2(t0.x + 16.0f, t0.y + titleSize + 4.0f), WithAlpha(IM_COL32(190, 210, 232, 235), a),
                        "NAVIGATION PLATFORM  ·  SURFACE OPERATIONS  ·  N-017");

            // Telemetry under the title.
            const float ty = t0.y + titleSize + subSize + 20.0f;
            const std::string tele = fmt::format("轨道实时影像   视高 {:.2f} km   焦点 E{:+.0f} N{:+.0f}",
                                                 map.Altitude / 1000.0f, map.Focus.x, -map.Focus.z);
            fg->AddText(ImVec2(t0.x + 16.0f, ty), WithAlpha(kTextDim, a), tele.c_str());
            // Link-quality bars.
            const float bx = t0.x + 16.0f;
            const float by = ty + 26.0f;
            fg->AddText(ImVec2(bx, by - 2.0f), WithAlpha(kTextDim, a), "上行链路");
            const float bx0 = bx + ImGui::CalcTextSize("上行链路").x + 10.0f;
            for (int i = 0; i < 5; ++i)
            {
                const float bh = 5.0f + 2.5f * static_cast<float>(i);
                const bool lit = i < 4 || pulse > 0.5f;
                fg->AddRectFilled(ImVec2(bx0 + i * 7.0f, by + 14.0f - bh), ImVec2(bx0 + i * 7.0f + 4.0f, by + 14.0f),
                                  WithAlpha(lit ? kDoneGreen : IM_COL32(60, 80, 100, 200), a));
            }

            // Compass: where north is on screen.
            {
                const ImVec2 cc(o.x + 70.0f, by + 70.0f);
                fg->AddCircleFilled(cc, 26.0f, WithAlpha(IM_COL32(8, 16, 28, 190), a), 32);
                fg->AddCircle(cc, 26.0f, WithAlpha(kPanelBorder, a), 32, 1.4f);
                ImVec2 f{};
                ImVec2 nth{};
                glm::vec2 dir(0.0f, -1.0f);
                if (ProjectToViewport(map.Focus, viewProj, vp, f) &&
                    ProjectToViewport(map.Focus + glm::vec3(0.0f, 0.0f, -60.0f), viewProj, vp, nth))
                {
                    const glm::vec2 v(nth.x - f.x, nth.y - f.y);
                    if (glm::length(v) > 1.0e-3f)
                    {
                        dir = glm::normalize(v);
                    }
                }
                const glm::vec2 n(-dir.y, dir.x);
                const ImVec2 tip(cc.x + dir.x * 20.0f, cc.y + dir.y * 20.0f);
                fg->AddTriangleFilled(tip, ImVec2(cc.x + n.x * 6.0f, cc.y + n.y * 6.0f), ImVec2(cc.x - n.x * 6.0f, cc.y - n.y * 6.0f),
                                      WithAlpha(IM_COL32(236, 60, 48, 255), a));
                fg->AddTriangleFilled(ImVec2(cc.x - dir.x * 20.0f, cc.y - dir.y * 20.0f), ImVec2(cc.x - n.x * 6.0f, cc.y - n.y * 6.0f),
                                      ImVec2(cc.x + n.x * 6.0f, cc.y + n.y * 6.0f), WithAlpha(IM_COL32(200, 214, 230, 230), a));
                const ImVec2 nl(cc.x + dir.x * 36.0f - 4.0f, cc.y + dir.y * 36.0f - 8.0f);
                ShadowText(fg, nl, kTextMain, "N", a);
            }

            // Right column: every contract.
            const float colW = std::clamp(w * 0.25f, 260.0f, 380.0f);
            DrawContractList(fg, ImVec2(o.x + w - 30.0f - colW, o.y + 30.0f), ImVec2(o.x + w - 30.0f, o.y + h - 70.0f), haul, a);

            // Bottom-left: drivability chart.
            const float inset = std::clamp(h * 0.24f, 150.0f, 230.0f);
            DrawSurfaceInset(fg, ImVec2(o.x + 38.0f, o.y + h - 70.0f - 50.0f - inset), inset, haul, map, a);
        }

        // While the camera climbs: the uplink banner.
        void DrawUplink(ImDrawList* fg, const ImGuiViewport* vp, float alpha, float progress)
        {
            const ImVec2 c(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.42f);
            const char* line1 = "正在接入领航员空间站轨道影像";
            const char* line2 = "ORBITAL UPLINK  ·  NAVIGATION PLATFORM";
            const ImVec2 s1 = ImGui::CalcTextSize(line1);
            const ImVec2 s2 = ImGui::CalcTextSize(line2);
            const float bw = 340.0f;
            const ImVec2 p0(c.x - bw * 0.5f - 18.0f, c.y - 16.0f);
            const ImVec2 p1(c.x + bw * 0.5f + 18.0f, c.y + s1.y + s2.y + 38.0f);
            fg->AddRectFilled(p0, p1, WithAlpha(IM_COL32(8, 16, 28, 200), alpha), 4.0f);
            fg->AddRect(p0, p1, WithAlpha(kPanelBorder, alpha), 4.0f);
            fg->AddText(ImVec2(c.x - s1.x * 0.5f, c.y - 6.0f), WithAlpha(kTextMain, alpha), line1);
            fg->AddText(ImVec2(c.x - s2.x * 0.5f, c.y + s1.y), WithAlpha(kTextDim, alpha), line2);
            const float by = c.y + s1.y + s2.y + 12.0f;
            const float fill = std::clamp(progress / 0.9f, 0.0f, 1.0f);
            fg->AddRectFilled(ImVec2(c.x - bw * 0.5f, by), ImVec2(c.x + bw * 0.5f, by + 5.0f), WithAlpha(IM_COL32(28, 38, 52, 220), alpha), 2.0f);
            fg->AddRectFilled(ImVec2(c.x - bw * 0.5f, by), ImVec2(c.x - bw * 0.5f + bw * fill, by + 5.0f), WithAlpha(kTargetCyan, alpha), 2.0f);
        }
    }

    void FWanderingHud::Draw(const FHudSnapshot& snapshot) const
    {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        if (!vp || vp->Size.x <= 1.0f || vp->Size.y <= 1.0f)
        {
            return;
        }
        ImDrawList* draw = ImGui::GetBackgroundDrawList(const_cast<ImGuiViewport*>(vp));

        // 2.39:1 cinema letterbox bars during Shot mode (smoothly retracts on roam/drive).
        if (snapshot.Letterbox && snapshot.LetterboxAlpha > 0.01f && snapshot.LetterboxAspect > 1.0f)
        {
            const float currentAspect = vp->Size.x / vp->Size.y;
            if (currentAspect < snapshot.LetterboxAspect)
            {
                const float targetH = vp->Size.x / snapshot.LetterboxAspect;
                const float barH = ((vp->Size.y - targetH) * 0.5f) * std::clamp(snapshot.LetterboxAlpha, 0.0f, 1.0f);
                const ImU32 black = IM_COL32(0, 0, 0, 255);
                draw->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + barH), black);
                draw->AddRectFilled(ImVec2(vp->Pos.x, vp->Pos.y + vp->Size.y - barH),
                                    ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), black);
            }
        }

        if (!snapshot.ShowHud)
        {
            return;
        }

        ImDrawList* fg = ImGui::GetForegroundDrawList(const_cast<ImGuiViewport*>(vp));
        const float pad = 18.0f;

        glm::mat4 viewProj(1.0f);
        if (snapshot.HasCamera)
        {
            const float aspect = vp->Size.x / std::max(1.0f, vp->Size.y);
            const glm::mat4 proj = glm::perspectiveRH_NO(glm::radians(snapshot.CameraFovDeg), aspect, 0.2f, 5000.0f);
            viewProj = proj * snapshot.CameraView;
        }

        const FHaulHud& haul = snapshot.Haul;
        // The orbital map replaces the ground HUD (markers, clusters, prompts) while it is up.
        const bool mapUp = haul.Roaming && haul.ShowMap;

        // World-space SnowRunner winch anchor rings while driving.
        if (snapshot.Driving && snapshot.HasCamera && !mapUp)
        {
            for (const FWinchAnchorCandidate& cand : snapshot.WinchCandidates)
            {
                ImVec2 screenPos{};
                if (!ProjectToViewport(cand.WorldPos, viewProj, vp, screenPos))
                {
                    continue;
                }
                const bool highlight = cand.IsAttached || cand.IsSelected;
                const float radius = cand.IsAttached ? 11.0f : (cand.IsSelected ? 9.5f : 6.5f);
                const ImU32 ringCol = cand.IsAttached
                    ? IM_COL32(255, 196, 56, 250)
                    : (cand.IsSelected ? IM_COL32(115, 224, 255, 240) : IM_COL32(220, 232, 245, 165));
                fg->AddCircle(screenPos, radius, ringCol, 20, highlight ? 2.4f : 1.5f);
                fg->AddCircleFilled(screenPos, 2.5f, ringCol, 12);
                if (highlight)
                {
                    const std::string tag = fmt::format("{} {:.0f}m", cand.Label, cand.Distance);
                    fg->AddText(ImVec2(screenPos.x + radius + 5.0f, screenPos.y - 7.0f), ringCol, tag.c_str());
                }
            }
        }

        if (haul.Roaming && haul.HasTarget && !haul.TargetInRange && snapshot.HasCamera && !haul.ShowMap)
        {
            DrawObjectiveMarker(fg, vp, viewProj, snapshot.CameraView, haul);
        }

        // Top-left cinema / mode status pill.
        const char* modeLabel = "CINEMA";
        if (snapshot.ModeName == "freecam") modeLabel = "FREECAM (F9)";
        else if (snapshot.ModeName == "foot") modeLabel = "ROAM ON FOOT (FROZEN)";
        else if (snapshot.ModeName == "drive") modeLabel = "CN171-11 8x8 DRIVE";

        const std::string header = fmt::format(
            "NEXTWANDERING  |  {}  |  BEAT {}/{}  |  {:05.2f}s / {:.0f}s{}",
            modeLabel, snapshot.Beat, std::max(1, snapshot.BeatCount), snapshot.ShotTime, snapshot.ShotDuration,
            snapshot.Paused ? "  [PAUSED]" : "");
        const ImVec2 headerSize = ImGui::CalcTextSize(header.c_str());
        const ImVec2 boxMin(vp->Pos.x + pad, vp->Pos.y + pad);
        const ImVec2 boxMax(boxMin.x + headerSize.x + 22.0f, boxMin.y + headerSize.y + 14.0f);
        if (!mapUp)
        {
            fg->AddRectFilled(boxMin, boxMax, IM_COL32(10, 16, 26, 200), 4.0f);
            fg->AddRect(boxMin, boxMax, IM_COL32(82, 168, 255, 165), 4.0f);
            fg->AddText(ImVec2(boxMin.x + 11.0f, boxMin.y + 7.0f), IM_COL32(228, 240, 255, 255), header.c_str());
        }

        // Top-right: tracked contract.
        if (haul.Roaming && !mapUp)
        {
            DrawContractPanel(fg, vp, pad, haul);
        }

        // Site ring under the truck: what [T] does here.
        if (snapshot.Driving && !haul.SiteName.empty() && !mapUp)
        {
            const std::string prompt = haul.Prompt.empty() ? haul.SiteName : fmt::format("{}  ·  {}", haul.SiteName, haul.Prompt);
            const ImVec2 psz = ImGui::CalcTextSize(prompt.c_str());
            const ImVec2 p0(vp->Pos.x + (vp->Size.x - psz.x) * 0.5f - 16.0f, vp->Pos.y + vp->Size.y * 0.70f);
            const ImVec2 p1(p0.x + psz.x + 32.0f, p0.y + psz.y + 16.0f);
            DrawBox(fg, p0, p1, haul.PromptReady ? kAmber : kPanelBorder);
            fg->AddText(ImVec2(p0.x + 16.0f, p0.y + 8.0f), haul.PromptReady ? IM_COL32(255, 232, 170, 255) : kTextDim,
                        prompt.c_str());
        }

        // Foot scouting interaction banner.
        if (snapshot.NearTransporter && !mapUp)
        {
            const std::string prompt = fmt::format("按 [E] 登上 CN171-11 重型 8x8 运载车 ({:.1f} m)", snapshot.NearTransporterDist);
            const ImVec2 psz = ImGui::CalcTextSize(prompt.c_str());
            const ImVec2 p0(vp->Pos.x + (vp->Size.x - psz.x) * 0.5f - 16.0f, vp->Pos.y + vp->Size.y * 0.76f);
            fg->AddRectFilled(p0, ImVec2(p0.x + psz.x + 32.0f, p0.y + psz.y + 16.0f), IM_COL32(14, 24, 38, 220), 6.0f);
            fg->AddRect(p0, ImVec2(p0.x + psz.x + 32.0f, p0.y + psz.y + 16.0f), IM_COL32(255, 196, 72, 230), 6.0f);
            fg->AddText(ImVec2(p0.x + 16.0f, p0.y + 8.0f), IM_COL32(255, 232, 170, 255), prompt.c_str());
        }
        if (snapshot.NearBoundary && !mapUp)
        {
            const char* warn = "警告：已接近 1 km 极寒暴风雪安全作业边界";
            const ImVec2 wsz = ImGui::CalcTextSize(warn);
            const ImVec2 w0(vp->Pos.x + (vp->Size.x - wsz.x) * 0.5f, vp->Pos.y + 62.0f);
            fg->AddText(w0, IM_COL32(255, 128, 72, 255), warn);
        }

        // SnowRunner-inspired dual-corner driving cluster.
        if (snapshot.Driving && !mapUp)
        {
            // Bottom-left: Fuel + L/min burn + Flint Core integrity + Surface + Speed.
            const ImVec2 blMax(vp->Pos.x + pad + 330.0f, vp->Pos.y + vp->Size.y - 52.0f);
            const ImVec2 blMin(vp->Pos.x + pad, blMax.y - 138.0f);
            fg->AddRectFilled(blMin, blMax, IM_COL32(10, 16, 26, 208), 6.0f);
            fg->AddRect(blMin, blMax, IM_COL32(82, 168, 255, 145), 6.0f);

            const float fuelFrac = std::clamp(snapshot.FuelLiters / std::max(1.0f, snapshot.FuelCapacity), 0.0f, 1.0f);
            const std::string fuelTxt = fmt::format("FUEL  {:.0f}/{:.0f} L  ({:.1f} L/m){}",
                                                    snapshot.FuelLiters, snapshot.FuelCapacity, snapshot.FuelBurnLPerMin,
                                                    snapshot.RefuelingNow ? "  [补油中]" : "");
            fg->AddText(ImVec2(blMin.x + 12.0f, blMin.y + 10.0f),
                        snapshot.RefuelingNow ? IM_COL32(128, 255, 168, 255) : IM_COL32(228, 240, 255, 255),
                        fuelTxt.c_str());
            const ImVec2 bar0(blMin.x + 12.0f, blMin.y + 30.0f);
            const ImVec2 bar1(blMax.x - 12.0f, blMin.y + 39.0f);
            fg->AddRectFilled(bar0, bar1, IM_COL32(28, 38, 52, 220), 3.0f);
            const ImU32 fuelCol = fuelFrac < 0.2f ? IM_COL32(255, 92, 68, 240) : IM_COL32(255, 188, 66, 240);
            fg->AddRectFilled(bar0, ImVec2(bar0.x + (bar1.x - bar0.x) * fuelFrac, bar1.y), fuelCol, 3.0f);

            // Bay: what the truck carries; the bar is fragile-cargo integrity, else how full the bay is.
            const std::string items = JoinCounted(haul.BayItems);
            const std::string bayTxt = haul.HasFragile
                ? fmt::format("货舱 {}/{}  {}  易碎 {:.0f}%", haul.BayUsed, haul.BayCapacity, items, haul.FragileIntegrity)
                : fmt::format("货舱 {}/{}  {}", haul.BayUsed, haul.BayCapacity, items.empty() ? "空" : items);
            fg->AddText(ImVec2(blMin.x + 12.0f, blMin.y + 48.0f), IM_COL32(138, 224, 255, 255), bayTxt.c_str());
            const ImVec2 fbar0(blMin.x + 12.0f, blMin.y + 68.0f);
            const ImVec2 fbar1(blMax.x - 12.0f, blMin.y + 77.0f);
            fg->AddRectFilled(fbar0, fbar1, IM_COL32(28, 38, 52, 220), 3.0f);
            const float bayFrac = haul.HasFragile
                ? std::clamp(haul.FragileIntegrity / 100.0f, 0.0f, 1.0f)
                : std::clamp(static_cast<float>(haul.BayUsed) / static_cast<float>(std::max(1, haul.BayCapacity)), 0.0f, 1.0f);
            const ImU32 bayCol = haul.HasFragile ? (haul.FragileIntegrity < 40.0f ? IM_COL32(255, 92, 68, 240) : IM_COL32(78, 212, 255, 240))
                                                 : IM_COL32(150, 176, 204, 230);
            if (bayFrac > 0.01f)
            {
                fg->AddRectFilled(fbar0, ImVec2(fbar0.x + (fbar1.x - fbar0.x) * bayFrac, fbar1.y), bayCol, 3.0f);
            }

            const std::string surfTxt = fmt::format("路况: {}  |  {}", snapshot.SurfaceName, snapshot.CameraViewName);
            fg->AddText(ImVec2(blMin.x + 12.0f, blMin.y + 90.0f), IM_COL32(180, 222, 255, 255), surfTxt.c_str());
            const std::string spdTxt = fmt::format("速度: {:4.1f} km/h   RPM: {:.0f}", snapshot.SpeedKmh, snapshot.Rpm);
            fg->AddText(ImVec2(blMin.x + 12.0f, blMin.y + 111.0f), IM_COL32(205, 222, 240, 240), spdTxt.c_str());

            // Bottom-right: Transfer case gate (R N L A H) + AWD/DIFF/PARK + Winch + 8-wheel diagram.
            const ImVec2 brMax(vp->Pos.x + vp->Size.x - pad, vp->Pos.y + vp->Size.y - 52.0f);
            const ImVec2 brMin(brMax.x - 362.0f, brMax.y - 138.0f);
            fg->AddRectFilled(brMin, brMax, IM_COL32(10, 16, 26, 208), 6.0f);
            fg->AddRect(brMin, brMax, IM_COL32(82, 168, 255, 145), 6.0f);

            static constexpr const char* kGears[5] = {"R", "N", "L", "A", "H"};
            for (int i = 0; i < 5; ++i)
            {
                const bool active = (snapshot.GearCode == kGears[i]);
                const ImVec2 g0(brMin.x + 12.0f + i * 34.0f, brMin.y + 12.0f);
                const ImVec2 g1(g0.x + 28.0f, g0.y + 26.0f);
                fg->AddRectFilled(g0, g1, active ? IM_COL32(255, 174, 48, 240) : IM_COL32(26, 36, 52, 210), 4.0f);
                fg->AddText(ImVec2(g0.x + 9.0f, g0.y + 5.0f),
                            active ? IM_COL32(14, 18, 24, 255) : IM_COL32(175, 195, 218, 230), kGears[i]);
            }

            auto drawLamp = [&](float x, float y, const char* label, bool on, ImU32 onCol)
            {
                const ImVec2 p0(x, y);
                const ImVec2 p1(x + 56.0f, y + 22.0f);
                fg->AddRectFilled(p0, p1, on ? onCol : IM_COL32(24, 34, 48, 200), 4.0f);
                fg->AddText(ImVec2(x + 11.0f, y + 4.0f),
                            on ? IM_COL32(12, 18, 24, 255) : IM_COL32(140, 160, 182, 200), label);
            };
            drawLamp(brMin.x + 12.0f, brMin.y + 46.0f, "AWD", snapshot.Awd, IM_COL32(92, 216, 255, 245));
            drawLamp(brMin.x + 74.0f, brMin.y + 46.0f, "DIFF", snapshot.DiffLock, IM_COL32(255, 178, 56, 245));
            drawLamp(brMin.x + 136.0f, brMin.y + 46.0f, "PARK", snapshot.Handbrake, IM_COL32(255, 96, 80, 245));

            // Winch status readout
            const std::string winchTxt = snapshot.WinchAttached
                ? fmt::format("绞盘: {} -> {} ({:.1f}m){}", snapshot.WinchHookName, snapshot.WinchTargetLabel,
                              snapshot.WinchLength, snapshot.WinchReeling ? " [绞收]" : " [绷紧]")
                : fmt::format("绞盘: {} (射程内 {} 锚点)", snapshot.WinchHookName, snapshot.WinchCandidates.size());
            fg->AddText(ImVec2(brMin.x + 12.0f, brMin.y + 78.0f),
                        snapshot.WinchAttached ? IM_COL32(255, 210, 88, 255) : IM_COL32(165, 198, 228, 230),
                        winchTxt.c_str());

            fg->AddText(ImVec2(brMin.x + 12.0f, brMin.y + 98.0f), IM_COL32(145, 178, 210, 215),
                        "1-4:L/A/H/R  Q:AWD  X:DIFF");
            fg->AddText(ImVec2(brMin.x + 12.0f, brMin.y + 115.0f), IM_COL32(145, 178, 210, 215),
                        "F:挂钩/绞收  V:换挂点  G:脱钩  C:视角");

            // 8-wheel mini schematic (4 axles x 2 sides).
            const float cx = brMax.x - 42.0f;
            const float topY = brMin.y + 22.0f;
            fg->AddRect(ImVec2(cx - 14.0f, topY + 2.0f), ImVec2(cx + 14.0f, topY + 92.0f), IM_COL32(90, 125, 160, 160), 2.0f);
            for (int axle = 0; axle < 4; ++axle)
            {
                const float wy = topY + 7.0f + axle * 23.0f;
                for (int side = 0; side < 2; ++side)
                {
                    const int idx = axle * 2 + side;
                    const float wx = side == 0 ? (cx - 24.0f) : (cx + 15.0f);
                    const ImU32 col = WheelColorFor(snapshot.WheelSurfaces[idx], snapshot.WheelSlips[idx]);
                    fg->AddRectFilled(ImVec2(wx, wy), ImVec2(wx + 9.0f, wy + 16.0f), col, 2.0f);
                }
            }
        }

        // Finale space-station title card (fades in during Beat 10, t = 49..54s).
        if (snapshot.ModeName == "shot" && snapshot.StationTitleAlpha > 0.02f)
        {
            const uint8_t a = static_cast<uint8_t>(std::clamp(snapshot.StationTitleAlpha, 0.0f, 1.0f) * 252.0f);
            const float baseX = vp->Pos.x + vp->Size.x * 0.068f;
            const float baseY = vp->Pos.y + vp->Size.y * 0.665f;
            ImFont* font = ImGui::GetFont();
            const float titleSize = std::max(30.0f, vp->Size.y * 0.048f);
            const float subSize = std::max(13.5f, vp->Size.y * 0.0195f);
            fg->AddRectFilled(ImVec2(baseX, baseY), ImVec2(baseX + 6.5f, baseY + titleSize + subSize + 12.0f),
                              IM_COL32(236, 40, 32, a), 1.0f);
            fg->AddText(font, titleSize, ImVec2(baseX + 18.0f, baseY - 2.0f),
                        IM_COL32(246, 250, 255, a), "领航员国际空间站");
            fg->AddText(font, subSize, ImVec2(baseX + 19.0f, baseY + titleSize + 6.0f),
                        IM_COL32(204, 218, 236, a), "THE NAVIGATION PLATFORM INTERNATIONAL SPACE STATION");
        }

        if (mapUp && snapshot.HasCamera)
        {
            if (snapshot.Map.Overlay > 0.01f)
            {
                DrawOrbitalMap(fg, vp, viewProj, haul, snapshot.Map);
            }
            if (snapshot.Map.Transit > 0.01f)
            {
                DrawUplink(fg, vp, snapshot.Map.Transit, snapshot.Map.Progress);
            }
        }

        // Bottom hint strip.
        const char* hint = "[Space] 暂停   [Left/Right] ±1s   [1-9] 跳节拍   [Tab] 定格下车勘路   [F9] 调镜";
        if (snapshot.ModeName == "freecam")
        {
            hint = "[WASD/QE] 移动   [右键] 视角   [滚轮] 速度   [K] 记录关键帧到SCAD   [F9] 返回镜头";
        }
        else if (snapshot.ModeName == "foot")
        {
            hint = "[WASD] 慢跑   [Ctrl] 慢走   [Shift] 冲刺   [Space] 跳跃   [E] 上车驾驶   [J] 切换合同   [M] 全图   [Tab] 无损返回镜头";
        }
        else if (snapshot.ModeName == "drive")
        {
            hint = "[WASD] 驾驶   [T] 装卸货   [B] 呼叫救援   [J] 切换合同   [M] 全图   [E] 下车   [Tab] 无损回轨";
        }
        if (mapUp && snapshot.Map.Overlay > 0.3f)
        {
            hint = "[WASD/左键拖动] 平移   [Q/E/右键拖动] 旋转俯仰   [滚轮] 缩放   [Shift] 加速   [J] 切换合同   [M] 返回地面";
        }
        const ImVec2 hintSize = ImGui::CalcTextSize(hint);
        const ImVec2 hintPos(vp->Pos.x + (vp->Size.x - hintSize.x) * 0.5f, vp->Pos.y + vp->Size.y - 34.0f);
        fg->AddRectFilled(ImVec2(hintPos.x - 12.0f, hintPos.y - 5.0f),
                          ImVec2(hintPos.x + hintSize.x + 12.0f, hintPos.y + hintSize.y + 5.0f),
                          IM_COL32(10, 16, 26, 175), 4.0f);
        fg->AddText(hintPos, IM_COL32(195, 215, 238, 235), hint);

        if (!snapshot.LiveError.empty())
        {
            const std::string errText = "SCAD ERROR: " + snapshot.LiveError;
            fg->AddText(ImVec2(vp->Pos.x + pad, boxMax.y + 10.0f), IM_COL32(255, 110, 90, 255), errText.c_str());
        }
        else if (!snapshot.Toast.empty())
        {
            // Dark backing so it reads over snow; above the hint strip while the map covers the top-left.
            const ImVec2 tsz = ImGui::CalcTextSize(snapshot.Toast.c_str());
            const ImVec2 t0 = haul.ShowMap
                ? ImVec2(vp->Pos.x + (vp->Size.x - tsz.x) * 0.5f, vp->Pos.y + vp->Size.y - 72.0f - tsz.y)
                : ImVec2(vp->Pos.x + pad + 2.0f, boxMax.y + 12.0f);
            fg->AddRectFilled(ImVec2(t0.x - 10.0f, t0.y - 6.0f), ImVec2(t0.x + tsz.x + 10.0f, t0.y + tsz.y + 6.0f),
                              IM_COL32(10, 16, 26, 200), 4.0f);
            fg->AddText(t0, IM_COL32(150, 228, 255, 255), snapshot.Toast.c_str());
        }
    }
}
