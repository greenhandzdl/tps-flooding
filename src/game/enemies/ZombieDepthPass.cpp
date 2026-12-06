#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

import gldx;

#include "game/enemies/ZombieDepthPass.h"
#include "game/enemies/ZombieManager.h"

namespace game {

ZombieDepthPass::ZombieDepthPass(const ZombieManager& zombies)
    : RenderPass("ZombieDepth"), zombies_(zombies) {
    auto depth = gldx::ShaderProgram::CreateFromSource(
        gldx::shaders::kDepthVertex, gldx::shaders::kDepthFragment);
    if (depth) depth_ = std::move(*depth);
    else std::fprintf(stderr, "[game] zombie depth shader: %s\n", depth.error().c_str());
    cube_.Upload(gldx::GeometryFactory::Sphere(0.5f, 12, 8));
}

void ZombieDepthPass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("ZombieDepthPass::Execute");
    if (!frame.shadow.enabled || !frame.shadow.map || !depth_.valid()) return;
    const auto states = zombies_.DebugStates();
    for (int cascade = 0; cascade < gldx::kCascadeCount; ++cascade) {
        frame.shadow.map->BeginCascade(cascade, false);
        depth_.Use();
        depth_.Set("uLightMat", frame.shadow.map->data().lightMat[cascade]);
        for (const auto& state : states) {
            if (!state.alive) continue;
            const glm::mat4 model = glm::translate(glm::mat4(1.0f),
                state.position + glm::vec3(0.0f, 0.85f, 0.0f))
                * glm::scale(glm::mat4(1.0f), glm::vec3(1.10f, 1.70f, 0.90f));
            depth_.Set("uModel", model);
            cube_.Draw();
        }
        frame.shadow.map->EndCascade();
    }
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    // Last depth pass of the frame: publish so a dump includes every caster.
    frame.shadow.map->Upload();
    glEnable(GL_CULL_FACE);
}

} // namespace game
