#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingConfig.hpp"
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
    FMapSelectionResult FWanderingHud::DrawMapSelection(const std::vector<FTakeConfig>& takes, bool loadFailed,
                                                        int resumeIndex, bool hasSave, bool& confirmNewGame,
                                                        const std::string& label) const
    {
        using namespace Ui;
        FMapSelectionResult result{};
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        BeginFrame(vp);
        const float width = std::min(vp->Size.x - Px(48.0f), Px(1000.0f));
        if (width < Px(200.0f) || vp->Size.y < Px(150.0f))
        {
            return result;
        }

        const int columns = width >= Px(760.0f) && takes.size() > 1 ? 2 : 1;
        const int rows = (static_cast<int>(takes.size()) + columns - 1) / columns;
        const float gap = Px(20.0f);
        const float cardWidth = (width - (columns - 1) * gap) / columns;
        const float cardHeight = Px(164.0f);
        const auto north = std::find_if(takes.begin(), takes.end(), [](const auto& take) { return take.Id == "surface"; });
        const float shiftHeight = north != takes.end() ? Px(124.0f) : 0.0f;
        const float headerHeight = Px(118.0f) + shiftHeight;
        const float contentHeight = headerHeight + rows * cardHeight + (rows - 1) * gap + Px(38.0f);
        const float left = vp->Pos.x + (vp->Size.x - width) * 0.5f;
        const float top = vp->Pos.y + std::max(Px(16.0f), (vp->Size.y - contentHeight) * 0.5f);

        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("##NextWanderingMapSelection", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav);

        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 end(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
        const ImU32 lower = Mix(Col::Ink, Col::PlateRaised, 0.55f) | IM_COL32_A_MASK;
        draw->AddRectFilledMultiColor(vp->Pos, end, Col::Ink, Col::Ink, lower, lower);
        draw->AddRectFilled(ImVec2(left, top), ImVec2(left + Px(36.0f), top + Px(3.0f)), Col::Amber);
        Text(draw, EFont::Heading, ImVec2(left, top + Px(14.0f)), Col::Text, "NextWandering", 1.0f, false, 1.70f);
        Text(draw, EFont::Bold, ImVec2(left, top + shiftHeight + Px(74.0f)), Col::TextDim, "长镜头与自由运输", 1.0f);

        const auto south = std::find_if(takes.begin(), takes.end(), [](const auto& take) { return take.Id == "antarctic"; });
        const int northIndex = north != takes.end() ? static_cast<int>(north - takes.begin()) : -1;
        if (north != takes.end())
        {
            const bool resume = resumeIndex >= 0 && resumeIndex < static_cast<int>(takes.size());
            const bool lastSouth = resume && takes[resumeIndex].Id == "antarctic";
            const ImVec2 min(left, top + Px(78.0f));
            const bool hasQuick = south != takes.end() && columns == 2;
            const float quickWidth = hasQuick ? Px(225.0f) : 0.0f;
            const float newWidth = columns == 2 ? Px(200.0f) : Px(170.0f);
            const ImVec2 max(left + width - newWidth - gap - (hasQuick ? quickWidth + gap : 0.0f), min.y + Px(100.0f));
            bool hovered = false;
            if (!confirmNewGame)
            {
                ImGui::SetCursorScreenPos(min);
                if (ImGui::InvisibleButton("##westShift", ImVec2(max.x - min.x, max.y - min.y)))
                {
                    result.Action = EMenuAction::StartShift;
                    result.SelectedTake = resume ? resumeIndex : northIndex;
                }
                hovered = ImGui::IsItemHovered();
                if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            Plate(draw, min, max, 1.0f, {.Fill = Mix(Col::PlateRaised, Col::Amber, hovered ? 0.22f : 0.09f),
                                       .Outline = Col::Amber, .AccentBar = Col::Amber});
            Text(draw, EFont::Heading, ImVec2(left + Px(24), min.y + Px(15)), Col::Amber, resume ? "继续运输" : "西线复通", 1.0f);
            TextWrapped(draw, EFont::Body, ImVec2(left + Px(24), min.y + Px(57)), Col::Text,
                        label, max.x - min.x - Px(48), 1.0f);
            Keycap(draw, ImVec2(max.x - Px(22) - KeycapWidth("Enter"), min.y + Px(20)), "Enter", 1.0f, hovered);

            const ImVec2 nMin(max.x + gap, min.y);
            const ImVec2 nMax(nMin.x + newWidth, max.y);
            bool hotNew = false;
            if (!confirmNewGame)
            {
                ImGui::SetCursorScreenPos(nMin);
                if (ImGui::InvisibleButton("##newGame", ImVec2(nMax.x - nMin.x, nMax.y - nMin.y)))
                {
                    if (hasSave)
                    {
                        confirmNewGame = true;
                    }
                    else
                    {
                        result.Action = EMenuAction::NewGame;
                        result.SelectedTake = northIndex;
                    }
                }
                hotNew = ImGui::IsItemHovered();
                if (hotNew) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            const ImU32 newAccent = hasSave ? Col::Danger : Col::Amber;
            Plate(draw, nMin, nMax, 1.0f, {.Fill = Mix(Col::PlateRaised, newAccent, hotNew ? 0.22f : 0.07f),
                                           .Outline = hotNew ? newAccent : Col::Hairline, .AccentBar = newAccent});
            Text(draw, EFont::Bold, {nMin.x + Px(20), nMin.y + Px(18)}, hotNew ? newAccent : Col::Text, "新游戏", 1.0f);
            KeyHint(draw, {nMin.x + Px(20), nMin.y + Px(55)}, "R", hasSave ? "清空存档重开" : "从头开始", 1.0f);

            if (hasQuick)
            {
                const ImVec2 a(nMax.x + gap, min.y), b(left + width, max.y);
                bool hot = false;
                if (!confirmNewGame)
                {
                    ImGui::SetCursorScreenPos(a);
                    if (ImGui::InvisibleButton("##southShift", ImVec2(b.x - a.x, b.y - a.y)))
                    {
                        result.Action = EMenuAction::StartShift;
                        result.SelectedTake = static_cast<int>((lastSouth ? north : south) - takes.begin());
                    }
                    hot = ImGui::IsItemHovered();
                    if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                }
                Plate(draw, a, b, 1.0f, {.Fill = Mix(Col::PlateRaised, Col::Nav, hot ? 0.22f : 0.09f), .AccentBar = Col::Nav});
                Text(draw, EFont::Bold, {a.x + Px(20), a.y + Px(18)}, Col::Nav, lastSouth ? "北区 · 西线复通" : "南区 · 南极远征", 1);
                KeyHint(draw, {a.x + Px(20), a.y + Px(55)}, lastSouth ? "PgUp" : "PgDn", lastSouth ? "进入北区" : "进入南区", 1);
            }
        }
        for (int i = 0; i < static_cast<int>(takes.size()); ++i)
        {
            const FTakeConfig& take = takes[static_cast<size_t>(i)];
            const bool surface = take.Id == "surface";
            const bool antarctic = take.Id == "antarctic";
            const std::string_view title = surface ? "火石保障区 N-017"
                : antarctic ? "S-1 南极远征" : std::string_view(take.Id);
            const std::string_view description = surface ? "从暴雪矿场飞向领航员空间站"
                : antarctic ? "穿过南极竖井，见证发动机阵列点火；翻天路、下冰川，把物资送上竖井台地" : "";
            const ImU32 accent = antarctic ? Col::Nav : Col::Amber;
            const ImVec2 min(left + (i % columns) * (cardWidth + gap),
                             top + headerHeight + (i / columns) * (cardHeight + gap));
            const ImVec2 max(min.x + cardWidth, min.y + cardHeight);
            bool hovered = false;
            if (!confirmNewGame)
            {
                ImGui::SetCursorScreenPos(min);
                if (ImGui::InvisibleButton(take.Id.c_str(), ImVec2(cardWidth, cardHeight)))
                {
                    result.Action = EMenuAction::OpenTake;
                    result.SelectedTake = i;
                }
                hovered = ImGui::IsItemHovered();
                if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            Plate(draw, min, max, 1.0f, {.Fill = hovered ? Mix(Col::PlateRaised, accent, 0.12f) : Col::PlateRaised,
                                       .Outline = hovered ? accent : Col::Hairline, .AccentBar = accent});
            const float textX = min.x + Px(24.0f);
            const std::string duration = fmt::format("长镜头 · {:.0f} 秒", take.Shot.DurationSeconds);
            Text(draw, EFont::Body, ImVec2(textX, min.y + Px(20.0f)), accent, duration, 1.0f);
            Text(draw, EFont::Heading, ImVec2(textX, min.y + Px(52.0f)), Col::Text, title, 1.0f);
            TextWrapped(draw, EFont::Body, ImVec2(textX, min.y + Px(98.0f)), Col::TextDim, description,
                        cardWidth - Px(48.0f), 1.0f);
            if (i < 9)
            {
                const std::string key = std::to_string(i + 1);
                Keycap(draw, ImVec2(max.x - Px(18.0f) - KeycapWidth(key), min.y + Px(17.0f)), key, 1.0f, hovered);
            }
        }

        if (loadFailed)
        {
            Text(draw, EFont::Bold, ImVec2(left, top + contentHeight - Px(24.0f)), Col::Danger,
                 "地图加载失败，请重新选择。", 1.0f);
        }

        if (confirmNewGame && northIndex >= 0)
        {
            draw->AddRectFilled(vp->Pos, end, IM_COL32(6, 11, 18, 178));
            const float boxW = std::min(Px(460.0f), vp->Size.x - Px(40.0f));
            const float boxH = Px(216.0f);
            const ImVec2 bMin(vp->Pos.x + (vp->Size.x - boxW) * 0.5f, vp->Pos.y + (vp->Size.y - boxH) * 0.5f);
            const ImVec2 bMax(bMin.x + boxW, bMin.y + boxH);
            Plate(draw, bMin, bMax, 1.0f,
                  {.Fill = IM_COL32(14, 22, 32, 250), .Outline = Col::Danger, .AccentBar = Col::Danger});
            Caption(draw, ImVec2(bMin.x + Px(28.0f), bMin.y + Px(20.0f)), Col::Danger, "NEW GAME", 1.0f);
            Text(draw, EFont::Heading, ImVec2(bMin.x + Px(28.0f), bMin.y + Px(44.0f)), Col::Text, "开始新游戏？", 1.0f);
            TextWrapped(draw, EFont::Body, ImVec2(bMin.x + Px(28.0f), bMin.y + Px(92.0f)), Col::TextDim,
                        "将清空当前存档进度，从北区开场重新开始。", boxW - Px(56.0f), 1.0f);

            const float btnY = bMax.y - Px(60.0f);
            const float btnH = Px(38.0f);
            const float btnGap = Px(14.0f);
            const float yesW = (boxW - Px(56.0f) - btnGap) * 0.62f;
            const float noW = (boxW - Px(56.0f) - btnGap) - yesW;

            const ImVec2 yMin(bMin.x + Px(28.0f), btnY);
            const ImVec2 yMax(yMin.x + yesW, btnY + btnH);
            ImGui::SetCursorScreenPos(yMin);
            if (ImGui::InvisibleButton("##confirmNewGameYes", ImVec2(yesW, btnH)))
            {
                confirmNewGame = false;
                result.Action = EMenuAction::NewGame;
                result.SelectedTake = northIndex;
            }
            const bool hotYes = ImGui::IsItemHovered();
            if (hotYes) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            Plate(draw, yMin, yMax, 1.0f, {.Fill = Mix(Col::PlateRaised, Col::Danger, hotYes ? 0.34f : 0.18f),
                                           .Outline = Col::Danger});
            KeyHint(draw, ImVec2(yMin.x + Px(14.0f), yMin.y + Px(9.0f)), "Enter", "确认清空并开始", 1.0f, Col::Text);

            const ImVec2 cMin(yMax.x + btnGap, btnY);
            const ImVec2 cMax(cMin.x + noW, btnY + btnH);
            ImGui::SetCursorScreenPos(cMin);
            if (ImGui::InvisibleButton("##confirmNewGameNo", ImVec2(noW, btnH)))
            {
                confirmNewGame = false;
            }
            const bool hotNo = ImGui::IsItemHovered();
            if (hotNo) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            Plate(draw, cMin, cMax, 1.0f, {.Fill = Mix(Col::PlateRaised, Col::Text, hotNo ? 0.14f : 0.04f),
                                           .Outline = hotNo ? Col::Text : Col::Hairline});
            KeyHint(draw, ImVec2(cMin.x + Px(14.0f), cMin.y + Px(9.0f)), "Esc", "取消", 1.0f, Col::TextDim);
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
             done ? "按 Enter 打开交班记录" : "沿橙色标杆行驶，在灯圈里停稳，按 T 装卸。", 1);
        dl->AddLine(point(0, 295), point(1, 295), Col::Hairline);
        Text(dl, EFont::Body, point(0, 317), Col::Text, "W 前进    S 制动    A / D 转向    4 倒车挡    2 自动挡    B 回堆场", 1);
        Text(dl, EFont::Body, point(0, 362), Col::Nav, "M / Esc 返回驾驶", 1);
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
            const float w = KeyHintWidth("Space", "跳过");
            KeyHint(dl, ImVec2(right - Px(34) - w, bottom - bar * 0.5f - Px(12)), "Space", "跳过", 1.0f, Col::TextDim);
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
        const auto next = northSample ? "已交付 1 车蓄热矿料 · 补给点已开放" : remaining > 0 ? fmt::format("还有 {} 份委托，按 M 打开合同板继续运输", remaining)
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
        Ui::DrawControlsOverlay(fg, vp, snapshot, controls);
        notices_.Draw(fg, vp, 1.0f, mapUp ? console_.RightInset() : 0.0f);
        // Radio waits while the map is up, so no line is lost behind the console.
        if (!mapUp && snapshot.ShowHud)
        {
            radio_.Update(dt);
            radio_.Draw(fg, vp, 1.0f, false, 0.0f);
        }
        if (snapshot.ShowSave && !mapUp)
        {
            using namespace Ui;
            const auto size = Measure(EFont::Body, snapshot.SaveLabel);
            const ImVec2 origin(vp->Pos.x + vp->Size.x - size.x - Px(34), vp->Pos.y + Px(24));
            fg->AddRectFilled(ImVec2(origin.x - Px(10), origin.y - Px(6)),
                              ImVec2(origin.x + size.x + Px(10), origin.y + size.y + Px(6)), Col::Ink);
            Text(fg, EFont::Body, origin, snapshot.SaveWarning ? Col::Amber : Col::Ok, snapshot.SaveLabel, 1.0f);
        }
        return actions;
    }
}
