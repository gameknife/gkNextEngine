#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/NextWanderingGameInstance.hpp"

#include "Engine/Runtime/Engine.hpp"

#include <SDL3/SDL.h>

void NextWanderingGameInstance::MoveMapSelection(int step)
{
    using namespace NextWandering;
    FHaulHud hud;
    FillHaulHud(hud);
    std::vector<std::string> rows;
    switch (mapConsole_.Tab)
    {
    case EMapTab::Contracts:
        for (const auto& c : hud.Contracts)
            if (c.State != EContractState::Locked) rows.push_back("contract:" + c.Id);
        break;
    case EMapTab::Fleet:
        for (const auto& t : hud.Trucks) rows.push_back("truck:" + std::to_string(t.Index));
        break;
    case EMapTab::Sites:
        for (const char* role : {"garage", "load", "deliver", "fuel"})
            for (const auto& site : hud.Sites)
                if (site.Kind == role) rows.push_back("site:" + site.Id);
        break;
    }
    if (rows.empty()) return;
    const auto it = std::find(rows.begin(), rows.end(), mapConsole_.Selected);
    if (!step && it == rows.end()) return;
    const int n = static_cast<int>(rows.size());
    const int i = it == rows.end() ? (step < 0 ? n - 1 : 0) : (static_cast<int>(it - rows.begin()) + step + n) % n;
    FHudActions action;
    action.Select = rows[i];
    if (mapConsole_.Tab == EMapTab::Fleet) action.FocusTruck = hud.Trucks[i].Index;
    if (mapConsole_.Tab == EMapTab::Sites) action.FocusSite = rows[i].substr(5);
    ApplyHudActions(action);
}

