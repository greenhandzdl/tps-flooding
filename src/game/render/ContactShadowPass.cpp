#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>

import gldx;

#include "game/character/Character.h"
#include "game/enemies/ZombieManager.h"
#include "game/render/ContactShadowPass.h"
#include "game/world/Terrain.h"

namespace game {
namespace {

gldx::Texture2DDesc MakeBlobTexture() {
    constexpr int size = 64;
    gldx::Texture2DDesc desc;
    desc.width = size;
    desc.height = size;
    desc.channels = 4;
    desc.srgb = false;
    desc.pixels.resize(static_cast<std::size_t>(size * size * 4));
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = (x + 0.5f) / size * 2.0f - 1.0f;
            const float v = (y + 0.5f) / size * 2.0f - 1.0f;
            const float r = std::sqrt(u * u + v * v);
            // Smooth falloff: solid near the feet, fading to nothing at the rim.
            const float alpha = std::clamp(1.0f - r, 0.0f, 1.0f);
            const float shaped = alpha * alpha * (3.0f - 2.0f * alpha);
            const std::size_t index = static_cast<std::size_t>((y * size + x) * 4);
            desc.pixels[index + 0] = 255;
            desc.pixels[index + 1] = 255;
            desc.pixels[index + 2] = 255;
            desc.pixels[index + 3] = static_cast<unsigned char>(shaped * 255.0f);
        }
    }
    return desc;
}

} // namespace

ContactShadowPass::ContactShadowPass(const Character& character,
                                     const ZombieManager& zombies)
    : RenderPass("ContactShadow"), character_(character), zombies_(zombies) {
    blob_.Upload(MakeBlobTexture());
    gldx::MeshData quad;
    gldx::Vertex v0; v0.position = {-0.5f, 0.0f, -0.5f}; v0.uv = {0.0f, 0.0f};
    gldx::Vertex v1; v1.position = { 0.5f, 0.0f, -0.5f}; v1.uv = {1.0f, 0.0f};
    gldx::Vertex v2; v2.position = { 0.5f, 0.0f,  0.5f}; v2.uv = {1.0f, 1.0f};
    gldx::Vertex v3; v3.position = {-0.5f, 0.0f,  0.5f}; v3.uv = {0.0f, 1.0f};
    quad.vertices = {v0, v1, v2, v3};
    quad.indices = {0, 2, 1, 0, 3, 2};
    quad_.Upload(std::move(quad));
    ready_ = blob_.valid() && quad_.valid();
}

void ContactShadowPass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("ContactShadowPass::Execute");
    if (!ready_ || !frame.overlay.sprite || !frame.overlay.white) return;

    // Strongest when the scene is dark; nearly invisible in daylight.
    const float darkness = std::clamp(1.0f - frame.lightSetup.sun.intensity / 3.0f,
                                      0.15f, 1.0f);
    const float alpha = 0.34f * darkness;
    if (alpha <= 0.01f) return;

    auto& batch = *frame.overlay.sprite;
    const auto& white = *frame.overlay.white;
    batch.Begin(white, frame.fbWidth, frame.fbHeight);

    auto drawBlob = [&](const glm::vec3& position, float radius) {
        const float y = position.y + 0.035f;
        batch.Draw(white, position.x - radius, y, radius * 2.0f, radius * 2.0f,
                   glm::vec4(0.015f, 0.02f, 0.05f, alpha));
    };

    const glm::vec3 player = character_.position();
    drawBlob(player, 0.62f);
    for (const auto& zombie : zombies_.DebugStates()) {
        if (!zombie.alive) continue;
        drawBlob(zombie.position, 0.72f);
    }
    batch.End();
}

} // namespace game
