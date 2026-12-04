#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <utility>

#include <glm/glm.hpp>

import gldx;

#include "game/weather/WeatherPass.h"

namespace game {
namespace {

constexpr std::size_t kRainCount = 384;
constexpr std::size_t kSnowCount = 256;
constexpr glm::vec3 kVolume{36.0f, 18.0f, 36.0f};
constexpr const char* kRainPath = "src/assets/fx/rain.png";
constexpr const char* kSnowPath = "src/assets/fx/snow.png";

constexpr const char* kVertexShader = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aVelocity;
layout(location=2) in vec2 aUv;
layout(location=3) in vec3 aParams;
layout(location=4) in vec4 aColor;

uniform mat4 uViewProj;
uniform vec3 uCameraPos;
uniform vec3 uCameraRight;
uniform vec3 uCameraUp;
uniform vec3 uVolume;
uniform float uTime;
uniform int uSnow;

out vec2 vUv;
out vec4 vColor;

vec3 WrapAroundCamera(vec3 p) {
    return mod(p + 0.5 * uVolume, uVolume) - 0.5 * uVolume;
}

void main() {
    vec3 p = aPos + aVelocity * uTime;
    vec2 corner = aUv - vec2(0.5);
    vec3 world;

    if (uSnow == 1) {
        float phase = aParams.z;
        p.x += sin(uTime * 0.55 + phase) * 0.85;
        p.z += cos(uTime * 0.43 + phase * 1.37) * 0.55;
        world = uCameraPos + vec3(0.0, 3.0, 0.0) + WrapAroundCamera(p);

        float angle = phase + uTime * (0.20 + 0.35 * fract(phase * 0.15915494));
        float c = cos(angle);
        float s = sin(angle);
        vec2 spun = vec2(c * corner.x - s * corner.y,
                         s * corner.x + c * corner.y);
        world += (uCameraRight * spun.x + uCameraUp * spun.y) * aParams.x;
    } else {
        world = uCameraPos + vec3(0.0, 3.0, 0.0) + WrapAroundCamera(p);
        vec3 along = normalize(aVelocity);
        vec3 across = cross(along, uCameraPos - world);
        if (dot(across, across) < 0.00001) across = uCameraRight;
        else across = normalize(across);
        // aParams.x is streak width, aParams.y is streak length.
        world += along * (corner.y * aParams.y)
               + across * (corner.x * aParams.x);
    }

    vUv = aUv;
    vColor = aColor;
    gl_Position = uViewProj * vec4(world, 1.0);
}
)GLSL";

constexpr const char* kFragmentShader = R"GLSL(#version 410 core
in vec2 vUv;
in vec4 vColor;
uniform sampler2D uTex;
out vec4 FragColor;

void main() {
    vec4 texel = texture(uTex, vUv);
    vec4 color = texel * vColor;
    if (color.a < 0.01) discard;
    FragColor = color;
}
)GLSL";

// xorshift32 plus an explicitly defined float conversion keeps seeded geometry
// identical across standard-library implementations. It is used only in Init.
class Rng {
public:
    explicit Rng(std::uint32_t seed) : state_(seed) {}

    std::uint32_t Next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }

    float Unit() { return static_cast<float>(Next() >> 8) * (1.0f / 16777216.0f); }
    float Range(float lo, float hi) { return lo + (hi - lo) * Unit(); }

private:
    std::uint32_t state_;
};

unsigned char Byte(float linear) {
    return static_cast<unsigned char>(std::clamp(linear, 0.0f, 1.0f) * 255.0f + 0.5f);
}

