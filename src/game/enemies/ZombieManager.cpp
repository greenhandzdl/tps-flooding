#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <random>
#include <utility>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

import gldx;

#include "game/character/Character.h"
#include "game/enemies/ZombieManager.h"
#include "game/enemies/ZombieShaders.h"
#include "game/world/Terrain.h"
#include "game/world/World.h"

namespace game {
namespace {

constexpr float kRadius = 0.34f;
constexpr float kMoveSpeed = 1.25f;
constexpr float kAttackRange = 1.60f;
constexpr float kAttackDuration = 0.90f;
constexpr float kAttackDamageTime = 0.40f;
constexpr float kPlayerAttackRange = 2.25f; // Matches World::Attack.
constexpr float kDeathVisibleTime = 1.20f;

float FaceYaw(const glm::vec2& direction) noexcept {
    return std::atan2(-direction.x, -direction.y);
}

glm::vec3 Forward(float yaw) noexcept {
    return glm::vec3(-std::sin(yaw), 0.0f, -std::cos(yaw));
}

float TurnToward(float current, float target, float maximumDelta) noexcept {
    const float delta = std::atan2(std::sin(target - current), std::cos(target - current));
    return current + std::clamp(delta, -maximumDelta, maximumDelta);
}

float Smooth01(float value) noexcept {
    const float t = std::clamp(value, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

glm::vec3 SafeDirection(const glm::vec3& value, const glm::vec3& fallback) noexcept {
    const float lengthSquared = glm::dot(value, value);
    return lengthSquared > 1.0e-8f ? value / std::sqrt(lengthSquared) : fallback;
}

} // namespace

bool ZombieManager::Init() {
    gldx::RenderContext::AssertRenderThread("ZombieManager::Init");
    initialized_ = false;
    const std::string fragments[] = {shaders::kZombiePbrFragment,
                               shaders::kZombieGoochFragment,
                               shaders::kZombieBlinnFragment};
    const char* labels[] = {"PBR", "Gooch", "Blinn-Phong"};
    for (int i = 0; i < 3; ++i) {
        auto program = gldx::ShaderProgram::CreateFromSource(shaders::kZombieVertex, fragments[i]);
        if (!program) {
            std::fprintf(stderr, "[game] zombie %s shader: %s\n", labels[i], program.error().c_str());
            return false;
        }
        programs_[static_cast<std::size_t>(i)].emplace(std::move(*program));
    }
    cube_.Upload(gldx::GeometryFactory::Cube(1.0f));
    initialized_ = true;
    return true;
}

bool ZombieManager::ready() const noexcept {
    return initialized_ && cube_.valid() && programs_[0].has_value()
        && programs_[1].has_value() && programs_[2].has_value();
}

void ZombieManager::Reset(std::uint32_t seed) {
    seed_ = seed;
    time_ = 0.0;
    spawnSerial_ = 0;
    aliveCount_ = 0;
    killCount_ = 0;
    zombies_.clear();
}

bool ZombieManager::SpawnOne(World& world, const glm::vec3& playerPosition,
                              std::uint32_t spawnSeed, float spawnRadius) {
    const glm::vec2 anchor(playerPosition.x, playerPosition.z);
    std::mt19937 random(spawnSeed ^ 0x5a4f4d42u);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const std::size_t index = spawnSerial_;
    Zombie zombie;
    spawnRadius = std::clamp(spawnRadius, 12.0f, 40.0f);

    auto place = [&](glm::vec2 proposed) {
        const float proposedGround = world.GroundHeightAt(proposed.x, proposed.y, 0.0f);
        const auto resolved = world.ResolveMovement(proposed, glm::vec2(0.0f), kRadius,
                                                    proposedGround, true);
        const glm::vec2 xz = resolved.position;
        if (!world.terrain().Inside(xz.x, xz.y, 2.0f)) return false;
        const float ground = world.GroundHeightAt(xz.x, xz.y, proposedGround);
        if (ground <= Terrain::kWaterLevel + 0.20f) return false;
        if (glm::distance(xz, anchor) < 7.5f) return false;
        for (const auto& other : zombies_) {
            if (!other.spawned) continue;
            if (glm::distance(xz, glm::vec2(other.position.x, other.position.z)) < 1.65f)
                return false;
        }
        zombie.position = glm::vec3(xz.x, ground, xz.y);
        zombie.yaw = FaceYaw(anchor - xz);
        zombie.phase = static_cast<float>(index % 12) * 0.83f
                     + unit(random) * 2.0f * std::numbers::pi_v<float>;
        zombie.attackCooldown = 0.15f + 0.35f * unit(random) + 0.04f * static_cast<float>(index);
        zombie.speedScale = 0.76f + unit(random) * 0.62f;
        zombie.preferredRange = 0.95f + unit(random) * 0.65f;
        zombie.turnRate = 4.0f + unit(random) * 3.5f;
        zombie.strafe = (index % 2 == 0 ? -1.0f : 1.0f) * (0.10f + unit(random) * 0.18f);
        zombie.spawned = true;
        return true;
    };

    bool placed = false;
    for (int attempt = 0; attempt < 96 && !placed; ++attempt) {
        const float angle = unit(random) * 2.0f * std::numbers::pi_v<float>;
        const float radius = spawnRadius * (0.55f + 0.45f * unit(random));
        placed = place(anchor + glm::vec2(std::cos(angle), std::sin(angle)) * radius);
    }
    for (float radius = 10.0f; radius <= spawnRadius && !placed; radius += 2.0f) {
        for (int step = 0; step < 40 && !placed; ++step) {
            const float angle = (static_cast<float>(step) + 0.37f * static_cast<float>(index))
                              * (2.0f * std::numbers::pi_v<float> / 40.0f);
            placed = place(anchor + glm::vec2(std::cos(angle), std::sin(angle)) * radius);
        }
    }
    if (!placed) return false;
    ++spawnSerial_;
    zombies_.push_back(zombie);
    ++aliveCount_;
    if (std::getenv("GLDX_GAME_TRACE")) {
        std::fprintf(stderr,
            "[trace] spawn #%zu pos=(%.2f,%.2f,%.2f) player distance=%.2f speed=%.2f\n",
            index, zombie.position.x, zombie.position.y, zombie.position.z,
            glm::distance(glm::vec2(zombie.position.x, zombie.position.z), anchor),
            zombie.speedScale);
    }
    return true;
}

void ZombieManager::DespawnFar(const glm::vec3& playerPosition, float maxDistance) {
    if (maxDistance <= 0.0f) return;
    const glm::vec2 anchor(playerPosition.x, playerPosition.z);
    zombies_.erase(std::remove_if(zombies_.begin(), zombies_.end(), [&](const Zombie& zombie) {
        const bool expired = !zombie.alive && zombie.deathElapsed >= 1.20f;
        const float distance = glm::distance(glm::vec2(zombie.position.x, zombie.position.z), anchor);
        const bool tooFar = zombie.alive && distance > maxDistance;
        if (tooFar) {
            --aliveCount_;
            if (std::getenv("GLDX_GAME_TRACE"))
                std::fprintf(stderr, "[trace] despawn distance=%.2f > %.2f\n", distance, maxDistance);
        }
        return expired || tooFar;
    }), zombies_.end());
}

void ZombieManager::StartWave(std::uint32_t seed) {
    seed_ = seed;
    spawnSerial_ = 0;
    time_ = 0.0;
    zombies_.clear();
    zombies_.resize(kZombieCount);
    for (std::size_t i = 0; i < zombies_.size(); ++i) {
        zombies_[i].phase = static_cast<float>(i) * 0.83f;
    }
    aliveCount_ = static_cast<int>(zombies_.size());
}

void ZombieManager::SpawnAll(World& world, const glm::vec3& playerPosition) {
    const glm::vec2 anchor(playerPosition.x, playerPosition.z);
    std::mt19937 random(seed_ ^ 0x5a4f4d42u);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    auto place = [&](Zombie& zombie, glm::vec2 proposed, std::size_t index) {
        const float proposedGround = world.GroundHeightAt(proposed.x, proposed.y, 0.0f);
        const auto resolved = world.ResolveMovement(proposed, glm::vec2(0.0f), kRadius,
                                                    proposedGround, true);
        const glm::vec2 xz = resolved.position;
        if (!world.terrain().Inside(xz.x, xz.y, 2.0f)) return false;
        const float ground = world.GroundHeightAt(xz.x, xz.y, proposedGround);
        if (ground <= Terrain::kWaterLevel + 0.20f) return false;
        if (glm::distance(xz, anchor) < 7.5f) return false;
        for (const auto& other : zombies_) {
            if (!other.spawned) continue;
            if (glm::distance(xz, glm::vec2(other.position.x, other.position.z)) < 1.65f) return false;
        }
        zombie.position = glm::vec3(xz.x, ground, xz.y);
        zombie.yaw = FaceYaw(anchor - xz);
        zombie.phase += unit(random) * 2.0f * std::numbers::pi_v<float>;
        zombie.attackCooldown = 0.15f + 0.35f * unit(random) + 0.04f * static_cast<float>(index);
        zombie.speedScale = 0.76f + unit(random) * 0.62f;
        zombie.preferredRange = 0.95f + unit(random) * 0.65f;
        zombie.turnRate = 4.0f + unit(random) * 3.5f;
        zombie.strafe = (index % 2 == 0 ? -1.0f : 1.0f) * (0.10f + unit(random) * 0.18f);
        zombie.spawned = true;
        if (std::getenv("GLDX_GAME_TRACE")) {
            std::fprintf(stderr,
                "[trace] zombie%zu spawn=(%.3f,%.3f,%.3f) player=(%.3f,%.3f) distance=%.3f speed=%.2f range=%.2f turn=%.2f\n",
                index, zombie.position.x, zombie.position.y, zombie.position.z,
                anchor.x, anchor.y, glm::distance(xz, anchor), zombie.speedScale,
                zombie.preferredRange, zombie.turnRate);
        }
        return true;
    };

    for (std::size_t i = 0; i < zombies_.size(); ++i) {
        auto& zombie = zombies_[i];
        if (zombie.spawned) continue;
        bool placed = false;
        for (int attempt = 0; attempt < 256 && !placed; ++attempt) {
            const float angle = unit(random) * 2.0f * std::numbers::pi_v<float>;
            const float radius = 9.0f + 14.0f * unit(random);
            const glm::vec2 candidate = anchor + glm::vec2(std::cos(angle), std::sin(angle)) * radius;
            placed = place(zombie, candidate, i);
        }
        // Deterministic rings make densely obstructed random candidates harmless.
        for (float radius = 10.0f; radius <= 30.0f && !placed; radius += 4.0f) {
            for (int step = 0; step < 40 && !placed; ++step) {
                const float angle = (static_cast<float>(step) + 0.37f * static_cast<float>(i))
                                  * (2.0f * std::numbers::pi_v<float> / 40.0f);
                placed = place(zombie, anchor + glm::vec2(std::cos(angle), std::sin(angle)) * radius, i);
            }
        }
        if (!placed) {
            std::fprintf(stderr, "[game] zombie %zu could not find a land spawn\n", i);
        }
    }
}

void ZombieManager::Kill(Zombie& zombie) noexcept {
    if (!zombie.alive) return;
    zombie.alive = false;
    zombie.health = 0;
    zombie.attackElapsed = -1.0f;
    zombie.attackDamageSent = true;
    zombie.walkBlend = 0.0f;
    zombie.deathElapsed = 0.0f;
    --aliveCount_;
    ++killCount_;
}

void ZombieManager::DebugKillAll() noexcept {
    for (auto& zombie : zombies_) Kill(zombie);
}

std::vector<ZombieDebugState> ZombieManager::DebugStates() const {
    std::vector<ZombieDebugState> result;
    result.reserve(zombies_.size());
    for (const auto& zombie : zombies_) {
        result.push_back({zombie.position, zombie.health, zombie.alive, zombie.attackElapsed >= 0.0f});
    }
    return result;
}

void ZombieManager::Update(World& world, const Character& player, float dt, double time) {
    time_ = time;
    dt = std::clamp(dt, 0.0f, 0.05f);
    SpawnAll(world, player.position());

    auto moveOnLand = [&](Zombie& zombie, glm::vec2 delta) {
        const glm::vec2 current(zombie.position.x, zombie.position.z);
        auto attempt = [&](glm::vec2 motion) {
            if (glm::dot(motion, motion) < 1.0e-10f) return false;
            const auto resolved = world.ResolveMovement(current, motion, kRadius, zombie.position.y, true);
            const float ground = world.GroundHeightAt(resolved.position.x, resolved.position.y,
                                                      zombie.position.y);
            if (ground <= Terrain::kWaterLevel + 0.025f || ground - zombie.position.y > 0.60f)
                return false;
            zombie.position = glm::vec3(resolved.position.x, ground, resolved.position.y);
            return true;
        };
        if (attempt(delta)) return;
        if (attempt(glm::vec2(delta.x, 0.0f))) return;
        attempt(glm::vec2(0.0f, delta.y));
    };

    const glm::vec2 playerXZ(player.position().x, player.position().z);
    for (std::size_t i = 0; i < zombies_.size(); ++i) {
        auto& zombie = zombies_[i];
        if (!zombie.spawned) continue;
        zombie.hitFlash = std::max(0.0f, zombie.hitFlash - dt);
        if (!zombie.alive) {
            zombie.deathElapsed += dt;
            continue;
        }
        zombie.attackCooldown = std::max(0.0f, zombie.attackCooldown - dt);

        glm::vec2 toPlayer = playerXZ - glm::vec2(zombie.position.x, zombie.position.z);
        const float distance = glm::length(toPlayer);
        const glm::vec2 direction = distance > 1.0e-5f ? toPlayer / distance : glm::vec2(0.0f, -1.0f);
        const float targetYaw = FaceYaw(direction);
        zombie.yaw = TurnToward(zombie.yaw, targetYaw, dt * zombie.turnRate);
        bool walking = false;

        if (zombie.attackElapsed >= 0.0f) {
            zombie.attackElapsed += dt;
            if (zombie.attackElapsed >= 0.16f && zombie.attackElapsed <= 0.48f) {
                const glm::vec3 forward = Forward(zombie.yaw);
                moveOnLand(zombie, glm::vec2(forward.x, forward.z) * (0.75f * dt));
            }
            if (!zombie.attackDamageSent && zombie.attackElapsed >= kAttackDamageTime) {
                zombie.attackDamageSent = true;
                toPlayer = playerXZ - glm::vec2(zombie.position.x, zombie.position.z);
                const float hitDistance = glm::length(toPlayer);
                const glm::vec3 facing = Forward(zombie.yaw);
                const glm::vec2 facingXZ(facing.x, facing.z);
                const float facingDot = hitDistance > 1.0e-5f
                    ? glm::dot(facingXZ, toPlayer / hitDistance) : 1.0f;
                if (hitDistance <= 1.90f && facingDot >= 0.05f
                    && std::abs(player.position().y - zombie.position.y) <= 1.75f
                    && onPlayerDamage) {
                    onPlayerDamage(10);
                }
            }
            if (zombie.attackElapsed >= kAttackDuration) {
                zombie.attackElapsed = -1.0f;
                zombie.attackCooldown = 1.05f;
            }
        } else if (distance <= (kAttackRange * 0.75f + zombie.preferredRange * 0.25f)
                    && zombie.attackCooldown <= 0.0f
                   && std::abs(player.position().y - zombie.position.y) <= 1.75f) {
            zombie.attackElapsed = 0.0f;
            zombie.attackDamageSent = false;
        } else if (distance > zombie.preferredRange) {
            const glm::vec2 lateral(-direction.y, direction.x);
            const float orbit = std::clamp((distance - zombie.preferredRange) / 4.0f, 0.0f, 1.0f);
            glm::vec2 steering = direction + lateral * zombie.strafe * orbit;
            for (std::size_t j = 0; j < zombies_.size(); ++j) {
                if (j == i || !zombies_[j].alive || !zombies_[j].spawned) continue;
                glm::vec2 away = glm::vec2(zombie.position.x, zombie.position.z)
                               - glm::vec2(zombies_[j].position.x, zombies_[j].position.z);
                const float separation = glm::length(away);
                if (separation > 1.0e-4f && separation < 0.90f)
                    steering += away / separation * ((0.90f - separation) * 1.4f);
            }
            if (glm::dot(steering, steering) > 1.0e-6f) steering = glm::normalize(steering);
            moveOnLand(zombie, steering * (kMoveSpeed * zombie.speedScale * dt));
            walking = true;
        }
        const float blendRate = 1.0f - std::exp(-dt * 10.0f);
        zombie.walkBlend += ((walking ? 1.0f : 0.0f) - zombie.walkBlend) * blendRate;
    }
}

bool ZombieManager::Attack(const glm::vec3& origin, const glm::vec3& forward, int damage) {
    if (damage <= 0) return false;
    const glm::vec3 direction = SafeDirection(forward, glm::vec3(0.0f, 0.0f, -1.0f));
    const glm::vec3 attackOrigin = origin + glm::vec3(0.0f, 0.90f, 0.0f);
    Zombie* best = nullptr;
    float bestDistance = kPlayerAttackRange;
    for (auto& zombie : zombies_) {
        if (!zombie.alive || !zombie.spawned) continue;
        const glm::vec3 delta = zombie.position + glm::vec3(0.0f, 0.95f, 0.0f) - attackOrigin;
        const float distance = glm::length(delta);
        if (distance > bestDistance || distance < 1.0e-4f) continue;
        if (glm::dot(delta / distance, direction) < 0.20f) continue;
        best = &zombie;
        bestDistance = distance;
    }
    if (!best) return false;
    best->health = std::max(0, best->health - damage);
    best->hitFlash = 0.18f;
    if (best->health == 0) Kill(*best);
    return true;
}

bool ZombieManager::AttackProjectile(const glm::vec3& center, float radius, int damage) {
    if (damage <= 0) return false;
    float closest = 1.0e9f;
    float closestVertical = 1.0e9f;
    for (auto& zombie : zombies_) {
        if (!zombie.alive || !zombie.spawned) continue;
        const glm::vec2 offset(center.x - zombie.position.x, center.z - zombie.position.z);
        const float vertical = std::abs(center.y - (zombie.position.y + 0.90f));
        closest = std::min(closest, glm::length(offset));
        closestVertical = std::min(closestVertical, vertical);
        if (glm::length(offset) > radius + 0.55f || vertical > 1.20f) continue;
        zombie.health = std::max(0, zombie.health - damage);
        if (std::getenv("GLDX_GAME_TRACE")) {
            std::fprintf(stderr, "[trace] zombie projectile damage %d -> hp %d\n",
                         damage, zombie.health);
        }
        zombie.hitFlash = 1.0f;
        if (zombie.health == 0) Kill(zombie);
        return true;
    }
    if (std::getenv("GLDX_GAME_TRACE") && closest < 2.5f) {
        std::fprintf(stderr, "[trace] projectile near-miss horizontal=%.3f vertical=%.3f\n",
                     closest, closestVertical);
    }
    return false;
}

void ZombieManager::Draw(gldx::RenderFrame& frame, ShadingMode mode) {
    gldx::RenderContext::AssertRenderThread("ZombieManager::Draw");
    if (!ready() || !frame.camera) return;
    int index = std::clamp(ShadingIndex(mode), 0, 2);
    auto& program = *programs_[static_cast<std::size_t>(index)];

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glDisable(GL_BLEND);

    // Standalone forward programs: no GBuffer, lighting UBO or texture dependency.
    program.Use();
    program.Set("uViewProj", frame.viewProj);
    program.SetBlockBinding("LightingBlock", gldx::LightBuffer::kBinding);
    program.SetBlockBinding("PointShadowBlock", gldx::kPointShadowBinding);
    program.Set("uPointShadow", static_cast<int>(gldx::texunit::pointShadow));
    if (frame.lights) frame.lights->Bind();
    if (frame.shadow.point && frame.shadow.point->active()) {
        frame.shadow.point->BindUniform();
        frame.shadow.point->Bind(gldx::texunit::pointShadow);
    }
    program.Set("uCamPos", frame.camera->Position());
    program.Set("uSunDir", SafeDirection(frame.lightSetup.sun.direction, glm::vec3(0.0f, -1.0f, 0.0f)));
    program.Set("uSunColor", frame.lightSetup.sun.color);
    program.Set("uSunIntensity", frame.lightSetup.sun.intensity);
    program.Set("uSkyColor", glm::vec3(0.20f, 0.28f, 0.38f));
    program.Set("uBounceColor", glm::vec3(0.12f, 0.10f, 0.075f));
    program.Set("uFogColor", frame.lightSetup.fogColor);
    program.Set("uFogStart", frame.lightSetup.fogStart);
    program.Set("uFogEnd", frame.lightSetup.fogEnd);

    const float time = static_cast<float>(time_);
    auto drawCube = [&](const glm::mat4& model, const glm::vec3& color) {
        program.Set("uModel", model);
        program.Set("uBaseColor", color);
        cube_.Draw();
    };
    auto limb = [&](const glm::mat4& base, const glm::vec3& pivot, float angle,
                    const glm::vec3& dimensions, const glm::vec3& color) {
        const glm::mat4 model = base * glm::translate(glm::mat4(1.0f), pivot)
            * glm::rotate(glm::mat4(1.0f), angle, glm::vec3(1.0f, 0.0f, 0.0f))
            * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -dimensions.y * 0.5f, 0.0f))
            * glm::scale(glm::mat4(1.0f), dimensions);
        drawCube(model, color);
    };

