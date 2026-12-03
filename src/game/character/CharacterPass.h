#pragma once

#include <optional>

namespace game {

class Character;

class CharacterPass final : public gldx::RenderPass {
public:
    explicit CharacterPass(Character& character);
    void Execute(gldx::RenderFrame& frame) override;
    [[nodiscard]] bool ready() const noexcept { return program_.has_value(); }

private:
    Character& character_;
    std::optional<gldx::ShaderProgram> program_;
    gldx::Mesh fallbackMesh_;
    gldx::Texture2D white_;
    gldx::Texture2D flatNormal_;
    gldx::Texture2D scalar_;
};

} // namespace game
