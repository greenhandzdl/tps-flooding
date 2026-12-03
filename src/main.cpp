// Island Roam: a third-person scene built directly on gldx/gldxwin/gldxcli.
//
// Controls: WASD move, mouse look, wheel zoom, Shift run, Space jump,
// Tab selects a shading object; 1/2/3 apply PBR/Gooch/Blinn-Phong to it.
// LMB attack, F capture/release cursor, H HUD, Esc release/quit, X quit.
// Walking into deep water switches to swimming; solid props and steep slopes
// block movement; orange spheres are attack targets.
//
// Verification: --quit-after N, --freeze-at SEC, --snapshot PATH --snap-at SEC,
// --action idle|walk|run|attack|jump|swim, --model PATH.

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

#include <glm/glm.hpp>

import gldx;
import gldxwin;
import gldxcli;

#include "game/app/GameApp.h"

int main(int argc, char** argv) {
    const gldx::cli::Flags flags(
        argc, argv,
        {"hud", "water", "bloom"},
        {"model", "seed", "freeze-at", "snapshot", "snap-at", "yaw", "pitch",
         "distance", "pos-x", "pos-z", "action", "shading", "object"},
        "GLFW_Template");
    if (flags.wantsHelp()) {
        flags.printUsage();
        std::printf("  actions: idle walk run attack jump swim\n");
        std::printf("  --shading pbr|gooch|blinn-phong  set every object at startup\n");
        std::printf("  --object terrain|trees|rocks|target0|target1|target2|character|water\n");
        std::printf("  runtime: Tab selects an object; keys 1/2/3 shade only that object\n");
        return 0;
    }

    game::GameOptions options;
    options.model = flags.string("model", options.model);
    options.action = flags.string("action");
    options.snapshot = flags.string("snapshot");
    options.seed = static_cast<std::uint32_t>(std::max(0, flags.integer("seed", 1337)));
    options.quitAfter = flags.quitAfter();
    options.freezeAt = flags.real("freeze-at", 0.0f, 0.0f, 1.0e6f);
    options.snapAt = flags.real("snap-at", 2.0f, 0.1f, 1.0e6f);
    options.spawnX = flags.real("pos-x", options.spawnX, -70.0f, 70.0f);
    options.spawnZ = flags.real("pos-z", options.spawnZ, -70.0f, 70.0f);
    options.yaw = flags.real("yaw", options.yaw, -100.0f, 100.0f);
    options.pitch = flags.real("pitch", options.pitch, -1.30f, 1.30f);
    options.distance = flags.real("distance", options.distance, 2.0f, 14.0f);
    if (const auto mode = game::ParseShadingMode(flags.string("shading", "pbr"))) {
        options.shading = *mode;
    } else {
        std::fprintf(stderr, "unknown --shading (expected pbr, gooch or blinn-phong)\n");
        return 2;
    }
    if (const auto object = game::ParseShadingObject(flags.string("object", "character"))) {
        options.shadingObject = *object;
    } else {
        std::fprintf(stderr, "unknown --object (see --help for object names)\n");
        return 2;
    }
    options.showHud = flags.on("hud", true);
    options.water = flags.on("water", true);
    options.bloom = flags.on("bloom", true);
    options.scripted = options.freezeAt > 0.0 || !options.snapshot.empty();

    gldx::win::WindowDesc desc;
    desc.width = 1280;
    desc.height = 720;
    desc.title = "Island Roam - gldx";
    gldx::win::Window window(desc);
    if (!window.Ok()) return 1;
    gldx::RenderContext::MarkAsRenderThread();

    game::GameApp app(window, options);
    if (!app.valid()) return 1;
    return app.Run();
}
