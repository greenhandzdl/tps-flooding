#pragma once

#include <array>
#include <optional>

namespace game {

// Owns the optional scene shader programs and injects them into the engine's
// regular GeometryPass. No duplicate scene traversal or GL target management.
class ScenePass final : public gldx::GeometryPass {
public:
    ScenePass();
    void Execute(gldx::RenderFrame& frame) override;
    [[nodiscard]] bool ready() const noexcept;

private:
    std::array<std::optional<gldx::ShaderProgram>, 2> styled_; // Gooch, Blinn-Phong
};

} // namespace game
