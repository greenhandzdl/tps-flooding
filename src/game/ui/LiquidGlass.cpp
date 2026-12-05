#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

import gldx;

#include "game/ui/LiquidGlass.h"

namespace {
constexpr const char* kVertex = R"GLSL(#version 410 core
void main() {
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                  (gl_VertexID == 2) ? 3.0 : -1.0);
    gl_Position = vec4(p, 0.0, 1.0);
}
)GLSL";

constexpr const char* kFragment = R"GLSL(#version 410 core
uniform sampler2D uScene;
uniform vec2 uResolution;
uniform vec4 uRect;
uniform float uRadius;
uniform vec4 uTint;
uniform float uTime;
out vec4 FragColor;

float RoundedDistance(vec2 p, vec2 size, float radius) {
    vec2 q = abs(p - size * 0.5) - (size * 0.5 - vec2(radius));
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

void main() {
    vec2 frag = vec2(gl_FragCoord.x, uResolution.y - gl_FragCoord.y);
    vec2 local = (frag - uRect.xy) / uRect.zw;
    vec2 size = uRect.zw;
    float radius = min(uRadius, min(size.x, size.y) * 0.5);
    float d = RoundedDistance(local * size, size, radius);
    float mask = 1.0 - smoothstep(-1.5, 1.0, d);
    if (mask < 0.001) discard;

    vec2 uv = gl_FragCoord.xy / uResolution;
    vec2 refraction = vec2(sin(local.y * 12.0 + uTime * 0.4),
                           cos(local.x * 10.0 - uTime * 0.35)) * 0.0015;
    vec2 texel = 1.0 / uResolution;
    vec2 sampleUv = uv + refraction;
    vec3 center = texture(uScene, sampleUv).rgb;
    vec3 blur = center * 0.40;
    blur += texture(uScene, sampleUv + vec2(texel.x * 3.0, 0.0)).rgb * 0.15;
    blur += texture(uScene, sampleUv - vec2(texel.x * 3.0, 0.0)).rgb * 0.15;
    blur += texture(uScene, sampleUv + vec2(0.0, texel.y * 3.0)).rgb * 0.15;
    blur += texture(uScene, sampleUv - vec2(0.0, texel.y * 3.0)).rgb * 0.15;

    float fresnel = pow(clamp(1.0 - abs(d) / max(radius, 1.0), 0.0, 1.0), 2.0);
    float edge = smoothstep(-3.0, 0.5, d) * fresnel;
    float band = pow(max(0.0, 1.0 - abs(local.x + local.y * 0.65
                    - 0.20 - 0.15 * sin(uTime * 0.30))), 16.0);
    vec3 color = mix(blur, uTint.rgb, 0.30);
    color += vec3(0.55, 0.82, 1.0) * edge * 0.24;
    color += vec3(1.0, 0.82, 0.95) * band * 0.14;
    float alpha = uTint.a * mask * (0.72 + 0.28 * edge);
    FragColor = vec4(color, alpha);
}
)GLSL";
}

bool LiquidGlassRenderer::Init() {
    auto program = gldx::ShaderProgram::CreateFromSource(kVertex, kFragment);
    if (!program) {
        std::fprintf(stderr, "[ui] liquid glass shader: %s\n", program.error().c_str());
        return false;
    }
    program_ = std::move(*program);
    program_.Use();
    program_.Set("uScene", 0);
    emptyVao_.Create();
    ready_ = program_.valid();
    return ready_;
}

void LiquidGlassRenderer::Draw(GLuint sceneTexture, float x, float y, float width,
                               float height, float corner, const glm::vec4& tint,
                               int framebufferWidth, int framebufferHeight, double time) const {
    if (!ready_ || sceneTexture == 0 || framebufferWidth <= 0 || framebufferHeight <= 0) return;
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
    glViewport(0, 0, framebufferWidth, framebufferHeight);
    program_.Use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTexture);
    program_.Set("uResolution", glm::vec2(framebufferWidth, framebufferHeight));
    program_.Set("uRect", glm::vec4(x, y, width, height));
    program_.Set("uRadius", corner);
    program_.Set("uTint", tint);
    program_.Set("uTime", static_cast<float>(time));
    emptyVao_.Bind();
    emptyVao_.DrawArrays(GL_TRIANGLES, 0, 3);
    emptyVao_.Unbind();
}
