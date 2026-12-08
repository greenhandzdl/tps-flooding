#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

import gldx;

#include "game/character/Character.h"
#include "game/enemies/ZombieManager.h"
#include "game/render/PointShadowPass.h"
#include "game/world/World.h"

namespace game {

PointShadowPass::PointShadowPass(gldx::PointLightShadow& shadow,
                                 const gldx::ShaderProgram& meshDepth,
                                 const gldx::ShaderProgram& instancedDepth,
                                 World& world, Character& character,
                                 ZombieManager& zombies)
    : RenderPass("PointShadow"), shadow_(shadow), meshDepth_(meshDepth),
      instancedDepth_(instancedDepth), world_(world), character_(character),
      zombies_(zombies) {
    proxy_.Upload(gldx::GeometryFactory::Sphere(0.5f, 12, 8));
}

void PointShadowPass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("PointShadowPass::Execute");
    // Deliberately independent of frame.shadow.enabled: that flag gates the CSM
    // cascades, while ambient point-shadow has its own switch. Keeping them
    // separate is what lets a lamp shadow be observed on its own.
    if (!frame.shadow.point || !frame.shadow.point->valid()) return;
    auto* point = frame.shadow.point;

    // The UBO and the depth cube are bound even when the shadow is inactive:
    // the shader only takes the shadow path when pointShadowInfo.x is 1, so the
    // bound cube is never sampled, and an unbound sampler would otherwise kill
    // the point lights on a --off pointshadow run.
    if (point->active()) {
        const glm::vec3 lightPos = point->position();
        const float lightRange = point->range();
        for (int face = 0; face < 6; ++face) {
            point->BeginFace(face);

            const glm::mat4& faceMatrix = point->faceMatrix(face);

            // Plain meshes: terrain, targets, lamp posts, character/zombie proxies.
            meshDepth_.Use();
            meshDepth_.Set("uViewProj", faceMatrix);
            meshDepth_.Set("uLightPos", lightPos);
            meshDepth_.Set("uRange", lightRange);
            if (frame.scene) {
                for (gldx::SceneNode* node : frame.scene->ShadowCasters()) {
                    if (!node->hasRenderable()) continue;
                    meshDepth_.Set("uModel", node->world());
                    node->mesh()->Draw();
                }
            }
            // Character: the same cheap body proxy the cascade pass uses.
            meshDepth_.Set("uModel",
                glm::translate(glm::mat4(1.0f),
                               character_.position() + glm::vec3(0.0f, 0.75f, 0.0f))
                * glm::scale(glm::mat4(1.0f), glm::vec3(0.65f, 1.50f, 0.65f)));
            proxy_.Draw();
            for (const auto& state : zombies_.DebugStates()) {
                if (!state.alive) continue;
                meshDepth_.Set("uModel",
                    glm::translate(glm::mat4(1.0f),
                                   state.position + glm::vec3(0.0f, 0.85f, 0.0f))
                    * glm::scale(glm::mat4(1.0f), glm::vec3(1.10f, 1.70f, 0.90f)));
                proxy_.Draw();
            }

            // Instanced vegetation: needs the instance-attribute vertex shader.
            instancedDepth_.Use();
            instancedDepth_.Set("uViewProj", faceMatrix);
            instancedDepth_.Set("uLightPos", lightPos);
            instancedDepth_.Set("uRange", lightRange);
            world_.DrawInstancesPointDepth(instancedDepth_);

            point->EndFace();
        }
    }
    point->Upload();
    point->BindUniform();
    point->Bind(gldx::texunit::pointShadow);

    // The six face renders set glDrawBuffer(GL_NONE) for the depth-only FBO.
    // Some drivers keep the draw/read buffer as context state rather than
    // per-FBO, so leaving GL_NONE in place would make every later pass -
    // including the present - write nowhere (fully black frame).
    glDrawBuffer(GL_BACK);
    glReadBuffer(GL_BACK);

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

} // namespace game