void NextWanderingGameInstance::PollController(float dt)
{
    stick_ = {};
    throttle_ = brake_ = 0.f;
    sprint_ = walk_ = reel_ = false;
    if (testPad_.empty() && (!controller_ || !SDL_GamepadConnected(controller_.get())))
    {
        if (controller_) padHints_ = false;
        rumbleSupported_ = false;
        StopRumble();
        dualSense_.Disconnect();
        controller_.reset();
        buttons_ = 0;
        if (!SDL_WasInit(SDL_INIT_GAMEPAD) || !SDL_HasGamepad()) return;
        int count = 0;
        auto* ids = SDL_GetGamepads(&count);
        if (count) controller_.reset(SDL_OpenGamepad(ids[0]), SDL_CloseGamepad);
        SDL_free(ids);
        if (!controller_) return;
        if (!GetEngine().GetOptions().AgentValidation) dualSense_.Connect(controller_.get());
        rumbleSupported_ = SDL_GetBooleanProperty(SDL_GetGamepadProperties(controller_.get()),
                                                  SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
    }
    auto* pad = testPad_.empty() ? controller_.get() : nullptr;
    uint32_t now = 0;
    if (pad)
    {
        for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i)
            if (SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(i))) now |= 1u << i;
    }
    else
    {
        const auto button = SDL_GetGamepadButtonFromString(testPad_.c_str());
        if (button != SDL_GAMEPAD_BUTTON_INVALID) now = 1u << button;
    }
    const uint32_t pressed = now & ~buttons_;
    buttons_ = now;
    auto hit = [pressed](SDL_GamepadButton b) { return (pressed & (1u << b)) != 0; };
    auto axis = [this, pad](SDL_GamepadAxis id, float dead = 0.18f)
    {
        if (!pad)
        {
            if (id == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER && testPad_ == "rt") return 1.f;
            if (id == SDL_GAMEPAD_AXIS_LEFT_TRIGGER && testPad_ == "lt") return 1.f;
            return 0.f;
        }
        const float v = SDL_GetGamepadAxis(pad, id) / 32768.f;
        return std::copysign(std::max(0.f, std::abs(v) - dead) / (1.f - dead), v);
    };
    // Dispatch one-shot actions through the same modal guards as keyboard input.
    auto tap = [this](SDL_Keycode key)
    {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = key;
        HandleKey(e);
        e.type = SDL_EVENT_KEY_UP;
        HandleKey(e);
        UpdateDriveMouseMode();
    };
    const bool a = hit(SDL_GAMEPAD_BUTTON_SOUTH), b = hit(SDL_GAMEPAD_BUTTON_EAST);
    const bool x = hit(SDL_GAMEPAD_BUTTON_WEST), y = hit(SDL_GAMEPAD_BUTTON_NORTH);
    const bool up = hit(SDL_GAMEPAD_BUTTON_DPAD_UP), down = hit(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    const bool left = hit(SDL_GAMEPAD_BUTTON_DPAD_LEFT), right = hit(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    const bool lb = hit(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), rb = hit(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    const bool start = hit(SDL_GAMEPAD_BUTTON_START), back = hit(SDL_GAMEPAD_BUTTON_BACK);
    const bool l3 = hit(SDL_GAMEPAD_BUTTON_LEFT_STICK), r3 = hit(SDL_GAMEPAD_BUTTON_RIGHT_STICK);
    const float lt = axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, .05f), rt = axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, .05f);
    const float rx = axis(SDL_GAMEPAD_AXIS_RIGHTX), ry = axis(SDL_GAMEPAD_AXIS_RIGHTY);
    const glm::vec2 move(axis(SDL_GAMEPAD_AXIS_LEFTX), axis(SDL_GAMEPAD_AXIS_LEFTY));
    if (pressed || std::max({std::abs(move.x), std::abs(move.y), std::abs(rx), std::abs(ry), lt, rt}) > .05f)
        padHints_ = true;
    if (break_ == EBreak::Workshop)
    {
        garageYaw_ += rx * dt * 2.f;
        garagePitch_ = std::clamp(garagePitch_ + ry * dt, .05f, 1.4f);
        HandleZoom((rt - lt) * dt * 6.f);
        if (b || start) tap(SDLK_ESCAPE);
        else if (y) tap(SDLK_TAB);
        else if (x || (a && garageFleet_)) tap(SDLK_RETURN);
        else if (garageFleet_ && (up || down)) tap(up ? SDLK_UP : SDLK_DOWN);
        else if (!garageFleet_ && !garageKeys_.empty())
        {
            const int count = static_cast<int>(garageKeys_.size());
            if (up || left || down || right) garageRow_ = (garageRow_ + (up || left ? -1 : 1) + count) % count;
            if (a && garageRow_ < count) tap(garageKeys_[garageRow_]);
        }
        return;
    }
    if (!sceneReady_ || break_ != EBreak::None || review_.Open() || prologue_.Active ||
        haul_.Reveal != EReveal::None || northDispatch_ || winchPicker_ || showControls_)
    {
        if (b || start || (back && northDispatch_)) tap(SDLK_ESCAPE);
        else if (a) tap(SDLK_RETURN);
        else if (up || down) tap(up ? SDLK_UP : SDLK_DOWN);
        else if (left || right) tap(left ? SDLK_LEFT : SDLK_RIGHT);
        return;
    }
    if (access_.truck >= 0) return;
    if (start) return tap(SDLK_ESCAPE);
    if (back) return tap(SDLK_M);
    stick_ = move;
    if (orbitalMap_.IsOpen())
    {
        orbitalMap_.AddOrbitDelta(rx * dt * 540.f, ry * dt * 540.f);
        orbitalMap_.AdjustZoom((rt - lt) * dt * 6.f);
        if (b) tap(SDLK_M);
        else if (lb || left || rb || right) tap(lb || left ? SDLK_LEFT : SDLK_RIGHT);
        else if (up || down) tap(up ? SDLK_UP : SDLK_DOWN);
        else if (l3) tap(SDLK_F);
        else if (r3) tap(SDLK_BACKSPACE);
        else if (y) tap(SDLK_N);
        else if (x) tap(SDLK_J);
        else if (a) tap(mapConsole_.Selected.empty() ? SDLK_DOWN : SDLK_RETURN);
        return;
    }
    if (mode_ == EMode::Shot)
    {
        if (a) tap(SDLK_SPACE);
        if (y) tap(SDLK_F8);
        if (left || right) tap(left ? SDLK_LEFT : SDLK_RIGHT);
        return;
    }
    const bool modifier = (now & (1u << SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) != 0;
    if (modifier)
    {
        if (ry != 0.f) HandleZoom(-ry * dt * 6.f);
        if (a) tap(SDLK_U);
        else if (b) tap(SDLK_G);
        else if (x) tap(SDLK_I);
        else if (y) tap(SDLK_Y);
        else if (up) tap(SDLK_R);
        else if (down) tap(SDLK_Z);
        else if (left) tap(SDLK_O);
        else if (right) tap(SDLK_K);
        else if (rb) tap(SDLK_V);
        else if (l3) tap(SDLK_H);
        else if (r3) tap(SDLK_RETURN);
    }
    else
    {
        if (rx || ry)
        {
            if (mode_ == EMode::Foot) suitPlayer_.AddLookDelta(rx * dt * 740.f, ry * dt * 740.f);
            if (mode_ == EMode::Drive) vehicleCamera_.AddOrbitDelta(rx * dt * 740.f, ry * dt * 740.f);
        }
        if (a) tap(SDLK_T);
        else if (y) tap(SDLK_E);
        else if (l3) tap(SDLK_J);
        else if (r3) tap(SDLK_L);
        else if (mode_ == EMode::Foot)
        {
            if (x) tap(SDLK_SPACE);
        }
        else if (mode_ == EMode::Drive)
        {
            if (b) tap(SDLK_P);
            else if (x) tap(SDLK_C);
            else if (up || down) tap(up ? SDLK_UP : SDLK_DOWN);
            else if (left || right) tap(left ? SDLK_Q : SDLK_X);
            else if (rb) tap(SDLK_F);
        }
    }
    if (mode_ == EMode::Drive && break_ == EBreak::None)
    {
        throttle_ = rt;
        brake_ = lt;
        reel_ = !modifier && (now & (1u << SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) != 0;
    }
    sprint_ = rt > .25f;
    walk_ = lt > .25f;
}

void NextWanderingGameInstance::StopRumble()
{
    dualSense_.Stop();
    if (nextRumbleMs_ && rumbleSupported_ && controller_)
        SDL_RumbleGamepad(controller_.get(), 0, 0, 0);
    nextRumbleMs_ = 0;
    rumble_ = {};
}

void NextWanderingGameInstance::UpdateRumble(float dt)
{
    const bool validation = GetEngine().GetOptions().AgentValidation;
    if (!padHints_ || !vehicle_.IsActive() || vehicle_.Drivetrain().Parked || showControls_ ||
        access_.truck >= 0 || review_.Open() || (!validation && (!controller_ || !SDL_GetKeyboardFocus())))
    {
        StopRumble();
        return;
    }

    // Jolt torque already includes the delivered throttle and the engine torque curve.
    // Use a common power reference so engine upgrades and lighter vehicles feel different.
    const auto& telemetry = vehicle_.Telemetry();
    constexpr float referenceKw = 750.f;
    const float kw = std::abs(telemetry.engineTorque * telemetry.rpm) * (glm::two_pi<float>() / 60000.f);
    const float power = std::sqrt(std::clamp(kw / referenceKw, 0.f, 1.f));
    // Use the actual brakes, not LT (which also drives in reverse). Fade out before auto-hold.
    const float speed = std::abs(telemetry.forwardSpeed);
    const float braking = (vehicle_.HandbrakeActive() ? 1.f : vehicle_.Brake()) * glm::smoothstep(.25f, 2.f, speed);
    if (!validation && dualSense_.Connected())
    {
        NextWandering::FDriveFeel feel{};
        feel.Rpm = telemetry.rpm;
        feel.Power = power;
        feel.Brake = braking;
        feel.Speed = speed;
        // In automatic reverse L2 supplies power and R2 brakes until the vehicle stops.
        feel.ReversePedal = (brake_ > .05f && vehicle_.Throttle() > .01f && vehicle_.Brake() < .05f) ||
                             (telemetry.forwardSpeed < -.35f && throttle_ > .05f && braking > 0.f);
        const float motion = glm::smoothstep(.25f, 3.f, speed);
        feel.Bump = motion * glm::smoothstep(.4f, 5.f, std::abs(vehicle_.BodyAcceleration().y));
        const int wheels = vehicle_.Setup().Wheels();
        for (int i = 0; i < wheels; ++i)
        {
            if (!vehicle_.WheelContacts()[i]) continue;
            using Surface = NextWandering::ESurfaceType;
            float roughness = .12f;
            switch (vehicle_.WheelSurfaces()[i])
            {
            case Surface::BlackIce:
            case Surface::BareIce: roughness = .04f; break;
            case Surface::ShallowSnow: roughness = .32f; break;
            case Surface::DeepSnow: roughness = .55f; break;
            case Surface::Mud: roughness = .68f; break;
            case Surface::Gravel: roughness = .9f; break;
            default: break;
            }
            const float slip = glm::smoothstep(.18f, .85f, vehicle_.WheelSlips()[i]);
            feel.Slip = std::max(feel.Slip, slip);
            feel.Road[i % 2] += (roughness * motion + .4f * slip * power) * (2.f / wheels);
        }
        if (dualSense_.Update(feel)) return;
    }
    if (!validation && !rumbleSupported_) return;
    const glm::vec2 target(.65f * power + .25f * braking, .12f * power + .83f * braking);
    for (int i = 0; i < 2; ++i)
    {
        const float response = target[i] > rumble_[i] ? 28.f : 14.f;
        rumble_[i] += (target[i] - rumble_[i]) * (1.f - std::exp(-response * dt));
    }
    if (std::max(rumble_.x, rumble_.y) < .01f && power == 0.f && braking == 0.f)
    {
        if (nextRumbleMs_ && controller_) SDL_RumbleGamepad(controller_.get(), 0, 0, 0);
        nextRumbleMs_ = 0;
        rumble_ = {};
        return;
    }
    // Validation samples the same mix without driving any connected hardware.
    if (validation) return;
    const auto now = SDL_GetTicks();
    if (now < nextRumbleMs_) return;
    auto amplitude = [](float level) { return static_cast<Uint16>(std::clamp(level, 0.f, 1.f) * 65535.f); };
    // Short renewable pulses also stop automatically if rendering stalls.
    if (!SDL_RumbleGamepad(controller_.get(), amplitude(rumble_.x), amplitude(rumble_.y), 120))
    {
        SPDLOG_WARN("[NextWandering] Gamepad rumble unavailable: {}", SDL_GetError());
        rumbleSupported_ = false;
        nextRumbleMs_ = 0;
        return;
    }
    nextRumbleMs_ = now + 33;
}
