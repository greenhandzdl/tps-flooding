#pragma once

#include <optional>

#include <glm/glm.hpp>

namespace game {

class Terrain;

class Water final : public gldx::RenderPass {
public:
    Water();
    bool Init(const Terrain& terrain, const gldx::EnvironmentMap& environment);

    void Execute(gldx::RenderFrame& frame) override;

    void SetTime(double seconds) noexcept { time_ = seconds; }
    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }
    [[nodiscard]] bool enabled() const noexcept { return enabled_; }
    [[nodiscard]] bool ready() const noexcept { return program_.has_value(); }

    // CPU counterpart of the vertex-stage wave, used for swim placement.
    [[nodiscard]] static float SurfaceHeight(float x, float z, double seconds) noexcept;

private:
    std::optional<gldx::ShaderProgram> program_;
    gldx::Mesh mesh_;
    gldx::Texture2D heightMap_;
    const gldx::EnvironmentMap* environment_ = nullptr;
    double time_ = 0.0;
    bool enabled_ = true;
};

} // namespace game
