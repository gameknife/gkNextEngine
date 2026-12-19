#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Engine/Assets/Core/Scene.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Runtime/Engine.hpp"

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>

namespace
{
    // Matches the isolated hangar in motor_pool.scad. Only render nodes enter this space.
    const glm::vec3 garageOrigin(0, -350, 0);
}

int NextWanderingGameInstance::GarageLane(int truck) const
{
    if (!IsFleetTruck(truck)) return -1;
    int lane = 0;
    for (int i = 0; i < truck; ++i)
        if (IsFleetTruck(i)) ++lane;
    return lane < static_cast<int>(NextWandering::FRuntimeLights::garageBays.size()) ? lane : -1;
}

NextWandering::FConvoyPose NextWanderingGameInstance::GaragePose(int truck, bool apron,
                                                                 const NextWandering::FSiteMarker* site) const
{
    NextWandering::FConvoyPose pose{};
    if (site)
    {
        pose.Position = site->Position;
        pose.Rotation = site->Rotation;
    }
    if (site || haul_.GarageSpot(pose.Position, pose.Rotation))
    {
        // nw_garage: +X in site space is the outward normal, +Z runs across the doors.
        const int lane = GarageLane(truck);
        const float lateral = lane < 0 ? 0.f : NextWandering::FRuntimeLights::garageBays[lane];
        pose.Position += pose.Rotation * glm::vec3(apron ? 14.f : -4.5f, 0, lateral);
    }
    return pose;
}

bool NextWanderingGameInstance::InGarageBay(int truck) const
{
    if (GarageLane(truck) < 0 || haul_.Book().Towing(truck)) return false;
    const bool live = truck == ActiveTruck();
    if (live && vehicle_.SpeedKmh() > 1.8f) return false;
    const auto target = GaragePose(truck);
    const auto parked = convoy_.CurrentPose(truck);
    const auto pos = live ? vehicle_.GroundPosition() : parked.Position;
    const auto rot = live ? vehicle_.BodyRotation() : parked.Rotation;
    const auto local = glm::inverse(target.Rotation) * (pos - target.Position);
    const auto axis = glm::inverse(target.Rotation) * (rot * glm::vec3(1, 0, 0));
    // Allow nose-in or reverse parking. A transverse truck must not occupy two slots.
    return std::abs(local.x) <= 4.5f && std::abs(local.z) <= 3.2f &&
           std::abs(axis.x) >= 0.707f && (rot * glm::vec3(0, 1, 0)).y > 0.7f;
}

void NextWanderingGameInstance::OpenGarage()
{
    const int truck = HaulTruck();
    garageTarget_ = -1;
    garageFleet_ = true;
    garageCameraX_ = 0;
    garageSlideTime_ = 1;
    garageYaw_ = 0.96f;
    garagePitch_ = 0.34f;
    garageZoom_ = 1;
    garageNotice_.clear();
    SetBreak(EBreak::Workshop);

    auto& scene = GetEngine().GetScene();
    auto& air = scene.GetEnvSettings().Atmosphere;
    // Dim outdoor headlamps for the indoor exposure without changing the work lights.
    std::vector<std::pair<size_t, glm::vec4>> emission;
    auto& materials = scene.Materials();
    for (size_t i = 0; i < materials.size(); ++i)
    {
        auto& m = materials[i].gpuMaterial_;
        if (m.MaterialModel != Assets::Material::Enum::DiffuseLight || materials[i].name_.starts_with("NW Runtime")) continue;
        emission.emplace_back(i, m.Diffuse);
        m.Diffuse = glm::vec4(glm::vec3(m.Diffuse) * 0.29f, m.Diffuse.w);
    }
    scene.MarkMaterialsDirty();
    restoreGarageLighting_ = [this, lights = scene.Lights(), fog = air.FogDensity, snow = snowfall_.Strength,
                              emission = std::move(emission)]()
    {
        auto& world = GetEngine().GetScene();
        world.Lights() = lights;
        for (const auto& [index, value] : emission) world.Materials()[index].gpuMaterial_.Diffuse = value;
        world.MarkMaterialsDirty();
        world.GetEnvSettings().Atmosphere.FogDensity = fog;
        snowfall_.Strength = snow;
    };
    air.FogDensity = 0;
    snowfall_.Strength = 0;
    runtimeLights_.LightGarage(scene, garageOrigin);
    // Count every fleet hull before filtering. An absent truck leaves its own bay empty.
    const auto& lanes = NextWandering::FRuntimeLights::garageBays;
    for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
    {
        if (!IsFleetTruck(i)) continue;
        const int slot = GarageLane(i);
        if (slot < 0 || i >= static_cast<int>(garagePresets_.size())) continue;
        if (!InGarageBay(i)) continue;
        const auto* rig = convoy_.GetTransporter(i);
        const auto& root = rig->Root;
        if (!root) continue;
        garagePoses_.push_back({root, root->Translation(), root->Rotation(), i, slot});
        auto offset = glm::vec3(lanes[slot], 0, 0);
        if (rig->Chassis) offset -= rig->Chassis->Translation();
        root->SetTranslation(garageOrigin + offset);
        root->SetRotation(glm::angleAxis(glm::radians(90.f), glm::vec3(0, 1, 0)));
        root->RecalcTransform(true);
    }
    const auto selected = std::find_if(garagePoses_.begin(), garagePoses_.end(),
                                       [truck](const auto& pose) { return pose.Index == truck; });
    garageFleet_ = selected == garagePoses_.end();
    if (!garagePoses_.empty()) SelectGarageTruck(garageFleet_ ? garagePoses_.front() : *selected, true);
    scene.MarkDirty();
}

