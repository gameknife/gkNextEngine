#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"

#include <algorithm>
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

        // World-space SnowRunner winch anchor rings & Relay Pad objective beacon while driving.
        if (snapshot.Driving)
        {
            const float aspect = vp->Size.x / std::max(1.0f, vp->Size.y);
            const glm::mat4 proj = glm::perspectiveRH_NO(glm::radians(snapshot.CameraFovDeg), aspect, 0.2f, 5000.0f);
            const glm::mat4 viewProj = proj * snapshot.CameraView;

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

            if (!snapshot.RelayDelivered)
            {
                ImVec2 relayScr{};
                if (ProjectToViewport(snapshot.RelayMarkerWorldPos, viewProj, vp, relayScr))
                {
                    const ImU32 cyan = IM_COL32(92, 224, 255, 235);
                    fg->AddQuad(ImVec2(relayScr.x, relayScr.y - 9.0f), ImVec2(relayScr.x + 9.0f, relayScr.y),
                                ImVec2(relayScr.x, relayScr.y + 9.0f), ImVec2(relayScr.x - 9.0f, relayScr.y), cyan, 2.0f);
                    const std::string lbl = fmt::format("3号火石中继台 {:.0f}m", snapshot.DistanceToRelay);
                    fg->AddText(ImVec2(relayScr.x + 13.0f, relayScr.y - 7.0f), cyan, lbl.c_str());
                }
            }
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
        fg->AddRectFilled(boxMin, boxMax, IM_COL32(10, 16, 26, 200), 4.0f);
        fg->AddRect(boxMin, boxMax, IM_COL32(82, 168, 255, 165), 4.0f);
        fg->AddText(ImVec2(boxMin.x + 11.0f, boxMin.y + 7.0f), IM_COL32(228, 240, 255, 255), header.c_str());

        // Top-right mission objective pill when driving or roaming.
        if (snapshot.Driving)
        {
            const std::string missionTxt = snapshot.RelayDelivered
                ? fmt::format("火石已送达 3 号中继台！ 用时 {:.1f}s | 完好度 {:.0f}%",
                              snapshot.MissionElapsedSeconds, snapshot.FlintIntegrity)
                : fmt::format("目标: 运送火石至 3 号中继台 ({:.0f} m)", snapshot.DistanceToRelay);
            const ImVec2 msz = ImGui::CalcTextSize(missionTxt.c_str());
            const ImVec2 mMax(vp->Pos.x + vp->Size.x - pad, vp->Pos.y + pad + msz.y + 14.0f);
            const ImVec2 mMin(mMax.x - msz.x - 24.0f, vp->Pos.y + pad);
            const ImU32 borderCol = snapshot.RelayDelivered ? IM_COL32(96, 245, 160, 235) : IM_COL32(92, 212, 255, 185);
            fg->AddRectFilled(mMin, mMax, IM_COL32(10, 16, 26, 200), 4.0f);
            fg->AddRect(mMin, mMax, borderCol, 4.0f);
            fg->AddText(ImVec2(mMin.x + 12.0f, mMin.y + 7.0f),
                        snapshot.RelayDelivered ? IM_COL32(150, 255, 196, 255) : IM_COL32(215, 242, 255, 255),
                        missionTxt.c_str());
        }

        // Foot scouting interaction banner.
        if (snapshot.NearTransporter)
        {
            const std::string prompt = fmt::format("按 [E] 登上 CN171-11 重型 8x8 运载车 ({:.1f} m)", snapshot.NearTransporterDist);
            const ImVec2 psz = ImGui::CalcTextSize(prompt.c_str());
            const ImVec2 p0(vp->Pos.x + (vp->Size.x - psz.x) * 0.5f - 16.0f, vp->Pos.y + vp->Size.y * 0.76f);
            fg->AddRectFilled(p0, ImVec2(p0.x + psz.x + 32.0f, p0.y + psz.y + 16.0f), IM_COL32(14, 24, 38, 220), 6.0f);
            fg->AddRect(p0, ImVec2(p0.x + psz.x + 32.0f, p0.y + psz.y + 16.0f), IM_COL32(255, 196, 72, 230), 6.0f);
            fg->AddText(ImVec2(p0.x + 16.0f, p0.y + 8.0f), IM_COL32(255, 232, 170, 255), prompt.c_str());
        }
        if (snapshot.NearBoundary)
        {
            const char* warn = "警告：已接近 1 km 极寒暴风雪安全作业边界";
            const ImVec2 wsz = ImGui::CalcTextSize(warn);
            const ImVec2 w0(vp->Pos.x + (vp->Size.x - wsz.x) * 0.5f, vp->Pos.y + 62.0f);
            fg->AddText(w0, IM_COL32(255, 128, 72, 255), warn);
        }

        // SnowRunner-inspired dual-corner driving cluster.
        if (snapshot.Driving)
        {
            // Bottom-left: Fuel + L/min burn + Flint Core integrity + Surface + Speed.
            const ImVec2 blMax(vp->Pos.x + pad + 278.0f, vp->Pos.y + vp->Size.y - 52.0f);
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

            const float flintFrac = std::clamp(snapshot.FlintIntegrity / 100.0f, 0.0f, 1.0f);
            const std::string flintTxt = fmt::format("火石抗震完好度  {:.0f}%", snapshot.FlintIntegrity);
            fg->AddText(ImVec2(blMin.x + 12.0f, blMin.y + 48.0f), IM_COL32(138, 224, 255, 255), flintTxt.c_str());
            const ImVec2 fbar0(blMin.x + 12.0f, blMin.y + 68.0f);
            const ImVec2 fbar1(blMax.x - 12.0f, blMin.y + 77.0f);
            fg->AddRectFilled(fbar0, fbar1, IM_COL32(28, 38, 52, 220), 3.0f);
            fg->AddRectFilled(fbar0, ImVec2(fbar0.x + (fbar1.x - fbar0.x) * flintFrac, fbar1.y),
                              IM_COL32(78, 212, 255, 240), 3.0f);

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

        // Bottom hint strip.
        const char* hint = "[Space] 暂停   [Left/Right] ±1s   [1-9] 跳节拍   [Tab] 定格下车勘路   [F9] 调镜";
        if (snapshot.ModeName == "freecam")
        {
            hint = "[WASD/QE] 移动   [右键] 视角   [滚轮] 速度   [K] 记录关键帧到SCAD   [F9] 返回镜头";
        }
        else if (snapshot.ModeName == "foot")
        {
            hint = "[WASD] 行走   [Shift] 急行   [Space] 跳跃   [右键] 视角   [E] 上车驾驶   [Tab] 无损返回镜头";
        }
        else if (snapshot.ModeName == "drive")
        {
            hint = "[WASD] 驾驶   [1-4] 分动箱   [Q] AWD   [X] 差速锁   [F/V/G] 绞盘   [C] 视角   [Tab] 无损回轨";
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
            fg->AddText(ImVec2(vp->Pos.x + pad, boxMax.y + 10.0f), IM_COL32(120, 220, 255, 255), snapshot.Toast.c_str());
        }
    }
}
