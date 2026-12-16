#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Subsystems/NextPhysics.hpp"

#include <SDL3/SDL.h>

bool NextWanderingGameInstance::CanPause() const
{
    return sceneReady_ && !loadingTake_ && startShift_ && !review_.Open() &&
           (mode_ == EMode::Drive || mode_ == EMode::Foot);
}

void NextWanderingGameInstance::SetBreak(EBreak page)
{
    if (break_ == page) return;
    if (break_ == EBreak::Workshop) CloseGarage();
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
        else if (key == SDLK_K && haul_.Book().BedSwapEnabled() && IsFleetTruck(HaulTruck())) OpenGarage();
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
        if (key == SDLK_4)
        {
            // Back to the game with the graphics panel up: changes are judged on the moving scene.
            SetBreak(Page::None);
            qualityPanel_.SetOpen(GetEngine(), true);
        }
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
        if ((key == SDLK_6 || key == SDLK_7) && haul_.Book().Semi() >= 0)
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
    dl->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), IM_COL32(4, 10, 17, 148));
    const float w = std::min(Px(720), vp->Size.x - Px(32));
    const float x = vp->Pos.x + (vp->Size.x - w) / 2;
    const float top = vp->Pos.y + (vp->Size.y - Px(650)) / 2;
    const float left = x + Px(38);
    const bool warn = break_ == Page::Rescue || break_ == Page::SaveError || break_ == Page::Discard;
    const auto accent = warn ? Col::Danger : Col::Amber;
    Plate(dl, {x, top}, {x + w, top + Px(650)}, 1, FPlateStyle{.AccentBar = accent});
    Caption(dl, {left, top + Px(30)}, accent, NextWandering::northSample ? "FR-08   /   WIND RIDGE" :
            IsAntarcticTake() ? "S-1   /   SOUTH" : "N-017   /   NORTH", 1);
    float y = top + Px(145);
    SDL_Keycode clicked = 0;
    auto heading = [&](const char* title)
    {
        Text(dl, EFont::Heading, {left, top + Px(61)}, Col::Text, title, 1);
    };
    auto line = [&](std::string_view text)
    {
        y += TextWrapped(dl, EFont::Body, {left, y}, Col::TextDim, text, w - Px(78), 1) + Px(20);
    };
    auto row = [&](SDL_Keycode code, const char* key, std::string_view label)
    {
        ImVec2 a(left - Px(8), y), b(x + w - Px(30), y + Px(52));
        const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
        if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) clicked = code;
        dl->AddRectFilled(a, b, hover ? Col::PlateRaised : IM_COL32(120, 150, 180, 19), Px(4));
        Keycap(dl, {left + Px(6), y + Px(13)}, key, 1, hover);
        Text(dl, EFont::Body, {left + Px(104), y + Px(13)}, hover ? accent : Col::Text, label, 1);
        y += Px(break_ == Page::Menu ? 55 : 60);
    };
    const auto status = [&]() -> std::string
    {
        if (NextWandering::northSample) return "单趟试驾 · 退出后重置";
        if (!workLive_) return "本次不保存 · 退出后放弃本次更改";
        if (store_.Status == NextWandering::FShiftStore::EStatus::Failed) return "保存失败 · 按 F6 重试";
        const int truck = HaulTruck();
        if (truck >= 0 && truck < static_cast<int>(stations_.size()) && haul_.Book().Site(stations_[truck]))
            return "货物随车保留 · 续玩停车点  " + haul_.Book().SiteName(stations_[truck]);
        return "货物随车保留 · 按站续玩";
    };
    switch (break_)
    {
    case Page::LoadError:
        heading("工区加载失败");
        line("检查场景资源后重试，原有班次仍保留。");
        row(SDLK_RETURN, "Enter", "重新加载工区");
        break;
    case Page::Menu:
        heading("作业暂停");
        line(status());
        row(SDLK_RETURN, "Enter", "继续作业    /    Esc");
        if (haul_.Book().BedSwapEnabled() && IsFleetTruck(HaulTruck())) row(SDLK_K, "K", "车库    /    改装与车队");
        row(SDLK_2, "2", "操作说明");
        row(SDLK_3, "3", "设置");
        if (workLive_) row(SDLK_4, "4", "选择工区");
        if (mode_ == EMode::Drive) row(SDLK_5, "5", "呼叫救援");
        row(SDLK_6, "6", workLive_ ? "保存并退出" : "退出");
        break;
    case Page::Controls:
        heading("操作说明");
        line("W 前进     S 制动     A / D 转向     Space 手刹");
        line("1 低速挡     2 自动挡     3 高速挡     4 倒车挡");
        line(haul_.Book().BedSwapEnabled() ? "Q 全驱  X 差速锁  T 装卸  U 退货  K 改装  I 对位  Y 挂接/摘挂"
                                          : "Q 全驱     X 差速锁     T 停稳装卸或退货");
        line("R 原地扶正并保留货物     B 救援回库");
        if (!NextWandering::northSample)
        {
            line("按住 Tab 鼠标选点     F 快挂收缆     G 脱钩     V 换点");
            line("E 上下车     C 切换视角     M 全图     J 切换合同");
        }
        else line("M 地面调度台");
        line("Enter 查看交班记录     H 显示或隐藏界面");
        break;
    case Page::Settings:
        heading("设置");
        line("声音与界面开关本次运行生效，画质改动会保存。");
        row(SDLK_1, "1", driveAudio_ ? "驾驶音效    开" : "驾驶音效    关");
        row(SDLK_2, "2", snowEnabled_ ? "飘雪效果    开" : "飘雪效果    关");
        row(SDLK_3, "3", showHud_ ? "驾驶界面    开" : "驾驶界面    关");
        row(SDLK_4, "4", "画质    边玩边调 · F5");
        row(SDLK_5, "5", musicEnabled_ ? "背景音乐    开" : "背景音乐    关");
        row(SDLK_6, "6", ambienceEnabled_ ? "环境音效    开" : "环境音效    关");
        break;
    case Page::Areas:
        heading("选择工区");
        line("切换前保存当前班次，货物随车留在原工区。");
        row(SDLK_1, "1", IsAntarcticTake() ? "北工区" : "北工区    当前");
        row(SDLK_2, "2", IsAntarcticTake() ? "南工区    当前" : "南工区");
        break;
    case Page::Rescue:
        if (rescueSemi_ >= 0)
        {
            heading("确认单独救援挂车？");
            line(fmt::format("S0{} 将送回仓库，所载 {} 格实物全部退回原点。其他车辆和交付进度保留。",
                             4 + rescueSemi_, haul_.Book().BayUsedSlots(haul_.Book().Semi(rescueSemi_))));
            row(SDLK_RETURN, "Enter", "确认单挂救援");
            break;
        }
        heading("确认救援回库？");
        line(haul_.Book().Towing(ActiveTruck()) ? "整组救援 · 半挂送回仓库。只救车头请先按 Y 摘挂。" : "救援将断开绞盘，把车辆拖回补给站。");
        if (haul_.Book().BayUsedSlots(ActiveTruck()) > 0)
            line("车上实物退回原仓库，散装货清空。已交付的货物保留。");
        line("只需扶正车辆时，返回驾驶按 R，货物不会丢失。");
        row(SDLK_RETURN, "Enter", "确认救援");
        if (haul_.Book().Semi() >= 0)
        {
            if (haul_.Book().Tow(0) < 0) row(SDLK_6, "6", "仅救援 S04 短挂…");
            if (haul_.Book().Tow(1) < 0) row(SDLK_7, "7", "仅救援 S05 长挂…");
        }
        break;
    case Page::Quit:
        heading(workLive_ ? "保存并退出？" : "退出本次作业？");
        line(status());
        if (!NextWandering::northSample) row(SDLK_1, "1", workLive_ ? "保存并返回首页" : "返回首页");
        row(SDLK_RETURN, "Enter", workLive_ ? "保存并退出游戏" : "退出游戏");
        break;
    case Page::SaveError:
        heading("保存失败");
        line("当前作业已暂停。检查存储空间和写入权限后重试。");
        row(SDLK_RETURN, "Enter", "重试保存");
        row(SDLK_2, "2", "放弃未保存的更改…");
        break;
    case Page::Discard:
        heading("停止保存？");
        line("此前的存档保留。本次后续进度不会写入，退出后丢失。");
        row(SDLK_RETURN, "Enter", "确认停止保存");
        break;
    default: break;
    }
    y = top + Px(570);
    if (break_ == Page::Menu && workLive_)
        row(SDLK_F6, "F6", "立即保存并继续");
    else if (break_ != Page::Menu)
        row(SDLK_ESCAPE, "Esc", break_ == Page::LoadError && NextWandering::northSample ? "退出游戏" : "返回");
    if (clicked) BreakKey(clicked);
}
