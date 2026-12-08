#pragma once

#include "game/render/Shading.h"

namespace game {

class World;
class Character;
class ZombieManager;

// Renders the six faces of the nearest lamp's depth cube. Runs after the CSM
// depth passes so the world/character/zombie casters are already in a known
// state; it re-uses the same depth program and proxy geometry as the cascade
// path, just from the lamp's point of view.
class PointShadowPass final : public gldx::RenderPass {
public:
    PointShadowPass(gldx::PointLightShadow& shadow, const gldx::ShaderProgram& depth,
                    World& world, Character& character, ZombieManager& zombies);
    void Execute(gldx::RenderFrame& frame) override;

private:
    gldx::PointLightShadow& shadow_;
    const gldx::ShaderProgram& depth_;
    World& world_;
    Character& character_;
    ZombieManager& zombies_;
    gldx::Mesh proxy_;
};

} // namespace game