void NextWanderingGameInstance::SelectGarageTruck(const FDisplayPose& pose, bool immediate)
{
    if (garageTarget_ == pose.Index) return;
    garageTarget_ = pose.Index;
    const auto& book = haul_.Book();
    previewFlat_ = book.Flatbed(garageTarget_);
    previewSaddle_ = book.Saddle(garageTarget_);
    previewSetup_ = book.Setup(garageTarget_);
    garageSlideFrom_ = garageCameraX_;
    garageSlideTo_ = NextWandering::FRuntimeLights::garageBays[pose.Bay];
    garageSlideTime_ = immediate ? 1.f : 0.f;
    if (immediate) garageCameraX_ = garageSlideTo_;
}

void NextWanderingGameInstance::SlideGarageCamera(float dt)
{
    if (garageSlideTime_ >= 1.f) return;
    const float duration = 0.44f + std::abs(garageSlideTo_ - garageSlideFrom_) * 0.018f;
    garageSlideTime_ = std::min(1.f, garageSlideTime_ + dt / duration);
    garageCameraX_ = glm::mix(garageSlideFrom_, garageSlideTo_, glm::smoothstep(0.f, 1.f, garageSlideTime_));
}

void NextWanderingGameInstance::CloseGarage()
{
    for (const auto& pose : garagePoses_)
    {
        pose.Root->SetTranslation(pose.Position);
        pose.Root->SetRotation(pose.Rotation);
        pose.Root->RecalcTransform(true);
    }
    garagePoses_.clear();
    if (restoreGarageLighting_) restoreGarageLighting_();
    restoreGarageLighting_ = {};
    GarageAppearance(false);
    garageTarget_ = -1;
}

void NextWanderingGameInstance::GarageAppearance(bool preview)
{
    const int truck = garageTarget_;
    if (truck < 0) return;
    const auto& book = haul_.Book();
    haul_.SetTruckAppearance(truck, preview ? previewFlat_ : book.Flatbed(truck),
                             preview ? previewSaddle_ : book.Saddle(truck), preview ? previewSetup_ : book.Setup(truck),
                             true);
    GetEngine().GetScene().MarkDirty();
}

NextWandering::FCameraSample NextWanderingGameInstance::GarageCamera() const
{
    const auto up = glm::vec3(0, 1, 0);
    const auto center = garageOrigin + glm::vec3(garageCameraX_, 1.8f, 0);
    // The display shed uses the same +Y SCAD opening as the field garage (-Z in engine space).
    const float distance = std::min((garageTarget_ < 0 ? 28.f : haul_.Book().Setup(garageTarget_).Scout() ? 11.f : 18.5f) * garageZoom_, 29.f);
    const auto side = glm::vec3(-std::cos(garageYaw_), 0, -std::sin(garageYaw_));
    const auto right = glm::cross(up, side);
    const float flank = glm::smoothstep(0.65f, 0.95f, std::abs(side.x));
    const float pitch = std::max(garagePitch_, glm::mix(0.08f, 0.48f, flank));
    const auto direction = side * std::cos(pitch) + up * std::sin(pitch);
    const auto offset = direction - right * 0.157f;
    // Keep the eye below the hoist and inside the walls when orbiting behind the cab.
    // Widen the lens on approach to retain the same framing.
    const float rear = 10.4f / std::max(0.01f, offset.z);
    const float wall = (18.9f - std::copysign(1.f, offset.x) * garageCameraX_) / std::max(0.01f, std::abs(offset.x));
    const float ceiling = 5.8f / std::max(0.01f, offset.y);
    const float limit = std::min({distance, rear, wall, ceiling});
    const float outside = glm::smoothstep(3.4f, 6.2f, -offset.z * limit);
    NextWandering::FCameraSample camera;
    camera.FocalDistance = glm::mix(limit, distance, outside);
    camera.FovDeg = glm::degrees(2.f * std::atan(std::tan(glm::radians(20.f)) * distance / camera.FocalDistance));
    camera.Position = center + offset * camera.FocalDistance;
    const auto aim = center - right * (0.157f * camera.FocalDistance);
    camera.Rotation = glm::normalize(glm::quat_cast(glm::inverse(glm::lookAtRH(camera.Position, aim, up))));
    return camera;
}

