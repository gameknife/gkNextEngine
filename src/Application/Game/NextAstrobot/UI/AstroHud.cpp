#include "Application/Game/NextAstrobot/UI/AstroHud.hpp"

#include <algorithm>

#include <fmt/format.h>
#include <imgui.h>

namespace NextAstrobot::AstroHud
{
    namespace
    {
        constexpr ImU32 kInk = IM_COL32(250, 250, 252, 235);
        constexpr ImU32 kShadow = IM_COL32(10, 12, 20, 190);
        constexpr ImU32 kAccent = IM_COL32(88, 172, 255, 250);

        std::string FormatClock(double seconds)
        {
            const int total = static_cast<int>(seconds);
            return fmt::format("{:02d}:{:02d}", total / 60, total % 60);
        }

        void ShadowText(ImDrawList& drawList, const ImVec2& position, ImU32 color, const char* text, float scale)
        {
            const float fontSize = ImGui::GetFontSize() * scale;
            ImFont* font = ImGui::GetFont();
            drawList.AddText(font, fontSize, ImVec2(position.x + 2.0f, position.y + 2.0f), kShadow, text);
            drawList.AddText(font, fontSize, position, color, text);
        }

        void DrawCentered(ImDrawList& drawList, const ImVec2& screen, float y, ImU32 color, const std::string& text,
                          float scale)
        {
            const float fontSize = ImGui::GetFontSize() * scale;
            const ImVec2 size = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str());
            ShadowText(drawList, ImVec2((screen.x - size.x) * 0.5f, y), color, text.c_str(), scale);
        }

        void DrawPlayingHud(ImDrawList& drawList, const ImVec2& screen, const FHudContext& context)
        {
            const FRunStats& stats = *context.stats;
            const float unit = std::min(screen.x / 1600.0f, screen.y / 900.0f);
            const float scale = unit / ImGui::GetFontSize();
            constexpr ImU32 navy = IM_COL32(8, 23, 60, 195);
            auto pill = [&](float x, float width, ImU32 accent, const std::string& label)
            {
                drawList.AddRectFilled({x, 30 * unit}, {x + width * unit, 86 * unit}, navy, 28 * unit);
                drawList.AddCircleFilled({x + 27 * unit, 58 * unit}, 10 * unit, accent);
                ShadowText(drawList, {x + 48 * unit, 44 * unit}, kInk, label.c_str(), 26 * scale);
            };
            pill(36 * unit, 135, IM_COL32(255, 207, 44, 255), fmt::format("{:03}", stats.coins));
            pill(181 * unit, 188, IM_COL32(89, 230, 255, 255), fmt::format("拼图  {}/{}", stats.puzzles, stats.puzzlesTotal));
            pill(379 * unit, 188, IM_COL32(255, 120, 178, 255), fmt::format("救援  {}/{}", stats.rescued, stats.rescuedTotal));
            pill(screen.x - 190 * unit, 154, kInk, FormatClock(stats.elapsedSeconds));

            if (!context.toast.empty() && context.toastAlpha > 0.01f)
            {
                const auto alpha = static_cast<int>(std::clamp(context.toastAlpha, 0.0f, 1.0f) * 255.0f);
                DrawCentered(drawList, screen, screen.y * 0.30f, IM_COL32(255, 226, 120, alpha), context.toast, 1.8f);
            }
        }

