#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cstdio>

import gldx;
import gldxwin;

#include "game/app/GameHud.h"

namespace game {

void GameHudPass::Build(gldx::RenderFrame&) {
    hud.SetVisible(telemetry_.showHud);
    hud.SetMarker(telemetry_.captured ? gldx::Hud::Marker::Dot : gldx::Hud::Marker::None);
    if (!telemetry_.showHud || !telemetry_.showDebug) return;

    hud.BeginSection(gldx::Hud::Anchor::TopLeft, 22.0f);
    char line[512];
    std::snprintf(line, sizeof(line), "海岛求生 | %s：%s",
                  telemetry_.shadingObject.c_str(), telemetry_.shading.c_str());
    hud.AddLine(line, gldx::Hud::kFg);
    hud.AddLineAt(telemetry_.shadingLines[0], 16.0f, gldx::Hud::kDim);
    hud.AddLineAt(telemetry_.shadingLines[1], 16.0f, gldx::Hud::kDim);
    if (!telemetry_.shadingLines[2].empty())
        hud.AddLineAt(telemetry_.shadingLines[2], 16.0f, gldx::Hud::kDim);
    std::snprintf(line, sizeof(line),
                  "动作 %s | 坐标 %.1f %.1f %.1f | 地面 %.2f | 水深 %.2f m",
                  telemetry_.action.c_str(), telemetry_.position.x, telemetry_.position.y,
                  telemetry_.position.z, telemetry_.ground, telemetry_.waterDepth);
    hud.AddLine(line, gldx::Hud::kFg);
    std::snprintf(line, sizeof(line), "帧率 %.0f | 仿真 %.2f 秒 | 碰撞 %d | 命中 %d",
                  telemetry_.fps, telemetry_.time, telemetry_.collisions, telemetry_.hits);
    hud.AddLine(line, gldx::Hud::kDim);
    std::snprintf(line, sizeof(line), "%s | MSAA %dx | SSAO %s | FXAA %s",
                  telemetry_.pipeline.c_str(), telemetry_.msaa,
                  telemetry_.ssao ? "开启" : "关闭", telemetry_.fxaa ? "开启" : "关闭");
    hud.AddLine(line, gldx::Hud::kDim);
    std::snprintf(line, sizeof(line), "植被：%zu 树 / %zu 岩石 | %s | 鼠标 %s",
                  telemetry_.trees, telemetry_.rocks,
                  telemetry_.swimming ? "游泳" : (telemetry_.grounded ? "地面" : "空中"),
                  telemetry_.captured ? "已捕获（F 释放）" : "自由（F 捕获）");
    hud.AddLine(line, gldx::Hud::kDim);

}

void PlayerVitalsPass::Execute(gldx::RenderFrame& frame) {
    if (!frame.overlay.sprite || !frame.overlay.white) return;
    auto& batch = *frame.overlay.sprite;
    const auto& white = *frame.overlay.white;
    if (telemetry_.damageFlash > 0.0f) {
        batch.Begin(white, frame.fbWidth, frame.fbHeight);
        batch.Draw(white, 0.0f, 0.0f, static_cast<float>(frame.fbWidth),
                   static_cast<float>(frame.fbHeight),
                   glm::vec4(0.65f, 0.03f, 0.02f, 0.28f * telemetry_.damageFlash));
        batch.End();
    }
    if (!telemetry_.showHud || !telemetry_.showVitals) return;

    const float w = 320.0f;
    const float h = 22.0f;
    const float x = static_cast<float>(frame.fbWidth) - w - 20.0f;
    const float y = 20.0f;
    const float ratio = telemetry_.maxHealth > 0
        ? std::clamp(static_cast<float>(telemetry_.health) / telemetry_.maxHealth, 0.0f, 1.0f)
        : 0.0f;
    const glm::vec4 fill = ratio > 0.55f ? glm::vec4(0.20f, 0.85f, 0.48f, 0.95f)
        : (ratio > 0.25f ? glm::vec4(0.95f, 0.68f, 0.16f, 0.95f)
                         : glm::vec4(0.94f, 0.20f, 0.16f, 0.95f));
    batch.Begin(white, frame.fbWidth, frame.fbHeight);
    batch.Draw(white, x - 8.0f, y - 8.0f, w + 16.0f, 104.0f,
               glm::vec4(0.015f, 0.035f, 0.06f, 0.68f));
    batch.Draw(white, x, y, w, h, glm::vec4(0.05f, 0.08f, 0.10f, 0.88f));
    if (ratio > 0.0f) batch.Draw(white, x, y, w * ratio, h, fill);
    if (frame.overlay.font) {
        char text[96];
        std::snprintf(text, sizeof(text), "生命 %d / %d", telemetry_.health, telemetry_.maxHealth);
        gldx::TextRenderer::Draw(batch, *frame.overlay.font, text, x, y + 30.0f, 20.0f,
                                 glm::vec4(0.92f, 0.97f, 1.0f, 0.96f));
        std::snprintf(text, sizeof(text), "击杀 %d / %d", telemetry_.kills, telemetry_.totalEnemies);
        gldx::TextRenderer::Draw(batch, *frame.overlay.font, text, x + 158.0f, y + 30.0f, 20.0f,
                                 glm::vec4(0.78f, 0.86f, 0.94f, 0.90f));
        if (telemetry_.nextWaveIn >= 0.0f)
            std::snprintf(text, sizeof(text), "第 %d 波 | 下一波 %.1f 秒", telemetry_.wave, telemetry_.nextWaveIn);
        else
            std::snprintf(text, sizeof(text), "第 %d 波", telemetry_.wave);
        gldx::TextRenderer::Draw(batch, *frame.overlay.font, text, x, y + 56.0f, 18.0f,
                                 glm::vec4(0.65f, 0.83f, 0.95f, 0.90f));
    }
    batch.End();
}

} // namespace game
