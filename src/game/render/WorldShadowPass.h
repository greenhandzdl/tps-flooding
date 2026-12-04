#pragma once

namespace game {

class World;

// Adds instanced vegetation to the engine's regular scene ShadowPass output.
class WorldShadowPass final : public gldx::RenderPass {
public:
    WorldShadowPass(World& world, const gldx::ShaderProgram& depth)
        : RenderPass("WorldShadow"), world_(world), depth_(depth) {}
    void Execute(gldx::RenderFrame& frame) override;

private:
    World& world_;
    const gldx::ShaderProgram& depth_;
};

} // namespace game
