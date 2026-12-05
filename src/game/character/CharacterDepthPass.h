#pragma once

namespace game {

class Character;

class CharacterDepthPass final : public gldx::RenderPass {
public:
    explicit CharacterDepthPass(Character& character);
    void Execute(gldx::RenderFrame& frame) override;

private:
    Character& character_;
    gldx::ShaderProgram depth_;
    gldx::Mesh fallbackMesh_;
};

} // namespace game
