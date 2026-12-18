#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Application/Game/NextWandering/UI/GroundHud.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <string>
#include <vector>

bool NextWanderingGameInstance::CanPause() const
{
    return sceneReady_ && !loadingTake_ && startShift_ && !review_.Open() &&
           (mode_ == EMode::Drive || mode_ == EMode::Foot);
}

void NextWanderingGameInstance::SetBreak(EBreak page)
{
    if (break_ == page) return;
    if (break_ == EBreak::Workshop) CloseGarage();
    if (break_ == EBreak::Graphics) qualityPanel_.SetOpen(GetEngine(), false);
    if (page == EBreak::Graphics) qualityPanel_.SetOpen(GetEngine(), true);
    if (page == EBreak::Controls) controlsGamepadTab_ = padHints_;
    breakRow_ = -1;
    breakRows_.clear();
    rescueSemi_ = -1;
    ClearInputState();
    auto* physics = GetEngine().GetPhysicsEngine();
    if (page == EBreak::None)
    {
        if (breakOwnsPhysics_ && physics) physics->SetPaused(false);
        breakOwnsPhysics_ = false;
    }
    else if (break_ == EBreak::None)
    {
        breakOwnsPhysics_ = physics && !physics->IsPaused();
        if (breakOwnsPhysics_) physics->SetPaused(true);
        UpdateDriveAudio(0, false);
        if (physics && vehicle_.IsActive()) physics->SetVehicleInput(vehicle_.VehicleId(), {});
        breakSteps_ = physics ? physics->GetBodyStats().simulatedSteps : 0;
        breakPosition_ = vehicle_.BodyPosition();
        breakFuel_ = vehicle_.FuelLiters();
        if (workLive_) UpdateStation();
    }
    break_ = page;
}

bool NextWanderingGameInstance::Checkpoint()
{
    if (!workLive_) return true;
    UpdateStation();
    if (SaveWork(true)) return true;
    SetBreak(EBreak::SaveError);
    return false;
}

