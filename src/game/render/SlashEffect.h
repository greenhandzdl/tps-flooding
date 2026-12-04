#pragma once

namespace game {

class World;
class ZombieManager;

struct SlashHit {
    bool enemy = false;
    bool target = false;
};

// A ranged sword-wave projectile. Its collision position is updated at the
// same fixed 120 Hz as the rest of gameplay; rendering is only a visual trail.
class SlashEffect final : public gldx::RenderPass {
public:
    SlashEffect();
    [[nodiscard]] bool Init();
    void Trigger(const glm::vec3& origin, const glm::vec3& forward);
    SlashHit Update(float dt, ZombieManager& zombies, World& world);
    void Reset() noexcept { age_ = -1.0f; traveled_ = 0.0f; }
    void Execute(gldx::RenderFrame& frame) override;
    [[nodiscard]] bool active() const noexcept { return age_ >= 0.0f; }
    [[nodiscard]] const glm::vec3& position() const noexcept { return position_; }
    [[nodiscard]] float traveled() const noexcept { return traveled_; }

private:
    void Rebuild();

    gldx::ShaderProgram program_;
    gldx::Mesh mesh_;
    glm::vec3 position_{0.0f};
    glm::vec3 direction_{0.0f, 0.0f, -1.0f};
    float yaw_ = 0.0f;
    float age_ = -1.0f;
    float traveled_ = 0.0f;
};

} // namespace game
