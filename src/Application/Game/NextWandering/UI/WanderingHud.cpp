#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
#include "Application/Game/NextWandering/UI/WanderingHud.hpp"

#include "Application/Game/NextWandering/UI/CinemaHud.hpp"
#include "Application/Game/NextWandering/UI/GroundHud.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"

#include <ThirdParty/fontawesome/IconsFontAwesome6.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <utility>
#include <fmt/format.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

namespace NextWandering
{
    namespace
    {
        using namespace Ui;
        using FClock = std::chrono::steady_clock;

        // The startup card is drawn from a plain function pointer (warm-up frames included), so its
        // timeline lives here rather than in the game instance.
        struct FSplashTimeline
        {
            FClock::time_point Start{};
            bool Started = false;
            bool Ready = false;
            bool Instant = false;     // validation runs: straight to the menu
            FClock::time_point ReadyAt{};
            bool Skip = false;
            std::array<FSplashCredit, 3> Credits{{{"Codex"}, {"Claude Code"}, {"Antigravity"}}};
        };
        FSplashTimeline GSplash;

        constexpr float splashHold = 3.6f;    // the engine card stays at least this long
        constexpr float splashFadeOut = 0.55f;
        constexpr float splashReveal = 0.95f; // black lifting off the title scene

        float Seconds(FClock::time_point from) { return std::chrono::duration<float>(FClock::now() - from).count(); }

        float Smooth(float a, float b, float x)
        {
            const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        // Seconds since the outro began (negative while the card still holds).
        float SplashOutro()
        {
            if (!GSplash.Ready) return -1.0f;
            if (GSplash.Instant) return splashFadeOut + splashReveal;
            const float held = Seconds(GSplash.Start);
            const float since = Seconds(GSplash.ReadyAt);
            const float hold = GSplash.Skip ? 0.0f : std::max(0.0f, splashHold - (held - since));
            return since - hold;
        }

        // A short row of text options on the title screen: hover or arrow keys select, Enter or a click picks.
        struct FMenuList
        {
            ImDrawList* Draw = nullptr;
            float Left = 0.0f;
            float Top = 0.0f;
            float Unit = 1.0f;
            int Selected = 0;
            bool Enabled = true;
            bool Activate = false;
            int Row = 0;
            float Y = 0.0f;
            int Hovered = -1;

            // Returns true when this row was picked.
            bool Item(const char* label, std::string_view note = {}, ImU32 noteColour = Col::Secondary)
            {
                const int index = Row++;
                const float u = Unit;
                const float h = (note.empty() ? 54.0f : 82.0f) * u;
                const ImVec2 a(Left - 18.0f * u, Y);
                const ImVec2 b(Left + 470.0f * u, Y + h - 6.0f * u);
                ImGui::SetCursorScreenPos(a);
                ImGui::PushID(index);
                // Always submit the button: a cursor move without an item trips ImGui's boundary check.
                const bool pressed = ImGui::InvisibleButton("##menu", {b.x - a.x, b.y - a.y});
                const bool clicked = Enabled && pressed;
                const bool hover = Enabled && ImGui::IsItemHovered();
                ImGui::PopID();
                if (hover)
                {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    if (ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f) Hovered = index;
                }
                const bool active = Selected == index;
                MenuRow(Draw, {Left, Y}, u, label, active, 1.0f, note, noteColour);
                Y += h;
                return clicked || (Enabled && Activate && active);
            }
        };
    }

    void FWanderingHud::SetSplashCredit(int index, ImTextureID icon, ImVec2 size)
    {
        if (index < 0 || index >= static_cast<int>(GSplash.Credits.size())) return;
        GSplash.Credits[static_cast<size_t>(index)].Icon = icon;
        GSplash.Credits[static_cast<size_t>(index)].IconSize = size;
    }

    void FWanderingHud::SplashReady(bool instant)
    {
        if (GSplash.Ready) return;
        GSplash.Ready = true;
        GSplash.Instant = instant;
        GSplash.ReadyAt = FClock::now();
        if (!GSplash.Started)
        {
            GSplash.Started = true;
            GSplash.Start = GSplash.ReadyAt;
        }
    }

    void FWanderingHud::SkipSplash()
    {
        GSplash.Skip = true;
    }

