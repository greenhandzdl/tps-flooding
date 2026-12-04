#pragma once

#include "game/ui/GameMenu.h"

namespace game {

// References application-owned state; neither reference may dangle.
class MenuPass final : public gldx::RenderPass {
public:
    MenuPass(GameMenu& menu, const MenuVisualState& state);
    void Execute(gldx::RenderFrame& frame) override;

private:
    GameMenu& menu_;
    const MenuVisualState& state_;
};

} // namespace game
