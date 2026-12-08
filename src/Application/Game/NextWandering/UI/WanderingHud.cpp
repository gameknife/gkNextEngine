#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"

#include "Application/Game/NextWandering/UI/CinemaHud.hpp"
#include "Application/Game/NextWandering/UI/GroundHud.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <utility>
#include <fmt/format.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

namespace NextWandering
{
    FHudActions FWanderingHud::Draw(const FHudSnapshot& snapshot)
    {
        FHudActions actions{};
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        if (!vp || vp->Size.x <= 1.0f || vp->Size.y <= 1.0f)
        {
            return actions;
        }
        const float dt = ImGui::GetIO().DeltaTime;
        Ui::BeginFrame(vp);
        anim_.BeginFrame(dt);
        notices_.Update(dt);
        ImDrawList* draw = ImGui::GetBackgroundDrawList(const_cast<ImGuiViewport*>(vp));

        // 2.39:1 cinema letterbox bars during Shot mode (smoothly retracts on roam/drive).
        float barH = 0.0f;
        if (snapshot.Letterbox && snapshot.LetterboxAlpha > 0.01f && snapshot.LetterboxAspect > 1.0f)
        {
            const float currentAspect = vp->Size.x / vp->Size.y;
            if (currentAspect < snapshot.LetterboxAspect)
            {
                const float targetH = vp->Size.x / snapshot.LetterboxAspect;
                barH = ((vp->Size.y - targetH) * 0.5f) * std::clamp(snapshot.LetterboxAlpha, 0.0f, 1.0f);
                const ImU32 black = IM_COL32(0, 0, 0, 255);
                draw->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + barH), black);
                draw->AddRectFilled(ImVec2(vp->Pos.x, vp->Pos.y + vp->Size.y - barH),
                                    ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), black);
            }
        }

        if (!snapshot.ShowHud)
        {
            return actions;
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
        if (snapshot.DebugHud)
        {
            fg->AddRectFilled(boxMin, boxMax, IM_COL32(10, 16, 26, 200), 4.0f);
            fg->AddRect(boxMin, boxMax, IM_COL32(82, 168, 255, 165), 4.0f);
            fg->AddText(ImVec2(boxMin.x + 11.0f, boxMin.y + 7.0f), IM_COL32(228, 240, 255, 255), header.c_str());
        }

        // Driving / on-foot HUD (tracker, compass, vehicle, cluster, prompts); the map replaces it.
        if (haul.Roaming && !mapUp)
        {
            Ui::DrawGroundHud(fg, vp, snapshot, viewProj, anim_);
        }

        if (snapshot.ModeName == "shot")
        {
            Ui::DrawCinemaHud(fg, vp, snapshot, barH, anim_);
        }
        else if (snapshot.ModeName == "freecam")
        {
            Ui::DrawFreeCamHints(fg, vp, 1.0f);
        }

        if (mapUp && snapshot.HasCamera)
        {
            console_.Draw(vp, snapshot, viewProj, anim_, actions);
            if (snapshot.Map.Transit > 0.01f)
            {
                Ui::FMapConsole::DrawUplink(fg, vp, snapshot.Map.Transit, snapshot.Map.Progress);
            }
        }

        if (!snapshot.LiveError.empty())
        {
            const std::string errText = "SCAD 错误：" + snapshot.LiveError;
            const ImVec2 es = Ui::Measure(Ui::EFont::Bold, errText);
            const ImVec2 e0(vp->Pos.x + (vp->Size.x - es.x) * 0.5f - Ui::Px(24.0f), vp->Pos.y + Ui::Px(18.0f));
            Ui::HazardBanner(fg, e0, ImVec2(e0.x + es.x + Ui::Px(48.0f), e0.y + es.y + Ui::Px(22.0f)), errText, Ui::Col::Danger, 1.0f);
        }
        const float controls = anim_.Fade("controls", snapshot.ShowControls && haul.Roaming && !mapUp, 0.15f, 0.15f);
        Ui::DrawControlsOverlay(fg, vp, snapshot, controls);
        notices_.Draw(fg, vp, 1.0f, mapUp ? console_.RightInset() : 0.0f);
        return actions;
    }
}
