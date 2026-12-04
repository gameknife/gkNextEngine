#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"

#include <algorithm>
#include <fmt/format.h>
#include <imgui.h>

namespace NextWandering
{
    namespace
    {
        ImU32 WheelColorFor(ESurfaceType surface, float slip)
        {
            if (slip > 1.25f)
            {
                return IM_COL32(255, 118, 66, 240); // Heavy wheelspin
            }
            switch (surface)
            {
            case ESurfaceType::DeepSnow:   return IM_COL32(130, 210, 255, 240);
            case ESurfaceType::BlackIce:   return IM_COL32(160, 140, 255, 240);
            case ESurfaceType::ShallowSnow:return IM_COL32(195, 215, 232, 220);
            case ESurfaceType::PackedRoad:
            default:                       return IM_COL32(120, 224, 156, 230);
            }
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

        // Top-left cinema / mode status pill.
        const char* modeLabel = "CINEMA";
        if (snapshot.ModeName == "freecam") modeLabel = "FREECAM (F9)";
        else if (snapshot.ModeName == "foot") modeLabel = "ROAM ON FOOT (FROZEN)";
        else if (snapshot.ModeName == "drive") modeLabel = "CN171-11 8x8 DRIVE";

        const std::string header = fmt::format(
            "NEXTWANDERING  |  {}  |  BEAT {}/9  |  {:05.2f}s / {:.0f}s{}",
            modeLabel, snapshot.Beat, snapshot.ShotTime, snapshot.ShotDuration,
            snapshot.Paused ? "  [PAUSED]" : "");
        const ImVec2 headerSize = ImGui::CalcTextSize(header.c_str());
        const ImVec2 boxMin(vp->Pos.x + pad, vp->Pos.y + pad);
        const ImVec2 boxMax(boxMin.x + headerSize.x + 22.0f, boxMin.y + headerSize.y + 14.0f);
        fg->AddRectFilled(boxMin, boxMax, IM_COL32(10, 16, 26, 200), 4.0f);
        fg->AddRect(boxMin, boxMax, IM_COL32(82, 168, 255, 165), 4.0f);
        fg->AddText(ImVec2(boxMin.x + 11.0f, boxMin.y + 7.0f), IM_COL32(228, 240, 255, 255), header.c_str());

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
            // Bottom-left: Fuel, real-time burn rate (L/min), dominant arctic surface.
            const ImVec2 blMin(vp->Pos.x + pad, vp->Pos.y + vp->Size.y - 148.0f);
            const ImVec2 blMax(blMin.x + 258.0f, blMin.y + 96.0f);
            fg->AddRectFilled(blMin, blMax, IM_COL32(10, 16, 26, 205), 6.0f);
            fg->AddRect(blMin, blMax, IM_COL32(82, 168, 255, 145), 6.0f);

            const float fuelFrac = std::clamp(snapshot.FuelLiters / std::max(1.0f, snapshot.FuelCapacity), 0.0f, 1.0f);
            const std::string fuelTxt = fmt::format("FUEL  {:.0f} / {:.0f} L   ({:.1f} L/min)",
                                                    snapshot.FuelLiters, snapshot.FuelCapacity, snapshot.FuelBurnLPerMin);
            fg->AddText(ImVec2(blMin.x + 12.0f, blMin.y + 10.0f), IM_COL32(228, 240, 255, 255), fuelTxt.c_str());
            const ImVec2 bar0(blMin.x + 12.0f, blMin.y + 34.0f);
            const ImVec2 bar1(blMax.x - 12.0f, blMin.y + 44.0f);
            fg->AddRectFilled(bar0, bar1, IM_COL32(28, 38, 52, 220), 3.0f);
            const ImU32 fuelCol = fuelFrac < 0.2f ? IM_COL32(255, 92, 68, 240) : IM_COL32(255, 188, 66, 240);
            fg->AddRectFilled(bar0, ImVec2(bar0.x + (bar1.x - bar0.x) * fuelFrac, bar1.y), fuelCol, 3.0f);

            const std::string surfTxt = fmt::format("路况: {}   |   {}", snapshot.SurfaceName, snapshot.CameraViewName);
            fg->AddText(ImVec2(blMin.x + 12.0f, blMin.y + 56.0f), IM_COL32(168, 218, 255, 255), surfTxt.c_str());
            const std::string spdTxt = fmt::format("速度: {:4.1f} km/h   RPM: {:.0f}", snapshot.SpeedKmh, snapshot.Rpm);
            fg->AddText(ImVec2(blMin.x + 12.0f, blMin.y + 74.0f), IM_COL32(205, 222, 240, 240), spdTxt.c_str());

            // Bottom-right: Transfer case gate (R N L A H) + AWD / DIFF / HAND + 8-wheel status diagram.
            const ImVec2 brMax(vp->Pos.x + vp->Size.x - pad, vp->Pos.y + vp->Size.y - 52.0f);
            const ImVec2 brMin(brMax.x - 280.0f, brMax.y - 122.0f);
            fg->AddRectFilled(brMin, brMax, IM_COL32(10, 16, 26, 205), 6.0f);
            fg->AddRect(brMin, brMax, IM_COL32(82, 168, 255, 145), 6.0f);

            static constexpr const char* kGears[5] = {"R", "N", "L", "A", "H"};
            for (int i = 0; i < 5; ++i)
            {
                const bool active = (snapshot.GearCode == kGears[i]);
                const ImVec2 g0(brMin.x + 12.0f + i * 32.0f, brMin.y + 12.0f);
                const ImVec2 g1(g0.x + 26.0f, g0.y + 26.0f);
                fg->AddRectFilled(g0, g1, active ? IM_COL32(255, 174, 48, 240) : IM_COL32(26, 36, 52, 210), 4.0f);
                fg->AddText(ImVec2(g0.x + 9.0f, g0.y + 5.0f),
                            active ? IM_COL32(14, 18, 24, 255) : IM_COL32(175, 195, 218, 230), kGears[i]);
            }

            auto drawLamp = [&](float x, float y, const char* label, bool on, ImU32 onCol)
            {
                const ImVec2 p0(x, y);
                const ImVec2 p1(x + 52.0f, y + 22.0f);
                fg->AddRectFilled(p0, p1, on ? onCol : IM_COL32(24, 34, 48, 200), 4.0f);
                fg->AddText(ImVec2(x + 9.0f, y + 4.0f),
                            on ? IM_COL32(12, 18, 24, 255) : IM_COL32(140, 160, 182, 200), label);
            };
            drawLamp(brMin.x + 12.0f, brMin.y + 48.0f, "AWD", snapshot.Awd, IM_COL32(92, 216, 255, 245));
            drawLamp(brMin.x + 70.0f, brMin.y + 48.0f, "DIFF", snapshot.DiffLock, IM_COL32(255, 178, 56, 245));
            drawLamp(brMin.x + 128.0f, brMin.y + 48.0f, "PARK", snapshot.Handbrake, IM_COL32(255, 96, 80, 245));

            fg->AddText(ImVec2(brMin.x + 12.0f, brMin.y + 82.0f), IM_COL32(150, 185, 218, 220),
                        "1:L  2:A  3:H  4:R  Q:AWD  X:DIFF");
            fg->AddText(ImVec2(brMin.x + 12.0f, brMin.y + 99.0f), IM_COL32(150, 185, 218, 220),
                        "C:视角  Space:手刹  R:救援扶正");

            // 8-wheel mini schematic (4 axles x 2 sides) showing surface & slip color.
            const float cx = brMax.x - 42.0f;
            const float topY = brMin.y + 18.0f;
            fg->AddRect(ImVec2(cx - 14.0f, topY + 2.0f), ImVec2(cx + 14.0f, topY + 84.0f), IM_COL32(90, 125, 160, 160), 2.0f);
            for (int axle = 0; axle < 4; ++axle)
            {
                const float wy = topY + 6.0f + axle * 22.0f;
                for (int side = 0; side < 2; ++side)
                {
                    const int idx = axle * 2 + side;
                    const float wx = side == 0 ? (cx - 24.0f) : (cx + 15.0f);
                    const ImU32 col = WheelColorFor(snapshot.WheelSurfaces[idx], snapshot.WheelSlips[idx]);
                    fg->AddRectFilled(ImVec2(wx, wy), ImVec2(wx + 9.0f, wy + 15.0f), col, 2.0f);
                }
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
            hint = "[WASD] 行走   [Shift] 急行   [Space] 跳跃   [右键] 视角   [E] 上车驾驶   [Tab] 无损返回镜头";
        }
        else if (snapshot.ModeName == "drive")
        {
            hint = "[WASD] 驾驶   [1-4] 分动箱 L/A/H/R   [Q] AWD   [X] 差速锁   [C] 视角   [E] 下车   [Tab] 无损返回镜头";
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
