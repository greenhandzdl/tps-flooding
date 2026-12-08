#pragma once

#include "game/render/Shading.h"

namespace game {

class World;
class Character;
class ZombieManager;

// Renders the six faces of the nearest lamp's depth cube.
//
// Two programs are needed, exactly like the cascade passes: plain meshes
// (terrain/targets/lamp posts/character and zombie proxies) use the model
// matrix path, while the instanced vegetation uses the instance-attribute
// path. Both write LINEAR distance/range into the depth cube, which is what
// the lit shaders compare against - a perspective depth buffer would make
// every lit fragment read as occluded.
class PointShadowPass final : public gldx::RenderPass {
public:
    PointShadowPass(gldx::PointLightShadow& shadow,
                    const gldx::ShaderProgram& meshDepth,
                    const gldx::ShaderProgram& instancedDepth,
                    World& world, Character& character, ZombieManager& zombies);
    void Execute(gldx::RenderFrame& frame) override;

private:
    gldx::PointLightShadow& shadow_;
    const gldx::ShaderProgram& meshDepth_;
    const gldx::ShaderProgram& instancedDepth_;
    World& world_;
    Character& character_;
    ZombieManager& zombies_;
    gldx::Mesh proxy_;
};

} // namespace game
