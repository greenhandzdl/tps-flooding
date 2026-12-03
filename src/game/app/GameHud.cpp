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
    char line[512];
    std::snprintf(line, sizeof(line), "ISLAND ROAM | edit %s: %s",
                  telemetry_.shadingObject.c_str(), telemetry_.shading.c_str());
    hud.AddLine(line, gldx::Hud::kFg);
    hud.AddLineAt(telemetry_.shadingLines[0], 11.0f, gldx::Hud::kDim);
    hud.AddLineAt(telemetry_.shadingLines[1], 11.0f, gldx::Hud::kDim);
    std::snprintf(line, sizeof(line),
                  "action %s | pos %.1f %.1f %.1f | ground %.2f | water %.2f m",
                  telemetry_.action.c_str(), telemetry_.position.x, telemetry_.position.y,
                  telemetry_.position.z, telemetry_.ground, telemetry_.waterDepth);
    hud.AddLine(line, gldx::Hud::kFg);
    std::snprintf(line, sizeof(line), "fps %.0f | sim %.2f s | collisions %d | target hits %d",
                  telemetry_.fps, telemetry_.time, telemetry_.collisions, telemetry_.hits);
    hud.AddLine(line, gldx::Hud::kDim);
    std::snprintf(line, sizeof(line), "%s | MSAA %dx | SSAO %s | FXAA %s",
                  telemetry_.pipeline.c_str(), telemetry_.msaa,
                  telemetry_.ssao ? "ON" : "OFF", telemetry_.fxaa ? "ON" : "OFF");
    hud.AddLine(line, gldx::Hud::kDim);
    std::snprintf(line, sizeof(line), "terrain: %zu trees / %zu rocks | %s | cursor %s",
                  telemetry_.trees, telemetry_.rocks,
                  telemetry_.swimming ? "SWIM" : (telemetry_.grounded ? "GROUND" : "AIR"),
                  telemetry_.captured ? "captured (F releases)" : "free (F captures)");
    hud.AddLine(line, gldx::Hud::kDim);
    hud.AddLineAt(telemetry_.model, 11.0f, gldx::Hud::kDim);

    hud.BeginSection(gldx::Hud::Anchor::BottomLeft, 14.0f);
    hud.AddLines({
        "WASD move | Shift run/boost | Ctrl crouch | Space jump | mouse / wheel camera",
        "LMB attack (orange targets) | water enters swim automatically",
        "Tab object | 1/2/3 selected | 4/5/6 all: PBR/Gooch/Blinn | F/H/Esc/X"
    }, gldx::Hud::kDim);
}

} // namespace game
