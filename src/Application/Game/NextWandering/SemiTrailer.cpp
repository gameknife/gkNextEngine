#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Runtime/Engine.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"

#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Modules/RenderViews/OffscreenRenderViewController.hpp"
#include "Modules/NextUI/Theme.hpp"
#include <glm/gtc/matrix_transform.hpp>

namespace
{
    constexpr glm::vec3 hitch{-3.45f, 0.39f, 0};
    glm::vec3 Pin(int index) { return {6.35f + index * 2.7f, 0, 0}; }
    // SCAD, save and HUD use the rear bogie as origin. Extend the collision body
    // towards the hitch on S05, leaving the same clearance to the tractor on both.
    glm::vec3 BodyOffset(int index) { return {1.35f * index, 0, 0}; }
    glm::vec3 HalfSize(int index) { return {3.30f + 1.35f * index, 0.40f, 1.55f}; }
    constexpr float deckHeight = 1.84f;

    glm::quat Heading(glm::quat rot)
    {
        const auto dir = rot * glm::vec3(1, 0, 0);
        return glm::angleAxis(std::atan2(-dir.z, dir.x), glm::vec3(0, 1, 0));
    }
}

void NextWanderingGameInstance::SelectSemi()
{
    const auto& book = haul_.Book();
    if (book.Semi() < 0 || !vehicle_.IsActive()) return;
    const int i = book.TrailerOf(ActiveTruck());
    const auto distance = [&](int j)
    {
        const auto& rig = semis_[j];
        return glm::distance(vehicle_.BodyPosition() + vehicle_.BodyRotation() * hitch, rig.Pos + rig.Rot * Pin(j));
    };
    focus_ = i >= 0 ? i : distance(1) < distance(0) ? 1 : 0;
}

float NextWanderingGameInstance::PinDistance() const
{
    return glm::distance(vehicle_.BodyPosition() + vehicle_.BodyRotation() * hitch, semis_[focus_].Pos + semis_[focus_].Rot * Pin(focus_));
}

float NextWanderingGameInstance::PinAngle() const
{
    return glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(Heading(vehicle_.BodyRotation()), Heading(semis_[focus_].Rot))))));
}

void NextWanderingGameInstance::StopSemi(int index)
{
    auto* physics = GetEngine().GetPhysicsEngine();
    if (physics && semis_[index].Body) physics->RemoveVehicle(semis_[index].Body);
    if (physics && !semis_[index].Parked.IsInvalid() && physics->GetBody(semis_[index].Parked)) physics->RemoveBody(semis_[index].Parked);
    semis_[index].Body = invalidNextVehicleId;
    semis_[index].Parked = {};
    semis_[index].Load = {};
}

void NextWanderingGameInstance::ParkSemi(int index)
{
    StopSemi(index);
    auto& rig = semis_[index];
    rig.Parked = GetEngine().GetPhysicsEngine()->CreateBoxBody(rig.Pos + rig.Rot * BodyOffset(index), rig.Rot,
                                                              HalfSize(index) * 2.0f, NextMotionType::Static);
}

bool NextWanderingGameInstance::ResetSemi(int index)
{
    auto& semi = semis_[index];
    auto* physics = GetEngine().GetPhysicsEngine();
    const auto own = semi.Body ? physics->GetVehicleBodyID(semi.Body) : semi.Parked;
    for (float side : {0.0f, -5.5f, 5.5f, -11.0f, 11.0f})
    {
        auto pos = semi.Home + semi.Facing * glm::vec3(0, 0, side);
        pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, -9999) + deckHeight;
        if (std::abs(pos.y - semi.Home.y) > 1.0f) continue;
        const float length = 5.4f + index * 1.35f;
        const auto center = pos + semi.Facing * glm::vec3(length - 3.3f, 0, 0);
        if (physics->OverlapsBox(center, semi.Facing, {length, 0.5f, 1.6f}, own, {})) continue;
        bool occupied = false;
        for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
        {
            if (!IsFleetTruck(i) || i == ActiveTruck()) continue;
            const auto d = glm::inverse(semi.Facing) * (convoy_.CurrentPose(i).Position - center);
            if (std::abs(d.x) < length + 5 && std::abs(d.z) < 3.4f) occupied = true;
        }
        if (occupied) continue;
        semi.Pos = pos;
        semi.Rot = semi.Facing;
        ParkSemi(index);
        return true;
    }
    return false;
}

