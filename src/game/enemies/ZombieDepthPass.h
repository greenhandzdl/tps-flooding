#pragma once

namespace game {

class ZombieManager;

class ZombieDepthPass final : public gldx::RenderPass {
public:
    explicit ZombieDepthPass(const ZombieManager& zombies);
    void Execute(gldx::RenderFrame& frame) override;

private:
    const ZombieManager& zombies_;
    gldx::ShaderProgram depth_;
    gldx::Mesh cube_;
};

} // namespace game
