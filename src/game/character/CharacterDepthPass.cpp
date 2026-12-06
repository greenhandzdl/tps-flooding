#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

import gldx;

#include "game/character/Character.h"
#include "game/character/CharacterDepthPass.h"
#include "game/character/CharacterShaders.h"

namespace game {

CharacterDepthPass::CharacterDepthPass(Character& character)
    : RenderPass("CharacterDepth"), character_(character) {
    auto depth = gldx::ShaderProgram::CreateFromSource(
        shaders::kCharacterVertex, gldx::shaders::kDepthFragment);
    if (depth) depth_ = std::move(*depth);
    else std::fprintf(stderr, "[game] character depth shader: %s\n", depth.error().c_str());
    fallbackMesh_.Upload(gldx::GeometryFactory::Sphere(0.5f, 12, 8));
}

void CharacterDepthPass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("CharacterDepthPass::Execute");
    if (!frame.shadow.enabled || !frame.shadow.map || !depth_.valid()) return;
    auto& model = character_.model();
    for (int cascade = 0; cascade < gldx::kCascadeCount; ++cascade) {
        frame.shadow.map->BeginCascade(cascade, false);
        depth_.Use();
        depth_.Set("uViewProj", frame.shadow.map->data().lightMat[cascade]);
        // A body proxy keeps shadows cheap even for the 800k-vertex model.
        // The full skinned mesh is unnecessary for readable gameplay shadows.
        if (cascade >= 0 || !character_.ready() || !model.ready() || model.palette().empty()) {
            depth_.Set("uSkinned", 0);
            // Build the proxy directly in world units. WorldMatrix() already
            // carries the model normalisation scale, so multiplying by it
            // would shrink the proxy a second time and erase the shadow.
            depth_.Set("uModel",
                glm::translate(glm::mat4(1.0f), character_.position() + glm::vec3(0.0f, 0.75f, 0.0f))
                * glm::scale(glm::mat4(1.0f), glm::vec3(0.65f, 1.50f, 0.65f)));
            fallbackMesh_.Draw();
            frame.shadow.map->EndCascade();
            continue;
        }
        depth_.Set("uSkinned", 1);
        depth_.Set("uModel", character_.WorldMatrix());
        model.BindPalette(depth_);
        for (std::size_t i = 0; i < model.meshes().size(); ++i) {
            const int material = i < model.meshMaterial().size() ? model.meshMaterial()[i] : -1;
            if (model.isHidden(material)) continue;
            model.meshes()[i].Draw();
        }
        frame.shadow.map->EndCascade();
    }
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

}
 // namespace game
