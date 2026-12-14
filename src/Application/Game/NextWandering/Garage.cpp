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

void NextWanderingGameInstance::OpenGarage()
{
    const int truck = HaulTruck();
    const auto& book = haul_.Book();
    if (!IsFleetTruck(truck) || truck >= static_cast<int>(garagePresets_.size())) return;
    garageTarget_ = truck;
    garageFleet_ = false;
    garageYaw_ = 0.96f;
    garagePitch_ = 0.34f;
    garageZoom_ = 1;
    garageNotice_.clear();
    previewFlat_ = book.Flatbed(truck);
    previewSaddle_ = book.Saddle(truck);
    previewSetup_ = book.Setup(truck);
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
    for (int i = 0; i < static_cast<int>(convoy_.Count()) + (book.Semi() >= 0 ? 2 : 0); ++i)
    {
        if (!book.IsSemi(i) && !IsFleetTruck(i)) continue;
        const auto& root = book.IsSemi(i) ? levelIndex_.Semi[i - book.Semi()].Root : convoy_.GetTransporter(i)->Root;
        if (root) garagePoses_.push_back({root, root->Translation(), root->Rotation(), i});
    }
    ArrangeGarage();
}

void NextWanderingGameInstance::ArrangeGarage()
{
    const auto& book = haul_.Book();
    int slot = 0;
    for (const auto& pose : garagePoses_)
    {
        const int i = pose.Index;
        const bool semi = book.IsSemi(i);
        glm::vec3 bay(0);
        if (i != garageTarget_)
        {
            if (semi) bay = glm::vec3(11 * (i == book.Semi() ? -1 : 1), 0, -24);
            else
            {
                bay = glm::vec3((slot % 2 ? 1 : -1) * (8 + 15 * (slot / 2)), 0, -15);
                ++slot;
            }
        }
        if (semi) bay += glm::vec3(-2.05f - 1.35f * (i - book.Semi()), 1.84f, 0);
        else if (const auto& hull = convoy_.GetTransporter(i)->Chassis) bay -= hull->Translation();
        pose.Root->SetTranslation(garageOrigin + bay);
        pose.Root->SetRotation(glm::quat(1, 0, 0, 0));
        pose.Root->RecalcTransform(true);
    }
    GetEngine().GetScene().MarkDirty();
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
}

void NextWanderingGameInstance::GarageAppearance(bool preview)
{
    const int truck = HaulTruck();
    const auto& book = haul_.Book();
    haul_.SetTruckAppearance(truck, preview ? previewFlat_ : book.Flatbed(truck),
                             preview ? previewSaddle_ : book.Saddle(truck), preview ? previewSetup_ : book.Setup(truck),
                             true);
    GetEngine().GetScene().MarkDirty();
}

NextWandering::FCameraSample NextWanderingGameInstance::GarageCamera() const
{
    const int target = garageTarget_;
    const auto& book = haul_.Book();
    const auto up = glm::vec3(0, 1, 0);
    const auto center = garageOrigin + up * 1.8f;
    const float radius = book.IsSemi(target) ? 18.f + 3.f * (target - book.Semi()) : 18.5f;
    const float yaw = garageYaw_;
    const auto side = glm::vec3(std::cos(yaw), 0, std::sin(yaw));
    const auto right = glm::cross(up, side);
    NextWandering::FCameraSample camera;
    camera.FovDeg = 40;
    // Keep the camera inside the hangar and below the overhead hoist.
    camera.FocalDistance = std::min(radius * garageZoom_, 29.0f);
    const float pitch = std::min(side.z < -0.4f ? std::max(garagePitch_, 0.27f) : garagePitch_, std::asin(std::min(1.f, 14.f / camera.FocalDistance)));
    const auto aim = center - right * (0.157f * camera.FocalDistance);
    camera.Position = aim + camera.FocalDistance * (side * std::cos(pitch) + up * std::sin(pitch));
    camera.Rotation = glm::normalize(glm::quat_cast(glm::inverse(glm::lookAtRH(camera.Position, aim, up))));
    return camera;
}

void NextWanderingGameInstance::GarageKey(SDL_Keycode key)
{
    using Page = EBreak;
    const bool enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;
    const int active = HaulTruck();
    auto& ledger = haul_.Book();
    garageNotice_.clear();
    if (key == SDLK_ESCAPE)
    {
        SetBreak(Page::None);
        return;
    }
    if (key == SDLK_TAB)
    {
        garageFleet_ = !garageFleet_;
        garageTarget_ = active;
        ArrangeGarage();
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
            const int count = static_cast<int>(convoy_.Count()) + (ledger.Semi() >= 0 ? 2 : 0);
            do
            {
                garageTarget_ = (garageTarget_ + count + (key == SDLK_UP ? -1 : 1)) % count;
            }
            while (!ledger.IsSemi(garageTarget_) && !IsFleetTruck(garageTarget_));
            ArrangeGarage();
        }
        if (!enter)
            return;
        if (garageTarget_ == active)
        {
            GarageKey(SDLK_TAB);
            return;
        }
        SetBreak(Page::None);
        if (ledger.IsSemi(garageTarget_))
        {
            orbitalMap_.Toggle();
            orbitalMap_.FlyTo(semis_[garageTarget_ - ledger.Semi()].Pos);
        }
        else
        {
            DriveTruckFromMap(garageTarget_);
            if (HaulTruck() == garageTarget_)
                Checkpoint();
        }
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
    if (key == SDLK_L)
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
            PushToast(fmt::format("已安装 · {} · {} · {}", book.BedName(truck), previewSetup_.EngineName(),
                                  previewSetup_.TireName()));
        }
    }
    else
        return;
    if (break_ == Page::Workshop)
        GarageAppearance(true);
}

