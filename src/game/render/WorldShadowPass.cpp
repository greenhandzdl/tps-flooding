#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

import gldx;

#include "game/render/WorldShadowPass.h"
#include "game/world/World.h"

namespace game {

void WorldShadowPass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("WorldShadowPass::Execute");
    if (!frame.shadow.enabled || !frame.shadow.map) return;
    auto& map = *frame.shadow.map;
    for (int cascade = 0; cascade < gldx::kCascadeCount; ++cascade) {
        map.BeginCascade(cascade, false);
        depth_.Use();
        depth_.Set("uViewProj", map.data().lightMat[cascade]);
        world_.DrawInstancesDepth(depth_);
        map.EndCascade();
    }
    map.Upload();
}

} // namespace game