std::string NextWanderingGameInstance::HitchProblem()
{
    const auto& book = haul_.Book();
    const int truck = ActiveTruck();
    if (!book.Saddle(truck)) return "请先回库按 K 安装牵引座";
    if (book.Tow(focus_) >= 0 && !book.Towing(truck)) return "挂车已连接 " + TruckCode(book.Tow(focus_));
    if (vehicle_.SpeedKmh() > 1.5f) return "请停车再操作";
    auto* physics = GetEngine().GetPhysicsEngine();
    const bool towing = book.Towing(truck);
    if (!towing)
    {
        const auto diff = (vehicle_.BodyPosition() + vehicle_.BodyRotation() * hitch) - (semis_[focus_].Pos + semis_[focus_].Rot * Pin(focus_));
        if (glm::length(glm::vec2(diff.x, diff.z)) > 1.5f) return "倒车靠近主销";
        if (std::abs(diff.y) > 0.65f) return "主销高度不符";
        if (PinAngle() > 18.0f) return "车头与挂车方向偏差过大";
        const auto& rig = semis_[focus_];
        const auto center = rig.Pos + diff + rig.Rot * BodyOffset(focus_);
        if (physics->OverlapsBox(center, rig.Rot, HalfSize(focus_), vehicle_.BodyId(physics), rig.Parked))
            return "挂车周围有障碍";
        return {};
    }
    if (!semis_[focus_].Body || PinDistance() > 0.6f || PinAngle() > 40) return "请先拉直车组";
    const auto up = semis_[focus_].Rot * glm::vec3(0, 1, 0);
    if (up.y < 0.983f) return "坡度过大 · 请移到平地";
    for (float x : {3.1f + 2.7f * focus_, -2.25f})
    {
        for (float z : {-1.1f, 1.1f})
        {
            const auto foot = semis_[focus_].Pos + semis_[focus_].Rot * glm::vec3(x, -deckHeight, z);
            if (std::abs(levelIndex_.SampleGroundHeight(foot.x, foot.z, -9999) - foot.y) > 0.48f)
                return "支腿下方地面不平";
            if (x > 0 && physics->OverlapsBox(foot + up * 0.95f, semis_[focus_].Rot, {0.3f, 0.57f, 0.28f},
                                              vehicle_.BodyId(physics), physics->GetVehicleBodyID(semis_[focus_].Body)))
                return "支腿下方有障碍";
        }
    }
    return {};
}

bool NextWanderingGameInstance::StartSemi()
{
    auto* physics = GetEngine().GetPhysicsEngine();
    StopSemi(focus_);
    FNextVehicleSettings cfg{};
    const auto offset = BodyOffset(focus_);
    const auto anchor = Pin(focus_) - offset;
    cfg.initialPosition = vehicle_.BodyPosition() + vehicle_.BodyRotation() * hitch - semis_[focus_].Rot * anchor;
    cfg.initialRotation = semis_[focus_].Rot;
    cfg.maxPitchRollDegrees = 180.f;
    cfg.mass = 5200.0f + 900.0f * focus_;
    cfg.chassisHalfExtent = HalfSize(focus_);
    cfg.centerOfMassOffset = {0.8f, -0.2f, 0};
    cfg.frontAntiRollStiffness = cfg.rearAntiRollStiffness = 17000;
    for (float x : {-2.25f, -0.45f})
    {
        for (float z : {-1.31f, 1.31f})
        {
            FNextWheelSettings wheel;
            wheel.position = {x - offset.x, -0.67f, z};
            wheel.radius = 0.78f;
            wheel.width = 0.54f;
            wheel.inertia = 48;
            wheel.suspensionMin = 0.12f;
            wheel.suspensionMax = 0.53f;
            wheel.suspensionFrequency = 2.0f;
            wheel.suspensionDamping = 0.85f;
            wheel.maxBrakeTorque = 12500;
            wheel.maxHandBrakeTorque = 18000;
            cfg.wheels.push_back(wheel);
        }
    }
    semis_[focus_].Body = physics->CreateWheeledVehicle(cfg);
    if (!semis_[focus_].Body || !physics->LinkVehicles(vehicle_.VehicleId(), semis_[focus_].Body, hitch, anchor, glm::radians(glm::vec3(12, 68, 26))))
    {
        ParkSemi(focus_);
        return false;
    }
    semis_[focus_].Pos = cfg.initialPosition - cfg.initialRotation * offset;
    return true;
}

