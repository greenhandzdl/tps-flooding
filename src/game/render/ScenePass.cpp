#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <cstdio>
#include <string>
#include <utility>

import gldx;

#include "game/render/ScenePass.h"

namespace game {

ScenePass::ScenePass() {
    auto compile = [this](int index, const std::string& fragment, const char* label) {
        auto program = gldx::ShaderProgram::CreateFromSource(gldx::shaders::kPbrVertex, fragment);
        if (!program) {
            std::fprintf(stderr, "[game] scene %s shader: %s\n", label, program.error().c_str());
            return;
        }
        program->Use();
        program->SetBlockBinding("LightingBlock", gldx::LightBuffer::kBinding);
        program->SetBlockBinding("ShadowBlock", gldx::CascadedShadowMap::kShadowBinding);
        styled_[static_cast<std::size_t>(index)].emplace(std::move(*program));
    };
    compile(0, gldx::shaders::kGoochFragment, "Gooch");
    compile(1, gldx::shaders::kBlinnPhongFragment, "Blinn-Phong");
}

bool ScenePass::ready() const noexcept {
    return styled_[0].has_value() && styled_[1].has_value();
}

void ScenePass::Execute(gldx::RenderFrame& frame) {
    if (ready()) {
        frame.gooch = &*styled_[0];
        frame.blinnPhong = &*styled_[1];
    }
    gldx::GeometryPass::Execute(frame);
}

} // namespace game
