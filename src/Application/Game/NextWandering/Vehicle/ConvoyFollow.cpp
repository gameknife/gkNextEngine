#include "Engine/Common/CoreMinimal.hpp"
#include "Application/Game/NextWandering/Vehicle/ConvoyFollow.hpp"

namespace NextWandering
{
    void FConvoyFollow::Reset()
    {
        trail_.clear();
        maxError_ = 0.f;
        reverse_ = braking_ = false;
    }

    void FConvoyFollow::Update(const FTransporterVehicle& front, const FTransporterVehicle& rear,
                               FDriveInput& frontInput, FDriveInput& rearInput, EGearMode gear,
                               float lockedLength, float cableLength)
    {
        const float speed = (front.ForwardSpeedMs() + rear.ForwardSpeedMs()) * 0.5f;
        // Both gearboxes must agree whether S is braking or starting a reverse manoeuvre.
        if (gear != EGearMode::Auto || frontInput.Brake <= 0.f) braking_ = false;
        else if (speed > 0.35f) braking_ = true;
        if (braking_)
        {
            frontInput.ServiceBrake = rearInput.ServiceBrake = frontInput.Brake;
            frontInput.Brake = rearInput.Brake = 0.f;
        }
        const bool reversing = gear == EGearMode::Reverse ||
            (gear == EGearMode::Auto && (speed < -0.35f || (frontInput.Brake > 0.f && frontInput.Throttle == 0.f)));
        if (reverse_ != reversing)
        {
            trail_.clear();
            reverse_ = reversing;
        }
        const auto& lead = reversing ? rear : front;
        const auto& follower = reversing ? front : rear;
        auto& controls = reversing ? frontInput : rearInput;
        auto& driver = reversing ? rearInput : frontInput;
        const float sign = reversing ? -1.f : 1.f;
        const auto sample = [](const FTransporterVehicle& rig)
        {
            const auto pos = rig.BodyPosition();
            const auto axis = rig.BodyRotation() * glm::vec3(1, 0, 0);
            const glm::vec2 heading(axis.x, axis.z);
            return FSample{{pos.x, pos.z}, heading / std::max(0.001f, glm::length(heading)), rig.CurrentSteer()};
        };
        const auto head = sample(lead);
        const auto tail = sample(follower);
        if (trail_.empty())
        {
            // No history between the two starting positions. Seed a straight approach.
            const auto delta = head.Position - tail.Position;
            const auto heading = sign * delta / std::max(0.01f, glm::length(delta));
            trail_.push_back({tail.Position, heading, 0.f});
            trail_.push_back({head.Position, head.Heading, 0.f});
        }

        // Sample by distance, so a stop or wheelspin never advances the follower's turn.
        constexpr float spacing = 0.4f;
        if (glm::distance(head.Position, trail_.back().Position) >= spacing)
        {
            trail_.push_back(head);
            if (trail_.size() > 256) trail_.pop_front();
        }

        float best = std::numeric_limits<float>::max();
        size_t segment = 0;
        float t = 0.f;
        for (size_t i = 0; i + 1 < trail_.size(); ++i)
        {
            const auto a = trail_[i].Position;
            const auto ab = trail_[i + 1].Position - a;
            const float u = std::clamp(glm::dot(tail.Position - a, ab) / std::max(0.0001f, glm::dot(ab, ab)), 0.f, 1.f);
            const auto offset = a + u * ab - tail.Position;
            const float error = glm::dot(offset, offset);
            if (error < best)
            {
                best = error;
                segment = i;
                t = u;
            }
        }
        while (segment > 0)
        {
            trail_.pop_front();
            --segment;
        }
        const auto position = glm::mix(trail_[0].Position, trail_[1].Position, t);
        const auto heading = glm::mix(trail_[0].Heading, trail_[1].Heading, t);
        const glm::vec2 right(-tail.Heading.y, tail.Heading.x);
        const float lateral = glm::dot(position - tail.Position, right);
        const float angle = std::atan2(glm::dot(heading, right), glm::dot(heading, tail.Heading));
        maxError_ = std::max(maxError_, std::sqrt(best));

        // Replay the steering at the same road position with a short hydraulic lead.
        // Correct accumulated drift using the measured heading and cross-track errors.
        const float velocity = sign * follower.ForwardSpeedMs();
        float preview = std::clamp(velocity * 0.16f, 0.f, 2.5f);
        float steer = glm::mix(trail_[0].Steer, trail_[1].Steer, t);
        auto from = position;
        for (size_t i = 1; i < trail_.size() && preview > 0.f; ++i)
        {
            const float length = glm::distance(from, trail_[i].Position);
            steer = glm::mix(steer, trail_[i].Steer, std::min(1.f, preview / std::max(0.001f, length)));
            preview -= length;
            from = trail_[i].Position;
        }
        // Smaller chassis need less steering input for the same turn radius.
        const float scale = (follower.Setup().Scout() ? 0.45f : 1.f) / (lead.Setup().Scout() ? 0.45f : 1.f);
        const float gain = follower.Setup().Scout() ? 0.65f : 1.f;
        controls.Steer = std::clamp(steer * scale + gain * (sign * 3.1f * angle + 0.24f * lateral), -1.f, 1.f);

        // Keep a small amount of slack so cable tension doesn't drag the rear truck across a bend.
        const float closing = velocity - sign * lead.ForwardSpeedMs();
        const float gap = cableLength - std::max(2.5f, lockedLength - 0.65f);
        const float excess = closing - std::clamp(gap * 0.65f, -3.f, 2.f);
        if (excess > 0.f)
        {
            const float pedal = std::clamp(1.f - excess * 0.85f, 0.f, 1.f);
            controls.Throttle *= pedal;
            if (reversing) controls.Brake *= pedal;
            if (velocity > 0.25f && excess > 1.1f)
                controls.ServiceBrake = std::max(controls.ServiceBrake, std::min(0.8f, (excess - 1.1f) * 0.24f));
        }
        // A laden follower can lag even at full throttle. Let it catch up.
        if (gap > 1.f && closing < 0.f)
        {
            const float pedal = std::clamp(1.f + closing * 0.35f, 0.15f, 1.f);
            driver.Throttle *= pedal;
            if (reversing) driver.Brake *= pedal;
        }
    }
}