gldx::Texture2DDesc MakePlaceholder(bool snow) {
    constexpr int kSide = 64;
    gldx::Texture2DDesc desc;
    desc.width = kSide;
    desc.height = kSide;
    desc.channels = 4;
    desc.srgb = false;
    desc.pixels.resize(static_cast<std::size_t>(kSide * kSide * 4));

    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / kSide;
            const float v = (static_cast<float>(y) + 0.5f) / kSide;
            float alpha;
            if (snow) {
                const float px = (u - 0.5f) * 2.0f;
                const float py = (v - 0.5f) * 2.0f;
                const float radius = std::sqrt(px * px + py * py);
                const float angle = std::atan2(py, px);
                const float core = std::exp(-radius * radius * 20.0f);
                const float arms = std::pow(std::abs(std::cos(angle * 3.0f)), 22.0f)
                                 * std::clamp(1.0f - radius, 0.0f, 1.0f);
                const float halo = std::exp(-radius * radius * 7.0f) * 0.18f;
                alpha = std::clamp(std::max(core, arms) + halo, 0.0f, 1.0f);
            } else {
                const float dx = (u - 0.5f) / 0.12f;
                const float ends = std::clamp(v * 7.0f, 0.0f, 1.0f)
                                 * std::clamp((1.0f - v) * 7.0f, 0.0f, 1.0f);
                alpha = std::exp(-dx * dx * 2.5f) * ends * 0.85f;
            }
            const std::size_t i = static_cast<std::size_t>((y * kSide + x) * 4);
            desc.pixels[i] = snow ? Byte(0.96f) : Byte(0.80f);
            desc.pixels[i + 1] = snow ? Byte(0.98f) : Byte(0.89f);
            desc.pixels[i + 2] = 255;
            desc.pixels[i + 3] = Byte(alpha);
        }
    }
    return desc;
}

bool LoadTexture(const char* path, bool snow, gldx::Texture2D& texture) {
    auto loaded = gldx::LoadImageToDesc(path, 4);
    gldx::Texture2DDesc desc;
    if (loaded) {
        desc = std::move(*loaded);
        // Weather textures carry coverage, not albedo; keep their values linear.
        desc.srgb = false;
    } else {
        std::fprintf(stderr,
                     "[game] weather texture %s unavailable (%s); "
                     "using generated 64x64 RGBA placeholder\n",
                     path, loaded.error().c_str());
        desc = MakePlaceholder(snow);
    }
    texture.Upload(desc);
    if (!texture.valid()) {
        std::fprintf(stderr, "[game] weather texture upload failed: %s\n", path);
        return false;
    }
    return true;
}

gldx::MeshData MakeMesh(WeatherType type) {
    const bool snow = type == WeatherType::Snow;
    const std::size_t count = snow ? kSnowCount : kRainCount;
    Rng rng(snow ? 0x9e3779b9u : 0x6d2b79f5u);
    constexpr glm::vec2 corners[4] = {
        {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}
    };
    constexpr std::uint32_t offsets[6] = {0, 1, 2, 0, 2, 3};

    gldx::MeshData data;
    data.vertices.resize(count * 4);
    data.indices.resize(count * 6);
    for (std::size_t i = 0; i < count; ++i) {
        gldx::Vertex vertex;
        vertex.position = glm::vec3(
            rng.Range(-kVolume.x * 0.5f, kVolume.x * 0.5f),
            rng.Range(-kVolume.y * 0.5f, kVolume.y * 0.5f),
            rng.Range(-kVolume.z * 0.5f, kVolume.z * 0.5f));

        if (snow) {
            vertex.normal = glm::vec3(rng.Range(0.08f, 0.24f),
                                      -rng.Range(0.45f, 0.95f),
                                      rng.Range(-0.10f, 0.10f));
            const float size = rng.Range(0.12f, 0.24f);
            vertex.tangent = glm::vec3(size, size, rng.Range(0.0f, 6.2831855f));
            vertex.color = glm::vec4(0.90f, 0.95f, 1.0f, rng.Range(0.65f, 0.95f));
        } else {
            vertex.normal = glm::vec3(rng.Range(-2.8f, -2.1f),
                                      -rng.Range(13.0f, 18.0f),
                                      rng.Range(0.45f, 0.85f));
            vertex.tangent = glm::vec3(rng.Range(0.012f, 0.024f),
                                       rng.Range(0.48f, 0.92f), 0.0f);
            vertex.color = glm::vec4(0.55f, 0.72f, 0.95f, rng.Range(0.20f, 0.40f));
        }

        for (std::size_t corner = 0; corner < 4; ++corner) {
            vertex.uv = corners[corner];
            data.vertices[i * 4 + corner] = vertex;
        }
        const auto base = static_cast<std::uint32_t>(i * 4);
        for (std::size_t j = 0; j < 6; ++j)
            data.indices[i * 6 + j] = base + offsets[j];
    }
    return data;
}

} // namespace