    bool FWanderingHud::SplashFinished()
    {
        return SplashOutro() >= splashFadeOut + splashReveal;
    }

    bool FWanderingHud::SplashShowsMenu()
    {
        return SplashOutro() >= splashFadeOut;
    }

    void FWanderingHud::DrawStartupSplash()
    {
        using namespace Ui;
        const auto* vp = ImGui::GetMainViewport();
        if (vp->Size.x <= 0 || vp->Size.y <= 0) return;
        if (!GSplash.Started)
        {
            GSplash.Started = true;
            GSplash.Start = FClock::now();
        }
        BeginFrame(vp);
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        auto* draw = ImGui::GetForegroundDrawList();
        const float t = Seconds(GSplash.Start);
        const float outro = SplashOutro();
        const float content = Smooth(0.25f, 1.1f, t) * (1.0f - Smooth(0.0f, splashFadeOut, outro));
        const float black = 1.0f - Smooth(splashFadeOut, splashFadeOut + splashReveal, outro);
        const ImVec2 end(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
        draw->AddRectFilled(vp->Pos, end, Alpha(IM_COL32(4, 5, 7, 255), black));
        if (content <= 0.0f) return;

        const float u = std::min(vp->Size.x / 1920.0f, vp->Size.y / 1080.0f);
        const ImVec2 centre = vp->GetCenter();
        // The engine lockup, rising a few pixels as it fades in.
        const float rise = (1.0f - Smooth(0.25f, 1.4f, t)) * 10.0f * u;
        EngineLogo(draw, {centre.x, centre.y - 46.0f * u + rise}, 560.0f * u, Col::Snow, content);

        // Developed with: the tools as quiet monochrome credits under the engine.
        const float credits = content * Smooth(1.0f, 1.9f, t);
        if (credits > 0.0f)
        {
            const float capScale = 13.0f * u / Size(EFont::Bold);
            constexpr std::string_view heading = "DEVELOPED WITH";
            const float hw = TrackedWidth(EFont::Bold, heading, 0.42f, capScale);
            const float headingY = centre.y + 88.0f * u;
            Tracked(draw, EFont::Bold, {centre.x - hw * 0.5f, headingY}, Col::Snow, heading, credits * 0.45f, 0.42f, capScale);

            const float nameScale = 22.0f * u / Size(EFont::Bold);
            const float icon = 22.0f * u;
            const float gap = 44.0f * u;
            float total = 0.0f;
            std::array<float, 3> widths{};
            for (size_t i = 0; i < GSplash.Credits.size(); ++i)
            {
                const FSplashCredit& c = GSplash.Credits[i];
                widths[i] = TrackedWidth(EFont::Bold, c.Name, 0.04f, nameScale) + (c.Icon ? icon + 10.0f * u : 0.0f);
                total += widths[i] + (i ? gap : 0.0f);
            }
            float x = centre.x - total * 0.5f;
            const float rowY = headingY + 34.0f * u;
            const float textH = Measure(EFont::Bold, "A", nameScale).y;
            for (size_t i = 0; i < GSplash.Credits.size(); ++i)
            {
                const FSplashCredit& c = GSplash.Credits[i];
                if (i)
                {
                    const float sx = x - gap * 0.5f;
                    draw->AddLine({sx, rowY + 4.0f * u}, {sx, rowY + textH - 4.0f * u}, Alpha(Col::Snow, credits * 0.25f), std::max(1.0f, u));
                }
                float tx = x;
                if (c.Icon)
                {
                    const float aspect = c.IconSize.y > 0.0f ? c.IconSize.x / c.IconSize.y : 1.0f;
                    const float iy = rowY + (textH - icon) * 0.5f;
                    draw->AddImage(c.Icon, {x, iy}, {x + icon * aspect, iy + icon}, {0, 0}, {1, 1}, Alpha(IM_COL32_WHITE, credits * 0.85f));
                    tx += icon * aspect + 10.0f * u;
                }
                Tracked(draw, EFont::Bold, {tx, rowY}, Col::Snow, c.Name, credits * 0.72f, 0.04f, nameScale);
                x += widths[i] + gap;
            }
        }

        // Still compiling or streaming after the card has had its moment: a quiet activity mark.
        const float busy = content * Smooth(splashHold, splashHold + 0.8f, t) * (GSplash.Ready ? 0.0f : 1.0f);
        if (busy > 0.0f)
        {
            const ImVec2 c(end.x - 64.0f * u, end.y - 60.0f * u);
            const float r = 10.0f * u;
            const float spin = t * 4.2f;
            draw->PathArcTo(c, r, spin, spin + 4.2f, 24);
            draw->PathStroke(Alpha(Col::Snow, busy * 0.55f), 0, std::max(1.5f, 2.0f * u));
        }
    }

    FMapSelectionResult FWanderingHud::DrawMapSelection(const std::vector<FTakeConfig>& takes, bool loadFailed,
                                                        int resumeIndex, bool hasSave, bool& confirmNewGame,
                                                        const std::string& label)
    {
        using namespace Ui;
        FMapSelectionResult result{};
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        BeginFrame(vp);
        const float w = vp->Size.x, h = vp->Size.y;
        if (w < 200 || h < 150) return result;
        const float u = std::min(w / 1920.0f, h / 1080.0f) * interfaceMagnification;
        const float left = vp->Pos.x + std::max(72.0f * u, w * 0.055f);
        const float top = vp->Pos.y + h * 0.15f;
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("##NextWanderingMapSelection", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus);

        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 end(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
        // A soft shade behind the left column, so the type holds over bright snow without a panel.
        const float shadeW = std::max(760.0f * u, w * 0.46f);
        Scrim(draw, {vp->Pos.x - 200.0f * u, vp->Pos.y - 200.0f * u}, {vp->Pos.x + shadeW * 0.62f, end.y + 200.0f * u},
              shadeW * 0.38f, 0.62f);
        draw->AddRectFilledMultiColor({vp->Pos.x, end.y - 150.0f * u}, end, 0, 0, IM_COL32(8, 10, 13, 120), IM_COL32(8, 10, 13, 120));

        const auto find = [&](std::string_view id)
        {
            const auto it = std::find_if(takes.begin(), takes.end(), [id](const auto& take) { return take.Id == id; });
            return it == takes.end() ? -1 : static_cast<int>(it - takes.begin());
        };
        const int northIndex = find("surface"), southIndex = find("antarctic");
        const bool resume = resumeIndex >= 0 && resumeIndex < static_cast<int>(takes.size());
        const bool enabled = !confirmNewGame;
        const bool activate = std::exchange(activateMenu_, false);
        // The title fades in as the black lifts, then the options follow.
        menuAge_ += ImGui::GetIO().DeltaTime;
        const float titleIn = std::clamp(menuAge_ / 0.9f, 0.0f, 1.0f);
        const float listIn = std::clamp((menuAge_ - 0.35f) / 0.6f, 0.0f, 1.0f);

        {
            GameTitle(draw, {left, top}, 70.0f * u, titleIn);

            FMenuList list{.Draw = draw, .Left = left + 18.0f * u, .Unit = u, .Enabled = enabled};
            list.Y = top + 372.0f * u + (1.0f - listIn) * 14.0f * u;
            if (menuPage_ == 0)
            {
                int count = 0;
                count += hasSave ? 2 : (northIndex >= 0 ? 1 : 0);
                count += southIndex >= 0;
                count += takes.empty() ? 0 : 1;
                count += 2;
                menuRow_ = (menuRow_ % count + count) % count;
                list.Selected = menuRow_;
                list.Activate = activate;
                const auto pick = [&](EMenuAction action, int take)
                {
                    if (action == EMenuAction::NewGame && hasSave) confirmNewGame = true;
                    else result = {action, take};
                };
                const bool warning = loadFailed || (hasSave && !label.empty() && !resume);
                const std::string note = loadFailed ? std::string("地图加载失败，请重试") : label;
                if (hasSave)
                {
                    if (list.Item(resume ? "继续运输" : "临时试驾", note, warning ? Col::Amber : Col::Secondary))
                        pick(EMenuAction::StartShift, resume ? resumeIndex : northIndex);
                    if (northIndex >= 0 && list.Item("新游戏")) pick(EMenuAction::NewGame, northIndex);
                }
                else if (northIndex >= 0 && list.Item("开始游戏", loadFailed ? note : std::string_view{}, Col::Amber))
                {
                    pick(EMenuAction::NewGame, northIndex);
                }
                if (southIndex >= 0)
                {
                    const bool back = resumeIndex == southIndex;
                    if (list.Item(back ? "北区运输" : "南极远征")) pick(EMenuAction::StartShift, back ? northIndex : southIndex);
                }
                if (!takes.empty() && list.Item("影像"))
                {
                    menuPage_ = 1;
                    menuRow_ = 0;
                }
                if (list.Item("设置")) pick(EMenuAction::Settings, -1);
                if (list.Item("退出游戏")) pick(EMenuAction::Quit, -1);
            }
            else
            {
                // The long takes: real-time films of each work area, apart from the campaign.
                const int count = static_cast<int>(takes.size()) + 1;
                menuRow_ = (menuRow_ % count + count) % count;
                list.Selected = menuRow_;
                list.Activate = activate;
                Tracked(draw, EFont::Bold, {list.Left, list.Y - 34.0f * u}, Col::Brand, "影像 · 实时长镜头", listIn, 0.3f,
                        15.0f * u / Size(EFont::Bold));
                for (int i = 0; i < static_cast<int>(takes.size()); ++i)
                {
                    const std::string name = i == northIndex ? "N-017 · 穿云" : i == southIndex ? "S-1 · 点火" : takes[i].Id;
                    const std::string note = fmt::format("{:.0f} 秒 · {}", takes[i].Shot.DurationSeconds,
                                                         i == northIndex ? "从暴雪矿场飞向领航员空间站" :
                                                         i == southIndex ? "穿过南极竖井，见证发动机阵列点火" : "长镜头");
                    if (list.Item(name.c_str(), note)) result = {EMenuAction::OpenTake, i};
                }
                if (list.Item("返回"))
                {
                    menuPage_ = 0;
                    menuRow_ = hasSave ? 3 : 2;
                }
            }
            const FKeyHintItem controls[] = {{"上下@DPAD_UD", "选择"}, {"Enter", "确认"}, {"Esc", "返回"}};
            KeyStrip(draw, vp->Pos.x + vp->Size.x * .5f, vp->Pos.y + vp->Size.y - Px(66), controls, listIn, false);
            if (list.Hovered >= 0) menuRow_ = list.Hovered;
        }
        // The engine, quietly, in the corner.
        EngineLogo(draw, {left + 80.0f * u, end.y - 58.0f * u}, 160.0f * u, Col::Snow, 0.42f * titleIn);
        if (confirmNewGame && northIndex >= 0)
        {
            draw->AddRectFilled(vp->Pos, end, IM_COL32(4, 6, 9, 196));
            const float boxW = std::min(560.0f * u, w - 80.0f * u);
            const ImVec2 c = vp->GetCenter();
            const float x0 = c.x - boxW * 0.5f;
            const float y0 = c.y - 120.0f * u;
            draw->AddRectFilled({x0, y0}, {x0 + 40.0f * u, y0 + 3.0f * u}, Col::Brand);
            Tracked(draw, EFont::Bold, {x0, y0 + 22.0f * u}, Col::Snow, "开始新游戏？", 1.0f, 0.08f, 34.0f * u / Size(EFont::Bold));
            TextWrapped(draw, EFont::Body, {x0, y0 + 82.0f * u}, Col::Secondary, "当前存档的进度会被清空，从北区开场重新开始。",
                        boxW, 1.0f, 20.0f * u / Size(EFont::Body));
            // Enter confirms and Esc cancels (OnKey), so the highlight starts on the confirm row.
            ImGui::PushID("confirmNewGame");
            FMenuList dialog{.Draw = draw, .Left = x0 + 18.0f * u, .Unit = u, .Selected = confirmRow_};
            dialog.Y = y0 + 140.0f * u;
            if (dialog.Item("清空存档并开始"))
            {
                confirmNewGame = false;
                result = {EMenuAction::NewGame, northIndex};
            }
            if (dialog.Item("取消")) confirmNewGame = false;
            if (dialog.Hovered >= 0) confirmRow_ = dialog.Hovered;
            ImGui::PopID();
        }
        else
        {
            confirmRow_ = 0;
        }

        ImGui::End();
        ImGui::PopStyleVar();
        return result;
    }

    static void DrawDispatchDesk(const FHudSnapshot& s, const ImGuiViewport* vp)
    {
        using namespace Ui;
        auto* dl = ImGui::GetForegroundDrawList(const_cast<ImGuiViewport*>(vp));
        const float w = std::min(Px(780), vp->Size.x - Px(36));
        const float h = Px(416);
        const float x = vp->Pos.x + (vp->Size.x - w) / 2;
        const float y = vp->Pos.y + (vp->Size.y - h) / 2;
        const float left = x + Px(34), right = x + w - Px(34);
        const auto point = [&](float t, float row) { return ImVec2(glm::mix(left, right, t), y + Px(row)); };
        const bool done = s.Haul.RequiredDone == 1;
        const bool loaded = s.Haul.BayUsed > 0;
        const float distance = std::abs((loaded ? 140.0f : -140.0f) - s.RoadX);
        dl->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), IM_COL32(5, 11, 17, 125));
        Plate(dl, ImVec2(x, y), ImVec2(x + w, y + h), 1, FPlateStyle{.Fill = IM_COL32(12, 21, 30, 249), .AccentBar = Col::Amber});
        Caption(dl, point(0, 24), Col::Amber, "FR-08    /    WIND RIDGE                          R8-04    /    8x8", 1);
        Text(dl, EFont::Heading, point(0, 52), Col::Text, "霜岭气象网 · 地面调度台", 1);
        Text(dl, EFont::Bold, point(0, 116), Col::Text, "A01   北风堆场", 1);
        const char* end = "B08   风标气象站";
        Text(dl, EFont::Bold, ImVec2(right - Measure(EFont::Bold, end).x, y + Px(116)), done ? Col::Ok : Col::Text, end, 1);
        dl->AddLine(point(0, 170), point(1, 170), Col::Hairline, Px(4));
        for (int i = 0; i <= 14; ++i)
            dl->AddLine(point(i / 14.0f, 164), point(i / 14.0f, 176), Col::TextDim, Px(1));
        const float pos = glm::clamp((s.RoadX + 140.0f) / 280.0f, 0.0f, 1.0f);
        dl->AddLine(point(0, 170), point(pos, 170), Col::Amber, Px(4));
        dl->AddCircleFilled(point(pos, 170), Px(11), Col::Amber);
        dl->AddCircleFilled(point(pos, 170), Px(5), Col::Ink);
        Text(dl, EFont::Bold, point(0, 207), done ? Col::Ok : Col::Amber,
             done ? "风标站已恢复供热 · 气象数据回传中" :
             fmt::format("{}    /    纵向距离 {:.0f} m", loaded ? "满载 · 向东运送蓄热矿料" : "空车 · 返回堆场装货", distance), 1);
        Text(dl, EFont::Body, point(0, 249), Col::TextDim,
             GamepadHints ? (done ? "按 A 打开交班记录" : "沿橙色标杆行驶，在灯圈里停稳，按 A 装卸。") : done ? "按 Enter 打开交班记录" : "沿橙色标杆行驶，在灯圈里停稳，按 T 装卸。", 1);
        dl->AddLine(point(0, 295), point(1, 295), Col::Hairline);
        Text(dl, EFont::Body, point(0, 317), Col::Text, GamepadHints ? "RT 前进    LT 制动    LS 转向    十字键上下换挡" : "W 前进    S 制动    A / D 转向    方向键上下换挡", 1);
        Text(dl, EFont::Body, point(0, 362), Col::Nav, GamepadHints ? "VIEW / B 返回驾驶" : "M / Esc 返回驾驶", 1);
    }

