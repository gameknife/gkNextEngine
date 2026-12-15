#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"
#include "Application/Game/NextWandering/UI/Kit/UiDraw.hpp"
#include "Engine/Runtime/Engine.hpp"

#include <glm/gtc/matrix_transform.hpp>

void NextWanderingGameInstance::ReleaseWinch()
{
    follow_.Reset();
    winchPicker_ = driveTogether_ = false;
    winch_.Detach();
    if (!towVehicle_.IsActive()) return;

    const int truck = towVehicle_.TransporterIndex();
    convoy_.Park(truck, {towVehicle_.GroundPosition(), towVehicle_.BodyRotation()});
    bogged_.resize(convoy_.Count());
    bogged_[truck] = towVehicle_.Overturned() || (towVehicle_.RutDepth() >= 0.72f && towVehicle_.SpeedKmh() < 4.f);
    if (workLive_ && IsFleetTruck(truck)) UpdateStation(towVehicle_);
    towVehicle_.Exit(GetEngine().GetPhysicsEngine());
}

bool NextWanderingGameInstance::CanDriveTogether() const
{
    return towVehicle_.IsActive() && IsFleetTruck(ActiveTruck()) && IsFleetTruck(towVehicle_.TransporterIndex()) &&
           ((winch_.HookIndex() == 1 && towHook_ == 0) || (winch_.HookIndex() == 0 && towHook_ == 1));
}

void NextWanderingGameInstance::TickTow(float dt, const NextWandering::FDriveInput& input)
{
    using namespace NextWandering;
    const int truck = towVehicle_.TransporterIndex();
    FDriveInput controls = input;
    if (driveTogether_)
    {
        towVehicle_.SetGear(vehicle_.Drivetrain().Gear);
    }
    else
    {
        towVehicle_.SetGear(EGearMode::Neutral);
        controls.Handbrake = winchPicker_ || orbitalMap_.IsOpen();
    }
    towVehicle_.SetDamage(haul_.Book().Damage(truck));
    SyncCargoLoad(towVehicle_);
    towVehicle_.Tick(dt, GetEngine().GetPhysicsEngine(), levelIndex_.Terrains, controls, infiniteFuel_ || !driveTogether_, true);
    convoy_.TrackTow(truck, {towVehicle_.GroundPosition(), towVehicle_.BodyRotation()});
    truckFuel_.at(truck) = towVehicle_.FuelLiters();
}

void NextWanderingGameInstance::ConnectWinch(const NextWandering::FWinchAnchorCandidate& anchor, int truck, int hook)
{
    const auto& book = haul_.Book();
    if (truck >= 0)
    {
        if (!towVehicle_.Enter(GetEngine().GetPhysicsEngine(), truck, *convoy_.GetTransporter(truck),
                               convoy_.CurrentPose(truck), config_.Vehicle, levelIndex_.IceBridgeBodyIds,
                               levelIndex_.DeckBodyIds, book.Setup(truck)))
        {
            towVehicle_.Exit(GetEngine().GetPhysicsEngine());
            PushToast("无法启动目标车底盘");
            return;
        }
        const float fuel = truckFuel_.at(truck);
        towVehicle_.SetFuel(fuel < 0 ? towVehicle_.FuelCapacity() : fuel);
        towHook_ = hook;
    }
    winch_.Attach(vehicle_, anchor);
    driveTogether_ = CanDriveTogether() && !NeedsSupport(truck);
    draggingHook_ = false;
}