WeatherPass::WeatherPass() : RenderPass("Weather") {}

bool WeatherPass::Init() {
    gldx::RenderContext::AssertRenderThread("WeatherPass::Init");
    ready_ = false;

    auto program = gldx::ShaderProgram::CreateFromSource(kVertexShader, kFragmentShader);
    if (!program) {
        std::fprintf(stderr, "[game] weather shader: %s\n", program.error().c_str());
        return false;
    }
    program_ = std::move(*program);
    program_.Use();
    program_.Set("uTex", 0);
    program_.Set("uVolume", kVolume);
    gldx::ShaderProgram::Unuse();

    if (!LoadTexture(kRainPath, false, rainTexture_)
        || !LoadTexture(kSnowPath, true, snowTexture_)) {
        return false;
    }

    // All particle storage is uploaded once. Update/Execute never resize a
    // container, consume RNG, or replace a vertex/index buffer.
    rainMesh_.Upload(MakeMesh(WeatherType::Rain));
    snowMesh_.Upload(MakeMesh(WeatherType::Snow));
    ready_ = program_.valid() && rainMesh_.valid() && snowMesh_.valid();
    return ready_;
}

void WeatherPass::SetWeather(WeatherType type) noexcept {
    if (weather_ == type) return;
    weather_ = type;
    time_ = 0.0;
}

void WeatherPass::Update(float dt, const glm::vec3& cameraPos) {
    cameraPos_ = cameraPos;
    if (weather_ == WeatherType::Clear || !(dt > 0.0f) || !std::isfinite(dt)) return;
    time_ += static_cast<double>(dt);
}

void WeatherPass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("WeatherPass::Execute");
    if (!ready_ || weather_ == WeatherType::Clear || !frame.camera) return;

    const gldx::Mesh* mesh = nullptr;
    const gldx::Texture2D* texture = nullptr;
    bool snow = false;
    switch (weather_) {
    case WeatherType::Rain:
        mesh = &rainMesh_;
        texture = &rainTexture_;
        break;
    case WeatherType::Snow:
        mesh = &snowMesh_;
        texture = &snowTexture_;
        snow = true;
        break;
    case WeatherType::Clear:
        return;
    }
    if (!mesh || !texture || !texture->valid()) return;

    GLboolean depthTest = GL_FALSE;
    GLboolean depthMask = GL_TRUE;
    GLboolean blend = GL_FALSE;
    GLboolean cull = GL_FALSE;
    GLint depthFunc = GL_LESS;
    GLint blendSrcRgb = GL_ONE;
    GLint blendDstRgb = GL_ZERO;
    GLint blendSrcAlpha = GL_ONE;
    GLint blendDstAlpha = GL_ZERO;
    GLint cullMode = GL_BACK;
    glGetBooleanv(GL_DEPTH_TEST, &depthTest);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    glGetBooleanv(GL_BLEND, &blend);
    glGetBooleanv(GL_CULL_FACE, &cull);
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcAlpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstAlpha);
    glGetIntegerv(GL_CULL_FACE_MODE, &cullMode);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);

    program_.Use();
    program_.Set("uViewProj", frame.viewProj);
    program_.Set("uCameraPos", cameraPos_);
    program_.Set("uCameraRight", frame.camera->Right());
    program_.Set("uCameraUp", frame.camera->Up());
    program_.Set("uTime", static_cast<float>(time_));
    program_.Set("uSnow", snow ? 1 : 0);
    texture->Bind(0);
    mesh->Draw();

    // Deliberately no viewport/framebuffer changes: the currently bound scaled
    // scene target controls raster size, and later post/HUD passes own present.
    gldx::Texture2D::Unbind(0);
    gldx::ShaderProgram::Unuse();
    glDepthMask(depthMask);
    glDepthFunc(static_cast<GLenum>(depthFunc));
    glBlendFuncSeparate(static_cast<GLenum>(blendSrcRgb),
                        static_cast<GLenum>(blendDstRgb),
                        static_cast<GLenum>(blendSrcAlpha),
                        static_cast<GLenum>(blendDstAlpha));
    glCullFace(static_cast<GLenum>(cullMode));
    if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
}

} // namespace game
