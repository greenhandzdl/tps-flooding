#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

import gldx;

#include "game/enemies/ZombieManager.h"
#include "game/enemies/ZombiePass.h"

namespace game {

ZombiePass::ZombiePass(ZombieManager& zombies, ShadingState& shading)
    : RenderPass("Zombies"), zombies_(zombies), shading_(shading) {}

bool ZombiePass::ready() const noexcept {
    return zombies_.ready();
}

void ZombiePass::Execute(gldx::RenderFrame& frame) {
    zombies_.Draw(frame, ModeFor(shading_, ShadingObject::Enemies));
}

ZombieOverlayPass::ZombieOverlayPass(ZombieManager& zombies)
    : RenderPass("Zombie health bars"), zombies_(zombies) {}

void ZombieOverlayPass::Execute(gldx::RenderFrame& frame) {
    zombies_.DrawHealthBars(frame);
}

} // namespace game
