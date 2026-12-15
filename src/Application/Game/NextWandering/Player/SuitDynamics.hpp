#pragma once

#include "Gameplay/Rig/RigPoseOps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace NextWandering
{
    // Runs on a fresh clip pose each tick. Only the spring states persist.
    class FSuitDynamics
    {
    public:
        bool Bind(const Assets::FRigDefinition& rig)
        {
            *this = FSuitDynamics{};
            lumbar_ = rig.FindBone("bone_torso");
            chest_ = rig.FindBone("bone_chest");
            yoke_ = rig.FindBone("bone_yoke");
            pack_ = rig.FindBone("bone_pack");
            head_ = rig.FindBone("bone_head");
            helmet_ = rig.FindBone("bone_helmet");
            hoses_[0] = {rig.FindBone("bone_hose_l"), rig.FindBone("bone_socket_l")};
            hoses_[1] = {rig.FindBone("bone_hose_r"), rig.FindBone("bone_socket_r")};
            hoses_[2] = {rig.FindBone("bone_hose_neck"), rig.FindBone("bone_socket_neck")};
            if (lumbar_ < 0 || chest_ < 0 || yoke_ < 0 || pack_ < 0 || head_ < 0 || helmet_ < 0)
            {
                return false;
            }
            NextGameplay::FRigPose rest;
            rest.Reset(rig.bones.size());
            std::vector<glm::mat4> bind;
            NextGameplay::ComputeRigComponentTransforms(rig, rest, bind);
            for (FHose& hose : hoses_)
            {
                if (hose.bone < 0 || hose.socket < 0)
                {
                    return false;
                }
                hose.span = glm::vec3(glm::inverse(bind[hose.bone]) * bind[hose.socket][3]);
                if (glm::length(hose.span) < 0.001f)
                {
                    return false;
                }
            }
            bound_ = true;
            return true;
        }

        void Reset()
        {
            state_ = {};
        }

        // The camera's optical axis is expressed in body space (+Z forward).
        // Fade through the rear blind sector before atan2 wraps at +/- pi.
        void LookAt(const Assets::FRigDefinition& rig, NextGameplay::FRigPose& pose,
                    std::vector<glm::mat4>& transforms, float dt, const glm::vec3& direction, float attention)
        {
            if (!bound_)
            {
                return;
            }
            const float horizontal = glm::length(glm::vec2(direction.x, direction.z));
            const float yaw = horizontal > 0.0001f ? std::atan2(direction.x, direction.z) : 0.0f;
            const float pitch = std::atan2(-direction.y, horizontal);
            const float weight = attention *
                (1.0f - glm::smoothstep(glm::radians(100.0f), glm::radians(155.0f), std::abs(yaw)));
            const glm::vec2 target = weight * glm::clamp(glm::vec2(yaw, pitch),
                glm::radians(glm::vec2(-65, -18)), glm::radians(glm::vec2(65, 22)));
            const auto follow = [dt](glm::vec2 current, glm::vec2 goal, float seconds, float degreesPerSecond)
            {
                const glm::vec2 change = (goal - current) * (1.0f - std::exp(-dt / seconds));
                const float limit = glm::radians(degreesPerSecond) * dt;
                return current + glm::clamp(change, glm::vec2(-limit), glm::vec2(limit));
            };
            state_.gaze = follow(state_.gaze, target, 0.105f, 210.0f);
            state_.shoulders = follow(state_.shoulders, target * glm::vec2(0.24f, 0.18f), 0.22f, 65.0f);

            // Preserve the authored head stabilisation and let the eyes lead
            // the slower shoulders. The outer shell has less travel than the head.
            const auto aim = [](glm::vec2 angles)
            {
                return glm::angleAxis(angles.x, glm::vec3(0, 1, 0)) *
                       glm::angleAxis(angles.y, glm::vec3(1, 0, 0));
            };
            const glm::quat head = NextGameplay::RigBoneRotation(transforms, head_);
            NextGameplay::RotateRigBoneInComponentSpace(rig, pose, transforms, lumbar_, aim(state_.shoulders));
            const glm::vec2 neck = glm::clamp(state_.gaze - state_.shoulders,
                glm::radians(glm::vec2(-50, -16)), glm::radians(glm::vec2(50, 19)));
            NextGameplay::SetRigBoneComponentRotation(rig, pose, transforms, head_,
                                                       aim(state_.shoulders + neck) * head);
            SetRotation(pose, helmet_, aim(neck * glm::vec2(0.68f, 0.32f)));
        }

        void Update(const Assets::FRigDefinition& rig, NextGameplay::FRigPose& pose,
                    std::vector<glm::mat4>& transforms, float dt, float yaw, const glm::vec3& velocity)
        {
            if (!bound_ || dt <= 0.0f)
            {
                return;
            }

            // The clips author a single local rotation. Keep its endpoint on the
            // shoulder ring, but let the rib cage follow the lower back in time.
            const glm::quat total = pose.bones[lumbar_].r;
            const glm::quat identity(1, 0, 0, 0);
            const glm::quat waist = glm::slerp(identity, total, 0.38f);
            if (!state_.ready)
            {
                state_.chest = total;
            }
            state_.chest = glm::normalize(glm::slerp(state_.chest, total, 1.0f - std::exp(-dt / 0.042f)));
            const glm::quat ribs = glm::slerp(identity, state_.chest, 0.78f);
            SetRotation(pose, lumbar_, waist);
            SetRotation(pose, chest_, glm::inverse(waist) * ribs);
            SetRotation(pose, yoke_, glm::inverse(ribs) * total);
            NextGameplay::RefreshRigComponentTransforms(rig, pose, lumbar_, transforms);

            // Combine actual world velocity with the movement of the harness
            // (footfalls, breathing, turning). Differencing in world space avoids
            // an artificial impulse when the body changes heading.
            const glm::quat heading = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
            const glm::vec3 mount = heading * NextGameplay::RigBonePosition(transforms, pack_);
            const glm::quat frame = heading * NextGameplay::RigBoneRotation(transforms, pack_);
            const glm::vec3 mountVelocity = velocity + (state_.ready ? (mount - state_.mount) / dt : glm::vec3(0));
            glm::vec3 acceleration(0);
            float turn = 0.0f;
            if (state_.ready)
            {
                // Filter the velocity before differentiating. Limiting each
                // acceleration sample would discard more impulse at high FPS.
                const glm::vec3 change = (mountVelocity - state_.velocity) * (1.0f - std::exp(-dt / 0.038f));
                state_.velocity += change;
                acceleration = glm::inverse(frame) * change / dt;
                const glm::quat delta = glm::inverse(state_.frame) * frame;
                turn = glm::clamp(2.0f * delta.y * glm::sign(delta.w) / dt, -5.0f, 5.0f);
            }
            else
            {
                state_.velocity = mountVelocity;
            }
            state_.ready = true;
            state_.mount = mount;
            state_.frame = frame;

            // Compliant shoulder straps allow vertical travel, the waist belt
            // limits fore/aft swing. The less damped hoses settle later.
            const glm::vec3 load(-acceleration.z * 0.0017f, -turn * 0.014f, -acceleration.x * 0.0021f);
            const glm::vec3 travel = -acceleration * glm::vec3(0.00032f, 0.00047f, 0.00018f);
            const glm::vec3 twist(acceleration.x * 0.003f + turn * 0.016f, acceleration.y * 0.0025f,
                                  acceleration.z * 0.002f);
            const int steps = std::max(1, static_cast<int>(std::ceil(dt * 180.0f)));
            for (int i = 0; i < steps; ++i)
            {
                const float h = dt / steps;
                state_.tilt.Step(load, 21.0f, 0.68f, h);
                state_.travel.Step(travel, 29.0f, 0.56f, h);
                state_.hose.Step(twist, 16.0f, 0.46f, h);
            }
            SetRotation(pose, pack_, glm::quat(glm::clamp(state_.tilt.value, glm::vec3(-0.06f), glm::vec3(0.06f))));
            auto& pack = pose.bones[pack_];
            pack.t = glm::clamp(state_.travel.value, glm::vec3(-0.018f), glm::vec3(0.018f));
            pack.Mark(NextGameplay::ERigPoseComponent::Position);
            NextGameplay::RefreshRigComponentTransforms(rig, pose, pack_, transforms);

            // Swing each curved hose about its chord. A small uniform stretch
            // closes the gap to the moving socket without sliding either end.
            const glm::vec3 sway = state_.hose.value;
            const std::array<float, 3> angles = {sway.x + sway.y, sway.x - sway.y, sway.x + sway.z};
            for (size_t i = 0; i < hoses_.size(); ++i)
            {
                const FHose& hose = hoses_[i];
                const glm::vec3 target(glm::inverse(transforms[hose.bone]) * transforms[hose.socket][3]);
                const glm::quat swing = glm::angleAxis(glm::clamp(angles[i], -0.14f, 0.14f), glm::normalize(hose.span));
                // These chords stay nearly parallel. Retain even sub-degree
                // changes that the general IK helper rounds to identity.
                const glm::vec3 a = glm::normalize(hose.span);
                const glm::vec3 b = glm::normalize(target);
                const glm::quat align = glm::normalize(glm::quat(1.0f + glm::dot(a, b), glm::cross(a, b)));
                SetRotation(pose, hose.bone, align * swing);
                auto& line = pose.bones[hose.bone];
                line.s = glm::vec3(glm::length(target) / glm::length(hose.span));
                line.Mark(NextGameplay::ERigPoseComponent::Scale);
            }
            NextGameplay::RefreshRigComponentTransforms(rig, pose, lumbar_, transforms);
        }

    private:
        static void SetRotation(NextGameplay::FRigPose& pose, int32_t index, const glm::quat& rotation)
        {
            pose.bones[index].r = glm::normalize(rotation);
            pose.bones[index].Mark(NextGameplay::ERigPoseComponent::Rotation);
        }

        struct FSpring
        {
            glm::vec3 value{0};
            glm::vec3 rate{0};

            void Step(const glm::vec3& target, float omega, float dampingRatio, float dt)
            {
                rate += (omega * omega * (target - value) - 2.0f * dampingRatio * omega * rate) * dt;
                value += rate * dt;
            }
        };

        struct FHose
        {
            int32_t bone = -1;
            int32_t socket = -1;
            glm::vec3 span{0};
        };

        struct FState
        {
            bool ready = false;
            glm::vec2 gaze{0};
            glm::vec2 shoulders{0};
            glm::quat chest{1, 0, 0, 0};
            glm::quat frame{1, 0, 0, 0};
            glm::vec3 mount{0};
            glm::vec3 velocity{0};
            FSpring tilt, travel, hose;
        };

        bool bound_ = false;
        int32_t lumbar_ = -1;
        int32_t chest_ = -1;
        int32_t yoke_ = -1;
        int32_t pack_ = -1;
        int32_t helmet_ = -1;
        int32_t head_ = -1;
        std::array<FHose, 3> hoses_{};
        FState state_;
    };
}
