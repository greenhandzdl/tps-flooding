// Island Roam: a third-person scene built directly on gldx/gldxwin/gldxcli.
//
// Controls: WASD move, Shift run/boost, Ctrl crouch, Space jump, mouse camera,
// Tab selects a shading object; 1/2/3 apply PBR/Gooch/Blinn-Phong to it.
// LMB attack, F capture/release cursor, H HUD, Esc release/quit, X quit.
// Walking into deep water switches to swimming; solid props and steep slopes
// block movement; orange spheres are attack targets.
//
// Rendering: --pipeline hybrid|forward, --msaa 1|2|4, --off ssao,fxaa,bloom.
// Verification: --quit-after N, --freeze-at SEC, --snapshot PATH --snap-at SEC,
// --action idle|walk|run|crouch|crouchwalk|attack|jump|swim, --model PATH.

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
        {"hud", "water", "bloom", "ssao", "fxaa"},
        {"model", "seed", "freeze-at", "snapshot", "snap-at", "yaw", "pitch",
         "distance", "pos-x", "pos-z", "action", "shading", "object",
         "bloom-strength", "bloom-threshold", "pipeline", "msaa"},
        "IslandRoam");
    if (flags.wantsHelp()) {
        flags.printUsage();
        std::printf("  actions: idle walk run crouch crouchwalk attack jump swim\n");
        std::printf("  --shading pbr|gooch|blinn-phong  set every object at startup\n");
        std::printf("  --object terrain|trees|rocks|target0|target1|target2|character|water\n");
        std::printf("  runtime: Tab selects an object; 1/2/3 shade it; 4/5/6 shade all\n");
        std::printf("  --pipeline hybrid|forward; --msaa 1|2|4 (hybrid requires 1)\n");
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
    options.bloomStrength = flags.real("bloom-strength", options.bloomStrength, 0.0f, 4.0f);
    options.bloomThreshold = flags.real("bloom-threshold", options.bloomThreshold, 0.0f, 16.0f);
    const std::string pipeline = flags.string("pipeline", "hybrid");
    if (pipeline == "hybrid") options.pipeline = game::RenderPipeline::Hybrid;
    else if (pipeline == "forward") options.pipeline = game::RenderPipeline::Forward;
    else {
        std::fprintf(stderr, "unknown --pipeline (expected hybrid or forward)\n");
        return 2;
    }
    const int requestedSamples = flags.integer("msaa", 0);
    if (requestedSamples == 0) {
        options.msaaSamples = options.pipeline == game::RenderPipeline::Hybrid ? 1 : 4;
    } else if (requestedSamples == 1 || requestedSamples == 2 || requestedSamples == 4) {
        options.msaaSamples = requestedSamples;
    } else {
        std::fprintf(stderr, "--msaa expects 1, 2 or 4\n");
        return 2;
    }
    if (options.pipeline == game::RenderPipeline::Hybrid && options.msaaSamples != 1) {
        std::fprintf(stderr, "hybrid G-buffer is single-sample; use --msaa 1 or --pipeline forward\n");
        return 2;
    }
    options.ssao = flags.on("ssao", true);
    options.fxaa = flags.on("fxaa", true);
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
