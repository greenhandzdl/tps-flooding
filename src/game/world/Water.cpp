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

    gldx::MeshData data;
    constexpr int cells = Terrain::kCells;
    constexpr int side = cells + 1;
    data.vertices.resize(static_cast<std::size_t>(side * side));
    data.indices.reserve(static_cast<std::size_t>(cells * cells * 6));
    for (int z = 0; z < side; ++z) {
        for (int x = 0; x < side; ++x) {
            auto& v = data.vertices[static_cast<std::size_t>(z * side + x)];
            v.position = glm::vec3(-Terrain::kHalfSize + x * Terrain::kCellSize,
                                   Terrain::kWaterLevel,
                                   -Terrain::kHalfSize + z * Terrain::kCellSize);
            v.normal = glm::vec3(0.0f, 1.0f, 0.0f);
            v.uv = glm::vec2(static_cast<float>(x) / cells, static_cast<float>(z) / cells);
            v.color = glm::vec4(1.0f);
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
    heightMap_.Upload(terrain.MakeHeightDesc());

    for (auto& slot : programs_) {
        auto& program = *slot;
        program.Use();
        program.Set("uHeightMap", 0);
        program.Set("uEnvironment", static_cast<int>(gldx::texunit::skybox));
        program.Set("uHalfSize", Terrain::kHalfSize);
        program.Set("uHeightBounds", glm::vec2(Terrain::kEncodeMin, Terrain::kEncodeMax));
        program.Set("uWaterLevel", Terrain::kWaterLevel);
    }
    return true;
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
