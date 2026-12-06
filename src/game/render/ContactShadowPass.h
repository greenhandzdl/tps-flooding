#pragma once

namespace game {

class Character;
class ZombieManager;

// Soft ground-contact blobs under the player and the zombies. Point lights do
// not cast shadow maps, so this cheap grounding cue keeps the night scene
// readable without a cube shadow for every street lamp.
class ContactShadowPass final : public gldx::RenderPass {
public:
    ContactShadowPass(const Character& character, const ZombieManager& zombies);
    void Execute(gldx::RenderFrame& frame) override;

private:
    const Character& character_;
    const ZombieManager& zombies_;
    gldx::ShaderProgram program_;
    gldx::Texture2D blob_;
    gldx::Mesh quad_;
    bool ready_ = false;
};

} // namespace game
