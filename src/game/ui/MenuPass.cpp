#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

import gldx;
import gldxwin;

#include "game/ui/MenuPass.h"

namespace game {

MenuPass::MenuPass(GameMenu& menu, const MenuVisualState& state)
    : RenderPass("GameMenu"), menu_(menu), state_(state) {}

void MenuPass::Execute(gldx::RenderFrame& frame) {
    if (menu_.screen() == Screen::Playing) return;
    menu_.Draw(frame, state_);
}

} // namespace game