void NextWanderingGameInstance::GarageKey(SDL_Keycode key)
{
    using Page = EBreak;
    const bool enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;
    const int active = garageTarget_;
    auto& ledger = haul_.Book();
    garageNotice_.clear();
    if (key == SDLK_ESCAPE)
    {
        SetBreak(Page::None);
        return;
    }
    if (active < 0) return;
    if (key == SDLK_TAB)
    {
        garageFleet_ = !garageFleet_;
        GarageAppearance(!garageFleet_);
        return;
    }
    if (key == SDLK_A || key == SDLK_D)
    {
        garageYaw_ += key == SDLK_A ? -0.45f : 0.45f;
        return;
    }
    if (key == SDLK_R)
    {
        garageYaw_ = 0.96f;
        garagePitch_ = 0.34f;
        garageZoom_ = 1.0f;
        return;
    }
    if (garageFleet_)
    {
        if (key == SDLK_UP || key == SDLK_DOWN)
        {
            const int count = static_cast<int>(garagePoses_.size());
            const auto it = std::find_if(garagePoses_.begin(), garagePoses_.end(),
                                         [active](const auto& pose) { return pose.Index == active; });
            const int row = static_cast<int>(it - garagePoses_.begin());
            SelectGarageTruck(garagePoses_[(row + count + (key == SDLK_UP ? -1 : 1)) % count], false);
        }
        if (!enter) return;
        if (active == ActiveTruck())
        {
            GarageKey(SDLK_TAB);
            return;
        }
        SetBreak(Page::None);
        DriveTruckFromMap(active);
        if (ActiveTruck() == active) Checkpoint();
        return;
    }
    auto& preset = garagePresets_[active];
    if (key == SDLK_P)
    {
        if (!workLive_)
        {
            garageNotice_ = "当前班次无法保存";
            return;
        }
        preset = {previewSetup_, previewFlat_, previewSaddle_, true};
        saveDirty_ = true;
        if (Checkpoint())
            garageNotice_ = "已收藏当前方案 · 尚未安装";
        return;
    }
    const bool bedKey = key == SDLK_0 || key == SDLK_1 || key == SDLK_2 || key == SDLK_5 ||
                        key == SDLK_9 || key == SDLK_F || key == SDLK_LEFT || key == SDLK_RIGHT;
    if (bedKey && previewSetup_.Scout())
    {
        garageNotice_ = "侦察车使用专用单格装备箱";
        return;
    }
    if (bedKey) previewSetup_.Module = NextWandering::EModule::None;
    if (key == SDLK_9 || key == SDLK_F)
    {
        previewSetup_.Bare = previewFlat_ = previewSaddle_ = false;
        previewSetup_.Module = key == SDLK_9 ? NextWandering::EModule::Repair : NextWandering::EModule::Tank;
    }
    else if (key == SDLK_L)
    {
        if (!preset.Saved)
        {
            garageNotice_ = "先按 P 收藏当前方案";
            return;
        }
        previewSetup_ = preset.Setup;
        previewFlat_ = preset.Flat;
        previewSaddle_ = preset.Saddle;
        garageNotice_ = "已调用收藏 · 按 Enter 安装";
    }
    else if (key == SDLK_1 || key == SDLK_LEFT)
    {
        previewSetup_.Bare = false;
        previewFlat_ = false;
        previewSaddle_ = false;
    }
    else if (key == SDLK_2 || key == SDLK_RIGHT)
    {
        previewSetup_.Bare = false;
        previewFlat_ = true;
        previewSaddle_ = false;
    }
    else if (key == SDLK_5 && haul_.Book().Semi() >= 0)
    {
        previewSetup_.Bare = false;
        previewFlat_ = false;
        previewSaddle_ = true;
    }
    else if (key == SDLK_0)
    {
        previewFlat_ = previewSaddle_ = false;
        previewSetup_.Bare = true;
    }
    else if (key == SDLK_6) previewSetup_.Lamps = !previewSetup_.Lamps;
    else if (key == SDLK_7) previewSetup_.Guard = !previewSetup_.Guard;
    else if (key == SDLK_8) previewSetup_.Rack = !previewSetup_.Rack;
    else if (key == SDLK_3)
        previewSetup_.Heavy = !previewSetup_.Heavy;
    else if (key == SDLK_4)
    {
        using Tire = NextWandering::ETire;
        previewSetup_.Tire = previewSetup_.Tire == Tire::Road ? Tire::Snow
            : previewSetup_.Tire == Tire::Snow                ? Tire::Studded
                                                              : Tire::Road;
    }
    else if (enter)
    {
        const int truck = active;
        auto& book = ledger;
        if (ActiveTruck() == truck && std::abs(vehicle_.ForwardSpeedMs()) > 0.5f)
        {
            garageNotice_ = "请先停车再安装";
            return;
        }
        if (!book.BedSwapEnabled() || truck < 0 || !book.Bay(truck).empty() || book.Towing(truck) ||
            (previewSaddle_ && book.Semi() < 0))
        {
            garageNotice_ = "请先卸货并摘挂再安装";
            return;
        }
        if (ActiveTruck() == truck && !vehicle_.Refit(GetEngine().GetPhysicsEngine(), previewSetup_))
        {
            SetBreak(Page::None);
            PushToast("改装失败 · 保留原配置");
            return;
        }
        if (!book.FitSetup(truck, previewFlat_, previewSetup_, previewSaddle_))
        {
            if (ActiveTruck() == truck) vehicle_.Refit(GetEngine().GetPhysicsEngine(), book.Setup(truck));
            garageNotice_ = "当前车辆无法安装此方案";
            return;
        }
        semiCamera_ = false;
        haul_.ResetShockTracking();
        SyncCargoLoad();
        saveDirty_ = true;
        if (Checkpoint())
        {
            SetBreak(Page::None);
            haul_.BeginService(truck, true);
            PlayMechanism("fit", 0.24f);
            BeginHoist(0.82f);
            PushToast(fmt::format("已安装 · {} · {} · {}", book.BedName(truck), previewSetup_.EngineName(),
                                  previewSetup_.TireName()));
        }
    }
    else
        return;
    if (break_ == Page::Workshop)
        GarageAppearance(true);
}

