#include "Application/Game/NextAstrobot/World/EnemySystem.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

#include "Engine/Assets/Core/Node.hpp"
#include "Engine/Runtime/Scene/NodeUtils.hpp"

#include "Application/Game/NextAstrobot/Mechanisms/MechanismCurves.hpp"

namespace NextAstrobot
{
    namespace
    {
        float EnemyHeight(EEnemyKind kind)
        {
            switch (kind)
            {
            case EEnemyKind::Walker: return 1.42f;
            case EEnemyKind::Flyer: return 1.0f;
            case EEnemyKind::Spiky: return 1.16f;
            }
            return 1.2f;
        }
    }

    void FEnemySystem::Unbind()
    {
        enemies_.clear();
    }

    void FEnemySystem::Bind(const FLevelIndex& index)
    {
        Unbind();
        enemies_.reserve(index.enemies.size());
        for (size_t i = 0; i < index.enemies.size(); ++i)
        {
            const FTypedNode& entry = index.enemies[i];
            FEnemy enemy;
            enemy.node = entry.node.node;
            enemy.kind = static_cast<EEnemyKind>(entry.kind);
            enemy.height = EnemyHeight(enemy.kind);
            // A deterministic per-enemy offset keeps a row of patrols from marching in step.
            enemy.phaseOffset = static_cast<float>(i) * 0.37f;
            if (enemy.node)
            {
                // The SCAD placement is on the floor. The drone's pivot and hit volume
                // both belong at the authored hover height, not at its shadow.
                if (enemy.kind == EEnemyKind::Flyer)
                {
                    for (const auto& child : enemy.node->Children())
                    {
                        if (child->GetName() == "ab_part_enemy_airframe")
                        {
                            enemy.node = child.get();
                            break;
                        }
                    }
                }
                enemy.origin = enemy.node->WorldTranslation();
                enemy.position = enemy.origin;
                enemy.bindScale = enemy.node->Scale();
                enemy.facing = enemy.node->WorldRotation() * glm::vec3(0, 0, 1);
                if (const auto* parent = enemy.node->GetParent())
                {
                    enemy.parentInverse = glm::inverse(glm::mat3(parent->WorldTransform()));
                }
                for (const auto& child : enemy.node->Children())
                {
                    const auto& name = child->GetName();
                    if (name == "ab_part_enemy_rotor")
                    {
                        enemy.rotor = child.get();
                    }
                    if (name == "ab_part_enemy_foot" || name == "ab_part_enemy_hand")
                    {
                        enemy.limbs.push_back({child.get(), child->Translation(), name == "ab_part_enemy_hand"});
                    }
                }
                enemy.bindRotation = enemy.node->Rotation();
                enemy.bindTranslation = enemy.node->Translation();
            }
            enemies_.push_back(std::move(enemy));
        }
    }

    void FEnemySystem::ResetAll()
    {
        for (FEnemy& enemy : enemies_)
        {
            enemy.alive = true;
            enemy.shove = {};
            enemy.defeatTime = 0.0f;
            enemy.recoilTime = 0.0f;
            if (!enemy.node)
            {
                continue;
            }
            enemy.node->SetTransform(enemy.bindTranslation, enemy.bindRotation, enemy.bindScale);
            enemy.position = enemy.origin;
            Assets::NodeUtils::SetVisibleRecursive(enemy.node, true);
        }
    }

    int FEnemySystem::AliveCount() const
    {
        return static_cast<int>(std::count_if(enemies_.begin(), enemies_.end(),
                                              [](const FEnemy& enemy) { return enemy.alive; }));
    }

