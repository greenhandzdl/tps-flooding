#pragma once

#include <glm/glm.hpp>

#include "game/render/Shading.h"

namespace game {

class Character;
class World;

struct ZombieDebugState {
    glm::vec3 position{0.0f};
    int health = 0;
    bool alive = false;
    bool attacking = false;
};

class ZombieManager {
public:
    static constexpr int kMaxHealth = 50;
    static constexpr std::size_t kZombieCount = 6;

    bool Init();
    void Reset(std::uint32_t seed);
    void StartWave(std::uint32_t seed); // legacy fixture only
    bool SpawnOne(World& world, const glm::vec3& playerPosition,
                  std::uint32_t spawnSeed, float spawnRadius = 18.0f);
    void DespawnFar(const glm::vec3& playerPosition, float maxDistance);
    void Update(World& world, const Character& player, float dt, double time);
    bool Attack(const glm::vec3& origin, const glm::vec3& forward, int damage);
    bool AttackProjectile(const glm::vec3& center, float radius, int damage);
    void Draw(gldx::RenderFrame& frame, ShadingMode mode);
    void DrawHealthBars(gldx::RenderFrame& frame);

    [[nodiscard]] int aliveCount() const noexcept { return aliveCount_; }
    [[nodiscard]] int totalCount() const noexcept { return static_cast<int>(zombies_.size()); }
    [[nodiscard]] int killCount() const noexcept { return killCount_; }
    [[nodiscard]] bool ready() const noexcept;

    // Test/settlement hooks. DebugKillAll counts every living enemy exactly once.
    void DebugKillAll() noexcept;
    [[nodiscard]] std::vector<ZombieDebugState> DebugStates() const;

    std::function<void(int)> onPlayerDamage;

private:
    struct Zombie {
        glm::vec3 position{0.0f};
        float yaw = 0.0f;
        float phase = 0.0f;
        float walkBlend = 0.0f;
        float speedScale = 1.0f;
        float preferredRange = 1.35f;
        float turnRate = 6.0f;
        float strafe = 0.0f;
        float attackElapsed = -1.0f;
        float attackCooldown = 0.0f;
        float hitFlash = 0.0f;
        float deathElapsed = 0.0f;
        int health = kMaxHealth;
        bool attackDamageSent = false;
        bool alive = true;
        bool spawned = false;
    };

    void SpawnAll(World& world, const glm::vec3& playerPosition);
    void Kill(Zombie& zombie) noexcept;

    std::vector<Zombie> zombies_;
    std::array<std::optional<gldx::ShaderProgram>, 3> programs_;
    gldx::Mesh cube_;
    std::uint32_t seed_ = 0;
    std::uint32_t spawnSerial_ = 0;
    double time_ = 0.0;
    int aliveCount_ = 0;
    int killCount_ = 0;
    bool initialized_ = false;
};

} // namespace game
