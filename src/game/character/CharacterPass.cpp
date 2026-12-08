#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <utility>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

import gldx;

#include "game/character/Character.h"
#include "game/character/CharacterPass.h"
#include "game/character/CharacterShaders.h"

namespace game {
namespace {

gldx::Texture2DDesc Solid(unsigned char r, unsigned char g, unsigned char b, bool srgb) {
    gldx::Texture2DDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.channels = 4;
    desc.srgb = srgb;
    desc.pixels = {r, g, b, 255};
    return desc;
}

} // namespace

CharacterPass::CharacterPass(Character& character, ShadingState& shading)
    : RenderPass("Character"), character_(character), shading_(shading) {
    const std::string fragments[] = {shaders::kCharacterFragment,
                               shaders::kCharacterGoochFragment,
                               shaders::kCharacterBlinnPhongFragment};
    const char* labels[] = {"PBR", "Gooch", "Blinn-Phong"};
    for (int i = 0; i < 3; ++i) {
        auto program = gldx::ShaderProgram::CreateFromSource(shaders::kCharacterVertex, fragments[i]);
        if (program) programs_[static_cast<std::size_t>(i)].emplace(std::move(*program));
        else std::fprintf(stderr, "[game] character %s shader: %s\n", labels[i], program.error().c_str());
    }
    fallbackMesh_.Upload(gldx::GeometryFactory::Sphere(0.5f, 16, 10));
    white_.Upload(Solid(255, 255, 255, true));
    flatNormal_.Upload(Solid(128, 128, 255, false));
    scalar_.Upload(Solid(255, 255, 255, false));
}

bool CharacterPass::ready() const noexcept {
    return programs_[0].has_value() && programs_[1].has_value() && programs_[2].has_value();
}

void CharacterPass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("CharacterPass::Execute");
    if (!ready() || !frame.camera) return;
    auto& program = *programs_[ShadingIndex(ModeFor(shading_, ShadingObject::Character))];

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(hybrid_ ? GL_LEQUAL : GL_LESS);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glDisable(GL_BLEND);

    program.Use();
    program.SetBlockBinding("LightingBlock", gldx::LightBuffer::kBinding);
    program.SetBlockBinding("PointShadowBlock", gldx::kPointShadowBinding);
    program.Set("uPointShadow", static_cast<int>(gldx::texunit::pointShadow));
    if (frame.lights) frame.lights->Bind();
    if (frame.shadow.point && frame.shadow.point->active()) {
        frame.shadow.point->BindUniform();
        frame.shadow.point->Bind(gldx::texunit::pointShadow);
    }
    program.Set("uViewProj", frame.viewProj);
    program.Set("uCamPos", frame.camera->Position());
    program.Set("uSunDir", glm::normalize(frame.lightSetup.sun.direction));
    program.Set("uSunColor", frame.lightSetup.sun.color);
    program.Set("uSunIntensity", frame.lightSetup.sun.intensity);
    program.Set("uSkyColor", glm::vec3(0.20f, 0.28f, 0.38f));
    program.Set("uBounceColor", glm::vec3(0.12f, 0.10f, 0.075f));
    program.Set("uFogColor", frame.lightSetup.fogColor);
    program.Set("uFogStart", frame.lightSetup.fogStart);
    program.Set("uFogEnd", frame.lightSetup.fogEnd);
    program.Set("uAlbedo", 0);
    program.Set("uNormal", 1);
    program.Set("uMetallic", 2);
    program.Set("uRoughness", 3);

    auto& model = character_.model();
    if (!character_.ready() || !model.ready() || model.palette().empty()) {
        const glm::mat4 world = character_.WorldMatrix()
            * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.75f, 0.0f))
            * glm::scale(glm::mat4(1.0f), glm::vec3(0.65f, 1.50f, 0.65f));
        program.Set("uModel", world);
        program.Set("uSkinned", 0);
        program.Set("uBaseColor", glm::vec4(0.25f, 0.62f, 0.86f, 1.0f));
        program.Set("uMetallicFactor", 0.05f);
        program.Set("uRoughnessFactor", 0.55f);
        program.Set("uHasAlbedo", 0);
        program.Set("uHasNormal", 0);
        program.Set("uHasMetallic", 0);
        program.Set("uHasRoughness", 0);
        program.Set("uBlended", 0);
        white_.Bind(0);
        flatNormal_.Bind(1);
        scalar_.Bind(2);
        scalar_.Bind(3);
        fallbackMesh_.Draw();
        return;
    }

    program.Set("uModel", character_.WorldMatrix());
    program.Set("uSkinned", 1);
    model.BindPalette(program);
    bool blending = false;
    bool cullingOff = false;
    for (std::size_t mi = 0; mi < model.meshes().size(); ++mi) {
        const int mat = (mi < model.meshMaterial().size()) ? model.meshMaterial()[mi] : -1;
        if (model.isHidden(mat)) continue;

        model.AlbedoOrFallback(mat).Bind(0);
        model.NormalOrFallback(mat).Bind(1);
        model.MetallicOrFallback(mat).Bind(2);
        model.RoughnessOrFallback(mat).Bind(3);
        program.Set("uHasAlbedo", model.hasAlbedo(mat) ? 1 : 0);
        program.Set("uHasNormal", model.hasNormal(mat) ? 1 : 0);
        program.Set("uHasMetallic", model.hasMetallic(mat) ? 1 : 0);
        program.Set("uHasRoughness", model.hasRoughness(mat) ? 1 : 0);
        if (const auto* material = model.MaterialFor(mi)) {
            program.Set("uBaseColor", material->baseColor);
            program.Set("uMetallicFactor", material->metallic);
            program.Set("uRoughnessFactor", material->roughness);
        } else {
            program.Set("uBaseColor", glm::vec4(1.0f));
            program.Set("uMetallicFactor", 0.0f);
            program.Set("uRoughnessFactor", 0.5f);
        }

        const bool blended = model.isBlended(mat);
        if (blended != blending) {
            blending = blended;
            if (blending) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glDepthMask(GL_FALSE);
            } else {
                glDisable(GL_BLEND);
                glDepthMask(GL_TRUE);
            }
        }
        program.Set("uBlended", blended ? 1 : 0);

        const bool twoSided = model.isTwoSided(mat);
        if (twoSided != cullingOff) {
            cullingOff = twoSided;
            if (twoSided) glDisable(GL_CULL_FACE);
            else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }
        }
        model.meshes()[mi].Draw();
    }
    if (blending) {
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }
    if (cullingOff) {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
    }
}

} // namespace game
