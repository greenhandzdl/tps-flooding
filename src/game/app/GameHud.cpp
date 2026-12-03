#include "gldx/core/Platform.h"

#include <cstdio>

import gldx;
import gldxwin;

#include "game/app/GameHud.h"

namespace game {

void GameHudPass::Build(gldx::RenderFrame&) {
    hud.SetVisible(telemetry_.showHud);
    hud.SetMarker(telemetry_.captured ? gldx::Hud::Marker::Dot : gldx::Hud::Marker::None);
    if (!telemetry_.showHud) return;

    hud.BeginSection(gldx::Hud::Anchor::TopLeft, 16.0f);
    hud.AddLine("ISLAND ROAM | gldx third-person scene", gldx::Hud::kFg);
    char line[512];
    std::snprintf(line, sizeof(line),
                  "action %s | pos %.1f %.1f %.1f | ground %.2f | water %.2f m",
                  telemetry_.action.c_str(), telemetry_.position.x, telemetry_.position.y,
                  telemetry_.position.z, telemetry_.ground, telemetry_.waterDepth);
    hud.AddLine(line, gldx::Hud::kFg);
    std::snprintf(line, sizeof(line), "fps %.0f | sim %.2f s | collisions %d | target hits %d",
                  telemetry_.fps, telemetry_.time, telemetry_.collisions, telemetry_.hits);
    hud.AddLine(line, gldx::Hud::kDim);
    std::snprintf(line, sizeof(line), "terrain: %zu trees / %zu rocks | %s | cursor %s",
                  telemetry_.trees, telemetry_.rocks,
                  telemetry_.swimming ? "SWIM" : (telemetry_.grounded ? "GROUND" : "AIR"),
                  telemetry_.captured ? "captured (F releases)" : "free (F captures)");
    hud.AddLine(line, gldx::Hud::kDim);
    hud.AddLineAt(telemetry_.model, 11.0f, gldx::Hud::kDim);

    hud.BeginSection(gldx::Hud::Anchor::BottomLeft, 14.0f);
    hud.AddLines({
        "WASD move | mouse look | wheel zoom | Shift run | Space jump",
        "LMB attack (orange targets) | water enters swim automatically",
        "F cursor | H HUD | Esc release / quit | X quit"
    }, gldx::Hud::kDim);
}

} // namespace game