    static void DrawReview(const FHudSnapshot& s, const ImGuiViewport* vp)
    {
        using namespace Ui;
        auto* dl = ImGui::GetForegroundDrawList(const_cast<ImGuiViewport*>(vp));
        const ImVec2 origin = vp->Pos;
        const float cx = origin.x + vp->Size.x * 0.5f;
        const float cy = origin.y + vp->Size.y * 0.5f;
        const float bottom = origin.y + vp->Size.y;
        const float right = origin.x + vp->Size.x;
        const bool south = s.Haul.Area.Code == "S-1";
        if (s.Flying)
        {
            const float bar = vp->Size.y * 0.105f;
            dl->AddRectFilled(origin, ImVec2(right, origin.y + bar), IM_COL32(7, 12, 18, 255));
            dl->AddRectFilled(ImVec2(origin.x, bottom - bar), ImVec2(right, bottom), IM_COL32(7, 12, 18, 255));
            const char* place = south ? (s.FlightProgress < 0.28f ? "西翼吊装台 · 双环就位" :
                s.FlightProgress < 0.75f ? "井沿照明 · 恢复供电" : "东翼变电站 · 供电正常") : northSample ? (s.FlightProgress < 0.5f ? "北风线 · 运输完成" : "风标站 · 气象数据已接通") : s.FlightProgress < 0.32f ? "西线钢桥 · 已通车"
                              : s.FlightProgress < 0.68f ? "西脊山路 · 冰河浅滩" : "西脊观测站 · 值守中";
            Text(dl, EFont::Bold, ImVec2(origin.x + Px(34), bottom - bar * 0.5f - Px(12)), Col::Text, place, 1.0f);
            const float w = KeyHintWidth("Enter", "跳过");
            KeyHint(dl, ImVec2(right - Px(34) - w, bottom - bar * 0.5f - Px(12)), "Enter", "跳过", 1.0f, Col::TextDim);
            dl->AddLine(ImVec2(origin.x, bottom - bar), ImVec2(origin.x + vp->Size.x * s.FlightProgress, bottom - bar),
                        Col::Amber, Px(3));
            return;
        }

        const float width = std::min(Px(574), vp->Size.x - Px(40));
        const float x = right - width - Px(36);
        const float y = cy - Px(180);
        const float left = x + Px(32);
        const float end = x + width - Px(32);
        dl->AddRectFilled(origin, ImVec2(right, bottom), IM_COL32(6, 13, 22, 45));
        Plate(dl, ImVec2(x, y), ImVec2(x + width, y + Px(360)), 1.0f,
              FPlateStyle{.Fill = IM_COL32(12, 19, 28, 243), .Outline = Alpha(Col::Amber, 0.7f), .Chamfer = 16.0f});
        Caption(dl, ImVec2(left, y + Px(25)), Col::Amber, northSample ? "FR-08   /   SHIFT REPORT" : south ? "S-1   /   SHIFT REPORT" : "N-017   /   SHIFT REPORT", 1.0f);
        Text(dl, EFont::Heading, ImVec2(left, y + Px(52)), Col::Text, northSample ? "北风线 · 交班完成" : south ? "两翼接力 · 交班完成" : "西线复通 · 交班完成", 1.0f);
        const auto& h = s.Haul;
        const int remaining = h.ContractsTotal - h.ContractsDone;
        const auto progress = northSample ? "北风堆场   /   风标气象站      280 m" : fmt::format("关键合同  {}/{}     全区合同  {}/{}", h.RequiredDone, h.RequiredCount,
                                          h.ContractsDone, h.ContractsTotal);
        Text(dl, EFont::Body, ImVec2(left, y + Px(98)), Col::TextDim, progress, 1.0f);
        SegmentMeter(dl, ImVec2(left, y + Px(133)), ImVec2(end, y + Px(141)), 1.0f, h.RequiredCount, Col::Ok, 1.0f);
        Text(dl, EFont::Bold, ImVec2(left, y + Px(163)), Col::Text, northSample ? "蓄热炉已点燃，风标站恢复值守" : south ? "双环就位 · 井沿复电 · 排土场开放补给" : "中继台供油 · 钢桥通车 · 西脊恢复值守", 1.0f);
        const auto next = northSample ? "已交付 1 车蓄热矿料 · 补给点已开放" : remaining > 0 ? fmt::format("还有 {} 份委托，按 {} 打开合同板继续运输", remaining, GamepadHints ? "VIEW" : "M")
                                        : std::string(south ? "南区合同全部完成" : "北区合同全部完成");
        Text(dl, EFont::Body, ImVec2(left, y + Px(208)), Col::Nav, next, 1.0f);
        Text(dl, EFont::Body, ImVec2(left, y + Px(242)), Col::TextDim, northSample ? "独立试驾 · 关闭后重置" : s.SaveLabel, 1.0f);
        dl->AddLine(ImVec2(left, y + Px(282)), ImVec2(end, y + Px(282)), Col::Hairline);
        const FKeyHintItem keys[] = {{"Enter", northSample ? "查看风标站" : south ? "查看井沿灯带" : "查看西线现场"}, {"Esc", s.Map.Progress > 0 ? "返回全图" : "继续运输"}};
        KeyStrip(dl, x + width * 0.5f, y + Px(305), keys, 1.0f, false);
    }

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
        if (northSample && snapshot.NorthDispatch)
        {
            DrawDispatchDesk(snapshot, vp);
            return actions;
        }
        if (snapshot.Reviewing)
        {
            DrawReview(snapshot, vp);
            return actions;
        }
        if (snapshot.Prologue)
        {
            ImDrawList* film = ImGui::GetForegroundDrawList(const_cast<ImGuiViewport*>(vp));
            radio_.Update(dt);
            const float bar = Ui::DrawPrologue(film, vp, snapshot.PrologueFilm);
            radio_.Draw(film, vp, 1.0f, true, bar);
            return actions;
        }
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