void NextWanderingGameInstance::BreakKey(SDL_Keycode key)
{
    using Page = EBreak;
    const bool enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;
    if (break_ == Page::Workshop)
    {
        GarageKey(key);
        return;
    }
    if (break_ == Page::Graphics)
    {
        if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) SetBreak(Page::Settings);
        else qualityPanel_.OnKey(key);
        return;
    }
    if (break_ == Page::Controls)
    {
        if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) SetBreak(Page::Menu);
        else if (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_A || key == SDLK_D || key == SDLK_TAB)
            controlsGamepadTab_ = !controlsGamepadTab_;
        else if (key == SDLK_1) controlsGamepadTab_ = false;
        else if (key == SDLK_2) controlsGamepadTab_ = true;
        return;
    }
    if (break_ == Page::LoadError)
    {
        if (enter)
        {
            SetBreak(Page::None);
            LoadTake(config_.ActiveTake, {}, true);
        }
        else if (key == SDLK_ESCAPE)
        {
            SetBreak(Page::None);
            startShift_ = false;
            if (NextWandering::northSample) GetEngine().RequestExit(0);
        }
        return;
    }
    // Arrow keys walk the rows; Enter picks the highlighted one (by default the row Enter always meant).
    if ((key == SDLK_UP || key == SDLK_DOWN) && !breakRows_.empty())
    {
        const int count = static_cast<int>(breakRows_.size());
        const int from = breakRow_ < 0 ? 0 : breakRow_;
        breakRow_ = ((from + (key == SDLK_UP ? -1 : 1)) % count + count) % count;
        return;
    }
    if (enter && breakRow_ >= 0 && breakRow_ < static_cast<int>(breakRows_.size()) &&
        breakRows_[static_cast<size_t>(breakRow_)] != SDLK_RETURN && breakRows_[static_cast<size_t>(breakRow_)] != SDLK_KP_ENTER)
    {
        BreakKey(breakRows_[static_cast<size_t>(breakRow_)]);
        return;
    }
    if (key == SDLK_ESCAPE)
    {
        const bool resume = break_ == Page::Menu || (break_ == Page::Rescue && !rescueFromMenu_);
        SetBreak(resume ? Page::None : Page::Menu);
        return;
    }
    switch (break_)
    {
    case Page::Menu:
        if (enter || key == SDLK_1) SetBreak(Page::None);
        else if (key == SDLK_M && (mode_ == EMode::Drive || mode_ == EMode::Foot))
        {
            SetBreak(Page::None);
            mapConsole_.Tab = NextWandering::EMapTab::Contracts;
            if (!orbitalMap_.IsOpen()) ToggleOrbitalMap();
        }
        else if (key == SDLK_K && haul_.Book().BedSwapEnabled() && IsFleetTruck(HaulTruck())) OpenGarage();
        else if (key == SDLK_Y && mode_ == EMode::Drive && haul_.Book().Towing(ActiveTruck()))
        {
            SetBreak(Page::None);
            ToggleSemi();
        }
        else if (key == SDLK_U && CanReturnCargoHere())
        {
            SetBreak(Page::None);
            HaulInteract(true);
        }
        else if (key == SDLK_R && haul_.Book().ShiftComplete())
        {
            SetBreak(Page::None);
            OpenReview();
        }
        else if (key == SDLK_2) SetBreak(Page::Controls);
        else if (key == SDLK_3) SetBreak(Page::Settings);
        else if (key == SDLK_4 && workLive_) SetBreak(Page::Areas);
        else if (key == SDLK_5 && mode_ == EMode::Drive)
        {
            rescueFromMenu_ = true;
            SetBreak(Page::Rescue);
        }
        else if (key == SDLK_6) SetBreak(Page::Quit);
        else if (key == SDLK_F6 && workLive_ && Checkpoint()) SetBreak(Page::None);
        break;
    case Page::Settings:
        if (key == SDLK_1) driveAudio_ = !driveAudio_;
        if (key == SDLK_2) snowEnabled_ = !snowEnabled_;
        if (key == SDLK_3) showHud_ = !showHud_;
        if (key == SDLK_5) musicEnabled_ = !musicEnabled_;
        if (key == SDLK_6) ambienceEnabled_ = !ambienceEnabled_;
        if (key == SDLK_4) SetBreak(Page::Graphics);
        break;
    case Page::Areas:
        if (key == SDLK_1 || key == SDLK_2)
        {
            const int index = config_.FindTake(key == SDLK_1 ? "surface" : "antarctic");
            if (index < 0) return;
            SetBreak(Page::None);
            if (index != config_.ActiveTake) LoadTake(index, {}, true);
        }
        break;
    case Page::Rescue:
        if (key == SDLK_R && rescueSemi_ < 0)
        {
            SetBreak(Page::None);
            RecoverUpright();
        }
        else if ((key == SDLK_6 || key == SDLK_7) && haul_.Book().Semi() >= 0)
        {
            const int i = key == SDLK_7;
            if (haul_.Book().Tow(i) < 0) rescueSemi_ = i;
        }
        else if (enter && rescueSemi_ >= 0)
        {
            const int i = rescueSemi_;
            SetBreak(Page::None);
            if (!ResetSemi(i))
            {
                PushToast("仓库车位被占 · 挂车和货物保留原位");
                return;
            }
            haul_.Book().ReturnTruckCargo(haul_.Book().Semi(i));
            saveDirty_ = true;
            Checkpoint();
            PushToast(fmt::format("S0{} 已送回仓库 · 实物已退库", i + 4));
        }
        else if (enter)
        {
            SetBreak(Page::None);
            RecoverToGarage();
            Checkpoint();
        }
        break;
    case Page::Quit:
        if ((enter || (key == SDLK_1 && !NextWandering::northSample)) && Checkpoint())
        {
            SetBreak(Page::None);
            workLive_ = false;
            if (enter) GetEngine().RequestExit(0);
            else
            {
                sceneReady_ = false;
                startShift_ = false;
                menuConfirmNewGame_ = false;
                LoadMenuScene();
                orbitalMap_.Reset();
                hud_.ClearNotices();
            }
        }
        break;
    case Page::SaveError:
        if (enter || key == SDLK_F6)
        {
            if (Checkpoint()) SetBreak(Page::Menu);
        }
        else if (key == SDLK_2) SetBreak(Page::Discard);
        break;
    case Page::Discard:
        if (enter)
        {
            workLive_ = false;
            SetBreak(Page::Menu);
        }
        break;
    default: break;
    }
}