    void FEnemySystem::AnimatePatrol(FEnemy& enemy, float time, float deltaSeconds)
    {
        const float clock = time + enemy.phaseOffset;
        const glm::vec3 up(0, 1, 0);
        glm::vec3 offset(0.0f);
        glm::quat rotation = enemy.bindRotation;
        float squash = 0.0f;
        if (enemy.kind == EEnemyKind::Flyer)
        {
            const float angle = clock * config_.FlyerOrbitSpeed;
            offset = glm::vec3(std::cos(angle) * config_.FlyerOrbitRadius, 0.14f * std::sin(clock * 4.5f),
                               std::sin(angle) * config_.FlyerOrbitRadius);
            rotation *= glm::angleAxis(-angle, up) *
                        glm::angleAxis(0.12f, glm::vec3(0, 0, 1)) *
                        glm::angleAxis(0.09f + 0.05f * std::sin(clock * 4.5f), glm::vec3(1, 0, 0));
            if (enemy.rotor)
            {
                enemy.rotor->Rotation() = glm::angleAxis(clock * 32.0f, up);
            }
        }
        else
        {
            const float half = std::max(config_.EnemyPatrolHalfLength, 0.01f);
            const float period = 4.0f * half / std::max(config_.EnemyPatrolSpeed, 0.05f);
            const float cycle = time / period + enemy.phaseOffset;
            const float travel = PingPong01(cycle, 1.0f);
            offset = enemy.facing * ((2.0f * travel - 1.0f) * half);

            // Ease through the half-turn while the feet are nearly stationary.
            const float direction = std::sin(glm::two_pi<float>() * cycle);
            const float yaw = glm::pi<float>() * (1.0f - glm::smoothstep(-0.15f, 0.15f, direction));
            const bool heavy = enemy.kind == EEnemyKind::Spiky;
            const float stride = heavy ? 0.48f : 0.76f;
            const float distance = 2.0f * half * (direction < 0.0f ? 1.0f - travel : travel);
            const float phase = distance * glm::two_pi<float>() / stride;
            const float weight = glm::smoothstep(0.0f, 0.28f, std::abs(direction));
            const float swing = std::sin(phase) * weight;
            const float lift = std::cos(phase) * weight;
            for (const FLimb& limb : enemy.limbs)
            {
                const float side = limb.rest.x < 0.0f ? -1.0f : 1.0f;
                const float pair = heavy && limb.rest.z < 0.0f ? -side : side;
                const float rise = std::max(0.0f, pair * lift);
                const float reach = limb.hand ? -0.19f : stride * 0.19f;
                limb.node->Translation() = limb.rest + glm::vec3(0, limb.hand ? 0.05f * swing * swing :
                    rise * (heavy ? 0.075f : 0.16f), reach * pair * swing);
            }
            const float roll = (heavy ? 0.035f : 0.085f) * lift;
            rotation *= glm::angleAxis(yaw, up) * glm::angleAxis(roll, glm::vec3(0, 0, 1));
            squash = (heavy ? 0.026f : 0.052f) * (swing * swing - lift * lift);
        }

        enemy.recoilTime = std::max(0.0f, enemy.recoilTime - deltaSeconds);
        const float recoil = glm::smoothstep(0.0f, 0.32f, enemy.recoilTime) *
                             (1.0f - glm::smoothstep(0.32f, 0.40f, enemy.recoilTime));
        offset += enemy.shove * recoil;
        enemy.position = enemy.origin + offset;
        squash += 0.18f * recoil;
        const glm::vec3 stretch(1.0f + squash * 0.5f, 1.0f - squash, 1.0f + squash * 0.5f);
        enemy.node->SetTransform(enemy.bindTranslation + enemy.parentInverse * offset,
                                 rotation, enemy.bindScale * stretch);
    }