    for (const auto& zombie : zombies_) {
        if (!zombie.spawned) continue;
        if (!zombie.alive && zombie.deathElapsed >= kDeathVisibleTime) continue;
        program.Set("uHitFlash", std::clamp(zombie.hitFlash / 0.18f, 0.0f, 1.0f));

        const float attackT = zombie.attackElapsed >= 0.0f
            ? std::clamp(zombie.attackElapsed / kAttackDuration, 0.0f, 1.0f) : 0.0f;
        const float raise = zombie.attackElapsed >= 0.0f
            ? Smooth01(attackT / 0.32f) * (1.0f - Smooth01((attackT - 0.70f) / 0.30f)) : 0.0f;
        const float lunge = zombie.attackElapsed >= 0.0f
            ? std::sin(attackT * std::numbers::pi_v<float>) : 0.0f;
        const float death = zombie.alive ? 0.0f : Smooth01(zombie.deathElapsed / 0.72f);
        const float idle = std::sin(time * 1.8f + zombie.phase);
        const float swing = std::sin(time * 6.4f + zombie.phase) * 0.62f * zombie.walkBlend;

        glm::mat4 root = glm::translate(glm::mat4(1.0f), zombie.position)
            * glm::rotate(glm::mat4(1.0f), zombie.yaw, glm::vec3(0.0f, 1.0f, 0.0f))
            * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -0.22f * lunge));
        if (!zombie.alive) {
            root = root * glm::rotate(glm::mat4(1.0f), -1.48f * death,
                                      glm::vec3(1.0f, 0.0f, 0.0f));
        } else {
            root = root * glm::translate(glm::mat4(1.0f),
                                         glm::vec3(0.0f, 0.012f * idle * (1.0f - zombie.walkBlend), 0.0f));
        }
        const glm::mat4 upper = root
            * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.72f, 0.0f))
            * glm::rotate(glm::mat4(1.0f), -0.30f * raise, glm::vec3(1.0f, 0.0f, 0.0f))
            * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.72f, 0.0f));

        const glm::vec3 skin(0.29f, 0.55f, 0.29f);
        const glm::vec3 shirt(0.10f, 0.34f, 0.39f);
        const glm::vec3 trousers(0.13f, 0.16f, 0.29f);
        drawCube(upper * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.08f, 0.0f))
                     * glm::scale(glm::mat4(1.0f), glm::vec3(0.56f, 0.72f, 0.30f)), shirt);

        const glm::mat4 head = upper
            * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.45f, 0.0f))
            * glm::rotate(glm::mat4(1.0f), 0.06f * idle * (1.0f - raise),
                          glm::vec3(0.0f, 1.0f, 0.0f));
        drawCube(head * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.25f, 0.0f))
                     * glm::scale(glm::mat4(1.0f), glm::vec3(0.50f)), skin);
        const glm::vec3 dark(0.025f, 0.035f, 0.025f);
        for (float x : {-0.11f, 0.11f}) {
            drawCube(head * glm::translate(glm::mat4(1.0f), glm::vec3(x, 0.31f, -0.253f))
                         * glm::scale(glm::mat4(1.0f), glm::vec3(0.085f, 0.070f, 0.018f)), dark);
        }
        drawCube(head * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.13f, -0.254f))
                     * glm::scale(glm::mat4(1.0f), glm::vec3(0.19f, 0.055f, 0.018f)), dark);

        const float leftWalk = -swing * 0.85f + idle * 0.025f;
        const float rightWalk = swing * 0.85f - idle * 0.025f;
        limb(upper, glm::vec3(-0.39f, 1.36f, 0.0f),
             leftWalk * (1.0f - raise) + 1.45f * raise,
             glm::vec3(0.20f, 0.68f, 0.24f), skin);
        limb(upper, glm::vec3(0.39f, 1.36f, 0.0f),
             rightWalk * (1.0f - raise) + 1.35f * raise,
             glm::vec3(0.20f, 0.68f, 0.24f), skin);
        limb(root, glm::vec3(-0.14f, 0.70f, 0.0f), swing,
             glm::vec3(0.25f, 0.70f, 0.27f), trousers);
        limb(root, glm::vec3(0.14f, 0.70f, 0.0f), -swing,
             glm::vec3(0.25f, 0.70f, 0.27f), trousers);
    }
    program.Set("uHitFlash", 0.0f);
}

