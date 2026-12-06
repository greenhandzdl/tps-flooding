#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>

import gldx;

#include "game/character/Character.h"
#include "game/enemies/ZombieManager.h"
#include "game/render/ContactShadowPass.h"

namespace game {
namespace {

constexpr const char* kVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aUV;
uniform mat4 uViewProj;
uniform vec3 uCenter;
uniform float uRadius;
out vec2 vUV;
void main() {
    vUV = aUV;
    vec3 world = uCenter + vec3(aPos.x * uRadius, 0.0, aPos.z * uRadius);
    gl_Position = uViewProj * vec4(world, 1.0);
}
)GLSL";

constexpr const char* kFragment = R"GLSL(#version 410 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uBlob;
uniform float uAlpha;
void main() {
    float a = texture(uBlob, vUV).a * uAlpha;
    if (a < 0.004) discard;
    FragColor = vec4(0.015, 0.022, 0.055, a);
}
)GLSL";

gldx::Texture2DDesc MakeBlobTexture() {
    constexpr int size = 64;
    gldx::Texture2DDesc desc;
    desc.width = size;
    desc.height = size;
    desc.channels = 4;
    desc.srgb = false;
    desc.pixels.resize(static_cast<std::size_t>(size * size * 4));
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = (x + 0.5f) / size * 2.0f - 1.0f;
            const float v = (y + 0.5f) / size * 2.0f - 1.0f;
            const float r = std::sqrt(u * u + v * v);
            const float alpha = std::clamp(1.0f - r, 0.0f, 1.0f);
            const float shaped = alpha * alpha * (3.0f - 2.0f * alpha);
            const std::size_t index = static_cast<std::size_t>((y * size + x) * 4);
            desc.pixels[index + 0] = 255;
            desc.pixels[index + 1] = 255;
            desc.pixels[index + 2] = 255;
            desc.pixels[index + 3] = static_cast<unsigned char>(shaped * 255.0f);
        }
    }
    return desc;
}

} // namespace

ContactShadowPass::ContactShadowPass(const Character& character,
                                     const ZombieManager& zombies)
    : RenderPass("ContactShadow"), character_(character), zombies_(zombies) {
    auto program = gldx::ShaderProgram::CreateFromSource(kVertex, kFragment);
    if (program) {
        program_ = std::move(*program);
        program_.Use();
        program_.Set("uBlob", 0);
        gldx::ShaderProgram::Unuse();
    } else {
        std::fprintf(stderr, "[game] contact shadow shader: %s\n", program.error().c_str());
    }
    blob_.Upload(MakeBlobTexture());
    gldx::MeshData quad;
    gldx::Vertex v0; v0.position = {-0.5f, 0.0f, -0.5f}; v0.uv = {0.0f, 0.0f};
    gldx::Vertex v1; v1.position = { 0.5f, 0.0f, -0.5f}; v1.uv = {1.0f, 0.0f};
    gldx::Vertex v2; v2.position = { 0.5f, 0.0f,  0.5f}; v2.uv = {1.0f, 1.0f};
    gldx::Vertex v3; v3.position = {-0.5f, 0.0f,  0.5f}; v3.uv = {0.0f, 1.0f};
    quad.vertices = {v0, v1, v2, v3};
    quad.indices = {0, 2, 1, 0, 3, 2};
    quad_.Upload(std::move(quad));
    ready_ = program_.valid() && blob_.valid() && quad_.valid();
}

void ContactShadowPass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("ContactShadowPass::Execute");
    if (!ready_ || !frame.camera) return;

    // Strongest when the scene is dark; nearly invisible in daylight.
    const float darkness = std::clamp(1.0f - frame.lightSetup.sun.intensity / 3.0f,
                                      0.15f, 1.0f);
    const float alpha = 0.55f * darkness;
    if (alpha <= 0.01f) return;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    program_.Use();
    program_.Set("uViewProj", frame.viewProj);
    program_.Set("uAlpha", alpha);
    blob_.Bind(0);

    auto drawBlob = [&](const glm::vec3& position, float radius) {
        program_.Set("uCenter", position + glm::vec3(0.0f, 0.04f, 0.0f));
        program_.Set("uRadius", radius);
        quad_.Draw();
    };

    drawBlob(character_.position(), 0.60f);
    for (const auto& zombie : zombies_.DebugStates()) {
        if (!zombie.alive) continue;
        drawBlob(zombie.position, 0.70f);
    }

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    gldx::ShaderProgram::Unuse();
}

} // namespace game