    void FEnemySystem::AnimateDefeat(FEnemy& enemy, float deltaSeconds)
    {
        // Combat has already removed the enemy. Finish a short visual follow-through.
        const float duration = enemy.flattened ? 0.19f : 0.34f;
        if (enemy.defeatTime >= duration)
        {
            return;
        }
        enemy.defeatTime += deltaSeconds;
        const float t = std::min(enemy.defeatTime / duration, 1.0f);
        if (t >= 1.0f)
        {
            Assets::NodeUtils::SetVisibleRecursive(enemy.node, false);
            return;
        }
        const float shrink = 1.0f - glm::smoothstep(0.5f, 1.0f, t);
        if (enemy.flattened)
        {
            const float press = glm::smoothstep(0.0f, 0.45f, t);
            enemy.node->SetScale(enemy.bindScale * glm::vec3(1 + 0.4f * press, 1 - 0.87f * press, 1 + 0.4f * press) * shrink);
            return;
        }
        const glm::vec3 arc = enemy.shove * (1.7f * t) + glm::vec3(0, 4.4f * t * (1.0f - t), 0);
        enemy.node->SetTransform(enemy.bindTranslation + enemy.parentInverse * (enemy.position - enemy.origin + arc),
            glm::angleAxis(deltaSeconds * 18.0f, glm::vec3(enemy.shove.z, 0, -enemy.shove.x)) *
                enemy.node->Rotation(), enemy.bindScale * shrink);
    }

    FEnemyOutcome FEnemySystem::Update(float time, float deltaSeconds, const glm::vec3& playerFoot,
                                       float playerHeight, float playerFallSpeed, bool punchActive,
                                       const glm::vec3& punchOrigin, const glm::vec3& punchDirection,
                                       float punchRange, float punchArcDegrees)
    {
        FEnemyOutcome outcome;
        const float punchCos = std::cos(glm::radians(punchArcDegrees * 0.5f));
        const glm::vec3 horizontalPunch(punchDirection.x, 0, punchDirection.z);
        const glm::vec3 punchForward = glm::length(horizontalPunch) > 0.001f ? glm::normalize(horizontalPunch)
                                                                            : glm::vec3(0, 0, 1);

        for (FEnemy& enemy : enemies_)
        {
            if (!enemy.node)
            {
                continue;
            }
            if (!enemy.alive)
            {
                AnimateDefeat(enemy, deltaSeconds);
                continue;
            }
            AnimatePatrol(enemy, time, deltaSeconds);

            // --- punch ---
            if (punchActive && enemy.recoilTime <= 0.0f)
            {
                // Horizontal sector, like InteractableSystem: a flyer overhead is still in
                // front of the player even though the 3D direction points up.
                const glm::vec3 toEnemy = enemy.position + glm::vec3(0.0f, enemy.height * 0.5f, 0.0f) - punchOrigin;
                const glm::vec3 flat(toEnemy.x, 0.0f, toEnemy.z);
                const float flatLength = glm::length(flat);
                if (glm::length(toEnemy) < punchRange + 0.5f &&
                    (flatLength < 0.05f || glm::dot(flat / flatLength, punchForward) >= punchCos))
                {
                    ++outcome.punchedCount;
                    if (enemy.kind == EEnemyKind::Spiky)
                    {
                        // Armoured: a punch only shoves it away.
                        enemy.shove = punchForward * 1.2f;
                        enemy.recoilTime = 0.40f;
                    }
                    else
                    {
                        enemy.alive = false;
                        enemy.flattened = false;
                        enemy.shove = punchForward;
                        continue;
                    }
                }
            }

            // --- contact ---
            const glm::vec3 delta = playerFoot - enemy.position;
            const float horizontal = std::sqrt(delta.x * delta.x + delta.z * delta.z);
            if (horizontal > config_.EnemyRadius)
            {
                continue;
            }
            const bool aboveHead = playerFoot.y >= enemy.position.y + enemy.height - config_.StompMargin;
            if (aboveHead && playerFallSpeed < -0.5f && enemy.kind != EEnemyKind::Spiky)
            {
                enemy.alive = false;
                enemy.flattened = true;
                outcome.stomped = true;
                continue;
            }
            if (playerFoot.y < enemy.position.y + enemy.height && playerFoot.y + playerHeight > enemy.position.y)
            {
                outcome.killedPlayer = true;
            }
        }
        return outcome;
    }
}
