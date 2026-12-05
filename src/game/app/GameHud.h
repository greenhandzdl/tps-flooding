#pragma once

#include <glm/glm.hpp>

#include "game/ui/LiquidGlass.h"

namespace game {

struct Telemetry {
    std::string action = "loading";
    std::string model = "loading";
    std::string shading = "PBR";
    std::string shadingObject = "Character";
    std::array<std::string, 3> shadingLines;
    glm::vec3 position{0.0f};
    float ground = 0.0f;
    float waterDepth = 0.0f;
    double time = 0.0;
    double fps = 0.0;
    std::string pipeline = "hybrid";
    int msaa = 1;
    bool ssao = true;
    bool fxaa = true;
    int collisions = 0;
    int hits = 0;
    int health = 100;
    int maxHealth = 100;
    int kills = 0;
    int experience = 0;
    int aliveEnemies = 0;
    int monsterCap = 0;
    float damageFlash = 0.0f;
    bool grounded = true;
    bool swimming = false;
    bool captured = false;
    bool showHud = true;
    bool showVitals = true;
    bool showDebug = false;
    std::size_t trees = 0;
    std::size_t rocks = 0;
};

class GameHudPass final : public gldx::HudPass {
public:
    explicit GameHudPass(Telemetry& telemetry) : HudPass("GameHud"), telemetry_(telemetry) {}
    void Build(gldx::RenderFrame& frame) override;
private:
    Telemetry& telemetry_;
};

class PlayerVitalsPass final : public gldx::RenderPass {
public:
    explicit PlayerVitalsPass(const Telemetry& telemetry)
        : RenderPass("PlayerVitals"), telemetry_(telemetry) {
        glassReady_ = glass_.Init();
    }
    void Execute(gldx::RenderFrame& frame) override;
private:
    const Telemetry& telemetry_;
    LiquidGlassRenderer glass_;
    bool glassReady_ = false;
};

} // namespace game