void NextWanderingGameInstance::ToggleSemi()
{
    const auto reason = HitchProblem();
    if (GetEngine().GetOptions().AgentValidation)
        SPDLOG_INFO("[NW hitch] S0{} distance {:.2f} yaw {:.1f} speed {:.2f} {}", 4 + focus_, PinDistance(),
                    PinAngle(), vehicle_.SpeedKmh(), reason);
    if (!reason.empty()) { PushToast(reason); return; }
    auto& book = haul_.Book();
    if (book.Towing(ActiveTruck()))
    {
        book.Uncouple(ActiveTruck());
        ParkSemi(focus_);
        PushToast("支腿已落地 · 挂车驻车，货物留在原位");
    }
    else
    {
        if (!book.Couple(ActiveTruck(), focus_)) return;
        if (!StartSemi())
        {
            book.Uncouple(ActiveTruck());
            PushToast("锁止失败 · 挂车留在原位");
            return;
        }
        PushToast("主销已锁止 · 半挂已接通制动");
    }
    SyncCargoLoad();
    haul_.ResetShockTracking();
    saveDirty_ = true;
    Checkpoint();
}

void NextWanderingGameInstance::RecoverUpright()
{
    if (NeedsSupport(ActiveTruck()))
    {
        for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
        {
            if (i == ActiveTruck() || !IsFleetTruck(i) || NeedsSupport(i)) continue;
            PushToast("重度受困 · M 换车靠近后按 P 救援，或 B 回库");
            return;
        }
    }
    if (!vehicle_.Overturned() && std::abs(vehicle_.ForwardSpeedMs()) > 2.f)
    {
        PushToast("请停稳再扶正");
        return;
    }
    auto* physics = GetEngine().GetPhysicsEngine();
    const auto rot = Heading(vehicle_.BodyRotation());
    const auto origin = vehicle_.BodyPosition();
    const auto& semi = semis_[focus_];
    const auto own = vehicle_.BodyId(physics);
    const auto trailer = semi.Body ? physics->GetVehicleBodyID(semi.Body) : NextBodyID{};
    const auto clear = [&](glm::vec3 center, glm::vec3 half)
    {
        if (physics->OverlapsBox(center, rot, half, own, trailer)) return false;
        for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
        {
            if (i == ActiveTruck() || !IsFleetTruck(i)) continue;
            const auto d = glm::inverse(rot) * (convoy_.CurrentPose(i).Position - center);
            if (std::abs(d.x) < half.x + 4.f && std::abs(d.z) < half.z + 1.6f) return false;
        }
        return true;
    };
    for (const auto offset : {glm::vec3(0), glm::vec3(3,0,0), glm::vec3(-3,0,0),
                              glm::vec3(0,0,4), glm::vec3(0,0,-4)})
    {
        auto pos = origin + rot * offset;
        pos.y = levelIndex_.SampleGroundHeight(pos.x, pos.z, -9999.f);
        if (std::abs(pos.y - origin.y) > 5.f) continue;
        const auto half = vehicle_.Setup().Scout() ? glm::vec3(2.65f,0.88f,1.1f) : glm::vec3(5.5f,1.22f,1.65f);
        if (!clear(pos + glm::vec3(0, half.y + 0.65f, 0), half)) continue;
        if (semi.Body)
        {
            const auto rear = pos + rot * (glm::vec3(hitch.x, deckHeight, 0) - Pin(focus_));
            const float ground = levelIndex_.SampleGroundHeight(rear.x, rear.z, -9999.f);
            if (std::abs(ground - pos.y) > 0.85f || !clear(rear + rot * BodyOffset(focus_), HalfSize(focus_))) continue;
        }
        winch_.Detach();
        vehicle_.Recover(physics, pos, rot);
        MoveSemi();
        haul_.ResetShockTracking();
        slippingSeconds_ = 0.f;
        saveDirty_ = true;
        Checkpoint();
        vehicleCamera_.Reset(vehicle_);
        cameraHandoff_.Cancel();
        ++uprightCount_;
        PushToast("已扶正 · 保留货物");
        return;
    }
    PushToast("附近无安全落点 · 请用绞盘或按 B 回库");
}

