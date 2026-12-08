#include "gldx/gmf.hpp"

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
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <glm/glm.hpp>

import gldx;
import gldxwin;
import gldxcli;

#include "game/app/GameApp.h"
#include "game/app/SelfTest.h"

int main(int argc, char** argv) {
    const gldx::cli::Flags flags(
        argc, argv,
        {"hud", "water", "bloom", "ssao", "fxaa", "menu", "shadows", "anime", "outline",
         "self-test", "ibl", "pointshadow"},
        {"model", "seed", "freeze-at", "snapshot", "snap-at", "yaw", "pitch",
         "distance", "pos-x", "pos-z", "action", "shading", "object",
         "bloom-strength", "bloom-threshold", "pipeline", "msaa",
         "regen-rate", "regen-cap", "regen-delay", "render-scale", "shadow-size",
         "monster-cap", "spawn-interval", "spawn-radius",
         "scene", "weather", "anime-strength", "shadow-quality"},
        "IslandRoam");
    if (flags.hasError()) {
        std::fprintf(stderr, "IslandRoam: invalid command line\n");
        return 2;
    }
    if (flags.wantsHelp()) {
        flags.printUsage();
        std::printf("  actions: idle walk run crouch crouchwalk attack jump swim\n");
        std::printf("  --shading pbr|gooch|blinn-phong  set every object at startup\n");
        std::printf("  --object terrain|trees|rocks|target0|target1|target2|character|water|enemies\n");
        std::printf("  runtime: Tab selects an object; 1/2/3 shade all; 4/5/6 selected\n");
        std::printf("  --pipeline hybrid|forward; --msaa 1|2|4 (hybrid requires 1)\n");
        std::printf("  --regen-rate HP/s --regen-cap HP --regen-delay seconds\n");
        std::printf("  --render-scale 0.5..1.0 (scene only; HUD stays native)\n");
        std::printf("  --scene day|sunset|night --weather clear|rain|snow\n");
        std::printf("  --monster-cap N --spawn-interval seconds --spawn-radius meters\n");
        std::printf("  --off anime / --anime-strength 0..1\n");
        std::printf("  --self-test  run headless asset/terrain validation and exit\n");
        std::printf("  --shadow-quality sharp|standard|soft  shadow filtering preset\n");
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
    options.regenRate = flags.real("regen-rate", options.regenRate, 0.0f, 20.0f);
    options.regenCap = flags.real("regen-cap", options.regenCap, 0.0f, 100.0f);
    options.regenDelay = flags.real("regen-delay", options.regenDelay, 0.0f, 30.0f);
    options.monsterCap = static_cast<int>(flags.real("monster-cap", options.monsterCap, 1.0f, 64.0f));
    options.spawnInterval = flags.real("spawn-interval", options.spawnInterval, 0.5f, 30.0f);
    options.spawnRadius = flags.real("spawn-radius", options.spawnRadius, 8.0f, 40.0f);
    options.renderScale = flags.real("render-scale", options.renderScale, 0.5f, 1.0f);
    options.shadows = flags.on("shadows", true);
    options.anime = flags.on("anime", true);
    options.outline = flags.on("outline", true);
    options.animeStrength = flags.real("anime-strength", options.animeStrength, 0.0f, 1.0f);
    if (const std::string scene = flags.string("scene", "day"); scene == "day") {
        options.scene = game::SceneTime::Day;
    } else if (scene == "sunset") {
        options.scene = game::SceneTime::Sunset;
    } else if (scene == "night") {
        options.scene = game::SceneTime::Night;
    } else {
        std::fprintf(stderr, "unknown --scene (expected day, sunset or night)\n");
        return 2;
    }
    if (const std::string weather = flags.string("weather", "clear"); weather == "clear") {
        options.weather = game::WeatherType::Clear;
    } else if (weather == "rain") {
        options.weather = game::WeatherType::Rain;
    } else if (weather == "snow") {
        options.weather = game::WeatherType::Snow;
    } else {
        std::fprintf(stderr, "unknown --weather (expected clear, rain or snow)\n");
        return 2;
    }
    if (const std::string quality = flags.string("shadow-quality", "standard"); quality == "sharp") {
        options.shadowQuality = game::ShadowQuality::Sharp;
    } else if (quality == "soft") {
        options.shadowQuality = game::ShadowQuality::Soft;
    } else if (quality != "standard") {
        std::fprintf(stderr, "unknown --shadow-quality (expected sharp, standard or soft)\n");
        return 2;
    }
    // 0 keeps the preset's resolution; any explicit value overrides it.
    options.shadowResolution = flags.integer("shadow-size", 0);
    if (options.shadowResolution != 0 && options.shadowResolution != 512
        && options.shadowResolution != 1024 && options.shadowResolution != 2048) {
        std::fprintf(stderr, "--shadow-size expects 512, 1024 or 2048\n");
        return 2;
    }
    const std::string pipeline = flags.string("pipeline", "forward");
    if (pipeline == "hybrid") options.pipeline = game::RenderPipeline::Hybrid;
    else if (pipeline == "forward") options.pipeline = game::RenderPipeline::Forward;
    else {
        std::fprintf(stderr, "unknown --pipeline (expected hybrid or forward)\n");
        return 2;
    }
    const int requestedSamples = flags.integer("msaa", 0);
    if (requestedSamples == 0) {
        options.msaaSamples = 1; // hybrid requires single-sample; forward may override to 2/4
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
    if (flags.on("self-test", false)) {
        return game::RunSelfTest(options.model.c_str());
    }
    options.ibl = flags.on("ibl", true);
    options.pointShadow = flags.on("pointshadow", true);
    options.ssao = flags.on("ssao", true);
    options.fxaa = flags.on("fxaa", true);
    options.forceMenu = flags.on("menu", false);
    options.scripted = options.freezeAt > 0.0 || !options.snapshot.empty();

    gldx::win::WindowDesc desc;
    desc.width = 1280;
    desc.height = 720;
    desc.title = "Island Roam - gldx";
    gldx::win::Window window(desc);
    if (!window.Ok()) return 1;
    gldx::RenderContext::MarkAsRenderThread();

    const auto started = std::chrono::steady_clock::now();
    game::GameApp app(window, options);
    if (!app.valid()) return 1;
    if (std::getenv("GLDX_PROFILE")) {
        const auto ready = std::chrono::steady_clock::now();
        std::fprintf(stderr, "[profile] startup %.1f ms\n",
                     std::chrono::duration<double, std::milli>(ready - started).count());
    }
    return app.Run();
}
