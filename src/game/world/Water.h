#pragma once

#include "game/render/Shading.h"

#include <glm/glm.hpp>

namespace game {

class Terrain;

class Water final : public gldx::RenderPass {
public:
    explicit Water(ShadingState& shading);
    bool Init(const Terrain& terrain, const gldx::EnvironmentMap& environment);

    void Execute(gldx::RenderFrame& frame) override;

    void SetTime(double seconds) noexcept { time_ = seconds; }
    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }
    void SetFocus(const Terrain& terrain, glm::vec2 focus);
    [[nodiscard]] bool enabled() const noexcept { return enabled_; }
    [[nodiscard]] bool ready() const noexcept;

    // CPU counterpart of the vertex-stage wave, used for swim placement.
    [[nodiscard]] static float SurfaceHeight(float x, float z, double seconds) noexcept;

private:
    void Rebuild(const Terrain& terrain);

    ShadingState& shading_;
    std::array<std::optional<gldx::ShaderProgram>, 3> programs_;
    gldx::Mesh mesh_;
    gldx::Texture2D heightMap_;
    const gldx::EnvironmentMap* environment_ = nullptr;
    double time_ = 0.0;
    glm::ivec2 focusChunk_{0};
    glm::vec2 focusCenter_{0.0f};
    bool enabled_ = true;
};

} // namespace game