void NextWanderingGameInstance::MoveSemi()
{
    if (!semis_[focus_].Body) return;
    semis_[focus_].Rot = vehicle_.BodyRotation();
    semis_[focus_].Pos = vehicle_.BodyPosition() + vehicle_.BodyRotation() * hitch - semis_[focus_].Rot * Pin(focus_);
    auto* physics = GetEngine().GetPhysicsEngine();
    auto& rig = semis_[focus_];
    rig.Load.Sampled = false;
    rig.Load.Accel = {};
    physics->SetVehicleBodyTransform(rig.Body, rig.Pos + rig.Rot * BodyOffset(focus_), rig.Rot);
    physics->SetBodyVelocity(physics->GetVehicleBodyID(semis_[focus_].Body), {}, {});
}

void NextWanderingGameInstance::TickSemi(int index, float dt)
{
    const auto& book = haul_.Book();
    const auto& rig = levelIndex_.Semi[index];
    if (book.Semi() < 0 || !rig.Root) return;
    auto* physics = GetEngine().GetPhysicsEngine();
    if (const auto& legs = levelIndex_.Legs[index])
    {
        auto& extension = semis_[index].LegExtension;
        const float target = book.Tow(index) < 0 ? 1.f : 0.f;
        if (extension != target)
        {
            const float step = std::max(0.f, dt) * 1.25f;
            extension = extension < 0.f ? target : extension + std::clamp(target - extension, -step, step);
            legs->SetScale({1.f, std::max(0.01f, extension), 1.f});
            legs->RecalcTransform(true);
        }
    }
    auto pos = semis_[index].Pos;
    auto rot = semis_[index].Rot;
    if (semis_[index].Body)
    {
        FNextVehicleInput in{};
        in.brake = vehicle_.Brake();
        in.handbrake = vehicle_.HandbrakeActive() || mode_ != EMode::Drive || orbitalMap_.IsOpen() ? 1.0f : 0.0f;
        physics->SetVehicleInput(semis_[index].Body, in);
        physics->GetVehicleBodyTransform(semis_[index].Body, semis_[index].Pos, semis_[index].Rot);
        physics->GetVehicleInterpolatedBodyTransform(semis_[index].Body, pos, rot);
        semis_[index].Load.Tick(*physics, semis_[index].Body, dt, 5200.f + 900.f * index, {0.8f, -0.2f, 0},
                                 book.Payload(book.Semi(index)), semis_[index].Pos, semis_[index].Rot);
        semis_[index].Pos -= semis_[index].Rot * BodyOffset(index);
        pos -= rot * BodyOffset(index);
    }
    rig.Root->SetTranslation(pos);
    rig.Root->SetRotation(rot);
    for (int i = 0; i < static_cast<int>(rig.Wheels.size()); ++i)
    {
        const auto& wheel = rig.Wheels[i];
        const int slot = semis_[index].Wheels[i];
        glm::vec3 local(slot < 2 ? -2.25f : -0.45f, -1.06f, slot % 2 ? 1.31f : -1.31f);
        glm::quat spin(1, 0, 0, 0);
        if (semis_[index].Body)
        {
            physics->GetVehicleInterpolatedWheelLocalTransform(semis_[index].Body, slot, local, spin);
            local += BodyOffset(index);
            const auto contact = physics->GetVehicleWheelContactBody(semis_[index].Body, slot);
            const auto surface = NextWandering::FSurfaceQuery::SampleWheel(levelIndex_.Terrains, contact, pos + rot * local,
                                                                           levelIndex_.IceBridgeBodyIds, &levelIndex_.DeckBodyIds);
            const auto tire = NextWandering::FSurfaceQuery::ParamsFor(surface);
            physics->SetVehicleWheelFrictionScale(semis_[index].Body, slot, tire.LongitudinalFriction, tire.LateralFriction);
        }
        wheel->SetTranslation(local);
        wheel->SetRotation(spin);
    }
    rig.Root->RecalcTransform(true);

}