        // The film hands over to play out of black: the HUD comes up with the picture.
        auto curtain = [&]()
        {
            if (snapshot.Curtain <= 0.0f) return;
            ImGui::GetForegroundDrawList(const_cast<ImGuiViewport*>(vp))->AddRectFilled(
                vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                IM_COL32(0, 0, 0, static_cast<int>(255.0f * std::clamp(snapshot.Curtain, 0.0f, 1.0f))));
        };
        if (!snapshot.ShowHud)
        {
            curtain();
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
        else if (snapshot.ModeName == "drive") modeLabel = northSample ? "R8-04  /  8x8" : "CN171-11 8x8 DRIVE";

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
        notices_.Draw(fg, vp, 1.0f, mapUp ? console_.RightInset() : 0.0f);
        // Radio waits while the map is up, so no line is lost behind the console.
        if (!mapUp && snapshot.ShowHud)
        {
            radio_.Update(dt);
            radio_.Draw(fg, vp, 1.0f, false, 0.0f);
        }
        if (snapshot.SaveWarning && snapshot.ShowSave && !mapUp)
        {
            // A save that cannot be written says so, in full, until it is dealt with.
            using namespace Ui;
            const auto size = Measure(EFont::Body, snapshot.SaveLabel);
            const ImVec2 origin(vp->Pos.x + vp->Size.x - size.x - Px(34), vp->Pos.y + Px(24));
            fg->AddRectFilled(ImVec2(origin.x - Px(10), origin.y - Px(6)),
                              ImVec2(origin.x + size.x + Px(10), origin.y + size.y + Px(6)), Col::Ink);
            Text(fg, EFont::Body, origin, Col::Amber, snapshot.SaveLabel, 1.0f);
        }
        else if (const float saved = anim_.Fade("hud.saved", snapshot.ShowSave && !mapUp, 0.25f, 0.6f); saved > 0.0f)
        {
            // Autosave: a small mark in the corner, nothing to read.
            using namespace Ui;
            const char* label = "已保存";
            const auto size = Measure(EFont::Body, label, 0.9f);
            const ImVec2 origin(vp->Pos.x + vp->Size.x - size.x - Px(34), vp->Pos.y + Px(28));
            Icon(fg, ImVec2(origin.x - Px(14), origin.y + size.y * 0.5f), ICON_FA_FLOPPY_DISK, Col::Secondary, saved, 0.62f);
            Text(fg, EFont::Body, origin, Col::Secondary, label, saved, true, 0.9f);
        }
        bool controlsTab = snapshot.ControlsGamepadTab;
        bool closeControls = false;
        Ui::DrawControlsOverlay(fg, vp, controls, controlsTab, &closeControls);
        if (controlsTab != snapshot.ControlsGamepadTab)
        {
            actions.ControlsGamepadTab = controlsTab;
        }
        if (closeControls)
        {
            actions.CloseControls = true;
        }
        curtain();
        return actions;
    }
}