void NextWanderingGameInstance::DrawBreak()
{
    using namespace NextWandering::Ui;
    using Page = EBreak;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    BeginFrame(vp);
    auto* dl = ImGui::GetForegroundDrawList();
    const ImVec2 end(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
    const float u = std::min(vp->Size.x / 1920.0f, vp->Size.y / 1080.0f);
    // The game stays in view, dimmed, darker under the column on the left.
    dl->AddRectFilled(vp->Pos, end, IM_COL32(4, 8, 12, 120));
    const ImU32 shade = IM_COL32(4, 6, 9, 215);
    dl->AddRectFilledMultiColor(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x * 0.58f, end.y), shade, 0, 0, shade);

    const float left = vp->Pos.x + std::max(110.0f * u, vp->Size.x * 0.07f);
    const float wrap = 560.0f * u;
    const bool warn = break_ == Page::Rescue || break_ == Page::SaveError || break_ == Page::Discard;
    const auto accent = warn ? Col::Danger : Col::Brand;
    float y = vp->Pos.y + vp->Size.y * 0.22f;
    const char* area = NextWandering::northSample ? "FR-08 风脊" : IsAntarcticTake() ? "S-1 南极工区" : "N-017 保障区";
    dl->AddRectFilled({left, y + 8.0f * u}, {left + 26.0f * u, y + 10.0f * u}, accent);
    Tracked(dl, EFont::Bold, {left + 38.0f * u, y}, Col::Snow, area, 0.7f, 0.3f, 16.0f * u / Size(EFont::Bold));
    y += 34.0f * u;

    std::vector<SDL_Keycode> rows;
    std::vector<std::string> labels;
    std::vector<std::string> notes;
    auto heading = [&](const char* title)
    {
        Tracked(dl, EFont::Bold, {left, y}, IM_COL32_WHITE, title, 1.0f, 0.08f, 46.0f * u / Size(EFont::Bold), true);
        y += 84.0f * u;
    };
    auto line = [&](std::string_view text)
    {
        y += TextWrapped(dl, EFont::Body, {left, y}, Col::TextDim, text, wrap, 1.0f, 19.0f * u / Size(EFont::Body)) + 12.0f * u;
    };
    auto row = [&](SDL_Keycode code, std::string_view label, std::string_view note = {})
    {
        rows.push_back(code);
        labels.emplace_back(label);
        notes.emplace_back(note);
    };
    const auto status = [&]() -> std::string
    {
        if (NextWandering::northSample) return "单趟试驾 · 退出后重置";
        if (!workLive_) return "本次不保存 · 退出后放弃本次更改";
        if (store_.Status == NextWandering::FShiftStore::EStatus::Failed) return GamepadHints ? "保存失败 · 请选择重试保存" : "保存失败 · 按 F6 重试";
        const int truck = HaulTruck();
        if (truck >= 0 && truck < static_cast<int>(stations_.size()) && haul_.Book().Site(stations_[truck]))
            return "续玩停车点 · " + haul_.Book().SiteName(stations_[truck]);
        return "货物随车保留";
    };
    const auto onOff = [](const char* name, bool on) { return fmt::format("{}  ·  {}", name, on ? "开" : "关"); };
    std::string footnote;
    switch (break_)
    {
    case Page::LoadError:
        heading("工区加载失败");
        line("检查场景资源后重试，原有班次仍保留。");
        row(SDLK_RETURN, "重新加载工区");
        break;
    case Page::Menu:
        heading("暂停");
        row(SDLK_RETURN, "继续");
        if (!NextWandering::northSample && (mode_ == EMode::Drive || mode_ == EMode::Foot))
            row(SDLK_M, "合同与地图");
        if (haul_.Book().BedSwapEnabled() && IsFleetTruck(HaulTruck())) row(SDLK_K, "车库与改装");
        if (mode_ == EMode::Drive && haul_.Book().Towing(ActiveTruck())) row(SDLK_Y, "摘挂半挂车");
        if (CanReturnCargoHere()) row(SDLK_U, "退回当前货物");
        if (haul_.Book().ShiftComplete()) row(SDLK_R, "查看交班记录");
        if (mode_ == EMode::Drive) row(SDLK_5, "呼叫救援");
        row(SDLK_2, "操作说明");
        row(SDLK_3, "设置");
        if (workLive_) row(SDLK_4, "选择工区");
        row(SDLK_6, workLive_ ? "保存并退出" : "退出");
        footnote = status();
        break;
    case Page::Controls:
    {
        bool close = false;
        DrawControlsOverlay(dl, vp, 1.f, controlsGamepadTab_, &close);
        breakRows_ = {SDLK_ESCAPE};
        breakRow_ = 0;
        if (close) BreakKey(SDLK_ESCAPE);
        return;
    }
    case Page::Settings:
        heading("设置");
        row(SDLK_1, onOff("驾驶音效", driveAudio_));
        row(SDLK_5, onOff("背景音乐", musicEnabled_));
        row(SDLK_6, onOff("环境音效", ambienceEnabled_));
        row(SDLK_2, onOff("飘雪效果", snowEnabled_));
        row(SDLK_3, onOff("驾驶界面", showHud_));
        row(SDLK_4, "画质", "实时预览");
        footnote = "声音与界面开关本次运行生效，画质改动会保存。";
        break;
    case Page::Areas:
        heading("选择工区");
        line("切换前保存当前班次，货物随车留在原工区。");
        y += 12.0f * u;
        row(SDLK_1, "北工区", IsAntarcticTake() ? std::string_view{} : "当前");
        row(SDLK_2, "南工区", IsAntarcticTake() ? "当前" : std::string_view{});
        break;
    case Page::Rescue:
        if (rescueSemi_ >= 0)
        {
            heading("单独救援挂车？");
            line(fmt::format("S0{} 将送回仓库，所载 {} 格实物全部退回原点。其他车辆和交付进度保留。",
                             4 + rescueSemi_, haul_.Book().BayUsedSlots(haul_.Book().Semi(rescueSemi_))));
            y += 12.0f * u;
            row(SDLK_RETURN, "确认单挂救援");
            break;
        }
        heading("呼叫救援");
        line(haul_.Book().Towing(ActiveTruck())
                 ? "整组拖回补给站（半挂送回仓库）。若只需救车头，请先在暂停菜单选择「摘挂半挂车」。"
                 : "可尝试原地扶正，或断开绞盘将车辆拖回补给站。");
        if (haul_.Book().BayUsedSlots(ActiveTruck()) > 0)
            line("救援回库会将车上实物退回原仓库、散装货清空；原地扶正可保留货物。");
        y += 12.0f * u;
        row(SDLK_R, "原地扶正", "保留当前货物");
        row(SDLK_RETURN, "确认救援回库");
        if (haul_.Book().Semi() >= 0)
        {
            if (haul_.Book().Tow(0) < 0) row(SDLK_6, "仅救援 S04 短挂…");
            if (haul_.Book().Tow(1) < 0) row(SDLK_7, "仅救援 S05 长挂…");
        }
        break;
    case Page::Quit:
        heading(workLive_ ? "保存并退出？" : "退出本次作业？");
        line(status());
        y += 12.0f * u;
        if (!NextWandering::northSample) row(SDLK_1, workLive_ ? "保存并返回首页" : "返回首页");
        row(SDLK_RETURN, workLive_ ? "保存并退出游戏" : "退出游戏");
        break;
    case Page::SaveError:
        heading("保存失败");
        line("当前作业已暂停。检查存储空间和写入权限后重试。");
        y += 12.0f * u;
        row(SDLK_RETURN, "重试保存");
        row(SDLK_2, "放弃未保存的更改…");
        break;
    case Page::Discard:
        heading("停止保存？");
        line("此前的存档保留。本次后续进度不会写入，退出后丢失。");
        y += 12.0f * u;
        row(SDLK_RETURN, "确认停止保存");
        break;
    default: break;
    }
    if (break_ != Page::Menu)
        row(SDLK_ESCAPE, break_ == Page::LoadError && NextWandering::northSample ? "退出游戏" : "返回");

    // The highlighted row starts on the one Enter has always picked.
    if (breakRow_ < 0 || breakRow_ >= static_cast<int>(rows.size()))
    {
        const auto it = std::find(rows.begin(), rows.end(), SDLK_RETURN);
        breakRow_ = it == rows.end() ? 0 : static_cast<int>(it - rows.begin());
    }
    SDL_Keycode clicked = 0;
    const ImGuiIO& io = ImGui::GetIO();
    const bool moved = io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const float h = MenuRowHeight(u, !notes[i].empty(), 28.0f);
        const ImVec2 a(left - 18.0f * u, y), b(left + 460.0f * u, y + h - 6.0f * u);
        if (ImGui::IsMouseHoveringRect(a, b, false))
        {
            if (moved) breakRow_ = static_cast<int>(i);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) clicked = rows[i];
        }
        y += MenuRow(dl, {left, y}, u, labels[i], breakRow_ == static_cast<int>(i), 1.0f, notes[i],
                     Col::Secondary, 28.0f);
    }
    breakRows_ = std::move(rows);

    const float bottom = end.y - 64.0f * u;
    if (!footnote.empty())
        Text(dl, EFont::Body, {left, bottom - 40.0f * u}, Col::TextDim, footnote, 0.85f, false, 17.0f * u / Size(EFont::Body));
    float hx = left;
    hx += KeyHint(dl, {hx, bottom}, "Enter", "确认", 0.8f, Col::TextDim) + 22.0f * u;
    KeyHint(dl, {hx, bottom}, "Esc", break_ == Page::Menu ? "继续" : "返回", 0.8f, Col::TextDim);
    if (clicked) BreakKey(clicked);
}