std::string NextWanderingGameInstance::DepartureAdvice() const
{
    const auto& book = haul_.Book();
    if (garageFleet_ || !book.Expedition() || book.Tracked() < 0 || garageTarget_ < 0) return {};
    const auto& job = book.Contracts()[book.Tracked()];
    const auto& kit = previewSetup_;
    const bool patrol = job.Id == "patrol" || job.Id == "recover_light";
    const bool repair = job.Id == "recover_heavy";
    const bool mine = job.Id == "first_flint";
    const bool ridge = job.Id == "ridge_station";
    if (patrol)
        return kit.Scout() ? "南堆场硬路 · 侦察箱随车，越野胎即可" : "巡检与便携维修件需由 SC-04 运送";
    if (mine || repair)
    {
        if (!kit.Light()) return "接管 LT-06 轻卡，再到 02 车位整备";
        if (repair && !kit.Repair()) return "大修组件需维修斗 · 请选择维修斗";
        if (mine && (kit.Service() || kit.Bare || previewSaddle_ || previewFlat_))
            return "散矿需带框斗 · 请选择带框斗";
        if (kit.Tire == NextWandering::ETire::Snow)
            return repair ? "深雪胎 · 沿旧辙进抢修点，低挡配合差速锁" : "深雪胎 · 左走近路，满载提前切低挡";
        if (kit.Tire == NextWandering::ETire::Studded)
            return repair ? "冰钉胎 · 抢修点深雪易陷，建议切换轮胎" : "冰钉胎 · 蓝桩冰面可抄近路，弯前减速";
        return repair ? "公路胎 · 沿黄桩绕行，末段深雪建议换胎" : "公路胎 · 满载走黄桩主路，避开深雪";
    }
    if (ridge || job.Id == "west_bridge")
    {
        if (kit.Scout()) return "西线工程运输 · 建议接管 SF 重卡";
        if (kit.Bare || kit.Service()) return "需要货台 · 请选择带框斗或平板斗";
        if (ridge) return previewSaddle_ ? "拖挂走盘山路 · 回头弯提前减速" :
            kit.Heavy ? "增扭引擎 · 可走直攀便道，易碎货物低挡稳油" : "原厂动力 · 选盘山路缓升，保护电池";
        return previewSaddle_ ? "钢梁可一次运齐 · 先挂接再装货" :
            kit.Heavy ? "每趟一段钢梁 · 增扭起步，满油门更费油" : "每趟一段钢梁 · 可预览增扭引擎";
    }
    return {};
}

