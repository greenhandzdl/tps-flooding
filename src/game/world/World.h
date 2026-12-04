#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <glm/glm.hpp>

#include "game/render/Shading.h"
#include "game/world/Terrain.h"

namespace game {

enum class ObstacleKind { Solid, Rock };

struct Obstacle {
    glm::vec2 center{0.0f};
    float radius = 0.5f;       // Solid: fixed radius; Rock: widest side radius.
    ObstacleKind kind = ObstacleKind::Solid;
    float yaw = 0.0f;          // Rock only: instance rotation about world Y.
    float scale = 1.0f;        // Rock only: matches the rendered instance.
    float centerHeight = 0.0f; // Rock only: ellipsoid centre, not its top.
};

struct MoveResult {
    glm::vec2 position{0.0f};
    glm::vec2 normal{0.0f};
    bool collided = false;
};

enum class LampMode { Off, Dusk, Night };

class World {
public:
    bool Build(std::uint32_t seed, const gldx::Texture2D& placeholder);
    void Update(float dt, double time);
    void Reset();
    void BuildLamps();
    [[nodiscard]] std::vector<gldx::PointLight> UpdateLamps(LampMode mode);
    void DrawInstances(gldx::RenderFrame& frame) const;
    void DrawInstancesGBuffer(const gldx::ShaderProgram& program,
                              const gldx::RenderFrame& frame) const;
    void DrawInstancesDepth(const gldx::ShaderProgram& program) const;
    void SetShadingState(const ShadingState& shading) noexcept { shading_ = &shading; }
    void ApplyShading();

    [[nodiscard]] MoveResult ResolveMovement(glm::vec2 current, glm::vec2 delta,
                                             float radius, float feetY, bool grounded) const;
    [[nodiscard]] float GroundHeightAt(float x, float z, float feetY) const noexcept;
    [[nodiscard]] glm::vec3 FindSafeSpawn(glm::vec2 preferred, float radius) const;
    [[nodiscard]] bool Attack(const glm::vec3& origin, const glm::vec3& forward);
    [[nodiscard]] bool AttackProjectile(const glm::vec3& center, float radius);

    [[nodiscard]] Terrain& terrain() noexcept { return terrain_; }
    [[nodiscard]] const Terrain& terrain() const noexcept { return terrain_; }
    [[nodiscard]] gldx::Scene& scene() noexcept { return scene_; }
    [[nodiscard]] const gldx::Scene& scene() const noexcept { return scene_; }
    [[nodiscard]] int hitCount() const noexcept { return hitCount_; }
    [[nodiscard]] std::size_t treeCount() const noexcept { return treeCount_; }
    [[nodiscard]] std::size_t rockCount() const noexcept { return rockCount_; }

private:
    struct Target {
        glm::vec3 position{0.0f};
        std::unique_ptr<gldx::PbrMaterial> material;
        gldx::SceneNode* node = nullptr;
        float flash = 0.0f;
    };

    void BuildVegetation(std::uint32_t seed);
    void BuildTargets();

    Terrain terrain_;
    gldx::Scene scene_;
    gldx::Mesh terrainMesh_;
    gldx::Texture2D terrainAlbedo_;
    gldx::PbrMaterial terrainMaterial_;
    gldx::SceneNode* terrainNode_ = nullptr;

    std::array<std::optional<gldx::ShaderProgram>, 3> instancePrograms_;
    const ShadingState* shading_ = nullptr;
    gldx::InstancedMesh trees_;
    gldx::InstancedMesh rocks_;
    std::vector<Obstacle> obstacles_;
    std::size_t treeCount_ = 0;
    std::size_t rockCount_ = 0;

    struct Lamp {
        gldx::SceneNode* pole = nullptr;
        gldx::SceneNode* arm = nullptr;
        gldx::SceneNode* shade = nullptr;
        gldx::SceneNode* bulb = nullptr;
        glm::vec3 position{0.0f};
    };

    gldx::Mesh lampPoleMesh_;
    gldx::Mesh lampArmMesh_;
    gldx::Mesh lampShadeMesh_;
    gldx::Mesh lampBulbMesh_;
    gldx::PbrMaterial lampPoleMaterial_;
    gldx::PbrMaterial lampBulbMaterial_;
    std::vector<Lamp> lamps_;

    gldx::Mesh targetMesh_;
    std::vector<Target> targets_;
    int hitCount_ = 0;
};

class WorldPass final : public gldx::RenderPass {
public:
    explicit WorldPass(World& world) : RenderPass("Instances"), world_(world) {}
    void Execute(gldx::RenderFrame& frame) override { world_.DrawInstances(frame); }
private:
    World& world_;
};

} // namespace game