void NextWanderingGameInstance::SemiHud(NextWandering::FHaulHud& hud)
{
    const auto& book = haul_.Book();
    hud.SemiLabel = {};
    hud.HitchHint.clear();
    if (book.Semi() < 0) return;
    for (int i = 0; i < 2; ++i)
    {
        hud.SemiPos[i] = semis_[i].Pos + semis_[i].Rot * Pin(i);
        hud.SemiLabel[i] = fmt::format("S0{}  {}/{}  {}", 4+i, book.BayUsedSlots(book.Semi(i)), 4+i,
                                      book.Tow(i) < 0 ? "驻车" : TruckCode(book.Tow(i)));
        for (const auto& item : book.Bay(book.Semi(i))) hud.SemiLabel[i] += " " + book.CargoName(item.Type);
    }
    const int truck = HaulTruck();
    const bool saddle = book.Saddle(truck);
    const bool findTrailer = saddle && !book.Towing(truck) && hud.TargetTruck < 0 && !hud.NeedsFrame;
    if (book.IsSemi(hud.TargetTruck) || (findTrailer && book.Tow(focus_) < 0))
    {
        const int target = book.IsSemi(hud.TargetTruck) ? hud.TargetTruck - book.Semi() : focus_;
        hud.HasTarget = true;
        hud.TargetTruck = -1;
        hud.TargetName = target ? "S05 长半挂" : "S04 半挂";
        hud.TargetPosition = hud.SemiPos[target];
        hud.TargetDistance = glm::distance(hud.PlayerPosition, hud.TargetPosition);
        hud.TargetInRange = hud.TargetDistance < 5;
        hud.Route.clear();
        hud.Landmark.clear();
        hud.GullyWarning = false;
        hud.RouteHint = saddle ? "对准挂车前端 · I 对位视角 · Y 挂接" : "货物留在半挂上 · 回库按 K 安装牵引座";
    }
    if (!saddle || mode_ != EMode::Drive) return;
    const char* code = focus_ ? "S05" : "S04";
    if (book.Towing(truck))
        hud.HitchHint = fmt::format("{}   已连接    转角 {:.0f}°    Y 摘挂    I 视角", code, PinAngle());
    else if (book.Tow(focus_) >= 0)
        hud.HitchHint = std::string(code) + " 由 " + TruckCode(book.Tow(focus_)) + " 牵引";
    else
        hud.HitchHint = fmt::format("{}   主销 {:.1f} m    偏角 {:.0f}°    I 视角    Y 挂接", code, PinDistance(), PinAngle());
}

void NextWanderingGameInstance::SemiCamera(NextWandering::FCameraSample& camera) const
{
    if (!haul_.Book().Saddle(ActiveTruck())) return;
    const auto front = Heading(vehicle_.RenderBodyRotation()) * glm::vec3(1, 0, 0);
    const auto up = glm::vec3(0, 1, 0);
    const auto center = vehicle_.RenderBodyPosition() - front * 3.45f;
    if (semiCamera_)
    {
        camera.Position = center + up * 14.0f + front * 0.5f;
        camera.Rotation = glm::normalize(glm::quat_cast(glm::inverse(glm::lookAtRH(camera.Position, center, front))));
        camera.FovDeg = 54;
        camera.FocalDistance = 14;
        camera.Aperture = 0;
    }
    else if (vehicleCamera_.ViewMode() != NextWandering::FVehicleCamera::EViewMode::InCab)
    {
        // Ease back to solo orbit only after the camera clears the parked cargo.
        const float weight = semis_[focus_].Body ? 1.0f : 1.0f - glm::smoothstep(5.0f, 20.0f, PinDistance());
        if (weight <= 0) return;
        const auto view = camera.Rotation * glm::vec3(0, 0, -1);
        const auto target = glm::mix(camera.Position + view * camera.FocalDistance, center + up, weight);
        const auto along = glm::normalize(glm::vec3(view.x, 0, view.z));
        const float pitch = std::clamp(std::asin(-view.y) + 0.24f * weight, 0.04f, 1.32f);
        const float distance = camera.FocalDistance + (8.0f + 2.0f * focus_) * weight;
        camera.Position = target + distance * (up * std::sin(pitch) - along * std::cos(pitch));
        camera.Rotation = glm::normalize(glm::quat_cast(glm::inverse(glm::lookAtRH(camera.Position, target, up))));
        camera.FocalDistance = distance;
    }
}

