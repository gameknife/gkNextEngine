#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"

#include <algorithm>
#include <fmt/format.h>
#include <imgui.h>

namespace NextWandering
{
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

        // Top-left cinema status pill.
        const std::string header = fmt::format(
            "NEXTWANDERING  |  {}  |  BEAT {}/9  |  {:05.2f}s / {:.0f}s{}",
            snapshot.ModeName == "shot" ? "CINEMA" : (snapshot.ModeName == "freecam" ? "FREECAM (F9)" : snapshot.ModeName),
            snapshot.Beat, snapshot.ShotTime, snapshot.ShotDuration,
            snapshot.Paused ? "  [PAUSED]" : "");
        const ImVec2 headerSize = ImGui::CalcTextSize(header.c_str());
        const ImVec2 boxMin(vp->Pos.x + pad, vp->Pos.y + pad);
        const ImVec2 boxMax(boxMin.x + headerSize.x + 22.0f, boxMin.y + headerSize.y + 14.0f);
        fg->AddRectFilled(boxMin, boxMax, IM_COL32(10, 16, 26, 195), 4.0f);
        fg->AddRect(boxMin, boxMax, IM_COL32(82, 168, 255, 160), 4.0f);
        fg->AddText(ImVec2(boxMin.x + 11.0f, boxMin.y + 7.0f), IM_COL32(228, 240, 255, 255), header.c_str());

        // Bottom hint strip.
        const char* hint = snapshot.ModeName == "freecam"
            ? "[WASD/QE] 移动   [右键] 视角   [滚轮] 速度   [K] 记录关键帧到SCAD   [F9] 返回镜头"
            : "[Space] 暂停   [Left/Right] ±1s   [1-9] 跳节拍   [F9] 自由调镜   [H] 显隐HUD";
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