void NextWanderingGameInstance::DrawGarage()
{
    using namespace NextWandering::Ui;
    using Surface = NextWandering::ESurfaceType;
    auto* vp = ImGui::GetMainViewport();
    BeginFrame(vp);
    auto* dl = ImGui::GetForegroundDrawList();
    const auto& book = haul_.Book();
    const float left = vp->Pos.x;
    const float top = vp->Pos.y;
    const float bottom = top + vp->Size.y;
    const float width = std::min(vp->Size.x * 0.37f, Px(490));
    const float x = left + Px(30);
    const float edge = left + width - Px(30);
    const float span = edge - x;
    const float unit = std::min(Px(1), vp->Size.y / 960.0f);
    const auto y = [&](float v) { return top + v * unit; };
    garageKeys_.clear();
    SDL_Keycode action = 0;
    auto label = [&](EFont font, float tx, float ty, ImU32 col, std::string_view value, float maxWidth)
    {
        Text(dl, font, {tx, ty}, col, value, 1, false,
             std::min(1.0f, maxWidth / std::max(1.0f, Measure(font, value).x)));
    };
    auto button = [&](float bx, float by, float w, float h, SDL_Keycode code, const char* key, std::string_view title,
                      bool selected = false, bool primary = false)
    {
        const ImVec2 a{bx, by}, b{bx + w, by + h};
        const bool focusable = !garageFleet_ && code != SDLK_TAB && code != SDLK_ESCAPE && code != SDLK_RETURN;
        const bool focused = GamepadHints && focusable && garageRow_ == static_cast<int>(garageKeys_.size());
        if (focusable) garageKeys_.push_back(code);
        const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
        if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            action = code;
        const ImU32 fill = primary ? Col::Amber : hover || selected ? Col::PlateRaised : Col::Plate;
        Plate(dl, a, b, 1,
              FPlateStyle{.Fill = fill,
                          .Outline = selected || hover ? Col::Amber : Col::Hairline,
                          .AccentBar = selected ? Col::Amber : 0,
                          .Chamfer = 5});
        if (focused) dl->AddRect(a, b, Col::Nav, Px(4), 0, Px(3));
        const float ky = by + h * .5f - Px(13);
        float tx = bx + Px(12);
        if (!GamepadHints) tx += Text(dl, EFont::Bold, {tx, ky}, primary ? Col::Ink : Col::Secondary, key, 1) + Px(12);
        const char* badge = focused ? "@A" : code == SDLK_TAB ? "@Y" : code == SDLK_RETURN ? "@X" :
                            code == SDLK_ESCAPE ? "@B" : nullptr;
        if (GamepadHints && badge) tx += Keycap(dl, {tx, ky}, badge, 1) + Px(8);
        label(EFont::Bold, tx, by + h * 0.5f - Size(EFont::Bold) * 0.5f,
              primary        ? Col::Ink
                  : selected ? Col::Amber
                             : Col::Text,
              title, bx + w - tx - Px(12));
    };
    dl->AddRectFilled({left, top}, {left + width, bottom}, Col::Plate);
    dl->AddRectFilled({left, top}, {left + Px(5), bottom}, Col::Amber);
    GameEmblem(dl, {x, y(20)}, 30 * unit, 1);
    Caption(dl, {x + 42 * unit, y(24)}, Col::Amber, IsAntarcticTake() ? "SNOWLINE FREIGHT   /   S-1" : "SNOWLINE FREIGHT   /   N-017", 1);
    label(EFont::Heading, x, y(60), Col::Text, garageFleet_ ? "车队调度" : "车辆改装", span);
    if (garageTarget_ < 0)
    {
        label(EFont::Heading, x, y(205), Col::Amber, "车库暂无车辆", span);
        label(EFont::Body, x, y(296), Col::Text, "将车辆驶入" + book.SiteName(book.GarageSite()), span);
        label(EFont::Body, x, y(345), Col::Secondary, fmt::format("驶入 {:02} 号车位，停稳并摘挂", GarageLane(HaulTruck()) + 1), span);
        label(EFont::Body, x, y(410), Col::Secondary, GamepadHints ? "返回关卡按 VIEW 查看外勤车辆和挂车" : "返回关卡按 M 查看外勤车辆和挂车", span);
        button(x, y(854), span, 64 * unit, SDLK_ESCAPE, "Esc", "返回关卡", false, true);
        if (action) GarageKey(action);
        return;
    }
    const int truck = garageTarget_;
    const auto current = book.Setup(truck);
    const auto& preset = garagePresets_[truck];
    button(x, y(119), span, 51 * unit, SDLK_TAB, "Tab", garageFleet_ ? "改装选中车辆" : "查看在库车辆");
    const float mid = left + width + (vp->Size.x - width) * 0.5f;
    const float right = left + vp->Size.x;
    const auto code = TruckCode(garageTarget_);
    const auto detail = garageFleet_ ? book.BedName(garageTarget_)
        : previewSetup_.Scout()      ? "侦察箱"
        : previewSetup_.Service()    ? (previewSetup_.Repair() ? "维修斗" : "油罐斗")
        : previewSetup_.Bare         ? "裸车架"
        : previewSaddle_             ? "牵引座"
        : previewFlat_               ? "平板斗"
                                     : "带框斗";
    const auto badge = fmt::format("{}    /    {}    ·    {}", code, detail, garageFleet_ ? "车队实况" : "改装预览");
    const float badgeWidth = Measure(EFont::Bold, badge).x + Px(44);
    Plate(dl, {mid - badgeWidth / 2, y(32)}, {mid + badgeWidth / 2, y(86)}, 1, FPlateStyle{.AccentBar = Col::Amber});
    Text(dl, EFont::Bold, {mid - badgeWidth / 2 + Px(22), y(59) - Size(EFont::Bold) / 2}, Col::Text, badge, 1);
    if (!garageFleet_ && book.Expedition())
    {
        auto advice = DepartureAdvice();
        if (GamepadHints)
        {
            for (const char* prefix : {"按 9 ", "按 1 ", "按 2 ", "按 3 ", "按 4 "})
                if (const auto pos = advice.find(prefix); pos != advice.npos) advice.erase(pos, std::strlen(prefix));
        }
        const auto kit = fmt::format("灯束 {:.0f} m     碰撞减伤 {:.0f}%     绞盘 {:.0f} m", previewSetup_.BeamRange(),
            (1.f - previewSetup_.ImpactScale()) * 100.f, std::max(28.f, config_.Winch.MaxRangeMeters) + previewSetup_.CableExtension());
        const float cardWidth = std::min(right - left - width - Px(56),
            std::max(Measure(EFont::Bold, advice).x, Measure(EFont::Body, kit).x) + Px(48));
        const float x0 = mid - cardWidth * 0.5f;
        Plate(dl, {x0, y(100)}, {x0 + cardWidth, y(advice.empty() ? 148 : 186)}, 1,
              FPlateStyle{.AccentBar = Col::Amber});
        if (!advice.empty())
            label(EFont::Bold, x0 + Px(22), y(124) - Size(EFont::Bold) / 2, Col::Text, advice, cardWidth - Px(44));
        label(EFont::Body, x0 + Px(22), y(advice.empty() ? 124 : 162) - Size(EFont::Body) / 2, Col::Secondary, kit, cardWidth - Px(44));
    }
    if (garageFleet_)
    {
        int row = 0;
        for (const auto& pose : garagePoses_)
        {
            const int i = pose.Index;
            const bool selected = garageTarget_ == i;
            const float pos = y(191 + 58 * row++);
            const ImVec2 a{x, pos}, b{edge, pos + 52 * unit};
            const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
            if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                SelectGarageTruck(pose, false);
            }
            Plate(dl, a, b, 1,
                  FPlateStyle{.Fill = hover || selected ? Col::PlateRaised : Col::Plate,
                              .Outline = selected ? Col::Amber : Col::Hairline,
                              .Chamfer = 4});
            const auto line = fmt::format("{:02}    {}    {}    {}/{} 格{}", pose.Bay + 1, TruckCode(i), book.BedName(i),
                                          book.BayUsedSlots(i), book.BayCapacity(i), i == ActiveTruck() ? "    当前" : "");
            label(EFont::Bold, x + Px(14), pos + 26 * unit - Size(EFont::Bold) / 2, selected ? Col::Amber : Col::Text,
                  line, span - Px(28));
        }
        const int id = garageTarget_;
        label(EFont::Body, x, y(727), Col::Secondary, book.SiteName(book.GarageSite()), span);
        const auto setup = book.Setup(id);
        label(EFont::Body, x, y(761), Col::Nav,
              fmt::format("{}   /   {}    ·    {:.0f} L", setup.EngineName(), setup.TireName(),
                                    id == ActiveTruck()      ? vehicle_.FuelLiters()
                                        : truckFuel_[id] < 0 ? vehicle_.FuelCapacity()
                                                             : truckFuel_[id]),
              span);
        std::string freight;
        for (const auto& item : book.Bay(id))
            freight += book.CargoName(item.Type) + "  ";
        label(EFont::Body, x, y(795), Col::Text, freight.empty() ? "空载" : freight, span);
    }
    else
    {
        const float half = (span - Px(10)) * 0.5f;
        const float col = edge - half;
        if (previewSetup_.Scout())
        {
            label(EFont::Body, x, y(196), Col::Amber, "SC-04   /   四轮侦察车", span);
            label(EFont::Body, x, y(250), Col::Text, "单格装备箱 · 巡线与便携抢修", span);
            label(EFont::Body, x, y(306), Col::Secondary, "专用动力、轮胎与车身附件", span);
        }
        else
        {
            button(x, y(188), half, 44 * unit, SDLK_1, "1", "带框斗  2 格", !previewFlat_ && !previewSaddle_ && !previewSetup_.Bare && !previewSetup_.Service());
            button(col, y(188), half, 44 * unit, SDLK_2, "2", "平板斗  2 格", previewFlat_);
            if (book.Semi() >= 0) button(x, y(239), half, 44 * unit, SDLK_5, "5", "牵引座", previewSaddle_);
            button(col, y(239), half, 44 * unit, SDLK_0, "0", "裸车架", previewSetup_.Bare);
            button(x, y(290), half, 44 * unit, SDLK_9, "9", "维修斗", previewSetup_.Repair());
            button(col, y(290), half, 44 * unit, SDLK_F, "F", "油罐斗", previewSetup_.Module == NextWandering::EModule::Tank);
        }
        label(EFont::Body, x, y(352), Col::TextDim, "动力与轮胎", span);
        button(x, y(384), half, 50 * unit, SDLK_3, "3", previewSetup_.EngineName(), current.Heavy != previewSetup_.Heavy);
        button(col, y(384), half, 50 * unit, SDLK_4, "4", previewSetup_.TireName(), current.Tire != previewSetup_.Tire);
        label(EFont::Body, x, y(457), Col::TextDim, "外部装备    /    点击装卸", span);
        button(x, y(489), half, 49 * unit, SDLK_6, "6", previewSetup_.Scout() ? "探照灯" : "雾灯组", previewSetup_.Lamps);
        button(col, y(489), half, 49 * unit, SDLK_7, "7", previewSetup_.Scout() ? "护杠" : "防撞梁", previewSetup_.Guard);
        button(x, y(546), span, 49 * unit, SDLK_8, "8", previewSetup_.Scout() ? "巡线器材架" : "车顶救援装备架", previewSetup_.Rack);
        label(EFont::Body, x, y(628), Col::TextDim, "性能对比       已装   /   预览", span);
        auto meter = [&](float v, const char* name, float from, float to, bool lower = false)
        {
            const auto tint = from == to ? Col::Secondary : (to > from) != lower ? Col::Ok : Col::Amber;
            label(EFont::Body, x, y(v), Col::Text, name, span * 0.24f);
            const float bar = x + span * 0.26f;
            const float len = span * 0.33f;
            dl->AddRectFilled({bar, y(v + 6)}, {bar + len, y(v + 15)}, Col::Hairline);
            dl->AddRectFilled({bar, y(v + 6)}, {bar + len * to / 2.2f, y(v + 15)}, tint);
            const float mark = bar + len * from / 2.2f;
            dl->AddLine({mark, y(v + 2)}, {mark, y(v + 19)}, Col::Text, Px(2));
            label(EFont::Body, x + span * 0.63f, y(v), tint, fmt::format("{:.0f}%  /  {:.0f}%", from * 100, to * 100),
                  span * 0.37f);
        };
        meter(672, "低转扭矩", current.TorqueScale(), previewSetup_.TorqueScale());
        meter(707, "满油门耗油", current.FuelScale(1), previewSetup_.FuelScale(1), true);
        meter(742, "硬路抓地", current.Grip(Surface::PackedRoad), previewSetup_.Grip(Surface::PackedRoad));
        meter(777, "深雪抓地", current.Grip(Surface::DeepSnow), previewSetup_.Grip(Surface::DeepSnow));
        const auto ice = book.Expedition() ? Surface::BareIce : Surface::BlackIce;
        meter(812, book.Expedition() ? "裸冰抓地" : "黑冰抓地", current.Grip(ice), previewSetup_.Grip(ice));
        const float w = (span - Px(10)) * 0.5f;
        button(x, y(868), w, 56 * unit, SDLK_P, "P", preset.Saved ? "更新收藏" : "收藏方案");
        button(edge - w, y(868), w, 56 * unit, SDLK_L, "L", "调用收藏");
    }

    const float foot = bottom - 105 * unit;
    const float start = left + width + Px(28);
    const float end = right - Px(28);
    const float bw = std::min(Px(250), (end - start) * 0.31f);
    button(end - bw, foot, bw, 62 * unit, SDLK_RETURN, "Enter",
           !garageFleet_                ? "确认安装"
               : garageTarget_ == ActiveTruck() ? "返回改装"
                                        : "接管车辆",
           false, true);
    button(start, foot, bw * 0.72f, 62 * unit, SDLK_ESCAPE, "Esc", "退出");
    if (GamepadHints)
    {
        static constexpr FKeyHintItem kGaragePadKeys[] = {
            {"@DPAD", "选择"}, {"@A", "确认"}, {"@RS", "环绕"}, {"@LT/RT", "缩放"},
        };
        const float stripW = KeyStripWidth(kGaragePadKeys);
        const float hw = std::min(stripW + Px(36), end - start - bw * 1.72f - Px(24));
        const float hx = (start + end - bw * 0.28f - hw) / 2;
        Plate(dl, {hx, foot}, {hx + hw, foot + 62 * unit}, 1);
        KeyStrip(dl, hx + hw * 0.5f, foot + 31 * unit - Px(12), kGaragePadKeys, 1.0f, false);
    }
    else
    {
        const auto help = garageFleet_ ? "上下键选择    拖动环绕    滚轮缩放" : "拖动或 A / D 环绕    滚轮缩放    R 复位";
        const float hw = std::min(Measure(EFont::Body, help).x + Px(36), end - start - bw * 1.72f - Px(24));
        const float hx = (start + end - bw * 0.28f - hw) / 2;
        Plate(dl, {hx, foot}, {hx + hw, foot + 62 * unit}, 1);
        label(EFont::Body, hx + Px(18), foot + 31 * unit - Size(EFont::Body) / 2, Col::Secondary, help, hw - Px(36));
    }
    std::string note = garageNotice_;
    if (!garageFleet_ && note.empty() && book.Expedition() && previewSetup_.Repair() && book.Tracked() >= 0 &&
        book.Contracts()[book.Tracked()].Id == "recover_heavy")
        note = "维修斗已选 · 安装后按 T 装大修组件";
    if (!garageFleet_ && note.empty() && previewSetup_.Scout())
        note = "侦察箱 · 巡线检测仪、便携维修件或测绘仪器";
    if (!garageFleet_ && note.empty() && previewSetup_.Service())
        note = previewSetup_.Repair() ? "100 件 · 靠近车辆按 T 维修 · 车库按 T 补满" : "600 L · 靠近车辆按 T 加油 · 车库按 T 补满";
    if (!garageFleet_ && note.empty() && book.Tracked() >= 0)
    {
        const auto& contract = book.Contracts()[book.Tracked()];
        int slots = 0;
        float remainingKg = 0.f;
        bool bulk = false;
        for (int i = 0; i < static_cast<int>(contract.Tasks.size()); ++i)
        {
            const auto& task = contract.Tasks[i];
            const int remaining = task.Count - book.Delivered(book.Tracked(), i);
            if (remaining <= 0)
                continue;
            const auto* cargo = book.CargoType(task.Cargo);
            if (!cargo) continue;
            remainingKg += cargo->MassKg * remaining;
            slots += (cargo->Bulk ? 2 : cargo->Slots) * remaining;
            bulk |= cargo->Bulk;
        }
        const auto trips = previewSetup_.Bare ? std::string("裸车架不能装货或牵引") : bulk && (previewSaddle_ || previewFlat_) ? std::string("散料需要带框斗")
            : previewSaddle_ ? fmt::format("短挂 {} 趟    长挂 {} 趟", (slots + 3) / 4, (slots + 4) / 5)
                             : fmt::format("至少 {} 趟", (slots + 1) / 2);
        note = contract.Id == "recover_heavy" ? "选择维修斗 · 安装后按 T 装大修组件" :
            book.Expedition() ? fmt::format("{}   /   待运 {:.2f} 吨 · {} 格 · {}", contract.Title, remainingKg / 1000.f, slots, trips) :
            fmt::format("{}    /    剩余 {} 格    ·    {}", contract.Title, slots, trips);
    }
    if (GamepadHints)
    {
        if (note == "先按 P 收藏当前方案") note = "先选择收藏方案";
        if (note == "已调用收藏 · 按 Enter 安装") note = "已调用收藏 · 按 X 安装";
        AdaptGameplayHints(note);
    }
    if (!note.empty())
    {
        const float w = std::min(Measure(EFont::Body, note).x + Px(44), end - start);
        Plate(dl, {mid - w / 2, foot - 76 * unit}, {mid + w / 2, foot - 23 * unit}, 1,
              FPlateStyle{.AccentBar = Col::Amber});
        label(EFont::Body, mid - w / 2 + Px(22), foot - 49 * unit - Size(EFont::Body) / 2, Col::Text, note, w - Px(44));
    }
    const auto& io = ImGui::GetIO();
    if (io.MousePos.x > left + width && io.MousePos.y < foot - 80 * unit &&
        (ImGui::IsMouseDragging(ImGuiMouseButton_Left) || ImGui::IsMouseDragging(ImGuiMouseButton_Right)))
    {
        garageYaw_ += io.MouseDelta.x * 0.008f;
        garagePitch_ = std::clamp(garagePitch_ - io.MouseDelta.y * 0.005f, 0.08f, 1.34f);
    }
    if (action)
        GarageKey(action);
}