void ZombieManager::DrawHealthBars(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("ZombieManager::DrawHealthBars");
    if (!frame.overlay.sprite || !frame.overlay.white || frame.fbWidth <= 0 || frame.fbHeight <= 0)
        return;
    auto& batch = *frame.overlay.sprite;
    const auto& white = *frame.overlay.white;
    batch.Begin(white, frame.fbWidth, frame.fbHeight);
    for (const auto& zombie : zombies_) {
        if (!zombie.alive || !zombie.spawned) continue;
        const glm::vec4 clip = frame.viewProj
            * glm::vec4(zombie.position + glm::vec3(0.0f, 2.14f, 0.0f), 1.0f);
        if (clip.w <= 0.01f) continue;
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (!std::isfinite(ndc.x) || !std::isfinite(ndc.y) || !std::isfinite(ndc.z)
            || ndc.z < -1.0f || ndc.z > 1.0f
            || ndc.x < -1.15f || ndc.x > 1.15f || ndc.y < -1.15f || ndc.y > 1.15f) continue;
        const float x = (ndc.x * 0.5f + 0.5f) * static_cast<float>(frame.fbWidth);
        const float y = (0.5f - ndc.y * 0.5f) * static_cast<float>(frame.fbHeight);
        const float distance = frame.camera ? glm::length(frame.camera->Position() - zombie.position) : clip.w;
        const float width = std::clamp(520.0f / std::max(distance, 1.0f), 30.0f, 58.0f);
        const float ratio = std::clamp(static_cast<float>(zombie.health)
                                       / static_cast<float>(kMaxHealth), 0.0f, 1.0f);
        const glm::vec4 fill = ratio > 0.50f ? glm::vec4(0.22f, 0.88f, 0.34f, 0.96f)
            : (ratio > 0.25f ? glm::vec4(0.95f, 0.68f, 0.15f, 0.96f)
                             : glm::vec4(0.94f, 0.18f, 0.12f, 0.96f));
        batch.Draw(white, x - width * 0.5f - 1.0f, y - 1.0f, width + 2.0f, 8.0f,
                   glm::vec4(0.015f, 0.02f, 0.025f, 0.85f));
        if (ratio > 0.0f)
            batch.Draw(white, x - width * 0.5f, y, width * ratio, 6.0f, fill);
    }
    batch.End();
}

} // namespace game