void NextWanderingGameInstance::DrawWinchPicker(const NextWandering::FHudSnapshot& snap)
{
    using namespace NextWandering;
    using namespace NextWandering::Ui;
    using Truck = FTransporterVehicle;
    const auto* vp = ImGui::GetMainViewport();
    BeginFrame(vp);
    auto* dl = ImGui::GetForegroundDrawList();
    const auto projection = glm::perspectiveRH_NO(glm::radians(snap.CameraFovDeg),
        vp->Size.x / std::max(vp->Size.y, 1.f), 0.2f, 5000.f) * snap.CameraView;
    const auto mouse = ImGui::GetMousePos();
    constexpr ImU32 own = IM_COL32(255, 190, 52, 255);
    constexpr ImU32 remote = IM_COL32(59, 235, 242, 255);
    constexpr ImU32 fixed = IM_COL32(245, 250, 255, 255);
    constexpr ImU32 ink = IM_COL32(6, 19, 29, 225);
    auto caption = [&](ImVec2 at, const std::string& text, ImU32 color)
    {
        const auto size = Measure(EFont::Bold, text);
        const float pad = Px(9);
        const float x = std::clamp(at.x - size.x * 0.5f, vp->Pos.x + pad,
            std::max(vp->Pos.x + pad, vp->Pos.x + vp->Size.x - size.x - pad));
        const float y = std::max(vp->Pos.y + pad, at.y - size.y - pad);
        dl->AddRectFilled({x - pad, y - pad}, {x + size.x + pad, y + size.y + pad}, ink, Px(5));
        Text(dl, EFont::Bold, {x, y}, color, text, 1.f);
    };
    const ImVec2 bottom(vp->GetCenter().x, vp->Pos.y + vp->Size.y - Px(24));
    const bool attached = winch_.IsAttached();
    struct FPoint
    {
        ImVec2 Screen;
        FWinchAnchorCandidate Anchor;
        int TruckIndex;
        int Hook;
    };
    std::vector<FPoint> points;
    int hovered = -1;
    float nearest = Px(21);
    auto add = [&](FWinchAnchorCandidate anchor, int truck, int hook)
    {
        ImVec2 p;
        if (!Project(anchor.WorldPos, projection, vp, p, 1.f)) return;
        const float distance = std::hypot(mouse.x - p.x, mouse.y - p.y);
        if (distance < nearest)
        {
            hovered = static_cast<int>(points.size());
            nearest = distance;
        }
        points.push_back({p, std::move(anchor), truck, hook});
    };

    const int current = ActiveTruck();
    for (int i = 0; i < Truck::kWinchHookCount; ++i)
        add({-1, Truck::WinchHookName(i), vehicle_.RenderWinchHookWorldPos(i)}, current, i);

    // Before choosing a source show the union of all four hooks' reachable targets.
    auto distanceToHook = [&](glm::vec3 world)
    {
        float best = std::numeric_limits<float>::max();
        for (int i = 0; i < Truck::kWinchHookCount; ++i)
        {
            if (hookPicked_ && i != winch_.HookIndex()) continue;
            const float distance = glm::distance(vehicle_.WinchHookWorldPos(i), world);
            if (winch_.InRange(distance)) best = std::min(best, distance);
        }
        return best;
    };
    for (size_t i = 0; i < levelIndex_.WinchAnchors.size(); ++i)
    {
        const float distance = distanceToHook(levelIndex_.WinchAnchors[i].WorldPos);
        if (winch_.InRange(distance)) add(winch_.Candidate(i, distance), -1, -1);
    }
    const auto& book = haul_.Book();
    for (int truck = 0; truck < static_cast<int>(convoy_.Count()); ++truck)
    {
        if (truck == current || !convoy_.GetTransporter(truck)->Fleet || book.Towing(truck)) continue;
        const auto pose = convoy_.CurrentPose(truck);
        for (int hook = 0; hook < Truck::kWinchHookCount; ++hook)
        {
            const auto pos = truck == towVehicle_.TransporterIndex() ? towVehicle_.RenderWinchHookWorldPos(hook)
                : pose.Position + pose.Rotation * Truck::HookOffset(hook, book.Setup(truck).Scout());
            const float distance = distanceToHook(pos);
            if (!winch_.InRange(distance)) continue;
            const auto label = fmt::format("{} · {} · {}", TruckCode(truck), Truck::WinchHookName(hook),
                                           IsFleetTruck(truck) ? "自有" : "救援");
            add({-1, label, pos, distance}, truck, hook);
        }
    }

    const auto* hit = hovered < 0 ? nullptr : &points[hovered];
    if (!attached && hit && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && hit->TruckIndex == current)
    {
        winch_.SelectHook(vehicle_, hit->Hook);
        hookPicked_ = draggingHook_ = true;
    }
    if (!attached && hookPicked_ && !rmbDown_)
    {
        const bool target = hit && hit->TruckIndex != current;
        ImVec2 start;
        if (Project(vehicle_.RenderWinchHookWorldPos(winch_.HookIndex()), projection, vp, start))
        {
            const auto end = target ? hit->Screen : mouse;
            dl->AddLine(start, end, ink, Px(5));
            dl->AddLine(start, end, own, Px(2.5f));
        }
        if (target && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
                       (draggingHook_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left))))
            ConnectWinch(hit->Anchor, hit->TruckIndex, hit->Hook);
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) draggingHook_ = false;

    if (attached)
    {
        ImVec2 from, to;
        const auto end = towVehicle_.IsActive() ? towVehicle_.RenderWinchHookWorldPos(towHook_) : winch_.AnchorWorldPos();
        if (Project(vehicle_.RenderWinchHookWorldPos(winch_.HookIndex()), projection, vp, from) &&
            Project(end, projection, vp, to))
        {
            dl->AddLine(from, to, ink, Px(5));
            dl->AddLine(from, to, own, Px(2.5f));
        }
    }
    for (const auto& point : points)
    {
        const bool source = point.TruckIndex == current;
        const bool selected = source ? (hookPicked_ || attached) && point.Hook == winch_.HookIndex()
            : attached && glm::distance(point.Anchor.WorldPos, winch_.AnchorWorldPos()) < 0.15f;
        const auto color = source ? own : point.TruckIndex < 0 ? fixed : remote;
        const auto p = point.Screen;
        const float radius = Px(&point == hit ? 13.f : source ? 9.f : 7.f);
        dl->AddCircleFilled(p, radius + Px(2), ink);
        dl->AddCircle(p, radius, color, 24, Px(2.5f));
        dl->AddCircleFilled(p, radius * (selected ? 0.7f : 0.29f), color);
    }
    if (hit)
    {
        const auto text = hit->TruckIndex == current ? hit->Anchor.Label :
            fmt::format("{}   {:.1f} m", hit->Anchor.Label, hit->Anchor.Distance);
        const float side = hit->Screen.x > vp->GetCenter().x ? -1.f : 1.f;
        const float offset = Measure(EFont::Bold, text).x * 0.5f + Px(34);
        caption({hit->Screen.x + side * offset, hit->Screen.y + Px(22)}, text, fixed);
    }
    if (winch_.IsAttached())
    {
        const char* mode = CanDriveTogether() ? (driveTogether_ ? "双车联动 · V 切换牵引" : "牵引 · V 开启联动") : "已挂接";
        caption(bottom, fmt::format("{}    /    {}    {:.1f} m    /    G 脱钩", mode,
            winch_.AttachedAnchorLabel(), winch_.CableLength()), own);
    }
    else
    {
        caption(bottom, hookPicked_ ? "点击目标或拖线连接    ·    右键旋转    ·    滚轮缩放" :
            "黄色 本车挂点    ·    蓝色 车辆    ·    白色 锚点    /    点击或拖动黄色挂点", fixed);
    }
}
