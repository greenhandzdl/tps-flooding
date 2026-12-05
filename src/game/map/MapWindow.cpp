#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

import gldx;
import gldxwin;

#include "game/character/Character.h"
#include "game/enemies/ZombieManager.h"
#include "game/map/MapWindow.h"
#include "game/ui/GameText.h"
#include "game/world/World.h"

namespace game {
namespace {

glm::vec4 BiomeColor(const Terrain& terrain, float x, float z) {
    const float height = terrain.HeightAt(x, z);
    if (height <= Terrain::kWaterLevel + 0.05f)
        return {0.08f, 0.27f, 0.48f, 0.96f};
    if (height < 1.0f) return {0.62f, 0.53f, 0.31f, 0.96f};
    if (height < Terrain::kSnowLevel) {
        const float slope = 1.0f - terrain.NormalAt(x, z).y;
        return slope > 0.25f ? glm::vec4(0.32f, 0.31f, 0.28f, 0.96f)
                             : glm::vec4(0.18f, 0.43f, 0.20f, 0.96f);
    }
    return {0.83f, 0.88f, 0.94f, 0.98f};
}

} // namespace

MapWindow::MapWindow(const World& world, const Character& player,
                     const ZombieManager& zombies, Callbacks callbacks)
    : world_(world), player_(player), zombies_(zombies),
      window_([] {
          gldx::win::WindowDesc desc;
          desc.width = 900;
          desc.height = 700;
          desc.title = "海岛地图";
          desc.resizable = true;
          desc.floating = true;
          return desc;
      }()),
      callbacks_(std::move(callbacks)) {
    GenerateAnchors();
    window_.SetCloseOnEsc(false);
    window_.OnCreate([this](gldx::win::Window&) { InitGL(); });
    window_.OnFrame([this](gldx::win::FrameInfo& info) { Render(info); });
    window_.OnKey([this](gldx::win::Window&, gldx::win::Key key,
                         gldx::win::KeyAction action, int) {
        if (action == gldx::win::KeyAction::Release) return;
        if (key == gldx::win::Key::M || key == gldx::win::Key::Escape) {
            if (callbacks_.onClose) callbacks_.onClose();
        }
    });
    window_.OnCursor([this](gldx::win::Window&, gldx::win::Vec2d position) {
        cursor_ = glm::vec2(static_cast<float>(position.x), static_cast<float>(position.y));
        hoveredAnchor_ = AnchorAtCursor();
    });
    window_.OnMouseButton([this](gldx::win::Window&, gldx::win::MouseButton button,
                                 gldx::win::KeyAction action, int) {
        if (button != gldx::win::MouseButton::Left
            || action != gldx::win::KeyAction::Press) return;
        if (cursor_.x >= fbWidth_ - 72.0f && cursor_.y <= 72.0f) {
            if (callbacks_.onClose) callbacks_.onClose();
            return;
        }
        ActivateAnchor(AnchorAtCursor());
    });
}

bool MapWindow::ActivateAnchor(int index) {
    if (index < 0 || index >= static_cast<int>(anchors_.size()) || !callbacks_.onTeleport)
        return false;
    callbacks_.onTeleport(anchors_[static_cast<std::size_t>(index)].position);
    return true;
}

bool MapWindow::CaptureScreenshot(const std::string& path) const {
    return window_.CaptureScreenshot(path);
}

MapWindow::~MapWindow() {
    if (window_.Ok()) glfwMakeContextCurrent(window_.Handle());
}

void MapWindow::InitGL() {
    gldx::RenderContext::MarkAsRenderThread();
    sprites_.Init();
    gldx::Texture2DDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.channels = 4;
    desc.srgb = false;
    desc.pixels = {255, 255, 255, 255};
    white_.Upload(desc);
    auto font = font_.LoadSystem(64.0f, kGameTextManifest);
    if (!font) std::fprintf(stderr, "[map] font: %s\n", font.error().c_str());
}

void MapWindow::GenerateAnchors() {
    anchors_.clear();
    std::mt19937 random(std::random_device{}());
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const glm::vec2 center(player_.position().x, player_.position().z);
    for (int attempt = 0; attempt < 160 && anchors_.size() < 5; ++attempt) {
        const float angle = unit(random) * 6.28318530718f;
        const float distance = 14.0f + unit(random) * 66.0f;
        const glm::vec2 candidate = center
            + glm::vec2(std::cos(angle), std::sin(angle)) * distance;
        const glm::vec3 safe = world_.FindSafeSpawn(candidate, 0.34f);
        const glm::vec2 position(safe.x, safe.z);
        if (safe.y <= Terrain::kWaterLevel + 0.20f
            || glm::distance(position, candidate) > 6.0f) continue;
        bool duplicate = false;
        for (const auto& anchor : anchors_)
            if (glm::distance(position, anchor.position) < 4.0f) duplicate = true;
        if (!duplicate)
            anchors_.push_back({position, static_cast<int>(anchors_.size())});
    }
    if (std::getenv("GLDX_GAME_TRACE")) {
        for (const auto& anchor : anchors_)
            std::fprintf(stderr, "[map] anchor %d=(%.2f,%.2f)\n",
                         anchor.index, anchor.position.x, anchor.position.y);
    }
}

glm::vec2 MapWindow::ToMap(glm::vec2 world) const {
    const glm::vec2 center(player_.position().x, player_.position().z);
    const float scale = std::min(fbWidth_, fbHeight_) * 0.42f / radius_;
    return {fbWidth_ * 0.5f + (world.x - center.x) * scale,
            fbHeight_ * 0.5f + (world.y - center.y) * scale};
}

int MapWindow::AnchorAtCursor() const {
    for (std::size_t i = 0; i < anchors_.size(); ++i) {
        const glm::vec2 point = ToMap(anchors_[i].position);
        if (glm::distance(point, cursor_) <= 22.0f)
            return static_cast<int>(i);
    }
    return -1;
}

void MapWindow::Render(gldx::win::FrameInfo& info) {
    if (window_.ShouldClose()) {
        if (callbacks_.onClose) callbacks_.onClose();
        return;
    }
    fbWidth_ = info.fbWidth;
    fbHeight_ = info.fbHeight;
    if (fbWidth_ <= 0 || fbHeight_ <= 0) return;
    glClearColor(0.012f, 0.022f, 0.045f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    sprites_.Begin(white_, fbWidth_, fbHeight_);
    sprites_.Draw(white_, 16.0f, 16.0f, fbWidth_ - 32.0f, fbHeight_ - 32.0f,
                  glm::vec4(0.035f, 0.065f, 0.11f, 0.96f));

    constexpr int grid = 16;
    constexpr float cell = 6.0f;
    const glm::vec2 center(player_.position().x, player_.position().z);
    for (int z = -grid; z <= grid; ++z) {
        for (int x = -grid; x <= grid; ++x) {
            const glm::vec2 world = center + glm::vec2(x, z) * cell;
            const glm::vec2 point = ToMap(world);
            const float size = std::min(fbWidth_, fbHeight_) * 0.42f / radius_ * cell + 1.0f;
            sprites_.Draw(white_, point.x - size * 0.5f, point.y - size * 0.5f,
                          size, size, BiomeColor(world_.terrain(), world.x, world.y));
        }
    }

    for (const auto& zombie : zombies_.DebugStates()) {
        if (!zombie.alive) continue;
        const glm::vec2 point = ToMap({zombie.position.x, zombie.position.z});
        if (glm::distance(glm::vec2(zombie.position.x, zombie.position.z), center) > radius_)
            continue;
        sprites_.Draw(white_, point.x - 4.0f, point.y - 4.0f, 8.0f, 8.0f,
                      glm::vec4(0.92f, 0.16f, 0.18f, 1.0f));
    }

    for (const auto& anchor : anchors_) {
        const glm::vec2 point = ToMap(anchor.position);
        const bool hovered = anchor.index == hoveredAnchor_;
        const float outer = hovered ? 22.0f : 17.0f;
        sprites_.Draw(white_, point.x - outer * 0.5f, point.y - outer * 0.5f,
                      outer, outer, glm::vec4(0.98f, 0.72f, 0.16f, 1.0f));
        sprites_.Draw(white_, point.x - outer * 0.25f, point.y - outer * 0.25f,
                      outer * 0.5f, outer * 0.5f,
                      glm::vec4(0.16f, 0.10f, 0.035f, 1.0f));
        if (font_.loaded()) {
            const std::string label = "A" + std::to_string(anchor.index + 1);
            gldx::TextRenderer::Draw(sprites_, font_, label, point.x + 14.0f,
                                     point.y - 12.0f, 20.0f,
                                     glm::vec4(1.0f, 0.88f, 0.48f, 1.0f));
        }
    }

    const glm::vec2 player = ToMap(center);
    sprites_.Draw(white_, player.x - 10.0f, player.y - 10.0f, 20.0f, 20.0f,
                  glm::vec4(0.94f, 0.98f, 1.0f, 1.0f));
    sprites_.Draw(white_, player.x - 7.0f, player.y - 7.0f, 14.0f, 14.0f,
                  glm::vec4(0.10f, 0.82f, 0.96f, 1.0f));
    sprites_.Draw(white_, fbWidth_ - 62.0f, 24.0f, 38.0f, 38.0f,
                  glm::vec4(0.48f, 0.12f, 0.16f, 0.92f));
    if (font_.loaded()) {
        gldx::TextRenderer::Draw(sprites_, font_, "海岛地图", 32.0f, 26.0f, 32.0f,
                                 glm::vec4(0.92f, 0.96f, 1.0f, 1.0f));
        gldx::TextRenderer::Draw(sprites_, font_, "X", fbWidth_ - 52.0f, 28.0f, 26.0f,
                                 glm::vec4(1.0f, 0.90f, 0.90f, 1.0f));
        gldx::TextRenderer::Draw(sprites_, font_, "玩家", player.x + 14.0f, player.y - 10.0f,
                                 20.0f, glm::vec4(0.62f, 0.94f, 1.0f, 1.0f));
    }
    sprites_.End();
}

} // namespace game