void NextWanderingGameInstance::DrawGarage()
{
    using namespace NextWandering::Ui;
    using Surface = NextWandering::ESurfaceType;
    auto* vp = ImGui::GetMainViewport();
    BeginFrame(vp);
    auto* dl = ImGui::GetForegroundDrawList();
    const auto& book = haul_.Book();
    const int truck = HaulTruck();
    const auto current = book.Setup(truck);
    const auto& preset = garagePresets_[truck];
    const float left = vp->Pos.x;
    const float top = vp->Pos.y;
    const float bottom = top + vp->Size.y;
    const float width = std::min(vp->Size.x * 0.37f, Px(490));
    const float x = left + Px(30);
    const float edge = left + width - Px(30);
    const float span = edge - x;
    const float unit = std::min(Px(1), vp->Size.y / 960.0f);
    const auto y = [&](float v) { return top + v * unit; };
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
        const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
        if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            action = code;
        const ImU32 fill = primary ? Col::Amber : hover || selected ? Col::PlateRaised : Col::Plate;
        Plate(dl, a, b, 1,
              FPlateStyle{.Fill = fill,
                          .Outline = selected || hover ? Col::Amber : Col::Hairline,
                          .AccentBar = selected ? Col::Amber : 0,
                          .Chamfer = 5});
        Keycap(dl, {bx + Px(12), by + h * 0.5f - Px(13)}, key, 1, selected);
        const float tx = bx + KeycapWidth(key) + Px(26);
        label(EFont::Bold, tx, by + h * 0.5f - Size(EFont::Bold) * 0.5f,
              primary        ? Col::Ink
                  : selected ? Col::Amber
                             : Col::Text,
              title, bx + w - tx - Px(12));
    };
    dl->AddRectFilled({left, top}, {left + width, bottom}, Col::Plate);
    dl->AddRectFilled({left, top}, {left + Px(5), bottom}, Col::Amber);
    Caption(dl, {x, y(30)}, Col::Amber, IsAntarcticTake() ? "S-1   /   MOTOR POOL" : "N-017   /   MOTOR POOL", 1);
    label(EFont::Heading, x, y(60), Col::Text, garageFleet_ ? "车队调度" : "车辆改装", span);
    button(x, y(119), span, 51 * unit, SDLK_TAB, "Tab", garageFleet_ ? "返回改装" : "查看车队与半挂");
    const float mid = left + width + (vp->Size.x - width) * 0.5f;
    const float right = left + vp->Size.x;
    const bool trailer = book.IsSemi(garageTarget_);
    const auto code = TruckCode(garageTarget_);
    const auto detail = garageFleet_ ? (trailer ? "半挂" : book.BedName(garageTarget_))
        : previewSetup_.Bare         ? "裸车架"
        : previewSaddle_             ? "牵引座"
        : previewFlat_               ? "平板斗"
                                     : "带框斗";
    const auto badge = fmt::format("{}    /    {}    ·    {}", code, detail, garageFleet_ ? "车队实况" : "改装预览");
    const float badgeWidth = Measure(EFont::Bold, badge).x + Px(44);
    Plate(dl, {mid - badgeWidth / 2, y(32)}, {mid + badgeWidth / 2, y(86)}, 1, FPlateStyle{.AccentBar = Col::Amber});
    Text(dl, EFont::Bold, {mid - badgeWidth / 2 + Px(22), y(59) - Size(EFont::Bold) / 2}, Col::Text, badge, 1);
    if (garageFleet_)
    {
        int row = 0;
        const int count = static_cast<int>(convoy_.Count()) + (book.Semi() >= 0 ? 2 : 0);
        for (int i = 0; i < count; ++i)
        {
            const bool semi = book.IsSemi(i);
            if (!semi && !IsFleetTruck(i))
                continue;
            const bool selected = garageTarget_ == i;
            const float pos = y(191 + 58 * row++);
            const ImVec2 a{x, pos}, b{edge, pos + 52 * unit};
            const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
            if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                garageTarget_ = i;
                ArrangeGarage();
            }
            Plate(dl, a, b, 1,
                  FPlateStyle{.Fill = hover || selected ? Col::PlateRaised : Col::Plate,
                              .Outline = selected ? Col::Amber : Col::Hairline,
                              .Chamfer = 4});
            const int tow = semi ? book.Tow(i - book.Semi()) : -1;
            std::string status = semi ? (tow < 0 ? "驻车" : TruckCode(tow))
                : book.Towing(i)      ? TruckCode(book.Carrier(i))
                                      : book.BedName(i);
            const auto line = fmt::format("{}    {}    {}/{} 格{}", TruckCode(i), status, book.BayUsedSlots(i),
                                          book.BayCapacity(i), i == truck ? "    当前" : "");
            label(EFont::Bold, x + Px(14), pos + 26 * unit - Size(EFont::Bold) / 2, selected ? Col::Amber : Col::Text,
                  line, span - Px(28));
        }
        const int id = garageTarget_;
        const auto pos = trailer ? semis_[id - book.Semi()].Pos
            : id == ActiveTruck() ? vehicle_.GroundPosition()
                                 : convoy_.CurrentPose(id).Position;
        const auto* site = haul_.SiteAt(pos);
        const auto where = site ? book.SiteName(site->Id) : fmt::format("工区坐标  {:.0f}, {:.0f}", pos.x, -pos.z);
        label(EFont::Body, x, y(727), Col::Secondary, where, span);
        const auto setup = book.Setup(id);
        label(EFont::Body, x, y(761), Col::Nav,
              trailer ? "地图定位后，驾驶牵引车到场接挂"
                      : fmt::format("{}   /   {}    ·    {:.0f} L", setup.EngineName(), setup.TireName(),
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
        label(EFont::Body, x, y(191), Col::TextDim, "货台    /    选择一种", span);
        button(x, y(222), half, 49 * unit, SDLK_1, "1", "带框斗  2 格", !previewFlat_ && !previewSaddle_ && !previewSetup_.Bare);
        button(col, y(222), half, 49 * unit, SDLK_2, "2", "平板斗  2 格", previewFlat_);
        if (book.Semi() >= 0)
            button(x, y(279), half, 49 * unit, SDLK_5, "5", "牵引座", previewSaddle_);
        button(col, y(279), half, 49 * unit, SDLK_0, "0", "裸车架", previewSetup_.Bare);
        label(EFont::Body, x, y(352), Col::TextDim, "动力与轮胎", span);
        button(x, y(384), half, 50 * unit, SDLK_3, "3", previewSetup_.EngineName(), current.Heavy != previewSetup_.Heavy);
        button(col, y(384), half, 50 * unit, SDLK_4, "4", previewSetup_.TireName(), current.Tire != previewSetup_.Tire);
        label(EFont::Body, x, y(457), Col::TextDim, "外部装备    /    点击装卸", span);
        button(x, y(489), half, 49 * unit, SDLK_6, "6", "雾灯组", previewSetup_.Lamps);
        button(col, y(489), half, 49 * unit, SDLK_7, "7", "防撞梁", previewSetup_.Guard);
        button(x, y(546), span, 49 * unit, SDLK_8, "8", "车顶救援装备架", previewSetup_.Rack);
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
        meter(812, "黑冰抓地", current.Grip(Surface::BlackIce), previewSetup_.Grip(Surface::BlackIce));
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
               : trailer                ? "地图定位"
               : garageTarget_ == truck ? "返回改装"
                                        : "接管车辆",
           false, true);
    button(start, foot, bw * 0.72f, 62 * unit, SDLK_ESCAPE, "Esc", "退出");
    const auto help = garageFleet_ ? "上下键选择    拖动环绕    滚轮缩放" : "拖动或 A / D 环绕    滚轮缩放    R 复位";
    const float hw = std::min(Measure(EFont::Body, help).x + Px(36), end - start - bw * 1.72f - Px(24));
    const float hx = (start + end - bw * 0.28f - hw) / 2;
    Plate(dl, {hx, foot}, {hx + hw, foot + 62 * unit}, 1);
    label(EFont::Body, hx + Px(18), foot + 31 * unit - Size(EFont::Body) / 2, Col::Secondary, help, hw - Px(36));
    std::string note = garageNotice_;
    if (!garageFleet_ && note.empty() && book.Tracked() >= 0)
    {
        const auto& contract = book.Contracts()[book.Tracked()];
        int slots = 0;
        bool bulk = false;
        for (int i = 0; i < static_cast<int>(contract.Tasks.size()); ++i)
        {
            const auto& task = contract.Tasks[i];
            const int remaining = task.Count - book.Delivered(book.Tracked(), i);
            if (remaining <= 0)
                continue;
            const auto* cargo = book.CargoType(task.Cargo);
            slots += (cargo->Bulk ? 2 : cargo->Slots) * remaining;
            bulk |= cargo->Bulk;
        }
        const auto trips = previewSetup_.Bare ? std::string("裸车架不能装货或牵引") : bulk && (previewSaddle_ || previewFlat_) ? std::string("散料需要带框斗")
            : previewSaddle_ ? fmt::format("短挂 {} 趟    长挂 {} 趟", (slots + 3) / 4, (slots + 4) / 5)
                             : fmt::format("至少 {} 趟", (slots + 1) / 2);
        note = fmt::format("{}    /    剩余 {} 格    ·    {}", contract.Title, slots, trips);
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
