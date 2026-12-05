#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

import gldx;

#include "game/world/Terrain.h"
#include "game/world/Water.h"
#include "game/world/WaterShaders.h"

namespace game {

Water::Water(ShadingState& shading) : RenderPass("Water"), shading_(shading) {}

float Water::SurfaceHeight(float x, float z, double seconds) noexcept {
    const float t = static_cast<float>(seconds);
    const float wave = 0.045f * std::sin(x * 0.52f + z * 0.21f + t * 1.45f)
                     + 0.025f * std::sin(x * -0.27f + z * 0.73f + t * 1.05f)
                     + 0.012f * std::sin(x * 1.34f + z * -0.91f + t * 2.10f);
    return Terrain::kWaterLevel + wave;
}

bool Water::Init(const Terrain& terrain, const gldx::EnvironmentMap& environment) {
    environment_ = &environment;
    const std::string fragments[] = {shaders::kWaterFragment,
                               shaders::kWaterGoochFragment,
                               shaders::kWaterBlinnPhongFragment};
    const char* labels[] = {"PBR", "Gooch", "Blinn-Phong"};
    for (int i = 0; i < 3; ++i) {
        auto program = gldx::ShaderProgram::CreateFromSource(shaders::kWaterVertex, fragments[i]);
        if (!program) {
            std::fprintf(stderr, "[game] water %s shader: %s\n", labels[i], program.error().c_str());
            return false;
        }
        programs_[static_cast<std::size_t>(i)].emplace(std::move(*program));
    }

    focusChunk_ = glm::ivec2(0);
    focusCenter_ = glm::vec2(0.0f);
    Rebuild(terrain);

    for (auto& slot : programs_) {
        auto& program = *slot;
        program.Use();
        program.Set("uHeightMap", 0);
        program.Set("uEnvironment", static_cast<int>(gldx::texunit::skybox));
        program.Set("uHalfSize", 220.0f);
        program.Set("uCenter", focusCenter_);
        program.Set("uHeightBounds", glm::vec2(Terrain::kEncodeMin, Terrain::kEncodeMax));
        program.Set("uWaterLevel", Terrain::kWaterLevel);
    }
    return true;
}

void Water::Rebuild(const Terrain& terrain) {
    constexpr int cells = 128;
    constexpr int side = cells + 1;
    constexpr float halfSize = 220.0f;
    constexpr float cellSize = (2.0f * halfSize) / cells;
    gldx::MeshData data;
    data.vertices.resize(static_cast<std::size_t>(side * side));
    data.indices.reserve(static_cast<std::size_t>(cells * cells * 6));
    gldx::Texture2DDesc height;
    height.width = side;
    height.height = side;
    height.channels = 1;
    height.srgb = false;
    height.pixels.resize(static_cast<std::size_t>(side * side));
    for (int z = 0; z < side; ++z) {
        for (int x = 0; x < side; ++x) {
            const float wx = focusCenter_.x - halfSize + x * cellSize;
            const float wz = focusCenter_.y - halfSize + z * cellSize;
            auto& v = data.vertices[static_cast<std::size_t>(z * side + x)];
            v.position = glm::vec3(wx, Terrain::kWaterLevel, wz);
            v.normal = glm::vec3(0.0f, 1.0f, 0.0f);
            v.uv = glm::vec2(static_cast<float>(x) / cells, static_cast<float>(z) / cells);
            v.color = glm::vec4(1.0f);
            const float h = terrain.HeightAt(wx, wz);
            height.pixels[static_cast<std::size_t>(z * side + x)] =
                static_cast<std::uint8_t>(std::clamp((h - Terrain::kEncodeMin)
                    / (Terrain::kEncodeMax - Terrain::kEncodeMin), 0.0f, 1.0f) * 255.0f + 0.5f);
        }
    }
    for (int z = 0; z < cells; ++z) {
        for (int x = 0; x < cells; ++x) {
            const std::uint32_t i00 = static_cast<std::uint32_t>(z * side + x);
            const std::uint32_t i10 = i00 + 1;
            const std::uint32_t i01 = i00 + side;
            const std::uint32_t i11 = i01 + 1;
            data.indices.insert(data.indices.end(), {i00, i01, i10, i10, i01, i11});
        }
    }
    mesh_.Upload(std::move(data));
    heightMap_.Upload(height);
    for (auto& slot : programs_) {
        if (!slot) continue;
        slot->Use();
        slot->Set("uCenter", focusCenter_);
        slot->Set("uHalfSize", halfSize);
    }
}

void Water::SetFocus(const Terrain& terrain, glm::vec2 focus) {
    const glm::ivec2 chunk(static_cast<int>(std::floor(focus.x / 16.0f)),
                           static_cast<int>(std::floor(focus.y / 16.0f)));
    if (chunk == focusChunk_) return;
    focusChunk_ = chunk;
    focusCenter_ = glm::vec2(chunk) * 16.0f;
    Rebuild(terrain);
}

bool Water::ready() const noexcept {
    return programs_[0].has_value() && programs_[1].has_value() && programs_[2].has_value();
}

void Water::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("Water::Execute");
    if (!enabled_ || !ready() || !mesh_.valid() || !frame.camera || !environment_) return;
    auto& program = *programs_[ShadingIndex(ModeFor(shading_, ShadingObject::Water))];

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);

    program.Use();
    program.Set("uViewProj", frame.viewProj);
    program.Set("uCamPos", frame.camera->Position());
    program.Set("uSunDir", glm::normalize(frame.lightSetup.sun.direction));
    program.Set("uSunColor", frame.lightSetup.sun.color);
    program.Set("uSunIntensity", frame.lightSetup.sun.intensity);
    program.Set("uTime", static_cast<float>(time_));
    program.Set("uFogColor", frame.lightSetup.fogColor);
    program.Set("uFogStart", frame.lightSetup.fogStart);
    program.Set("uFogEnd", frame.lightSetup.fogEnd);
    heightMap_.Bind(0);
    environment_->sky().Bind(gldx::texunit::skybox);
    mesh_.Draw();

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
}

} // namespace game