        void DrawResult(ImDrawList& drawList, const ImVec2& screen, const FHudContext& context)
        {
            drawList.AddRectFilled(ImVec2(0.0f, 0.0f), screen, IM_COL32(8, 10, 18, 195));
            const FRunStats& stats = *context.stats;
            const bool finished = context.nextLevelName.empty();
            float y = screen.y * 0.20f;
            DrawCentered(drawList, screen, y, kAccent, finished ? "RUN COMPLETE" : "LEVEL COMPLETE", 3.0f);
            y += 44.0f;
            DrawCentered(drawList, screen, y, kInk,
                         fmt::format("{}   ({} / {})", context.levelName, context.levelIndex + 1,
                                     context.levelCount),
                         1.4f);
            y += 44.0f;
            DrawCentered(drawList, screen, y, kInk, fmt::format("Coins      {} / {}", stats.coins, stats.coinsTotal),
                         1.6f);
            y += 36.0f;
            DrawCentered(drawList, screen, y, kInk,
                         fmt::format("Puzzles    {} / {}", stats.puzzles, stats.puzzlesTotal), 1.6f);
            y += 36.0f;
            DrawCentered(drawList, screen, y, kInk,
                         fmt::format("Rescued    {} / {}", stats.rescued, stats.rescuedTotal), 1.6f);
            y += 36.0f;
            DrawCentered(drawList, screen, y, kInk, fmt::format("Deaths     {}", stats.deaths), 1.6f);
            y += 36.0f;
            DrawCentered(drawList, screen, y, kInk, fmt::format("Time       {}", FormatClock(stats.elapsedSeconds)),
                         1.6f);
            y += 46.0f;
            // The campaign line only means anything once more than one level is behind us.
            if (finished && context.campaign != nullptr && context.levelCount > 1)
            {
                const FRunStats& total = *context.campaign;
                DrawCentered(drawList, screen, y, kAccent,
                             fmt::format("Campaign   {} coins   {} puzzles   {} rescued   {} deaths   {}",
                                         total.coins, total.puzzles, total.rescued, total.deaths,
                                         FormatClock(total.elapsedSeconds)),
                             1.4f);
                y += 46.0f;
            }
            if (finished)
            {
                DrawCentered(drawList, screen, y, kInk, "[R] Replay      [Space / (X)] Start over      [Esc] Quit", 1.3f);
            }
            else
            {
                DrawCentered(drawList, screen, y, kAccent,
                             fmt::format("[Space / (X)] Next: {}", context.nextLevelName), 1.6f);
                y += 34.0f;
                DrawCentered(drawList, screen, y, kInk, "[R] Replay      [Esc] Quit", 1.3f);
            }
        }
    }

    bool Draw(const FHudContext& context)
    {
        if (!context.stats)
        {
            return false;
        }

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        if (!drawList)
        {
            return false;
        }
        const ImVec2 screen = ImGui::GetIO().DisplaySize;

        switch (context.state)
        {
        case ELevelState::Title:
        {
            const float unit = std::min(screen.x / 1600.0f, screen.y / 900.0f);
            const float x = screen.x * 0.08f;
            const float y = screen.y * 0.33f;
            const float scale = unit / ImGui::GetFontSize();
            constexpr ImU32 navy = IM_COL32(8, 23, 60, 242);
            constexpr ImU32 cyan = IM_COL32(70, 232, 255, 255);
            drawList->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(screen.x * 0.64f, screen.y),
                                              navy, 0, 0, navy);
            ShadowText(*drawList, {x, y}, cyan, fmt::format("WORLD   {:02}   /   {:02}", context.levelIndex + 1,
                       context.levelCount).c_str(), 26 * scale);
            ShadowText(*drawList, {x, y + 45 * unit}, kInk, context.levelName.c_str(), 78 * scale);
            const float buttonY = y + 182 * unit;
            drawList->AddRectFilled({x, buttonY}, {x + 338 * unit, buttonY + 64 * unit}, cyan, 32 * unit);
            drawList->AddText(ImGui::GetFont(), 26 * unit, {x + 30 * unit, buttonY + 18 * unit}, navy,
                              "开始冒险    SPACE / (X)");
            ShadowText(*drawList, {x, y + 283 * unit}, kInk, "WASD / 摇杆  移动      空格  跳跃 · 空中再按悬浮", 21 * scale);
            ShadowText(*drawList, {x, y + 318 * unit}, kInk, "X / 方块键  连击 · 空中踢", 21 * scale);
            break;
        }
        case ELevelState::Intro:
            DrawCentered(*drawList, screen, screen.y * 0.88f, kInk, "Press any key / (X) to skip", 1.2f);
            break;
        case ELevelState::Paused:
            drawList->AddRectFilled(ImVec2(0.0f, 0.0f), screen, IM_COL32(8, 10, 18, 150));
            DrawCentered(*drawList, screen, screen.y * 0.42f, kAccent, "PAUSED", 3.0f);
            DrawCentered(*drawList, screen, screen.y * 0.54f, kInk, "[Esc / Start] Resume", 1.4f);
            break;
        case ELevelState::Result:
            DrawResult(*drawList, screen, context);
            break;
        case ELevelState::Playing:
        case ELevelState::Dead:
        case ELevelState::Goal:
            DrawPlayingHud(*drawList, screen, context);
            if (context.deathFade > 0.001f)
            {
                const auto alpha = static_cast<int>(std::clamp(context.deathFade, 0.0f, 1.0f) * 255.0f);
                drawList->AddRectFilled(ImVec2(0.0f, 0.0f), screen, IM_COL32(0, 0, 0, alpha));
            }
            if (context.state == ELevelState::Goal)
            {
                DrawCentered(*drawList, screen, screen.y * 0.40f, kAccent, "GOAL!", 3.2f);
            }
            break;
        }

        if (context.showDebug)
        {
            ImGui::SetNextWindowPos(ImVec2(screen.x - 300.0f, 90.0f), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(280.0f, 0.0f), ImGuiCond_FirstUseEver);
            if (ImGui::Begin("Astro Debug", nullptr, ImGuiWindowFlags_NoFocusOnAppearing))
            {
                ImGui::Text("state       %s", LevelStateName(context.state));
                ImGui::Text("locomotion  %s", context.locomotion.c_str());
                ImGui::Text("position    %.2f %.2f %.2f", context.playerX, context.playerY, context.playerZ);
                ImGui::Text("onGround    %s", context.onGround ? "yes" : "no");
                ImGui::Text("checkpoint  %d", context.checkpoint);
                ImGui::Text("mechanisms  %d", context.mechanismCount);
                ImGui::Text("enemies     %d", context.enemiesAlive);
            }
            ImGui::End();
        }
        return false;
    }
}
