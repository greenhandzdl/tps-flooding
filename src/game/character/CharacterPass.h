#pragma once

#include <array>
#include <optional>

#include "game/render/Shading.h"

namespace game {

class Character;

class CharacterPass final : public gldx::RenderPass {
public:
    CharacterPass(Character& character, ShadingState& shading);
    void Execute(gldx::RenderFrame& frame) override;
    void SetHybrid(bool hybrid) noexcept { hybrid_ = hybrid; }
    [[nodiscard]] bool ready() const noexcept;


private:
    Character& character_;
    ShadingState& shading_;
    bool hybrid_ = false;
    std::array<std::optional<gldx::ShaderProgram>, 3> programs_;
    gldx::Mesh fallbackMesh_;
    gldx::Texture2D white_;
    gldx::Texture2D flatNormal_;
    gldx::Texture2D scalar_;
};

} // namespace game