void NextWanderingGameInstance::RestoreSemiPose(int index)
{
    auto& book = haul_.Book();
    auto* physics = GetEngine().GetPhysicsEngine();
    const int tow = book.Tow(index);
    const glm::vec3 tractor = semis_[index].Pos + semis_[index].Rot * Pin(index) - semis_[index].Tractor * glm::vec3(hitch.x, deckHeight, 0);
    const auto blocked = [&](glm::vec3 center, glm::quat rot, glm::vec3 size)
    {
        if ((rot * glm::vec3(0, 1, 0)).y < 0.75f) return true;
        const float h = levelIndex_.SampleGroundHeight(center.x, center.z, -9999);
        if (center.y < h + 0.5f || center.y > h + 4.5f) return true;
        if (physics->OverlapsBox(center, rot, size, {}, {})) return true;
        for (int i = 0; i < static_cast<int>(convoy_.Count()); ++i)
        {
            if (!IsFleetTruck(i) || i == tow) continue;
            const auto delta = glm::inverse(rot) * (convoy_.CurrentPose(i).Position - center);
            if (std::abs(delta.x) < size.x + 4 && std::abs(delta.z) < size.z + 1.6f) return true;
        }
        return false;
    };
    if (blocked(semis_[index].Pos + semis_[index].Rot * BodyOffset(index), semis_[index].Rot, HalfSize(index)) ||
        (tow >= 0 && blocked(tractor + glm::vec3(0, 1.45f, 0), semis_[index].Tractor, {5.2f, 0.72f, 1.42f})))
    {
        SPDLOG_WARN("[NW hitch] S0{} blocked at {:.1f},{:.1f},{:.1f}, tow {}", 4 + index,
                    semis_[index].Pos.x, semis_[index].Pos.y, semis_[index].Pos.z, tow);
        if (tow >= 0) book.Uncouple(tow);
        if (ResetSemi(index))
            PushToast("原车位被占 · 半挂与货物已移回仓库", 6);
        else
        {
            semis_[index].Pos = semis_[index].Home;
            semis_[index].Rot = semis_[index].Facing;
            ParkSemi(index);
            PushToast("仓库拥挤 · 请检查挂车车位", 6);
        }
        return;
    }
    if (tow >= 0) convoy_.Park(tow, {tractor, semis_[index].Tractor});
    ParkSemi(index);
}

bool NextWanderingGameInstance::ReverseView() const
{
    return vehicle_.Drivetrain().Gear == NextWandering::EGearMode::Reverse || vehicle_.ForwardSpeedMs() < -0.6f;
}

