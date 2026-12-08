#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <cstdio>

import gldx;

#include "game/character/Character.h"
#include "game/enemies/ZombieManager.h"
#include "game/render/PointShadowPass.h"
#include "game/world/World.h"

namespace game {

PointShadowPass::PointShadowPass(gldx::PointLightShadow& shadow,
                                 const gldx::ShaderProgram& depth,
                                 World& world, Character& character,
                                 ZombieManager& zombies)
    : RenderPass("PointShadow"), shadow_(shadow), depth_(depth), world_(world),
      character_(character), zombies_(zombies) {
    proxy_.Upload(gldx::GeometryFactory::Sphere(0.5f, 12, 8));
}

void PointShadowPass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("PointShadowPass::Execute");
    if (!frame.shadow.point || !frame.shadow.point->active() || !frame.shadow.point->valid())
        return;
    auto* point = frame.shadow.point;

    for (int face = 0; face < 6; ++face) {
        point->BeginFace(face);
        depth_.Use();
        depth_.Set("uLightMat", point->faceMatrix(face));

        // Static scene casters (terrain, targets, lamp posts) exactly as the
        // cascade pass draws them.
        if (frame.scene) {
            for (gldx::SceneNode* node : frame.scene->ShadowCasters()) {
                if (!node->hasRenderable()) continue;
                depth_.Set("uModel", node->world());
                node->mesh()->Draw();
            }
        }
        world_.DrawInstancesDepth(depth_);

        // Character: the same cheap body proxy the cascade pass uses.
        const auto& model = character_.model();
        if (!character_.ready() || !model.ready() || model.palette().empty()) {
            depth_.Set("uSkinned", 0);
            depth_.Set("uModel",
                glm::translate(glm::mat4(1.0f),
                               character_.position() + glm::vec3(0.0f, 0.75f, 0.0f))
                * glm::scale(glm::mat4(1.0f), glm::vec3(0.65f, 1.50f, 0.65f)));
            proxy_.Draw();
        } else {
            depth_.Set("uSkinned", 1);
            depth_.Set("uModel", character_.WorldMatrix());
            model.BindPalette(depth_);
            for (std::size_t i = 0; i < model.meshes().size(); ++i) {
                const int material = i < model.meshMaterial().size() ? model.meshMaterial()[i] : -1;
                if (model.isHidden(material)) continue;
                model.meshes()[i].Draw();
            }
        }

        // Zombies: body ellipsoid proxy.
        depth_.Set("uSkinned", 0);
        for (const auto& state : zombies_.DebugStates()) {
            if (!state.alive) continue;
            depth_.Set("uModel",
                glm::translate(glm::mat4(1.0f), state.position + glm::vec3(0.0f, 0.85f, 0.0f))
                * glm::scale(glm::mat4(1.0f), glm::vec3(1.10f, 1.70f, 0.90f)));
            proxy_.Draw();
        }

        point->EndFace();
    }
    point->Upload();

    // The six face renders set glDrawBuffer(GL_NONE) for the depth-only FBO.
    // Some drivers (macOS GL in particular) keep the draw/read buffer as
    // context state rather than per-FBO, so leaving GL_NONE in place would make
    // every later pass -- including the final present -- write nowhere and the
    // whole frame come out black. Restore the default back buffer explicitly.
    glDrawBuffer(GL_BACK);
    glReadBuffer(GL_BACK);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

} // namespace game
