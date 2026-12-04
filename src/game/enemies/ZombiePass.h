#pragma once

#include "game/render/Shading.h"

namespace game {

class ZombieManager;

class ZombiePass final : public gldx::RenderPass {
public:
    ZombiePass(ZombieManager& zombies, ShadingState& shading);
    void Execute(gldx::RenderFrame& frame) override;
    [[nodiscard]] bool ready() const noexcept;

private:
    ZombieManager& zombies_;
    ShadingState& shading_;
};

class ZombieOverlayPass final : public gldx::RenderPass {
public:
    explicit ZombieOverlayPass(ZombieManager& zombies);
    void Execute(gldx::RenderFrame& frame) override;

private:
    ZombieManager& zombies_;
};

} // namespace game