void NextWanderingGameInstance::DrawMirror()
{
    using namespace NextWandering::Ui;
    mirrorReady_ = false;
    if (!mirrorPinned_ && !ReverseView()) return;
    auto* ui = GetEngine().GetUiHost();
    if (!ui) return;
    const bool towing = semis_[focus_].Body != invalidNextVehicleId;
    const bool scout = vehicle_.Setup().Scout();
    const auto rotation = towing ? semis_[focus_].Rot : vehicle_.RenderBodyRotation();
    const auto origin = towing ? semis_[focus_].Pos : vehicle_.RenderGroundPosition();
    const auto forward = rotation * glm::vec3(1, 0, 0);
    const auto up = rotation * glm::vec3(0, 1, 0);
    const auto right = rotation * glm::vec3(0, 0, 1);
    const auto eye = origin - forward * (towing ? 3.52f : scout ? 2.82f : 6.15f)
                   + up * (towing ? 0.66f : scout ? 1.92f : 2.75f);
    Assets::Camera camera{};
    camera.ModelView = glm::lookAtRH(eye, eye - forward - 0.43f * up, up);
    camera.FieldOfView = 54.f;
    camera.FocalDistance = 9.f;
    camera.Aperture = 0.f;
    camera.NearPlane = 0.08f;
    camera.FarPlane = 1500.f;
    auto& views = RenderViews::OffscreenViews(GetEngine().GetRenderer());
    constexpr uint32_t slot = 2;
    views.SetRenderExtent(slot, {448, 168});
    views.SetCameraOverride(slot, camera);
    views.RequestThisFrame(slot);
    if (!views.IsReady(slot)) return;
    const auto tex = NextUI::ToImTextureId(ui->ResolveRawSlotId(views.SampleSlot(slot), true));
    if (!tex) return;
    mirrorReady_ = true;
    const auto* vp = ImGui::GetMainViewport();
    const float w = std::min(vp->Size.x * 0.26f, vp->Size.y * 0.435f);
    const float h = w * 0.375f;
    const ImVec2 a(vp->Pos.x + vp->Size.x * 0.979f - w, vp->Pos.y + vp->Size.y * 0.072f);
    const ImVec2 b(a.x + w, a.y + h);
    const float angle = towing ? PinAngle() : 0.f;
    const auto ink = angle >= 53.f ? IM_COL32(255,92,65,255) : Col::Amber;
    auto* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled({a.x-3,a.y-3},{b.x+3,b.y+Px(33)},IM_COL32(10,16,23,235),4.f);
    // Average neighbouring taps on the same frame. The secondary view has no temporal denoiser.
    for (int i = 0; i < 4; ++i)
    {
        const float u = (i & 1 ? 1.f : -1.f) * (0.65f / 448.f);
        const float v = (i & 2 ? 1.f : -1.f) * (0.65f / 168.f);
        dl->AddImage(tex, a, b, {0.998f + u,0.004f + v}, {0.002f + u,0.996f + v},
                     IM_COL32(117,115,106,255 / (i + 1)));
    }
    // Project a short swept track onto the local road tangent. Left/right follow the
    // driver, so the sampled texture and projected X coordinates are both mirrored.
    if (ReverseView())
    {
        const auto view = glm::normalize(-forward - 0.43f * up);
        const auto vertical = glm::normalize(glm::cross(view, right));
        const float focal = 0.5f * h / std::tan(glm::radians(camera.FieldOfView * 0.5f));
        const float articulation = glm::dot(Heading(vehicle_.RenderBodyRotation()) * glm::vec3(1,0,0), right);
        const float curvature = towing ? -articulation / (Pin(focus_).x + 1.35f)
            : std::tan(vehicle_.CurrentSteer() * glm::radians(scout ? 37.f : config_.Vehicle.MaxSteerAngleDeg)) / (scout ? 3.52f : 6.5f);
        const float height = towing ? 2.50f : scout ? 1.92f : 2.75f;
        auto project = [&](float d, float side)
        {
            const float offset = side * (scout ? 1.26f : 1.89f) + 0.5f * curvature * d * d;
            const auto v = right * offset - forward * d - up * height;
            const float k = focal / std::max(0.1f, glm::dot(v, view));
            return ImVec2(a.x + w * 0.5f + k * offset, a.y + h * 0.5f - k * glm::dot(v, vertical));
        };
        dl->PushClipRect(a, b, true);
        for (float side : {-1.f, 1.f})
            for (int i = 1; i < 22; ++i)
            {
                const float d = i * 0.5f;
                const auto color = d <= 3.f ? IM_COL32(255,95,55,230) : IM_COL32(255,215,95,210);
                dl->AddLine(project(d,side), project(d+0.5f,side), IM_COL32(8,14,21,215), 5.f);
                dl->AddLine(project(d,side), project(d+0.5f,side), color, 2.5f);
                if (i == 6 || i == 12) dl->AddLine(project(d,side),project(d,side*0.68f),color,2.f);
            }
        dl->PopClipRect();
    }
    const auto hint = towing ? fmt::format("挂车后视   {:.0f}°   {}", angle, angle >= 53.f ? "折叠风险 · 前进回正" : "I 俯视")
                             : std::string("车尾后视    Z 常开");
    Text(dl, EFont::Body, {a.x + Px(10), b.y + Px(4)}, ink, hint, 1.f);
}
