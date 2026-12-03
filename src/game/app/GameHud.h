#pragma once

#include <array>
#include <string>

#include <glm/glm.hpp>

namespace game {

struct Telemetry {
    std::string action = "loading";
    std::string model = "loading";
    std::string shading = "PBR";
    std::string shadingObject = "Character";
    std::array<std::string, 2> shadingLines;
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
    bool grounded = true;
    bool swimming = false;
    bool captured = false;
    bool showHud = true;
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

} // namespace game
