#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string>
#include <utility>

#include <glm/glm.hpp>

import gldx;
import gldxwin;
import gldxcli;

#include "game/app/GameApp.h"
#include "game/character/CharacterPass.h"
#include "game/character/CharacterDepthPass.h"
#include "game/enemies/ZombieDepthPass.h"
#include "game/enemies/ZombiePass.h"
#include "game/render/DeferredScenePass.h"
#include "game/render/ScenePass.h"
#include "game/render/PointShadowPass.h"
#include "game/render/WorldShadowPass.h"
#include "game/render/ShadowQuality.h"
#include "game/map/MapWindow.h"
#include "game/render/SlashEffect.h"
#include "game/ui/MenuPass.h"
#include "game/ui/GameText.h"

namespace game {
namespace {

gldx::Texture2DDesc WhitePixel() {
    gldx::Texture2DDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.channels = 4;
    desc.srgb = false;
    desc.pixels = {255, 255, 255, 255};
    return desc;
}

std::string CompactShadingLine(const ShadingState& state,
                               std::initializer_list<ShadingObject> objects) {
    std::string result;
    for (const ShadingObject object : objects) {
        if (!result.empty()) result += " | ";
        result += ShadingObjectName(object);
        result += " ";
        result += ShadingModeShortName(ModeFor(state, object));
    }
    return result;
}

} // namespace

GameApp::GameApp(gldx::win::Window& window, GameOptions options)
    : window_(window), options_(std::move(options)), input_(window, options_.scripted) {
    SetAllModes(shading_, options_.shading);
    globalShading_ = options_.shading;
    shading_.selected = options_.shadingObject;
    input_.onShadingMode = [this](ShadingMode mode) {
        SetModeFor(shading_, shading_.selected, mode);
        std::fprintf(stderr, "[game] shading %s = %s\n",
                     ShadingObjectName(shading_.selected), ShadingModeName(mode));
    };
    input_.onShadingAll = [this](ShadingMode mode) {
        globalShading_ = mode;
        SetAllModes(shading_, mode);
        std::fprintf(stderr, "[game] shading all = %s\n", ShadingModeName(mode));
    };
    input_.onNextObject = [this] {
        shading_.selected = NextShadingObject(shading_.selected);
        std::fprintf(stderr, "[game] shading object %s (%s)\n",
                     ShadingObjectName(shading_.selected),
                     ShadingModeName(ModeFor(shading_, shading_.selected)));
    };
    input_.onUiKey = [this](gldx::win::Key key, gldx::win::KeyAction action) {
        return menu_.screen() != Screen::Playing && menu_.HandleKey(key, action);
    };
    input_.onPrimaryAction = [this] {
        if (menu_.screen() == Screen::Playing) return false;
        const auto fb = window_.FramebufferSize();
        return menu_.HandleClick(window_.CursorPos(), window_.Size(),
                                 static_cast<int>(fb.x), static_cast<int>(fb.y));
    };
    input_.onUiCursor = [this](gldx::win::Vec2d position) {
        if (menu_.screen() == Screen::Playing) return;
        const auto fb = window_.FramebufferSize();
        menu_.HandleCursor(position, window_.Size(), static_cast<int>(fb.x), static_cast<int>(fb.y));
    };
    input_.onEscape = [this] { HandleEscape(); };
    input_.onCommand = [this](int command) { HandleCommand(command); };
    menu_.SetActionCallback([this](MenuAction action) { HandleMenuAction(action); });
    menu_.SetValueActionCallback([this](MenuAction action, float value) {
        switch (action) {
            case MenuAction::SetMasterVolume: audio_.SetMasterVolume(value); break;
            case MenuAction::SetMusicVolume: audio_.SetMusicVolume(value); break;
            case MenuAction::SetSfxVolume: audio_.SetSfxVolume(value); break;
            case MenuAction::SetRenderScale: options_.renderScale = value; break;
            case MenuAction::SetRegenRateText: options_.regenRate = value; break;
            case MenuAction::SetRegenCapText: options_.regenCap = value; break;
            case MenuAction::SetSpawnIntervalText: options_.spawnInterval = value; break;
            case MenuAction::SetMonsterCapText: options_.monsterCap = static_cast<int>(value); break;
            default: break;
        }
        UpdateMenuState();
    });
    input_.onMouseRelease = [this] { menu_.EndSliderDrag(); };
    menu_.SetBindings(input_.bindings());
    input_.onMap = [this] { ToggleMap(); };
    input_.onBindingCapture = [this] { return menu_.waitingForKey(); };
    input_.onTextInput = [this] { return menu_.editingText(); };
    input_.onUiChar = [this](unsigned int codepoint) { return menu_.HandleChar(codepoint); };
    input_.onUiScroll = [this](float dy) {
        if (menu_.screen() == Screen::Bindings) {
            menu_.CycleBindingKey(dy > 0.0f ? 1 : -1);
            return true;
        }
        if (menu_.screen() == Screen::Settings) {
            menu_.ScrollSettings(dy > 0.0f ? -1 : 1);
            return true;
        }
        return false;
    };
    zombies_.onPlayerDamage = [this](int amount) { DamagePlayer(amount); };
    world_.SetShadingState(shading_);
    scene_ = options_.scene;
    weatherType_ = options_.weather;
    input_.showHud = options_.showHud;
    input_.camera().SetYawPitch(options_.yaw, options_.pitch);
    input_.camera().SetDistance(options_.distance);

    character_.StartLoad(options_.model);
    audio_.Init("assets/audio");

    lightSetup_.sun.direction = glm::normalize(glm::vec3(0.42f, -1.0f, 0.28f));
    lightSetup_.sun.color = glm::vec3(1.0f, 0.91f, 0.76f);
    lightSetup_.sun.intensity = 3.1f;
    lightSetup_.ambient = glm::vec3(0.18f, 0.22f, 0.28f);
    lightSetup_.fogColor = glm::vec3(0.34f, 0.48f, 0.62f);
    lightSetup_.fogStart = 48.0f;
    lightSetup_.fogEnd = 118.0f;

    renderer_.Init();
    shadowQuality_ = options_.shadowQuality;
    if (options_.shadows) {
        const ShadowQualityPreset preset = ShadowPreset(shadowQuality_);
        // An explicit --shadow-size wins over the preset resolution, which is
        // how CI forces a 512 map under software rendering.
        const int resolution = options_.shadowResolution > 0
            ? options_.shadowResolution : preset.resolution;
        shadowMap_.Init(resolution);
        std::fprintf(stderr, "[game] shadow map %dx%d (quality=%s%s)\n", resolution,
                     resolution, ShadowQualityName(shadowQuality_),
                     options_.shadowResolution > 0 ? ", --shadow-size" : "");
        ApplyShadowQuality(shadowQuality_);
        auto depth = gldx::ShaderProgram::CreateFromSource(
            gldx::shaders::kDepthVertex, gldx::shaders::kDepthFragment);
        if (!depth) {
            std::fprintf(stderr, "[game] shadow depth shader: %s\n", depth.error().c_str());
            valid_ = false;
            return;
        }
        depth_ = std::move(*depth);
        auto instanceDepth = gldx::ShaderProgram::CreateFromSource(
            gldx::shaders::kInstancedVertex, gldx::shaders::kDepthFragment);
        if (!instanceDepth) {
            std::fprintf(stderr, "[game] instanced shadow shader: %s\n", instanceDepth.error().c_str());
            valid_ = false;
            return;
        }
        instanceDepth_.emplace(std::move(*instanceDepth));
        // Point-shadow depth cube for the nearest lamp. 512 is enough at the
        // lamp ranges used here (a 24 m lamp covers ~5 cm per texel).
    }
    // Point shadow is independent of the CSM switch: it has its own toggle.
    if (options_.pointShadow) {
    pointShadow_.Init(512);

    // Point-light depth programs. They write linear distance/range into the
    // cube (see kPointDepthFragment): the lit shaders compare a linear
    // distance, so a perspective depth buffer would read as fully occluded.
    auto pointMeshDepth = gldx::ShaderProgram::CreateFromSource(
        gldx::shaders::kPointDepthVertex, gldx::shaders::kPointDepthFragment);
    if (!pointMeshDepth) {
        std::fprintf(stderr, "[game] point mesh depth shader: %s\n",
                     pointMeshDepth.error().c_str());
        valid_ = false;
        return;
    }
    pointMeshDepth_ = std::move(*pointMeshDepth);
    auto pointInstancedDepth = gldx::ShaderProgram::CreateFromSource(
        gldx::shaders::kPointDepthInstancedVertex, gldx::shaders::kPointDepthFragment);
    if (!pointInstancedDepth) {
        std::fprintf(stderr, "[game] point instanced depth shader: %s\n",
                     pointInstancedDepth.error().c_str());
        valid_ = false;
        return;
    }
    pointInstancedDepth_ = std::move(*pointInstancedDepth);
    }
    auto pbr = gldx::ShaderProgram::CreateFromSource(
        gldx::shaders::kPbrVertex, gldx::shaders::kPbrFragment);
    if (!pbr) {
        std::fprintf(stderr, "[game] PBR shader: %s\n", pbr.error().c_str());
        valid_ = false;
        return;
    }
    pbr_.emplace(std::move(*pbr));
    pbr_->Use();
    pbr_->SetBlockBinding("LightingBlock", gldx::LightBuffer::kBinding);
    pbr_->SetBlockBinding("ShadowBlock", gldx::CascadedShadowMap::kShadowBinding);
    pbr_->Set("uShadowMap", static_cast<int>(gldx::texunit::shadowArray));
    pbr_->Set("uIrradiance", static_cast<int>(gldx::texunit::irradiance));
    pbr_->Set("uPrefilter", static_cast<int>(gldx::texunit::prefilter));
    pbr_->Set("uBrdfLut", static_cast<int>(gldx::texunit::brdfLut));

    if (!skybox_.Init()) {
        std::fprintf(stderr, "[game] skybox initialization failed\n");
        valid_ = false;
        return;
    }
    if (options_.ibl && (!LoadSkyTexture(SceneTime::Day) || !environment_.GenerateFromEquirect(skyImage_))) {
        if (!environment_.Generate(lightSetup_.sun.direction, 128, 16, 128)) {
            std::fprintf(stderr, "[game] sky/environment initialization failed\n");
            valid_ = false;
            return;
        }
    }
    if (!post_.Init() || !sprite_.Init()) {
        std::fprintf(stderr, "[game] post/sprite initialization failed\n");
        valid_ = false;
        return;
    }
    post_.SetExposure(1.0f);
    lights_.Init();
    white_.Upload(WhitePixel());
    if (auto loadedFont = font_.LoadSystem(48.0f, kGameTextManifest); !loadedFont) {
        std::fprintf(stderr, "[game] HUD font disabled: %s\n", loadedFont.error().c_str());
    }
    if (!menu_.Init()) {
        // A machine without any system font must still run the 3D scene. The
        // menu text is unavailable, so continue straight into the game instead
        // of aborting the whole application.
        std::fprintf(stderr,
            "[game] menu initialization failed (no usable system font); "
            "continuing without menu text\n");
        options_.forceMenu = false;
    }
    if (!world_.Build(options_.seed, white_) || !zombies_.Init()) {
        valid_ = false;
        return;
    }
    character_.SetSpawn(glm::vec2(options_.spawnX, options_.spawnZ));

    if (options_.shadows) {
        renderer_.AddPass(std::make_unique<gldx::ShadowPass>());
        renderer_.AddPass(std::make_unique<WorldShadowPass>(world_, *instanceDepth_));
        renderer_.AddPass(std::make_unique<CharacterDepthPass>(character_));
        renderer_.AddPass(std::make_unique<ZombieDepthPass>(zombies_));
    }
    // The lamp depth cube has its own switch, so its pass is registered even
    // when --off shadows disables the cascades; Execute() early-outs when the
    // shadow is inactive.
    if (options_.pointShadow) {
        auto pointShadow = std::make_unique<PointShadowPass>(
            pointShadow_, *pointMeshDepth_, *pointInstancedDepth_,
            world_, character_, zombies_);
        pointShadowPass_ = pointShadow.get();
        renderer_.AddPass(std::move(pointShadow));
    }
    if (options_.pipeline == RenderPipeline::Hybrid) {
        auto deferred = std::make_unique<DeferredScenePass>(world_, environment_, options_.ssao);
        if (!deferred->Init()) valid_ = false;
        deferred_ = deferred.get();
        renderer_.AddPass(std::move(deferred));
    } else {
        auto scenePass = std::make_unique<ScenePass>();
        if (!scenePass->ready()) valid_ = false;
        renderer_.AddPass(std::move(scenePass));
        renderer_.AddPass(std::make_unique<WorldPass>(world_));
    }
    renderer_.AddPass(std::make_unique<gldx::SkyboxPass>());
    auto characterPass = std::make_unique<CharacterPass>(character_, shading_);
    characterPass->SetHybrid(options_.pipeline == RenderPipeline::Hybrid);
    if (!characterPass->ready()) valid_ = false;
    renderer_.AddPass(std::move(characterPass));
    auto slash = std::make_unique<SlashEffect>();
    slash_ = slash.get();
    if (!slash->Init()) valid_ = false;
    renderer_.AddPass(std::move(slash));
    auto zombiePass = std::make_unique<ZombiePass>(zombies_, shading_);
    if (!zombiePass->ready()) valid_ = false;
    renderer_.AddPass(std::move(zombiePass));

    auto waterPass = std::make_unique<Water>(shading_);
    water_ = waterPass.get();
    if (!waterPass->Init(world_.terrain(), environment_)) valid_ = false;
    waterPass->SetEnabled(options_.water);
    renderer_.AddPass(std::move(waterPass));
    auto weather = std::make_unique<WeatherPass>();
    weatherPass_ = weather.get();
    if (!weather->Init()) {
        std::fprintf(stderr, "[game] weather initialization failed\n");
        valid_ = false;
        return;
    }
    weatherPass_->SetWeather(weatherType_);
    renderer_.AddPass(std::move(weather));
    renderer_.AddPass(std::make_unique<gldx::PostProcessPass>());
    renderer_.AddPass(std::make_unique<ZombieOverlayPass>(zombies_));
    renderer_.AddPass(std::make_unique<GameHudPass>(telemetry_));
    renderer_.AddPass(std::make_unique<PlayerVitalsPass>(telemetry_));
    renderer_.AddPass(std::make_unique<MenuPass>(menu_, menuState_));

    character_.WaitAndUpload();
    ResetGame();
    if (!options_.action.empty()) character_.ForceAction(options_.action);
    telemetry_.model = character_.status();
    telemetry_.trees = world_.treeCount();
    telemetry_.rocks = world_.rockCount();
    SetScreen(options_.forceMenu || !options_.scripted ? Screen::MainMenu : Screen::Playing);
}

GameApp::~GameApp() {
    window_.OnFrame({});
    audio_.Shutdown();
}

void GameApp::ApplyShadowQuality(ShadowQuality quality) {
    const ShadowQualityPreset preset = ShadowPreset(quality);
    shadowMap_.SetQuality(preset.penumbra, preset.biasScale);
    // --shadow-size pins the resolution for the whole session, so switching
    // quality at runtime changes only the kernel, never the map size.
    const int resolution = options_.shadowResolution > 0
        ? options_.shadowResolution : preset.resolution;
    std::fprintf(stderr, "[game] shadow quality=%s penumbra=%.1f texels bias=%.2f res=%d\n",
                 ShadowQualityName(quality), preset.penumbra, preset.biasScale, resolution);
    // A different resolution needs a new depth array, so rebuild it once.
    if (options_.shadows && shadowMap_.valid() && shadowMap_.resolution() != resolution) {
        shadowMap_.Init(resolution);
        std::fprintf(stderr, "[game] shadow map resolution = %d\n", resolution);
    }
}

void GameApp::ToggleMap() {
    if (map_) {
        CloseMap();
        return;
    }
    if (menu_.screen() != Screen::Playing && menu_.screen() != Screen::Paused) return;
    mapReturnScreen_ = menu_.screen();
    if (menu_.screen() == Screen::Playing) SetScreen(Screen::Paused);
    // Release the main window before creating and focusing the map. This is a
    // native GLFW transition, not only the Input boolean used by gameplay.
    window_.SetCursorCaptured(false);
    window_.SetCursorVisible(true);
    MapWindow::Callbacks callbacks;
    callbacks.onTeleport = [this](glm::vec2 anchor) { TeleportToAnchor(anchor); };
    callbacks.onClose = [this] { CloseMap(); };
    map_ = std::make_unique<MapWindow>(world_, character_, zombies_, std::move(callbacks));
    glfwMakeContextCurrent(window_.Handle());
    map_->Focus();
}

void GameApp::CloseMap() {
    if (!map_) return;
    map_.reset();
    glfwMakeContextCurrent(window_.Handle());
    window_.Focus();
    if (mapReturnScreen_ == Screen::Playing && menu_.screen() == Screen::Paused)
        SetScreen(Screen::Playing);
    window_.SetCursorCaptured(menu_.screen() == Screen::Playing && !options_.scripted);
    window_.SetCursorVisible(menu_.screen() != Screen::Playing || options_.scripted);
}

void GameApp::TeleportToAnchor(glm::vec2 anchor) {
    if (!map_) return;
    const glm::vec3 safe = world_.FindSafeSpawn(anchor, 0.34f);
    // The map callback runs with the map's GL context current. Restore the
    // scene context before rebuilding terrain and instanced GPU resources.
    CloseMap();
    character_.ResetForNewGame(safe);
    world_.SetFocus(anchor);
    spawnInvulnerability_ = 5.0f;
    if (std::getenv("GLDX_GAME_TRACE"))
        std::fprintf(stderr, "[map] teleport to %.2f %.2f %.2f\n", safe.x, safe.y, safe.z);
}

void GameApp::SetScreen(Screen screen) {
    const Screen previous = menu_.screen();
    if (previous == Screen::Playing && screen != Screen::Playing) {
        nonPlayingStartedAt_ = latestFrameTime_;
    } else if (previous != Screen::Playing && screen == Screen::Playing
               && nonPlayingStartedAt_ >= 0.0) {
        // Menus and settings freeze simulation. Shift the run epoch by the
        // paused interval so resuming cannot fast-forward through it.
        runStartedAt_ += std::max(0.0, latestFrameTime_ - nonPlayingStartedAt_);
        nonPlayingStartedAt_ = -1.0;
    }
    if (std::getenv("GLDX_GAME_TRACE"))
        std::fprintf(stderr, "[trace] screen %d -> %d\n",
                     static_cast<int>(previous), static_cast<int>(screen));
    menu_.SetScreen(screen);
    input_.SetCaptured(screen == Screen::Playing && !options_.scripted);
    audio_.StartMusic(screen == Screen::Playing ? EnvironmentMusic() : "menu");
    UpdateMenuState();
}

void GameApp::ResetGame() {
    const glm::vec3 spawn = world_.FindSafeSpawn(
        glm::vec2(options_.spawnX, options_.spawnZ), 0.34f);
    if (std::getenv("GLDX_GAME_TRACE")) {
        std::fprintf(stderr,
            "[trace] reset spawn=(%.3f, %.3f, %.3f) runStartedAt=%.3f latest=%.3f\n",
            spawn.x, spawn.y, spawn.z, runStartedAt_, latestFrameTime_);
    }
    health_ = 100;
    spawnInvulnerability_ = 5.0f;
    regenCooldown_ = 0.0f;
    regenAccumulator_ = 0.0f;
    experience_ = 0;
    lastExperienceKillCount_ = 0;
    spawnCooldown_ = 0.0f;
    spawnSerial_ = 0;
    wasSwimming_ = false;
    swimSfxClock_ = 0.0f;
    damageFlash_ = 0.0f;
    simTime_ = 0.0;
    weatherTime_ = 0.0;
    runStartedAt_ = latestFrameTime_;
    nonPlayingStartedAt_ = -1.0;
    if (std::getenv("GLDX_GAME_TRACE"))
        std::fprintf(stderr, "[trace] reset complete sim=%.3f run=%.3f\n", simTime_, runStartedAt_);
    world_.Reset();
    if (slash_) slash_->Reset();
    character_.ResetForNewGame(spawn);
    zombies_.Reset(options_.seed);
    telemetry_.hits = 0;
    UpdateMenuState();
}

int GameApp::MonsterCapForXP() const noexcept {
    return std::min(options_.monsterCap, 3 + experience_ / 20);
}

void GameApp::DamagePlayer(int amount, bool force) {
    if (amount <= 0 || health_ <= 0 || (!force && spawnInvulnerability_ > 0.0f)) return;
    if (std::getenv("GLDX_GAME_TRACE")) {
        float nearest = 1.0e9f;
        for (const auto& zombie : zombies_.DebugStates()) {
            if (zombie.alive) nearest = std::min(nearest, glm::distance(zombie.position, character_.position()));
        }
        std::fprintf(stderr,
            "[trace] damage amount=%d hp=%d->%d sim=%.3f app=%.3f run=%.3f grace=%.3f pos=(%.3f,%.3f,%.3f) nearest=%.3f\n",
            amount, health_, std::max(0, health_ - amount), simTime_, latestFrameTime_,
            runStartedAt_, spawnInvulnerability_, character_.position().x,
            character_.position().y, character_.position().z, nearest);
    }
    health_ = std::max(0, health_ - amount);
    regenCooldown_ = options_.regenDelay;
    regenAccumulator_ = 0.0f;
    damageFlash_ = 1.0f;
    audio_.Play(Sound::Hurt);
    if (health_ == 0) {
        audio_.Play(Sound::Defeat);
        SetScreen(Screen::Defeat);
    }
}

void GameApp::HandleEscape() {
    switch (menu_.screen()) {
        case Screen::Playing: SetScreen(Screen::Paused); break;
        case Screen::Paused: SetScreen(Screen::Playing); break;
        case Screen::Settings:
        case Screen::Bindings: SetScreen(bindingsReturn_); break;
        case Screen::Victory:
        case Screen::Defeat: SetScreen(Screen::MainMenu); break;
        case Screen::MainMenu: window_.Close(); break;
        default: break;
    }
}

void GameApp::HandleMenuAction(MenuAction action) {
    audio_.Play(Sound::UiClick);
    auto adjust = [](float value, float delta, float lo, float hi) {
        return std::clamp(value + delta, lo, hi);
    };
    switch (action) {
        case MenuAction::Start:
        case MenuAction::Restart: ResetGame(); SetScreen(Screen::Playing); break;
        case MenuAction::Resume: SetScreen(Screen::Playing); break;
        case MenuAction::MainMenu: SetScreen(Screen::MainMenu); break;
        case MenuAction::Quit: window_.Close(); break;
        case MenuAction::OpenSettings:
            settingsReturn_ = menu_.screen();
            SetScreen(Screen::Settings);
            break;
        case MenuAction::OpenBindings:
            bindingsReturn_ = menu_.screen();
            SetScreen(Screen::Bindings);
            break;
        case MenuAction::Back:
            if (menu_.screen() == Screen::Bindings) SetScreen(bindingsReturn_);
            else SetScreen(settingsReturn_);
            break;
        case MenuAction::ToggleBloom: options_.bloom = !options_.bloom; break;
        case MenuAction::ToggleSSAO: options_.ssao = !options_.ssao; break;
        case MenuAction::CycleScene: {
            scene_ = static_cast<SceneTime>((static_cast<int>(scene_) + 1) % 3);
            break;
        }
        case MenuAction::CycleWeather: {
            weatherType_ = static_cast<WeatherType>((static_cast<int>(weatherType_) + 1) % 3);
            if (weatherPass_) weatherPass_->SetWeather(weatherType_);
            break;
        }
        case MenuAction::CycleRenderScale: {
            const float levels[] = {1.0f, 0.85f, 0.75f, 0.60f};
            int index = 0;
            for (int i = 0; i < 4; ++i)
                if (std::abs(options_.renderScale - levels[i]) < 0.01f) index = i;
            options_.renderScale = levels[(index + 1) % 4];
            break;
        }
        case MenuAction::CycleShadowQuality: {
            shadowQuality_ = static_cast<ShadowQuality>(
                (static_cast<int>(shadowQuality_) + 1) % 3);
            ApplyShadowQuality(shadowQuality_);
            std::fprintf(stderr, "[game] shadow quality = %s\n",
                         ShadowQualityName(shadowQuality_));
            break;
        }
        case MenuAction::CycleShading: {
            const int next = (ShadingIndex(globalShading_) + 1) % 3;
            globalShading_ = static_cast<ShadingMode>(next);
            SetAllModes(shading_, globalShading_);
            std::fprintf(stderr, "[game] shading all = %s\n", ShadingModeName(globalShading_));
            break;
        }
        case MenuAction::ToggleFxaa: options_.fxaa = !options_.fxaa; break;
        case MenuAction::ToggleAnime: options_.anime = !options_.anime; break;
        case MenuAction::ToggleOutline: options_.outline = !options_.outline; break;
        case MenuAction::ToggleVitals: input_.showVitals = !input_.showVitals; break;
        case MenuAction::ToggleDebug: input_.showDebug = !input_.showDebug; break;
        case MenuAction::MasterDown:
        case MenuAction::MasterUp: {
            const float delta = action == MenuAction::MasterDown ? -0.1f : 0.1f;
            audio_.SetMasterVolume(adjust(audio_.masterVolume(), delta, 0.0f, 1.0f));
            break;
        }
        case MenuAction::MusicDown:
        case MenuAction::MusicUp: {
            const float delta = action == MenuAction::MusicDown ? -0.1f : 0.1f;
            audio_.SetMusicVolume(adjust(audio_.musicVolume(), delta, 0.0f, 1.0f));
            break;
        }
        case MenuAction::SfxDown:
        case MenuAction::SfxUp: {
            const float delta = action == MenuAction::SfxDown ? -0.1f : 0.1f;
            audio_.SetSfxVolume(adjust(audio_.sfxVolume(), delta, 0.0f, 1.0f));
            break;
        }
        case MenuAction::SensitivityDown:
        case MenuAction::SensitivityUp: {
            const float delta = action == MenuAction::SensitivityDown ? -0.25f : 0.25f;
            input_.sensitivity = adjust(input_.sensitivity, delta, 0.25f, 3.0f);
            break;
        }
        case MenuAction::RegenRateDown:
        case MenuAction::RegenRateUp: {
            const float delta = action == MenuAction::RegenRateDown ? -0.5f : 0.5f;
            options_.regenRate = adjust(options_.regenRate, delta, 0.0f, 20.0f);
            break;
        }
        case MenuAction::RegenCapDown:
        case MenuAction::RegenCapUp: {
            const float delta = action == MenuAction::RegenCapDown ? -5.0f : 5.0f;
            options_.regenCap = adjust(options_.regenCap, delta, 0.0f, 100.0f);
            break;
        }
        case MenuAction::SpawnIntervalDown:
        case MenuAction::SpawnIntervalUp: {
            const float delta = action == MenuAction::SpawnIntervalUp ? 0.5f : -0.5f;
            options_.spawnInterval = adjust(options_.spawnInterval, delta, 0.5f, 30.0f);
            break;
        }
        case MenuAction::MonsterCapDown:
        case MenuAction::MonsterCapUp: {
            const float delta = action == MenuAction::MonsterCapUp ? 1.0f : -1.0f;
            options_.monsterCap = static_cast<int>(adjust(static_cast<float>(options_.monsterCap), delta, 1.0f, 64.0f));
            break;
        }
        default: break;
    }
    UpdateMenuState();
}

void GameApp::HandleCommand(int command) {
    switch (command) {
        case 20: if (menu_.screen() != Screen::Playing) HandleMenuAction(MenuAction::Start); break;
        case 21:
            if (menu_.screen() == Screen::Playing) SetScreen(Screen::Paused);
            else if (menu_.screen() == Screen::Paused) SetScreen(Screen::Playing);
            break;
        case 22: HandleMenuAction(MenuAction::OpenSettings); break;
        case 23: HandleMenuAction(MenuAction::Back); break;
        case 24: DamagePlayer(health_, true); break;
        case 25:
            zombies_.DebugKillAll();
            break;
        case 26: DamagePlayer(25, true); break;
        case 27: HandleMenuAction(MenuAction::Restart); break;
        case 28: HandleMenuAction(MenuAction::MainMenu); break;
        case 29: HandleMenuAction(MenuAction::ToggleBloom); break;
        case 30: HandleMenuAction(MenuAction::ToggleSSAO); break;
        case 31: HandleMenuAction(MenuAction::ToggleFxaa); break;
        case 36: HandleMenuAction(MenuAction::ToggleVitals); break;
        case 37: HandleMenuAction(MenuAction::ToggleDebug); break;
        case 38: HandleMenuAction(MenuAction::CycleShading); break;
        case 39: HandleMenuAction(MenuAction::CycleRenderScale); break;
        case 40: HandleMenuAction(MenuAction::OpenBindings); break;
        case 41: menu_.CycleBindingKey(1); break;
        case 42: menu_.CycleBindingKey(-1); break;
        case 43: menu_.HandleKey(gldx::win::Key::Enter, gldx::win::KeyAction::Press); break;
        case 44: menu_.HandleKey(gldx::win::Key::K, gldx::win::KeyAction::Press); break;
        case 45: menu_.HandleKey(gldx::win::Key::Space, gldx::win::KeyAction::Press); break;
        case 46: HandleMenuAction(MenuAction::CycleScene); break;
        case 47: HandleMenuAction(MenuAction::CycleWeather); break;
        case 48:
            if (menu_.screen() == Screen::Bindings) menu_.CycleBindingKey(1);
            break;
        case 49:
            if (menu_.screen() == Screen::Bindings) menu_.CycleBindingKey(-1);
            break;
        case 60: {
            using gldx::win::Key;
            using gldx::win::KeyAction;
            for (int i = 0; i < 8; ++i) menu_.ScrollSettings(1);
            menu_.HandleClick({700.0, 350.0}, {1280.0, 720.0}, 2560, 1440);
            menu_.HandleKey(Key::Backspace, KeyAction::Press);
            menu_.HandleKey(Key::Backspace, KeyAction::Press);
            menu_.HandleChar('2');
            menu_.HandleChar('0');
            menu_.HandleKey(Key::Enter, KeyAction::Press);
            if (std::getenv("GLDX_GAME_TRACE"))
                std::fprintf(stderr, "[trace] valid text cap=%d\n", options_.monsterCap);
            break;
        }
        case 62:
            for (int i = 0; i < 20; ++i) menu_.ScrollSettings(1);
            break;
        case 63:
            menu_.ScrollSettings(-1);
            break;
        case 64: ToggleMap(); break;
        case 65: CloseMap(); break;
        case 66: if (map_) map_->ActivateAnchor(0); break;
        case 67: if (map_) (void)map_->CaptureScreenshot("/tmp/island-map.png"); break;
        case 68:
            menu_.HandleKey(gldx::win::Key::Right, gldx::win::KeyAction::Press);
            menu_.CycleBindingKey(1);
            break;
        case 70: if (map_) (void)map_->ClickAt({860.0f, 40.0f}); break;
        case 71: (void)menu_.HandleClick({640.0, 590.0}, {1280.0, 720.0}, 2560, 1440); break;
        case 72:
            (void)menu_.HandleClick({1190.0, 400.0}, {1280.0, 720.0}, 2560, 1440);
            menu_.HandleCursor({1190.0, 520.0}, {1280.0, 720.0}, 2560, 1440);
            menu_.EndSliderDrag();
            break;
        case 69:
            HandleMenuAction(MenuAction::Back);
            HandleMenuAction(MenuAction::Back);
            break;
        case 61: {
            using gldx::win::Key;
            using gldx::win::KeyAction;
            for (int i = 0; i < 8; ++i) menu_.ScrollSettings(1);
            menu_.HandleClick({700.0, 350.0}, {1280.0, 720.0}, 2560, 1440);
            menu_.HandleKey(Key::Backspace, KeyAction::Press);
            menu_.HandleKey(Key::Backspace, KeyAction::Press);
            menu_.HandleChar('1');
            menu_.HandleChar('2');
            menu_.HandleChar('x'); // ignored
            menu_.HandleChar('.');
            menu_.HandleKey(Key::Enter, KeyAction::Press); // integer decimal is invalid
            if (std::getenv("GLDX_GAME_TRACE"))
                std::fprintf(stderr, "[trace] invalid text cap=%d\n", options_.monsterCap);
            break;
        }
        case 32:
            DamagePlayer(health_, true);
            HandleMenuAction(MenuAction::Restart);
            break;
        default: break;
    }
}

void GameApp::UpdateMenuState() {
    menuState_.bloom = options_.bloom;
    menuState_.ssao = options_.ssao;
    menuState_.fxaa = options_.fxaa;
    menuState_.anime = options_.anime;
    menuState_.outline = options_.outline;
    menuState_.showVitals = input_.showVitals;
    menuState_.showDebug = input_.showDebug;
    menuState_.shading = ShadingIndex(globalShading_);
    menuState_.shadowQuality = static_cast<int>(shadowQuality_);
    menuState_.renderScale = options_.renderScale;
    menuState_.scene = static_cast<int>(scene_);
    menuState_.weather = static_cast<int>(weatherType_);
    menuState_.master = audio_.masterVolume();
    menuState_.music = audio_.musicVolume();
    menuState_.sfx = audio_.sfxVolume();
    menuState_.sensitivity = input_.sensitivity;
    menuState_.regenRate = options_.regenRate;
    menuState_.regenCap = options_.regenCap;
    menuState_.regenDelay = options_.regenDelay;
    menuState_.kills = zombies_.killCount();
    menuState_.totalEnemies = zombies_.aliveCount();
    menuState_.experience = experience_;
    menuState_.aliveEnemies = zombies_.aliveCount();
    menuState_.monsterCap = options_.monsterCap;
    menuState_.spawnInterval = options_.spawnInterval;
    menuState_.health = health_;
    menuState_.elapsed = simTime_;
}

void GameApp::UpdateFixed(float dt, const CharacterIntent& intent) {
    if (std::getenv("GLDX_GAME_TRACE") && simTime_ < dt * 1.5f)
        std::fprintf(stderr, "[trace] first fixed sim=%.3f app=%.3f run=%.3f grace=%.3f\n",
                     simTime_, latestFrameTime_, runStartedAt_, spawnInvulnerability_);
    simTime_ += dt;
    spawnInvulnerability_ = std::max(0.0f, spawnInvulnerability_ - dt);
    damageFlash_ = std::max(0.0f, damageFlash_ - dt * 3.0f);
    regenCooldown_ = std::max(0.0f, regenCooldown_ - dt);
    if (regenCooldown_ <= 0.0f && health_ > 0 && health_ < options_.regenCap
        && options_.regenRate > 0.0f) {
        regenAccumulator_ += options_.regenRate * dt;
        const int amount = static_cast<int>(regenAccumulator_);
        if (amount > 0) {
            health_ = std::min(options_.regenCap, static_cast<float>(health_ + amount));
            regenAccumulator_ -= static_cast<float>(amount);
        }
    }
    glm::vec3 attackDirection(0.0f, 0.0f, -1.0f);
    if (intent.attackPressed) {
        attackDirection = input_.camera().target() - input_.camera().eye();
        attackDirection.y = std::clamp(attackDirection.y, -0.75f, 0.75f);
        if (glm::dot(attackDirection, attackDirection) > 1.0e-8f)
            attackDirection = glm::normalize(attackDirection);
        character_.AimAt(attackDirection);
        if (std::getenv("GLDX_GAME_TRACE")) {
            const auto& orbit = input_.camera();
            std::fprintf(stderr,
                "[trace] orbit yaw=%.3f pitch=%.3f eye=(%.3f,%.3f,%.3f) target=(%.3f,%.3f,%.3f)\n",
                orbit.yaw(), orbit.pitch(), orbit.eye().x, orbit.eye().y, orbit.eye().z,
                orbit.target().x, orbit.target().y, orbit.target().z);
        }
        if (std::getenv("GLDX_GAME_TRACE")) {
            std::fprintf(stderr,
                "[trace] attack direction=(%.3f,%.3f,%.3f) character forward=(%.3f,%.3f,%.3f)\n",
                attackDirection.x, attackDirection.y, attackDirection.z,
                character_.forward().x, character_.forward().y, character_.forward().z);
        }
        audio_.Play(Sound::Attack);
    }
    character_.Update(world_, intent, dt, simTime_);
    if (intent.attackPressed && slash_)
        slash_->Trigger(character_.position(), attackDirection);

    const bool swimming = character_.swimming();
    if (swimming != wasSwimming_) {
        audio_.Play(swimming ? Sound::SplashEnter : Sound::SplashExit);
        wasSwimming_ = swimming;
        swimSfxClock_ = 0.0f;
    }
    if (swimming && glm::length(intent.move) > 0.05f) {
        swimSfxClock_ += dt;
        if (swimSfxClock_ >= 1.1f) {
            audio_.Play(Sound::SwimStroke);
            swimSfxClock_ = 0.0f;
        }
    } else {
        swimSfxClock_ = 0.0f;
    }

    const SlashHit hit = slash_ ? slash_->Update(dt, zombies_, world_) : SlashHit{};
    if (hit.enemy || hit.target) audio_.Play(Sound::Hit);
    const int kills = zombies_.killCount();
    if (kills > lastExperienceKillCount_) {
        experience_ += 10 * (kills - lastExperienceKillCount_);
        lastExperienceKillCount_ = kills;
        audio_.Play(Sound::EnemyDown);
    }
    if (hit.target) std::fprintf(stderr, "[game] target hit %d\n", world_.hitCount());
    zombies_.Update(world_, character_, dt, simTime_);
    world_.Update(dt, simTime_);
    zombies_.DespawnFar(character_.position(), options_.spawnRadius * 3.0f);
    spawnCooldown_ = std::max(0.0f, spawnCooldown_ - dt);
    if (zombies_.aliveCount() < MonsterCapForXP() && spawnCooldown_ <= 0.0f) {
        const std::uint32_t spawnSeed = options_.seed + spawnSerial_++ * 0x9e3779b9u;
        const bool spawned = zombies_.SpawnOne(world_, character_.position(), spawnSeed,
                                               options_.spawnRadius);
        spawnCooldown_ = spawned ? options_.spawnInterval : 0.5f;
        if (spawned && std::getenv("GLDX_GAME_TRACE")) {
            std::fprintf(stderr, "[trace] xp=%d alive=%d cap=%d next=%.2fs\n",
                         experience_, zombies_.aliveCount(), MonsterCapForXP(), spawnCooldown_);
        }
    }
}

void GameApp::UpdateCamera(int fbWidth, int fbHeight) {
    auto& orbit = input_.camera();
    const glm::vec3 target = character_.position()
        + glm::vec3(0.0f, character_.swimming() ? 0.55f : 1.05f, 0.0f);
    orbit.SetTarget(target);
    const float aspect = fbHeight > 0 ? static_cast<float>(fbWidth) / fbHeight : 1.0f;
    orbit.Apply(48.0f, aspect, 0.08f, 220.0f);

    auto& camera = orbit.camera();
    glm::vec3 eye = camera.Position();
    const float clearance = world_.terrain().HeightAt(eye.x, eye.z) + 0.28f;
    if (eye.y < clearance) {
        eye.y = clearance;
        camera.LookAt(eye, target, glm::vec3(0.0f, 1.0f, 0.0f));
    }
    if (camera.Position().y < Terrain::kWaterLevel) {
        lightSetup_.fogColor = glm::vec3(0.018f, 0.13f, 0.16f);
        lightSetup_.fogStart = 0.8f;
        lightSetup_.fogEnd = 20.0f;
    } else {
        lightSetup_.fogColor = glm::vec3(0.34f, 0.48f, 0.62f);
        lightSetup_.fogStart = 48.0f;
        lightSetup_.fogEnd = 118.0f;
    }
}

bool GameApp::LoadSkyTexture(SceneTime scene) {
    // ASCII-only file names keep the loader working on Windows, where a
    // narrow ANSI code page cannot address the original Chinese names.
    const char* filename = "skybox_day.png";
    if (scene == SceneTime::Sunset)
        filename = "skybox_sunset.png";
    else if (scene == SceneTime::Night)
        filename = "skybox_night.png";
    const std::string path = std::string("src/assets/skybox/") + filename;
    auto image = gldx::LoadImageToDesc(path, 4);
    if (!image) {
        std::fprintf(stderr, "[game] sky image unavailable: %s (%s)\n",
                     path.c_str(), image.error().c_str());
        return false;
    }
    image->srgb = true; // decode the PNG into linear light before ACES + gamma
    skyImage_.Upload(*image);
    if (std::getenv("GLDX_GAME_TRACE"))
        std::fprintf(stderr, "[trace] sky image %s\n", path.c_str());
    return skyImage_.valid();
}

const char* GameApp::EnvironmentMusic() const noexcept {
    if (weatherType_ == WeatherType::Rain) return "rain";
    if (weatherType_ == WeatherType::Snow) return "snow";
    return scene_ == SceneTime::Night ? "wind" : "island";
}

void GameApp::UpdateEnvironment() {
    switch (scene_) {
        case SceneTime::Day:
            lightSetup_.sun.direction = glm::normalize(glm::vec3(0.42f, -1.0f, 0.28f));
            lightSetup_.sun.color = glm::vec3(1.0f, 0.84f, 0.78f);
            lightSetup_.sun.intensity = 3.1f;
            lightSetup_.ambient = glm::vec3(0.20f, 0.20f, 0.32f);
            lightSetup_.fogColor = glm::vec3(0.44f, 0.48f, 0.70f);
            lightSetup_.fogStart = 48.0f;
            lightSetup_.fogEnd = 118.0f;
            break;
        case SceneTime::Sunset:
            lightSetup_.sun.direction = glm::normalize(glm::vec3(0.72f, -0.48f, 0.24f));
            lightSetup_.sun.color = glm::vec3(1.0f, 0.48f, 0.38f);
            lightSetup_.sun.intensity = 1.8f;
            lightSetup_.ambient = glm::vec3(0.16f, 0.16f, 0.22f);
            lightSetup_.fogColor = glm::vec3(0.46f, 0.30f, 0.52f);
            lightSetup_.fogStart = 34.0f;
            lightSetup_.fogEnd = 104.0f;
            break;
        case SceneTime::Night:
            lightSetup_.sun.direction = glm::normalize(glm::vec3(-0.25f, -0.85f, 0.15f));
            // A brighter cool key light keeps the moon shadow readable at
            // night; the street lamps add the warm fill on top of it.
            lightSetup_.sun.color = glm::vec3(0.46f, 0.60f, 0.98f);
            lightSetup_.sun.intensity = 1.15f;
            lightSetup_.ambient = glm::vec3(0.07f, 0.09f, 0.20f);
            lightSetup_.fogColor = glm::vec3(0.05f, 0.07f, 0.18f);
            lightSetup_.fogStart = 24.0f;
            lightSetup_.fogEnd = 92.0f;
            break;
        default: break;
    }
    if (weatherType_ == WeatherType::Rain) {
        lightSetup_.fogColor = glm::mix(lightSetup_.fogColor, glm::vec3(0.24f, 0.32f, 0.42f), 0.28f);
        lightSetup_.fogEnd *= 0.82f;
    } else if (weatherType_ == WeatherType::Snow) {
        lightSetup_.fogColor = glm::mix(lightSetup_.fogColor, glm::vec3(0.72f, 0.80f, 0.92f), 0.28f);
        lightSetup_.fogEnd *= 0.82f;
    }
    const auto& camera = input_.camera().camera();
    if (camera.Position().y < Terrain::kWaterLevel) {
        lightSetup_.fogColor = glm::vec3(0.018f, 0.13f, 0.16f);
        lightSetup_.fogStart = 0.8f;
        lightSetup_.fogEnd = 20.0f;
    }
    lightSetup_.points = world_.UpdateLamps(scene_ == SceneTime::Night
        ? LampMode::Night : (scene_ == SceneTime::Sunset ? LampMode::Dusk : LampMode::Off));
    if (menu_.screen() == Screen::Playing) audio_.StartMusic(EnvironmentMusic());
    if (scene_ != lastEnvironmentScene_ && std::getenv("GLDX_GAME_TRACE")) {
        std::fprintf(stderr, "[trace] scene=%d lamps=%zu range=%.1f intensity=%.1f\n",
                     static_cast<int>(scene_), lightSetup_.points.size(),
                     lightSetup_.points.empty() ? 0.0f : lightSetup_.points.front().range,
                     lightSetup_.points.empty() ? 0.0f : lightSetup_.points.front().intensity);
    }
    if (scene_ != lastEnvironmentScene_) {
        if (options_.ibl && (!LoadSkyTexture(scene_) || !environment_.GenerateFromEquirect(skyImage_))) {
            environment_.Generate(lightSetup_.sun.direction, 128, 16, 128);
        }
        lastEnvironmentScene_ = scene_;
    }
    // Pick the lamp closest to the CHARACTER, not to the camera, and rebuild its
    // six face matrices. Keying off the eye made the shadowed lamp change every
    // time the camera orbited: the pool the player stands in kept its lighting
    // but lost its shadow, and a lamp on the far side of the orbit took the cube
    // instead. Keying off the character makes the choice view-independent, which
    // is what "the lamp I am standing under" means.
    //
    // Only one lamp is shadowed per frame; the others keep plain falloff, which
    // keeps the six extra depth renders bounded. Daytime has no point lights at
    // all (LampMode::Off), so the pass early-outs and costs nothing.
    bool pointShadowActive = false;
    if (options_.pointShadow && !lightSetup_.points.empty()) {
        const glm::vec3 focus = character_.position();
        std::size_t nearest = 0;
        float nearestDistance = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i < lightSetup_.points.size(); ++i) {
            const float d = glm::distance(lightSetup_.points[i].position, focus);
            if (d < nearestDistance) {
                nearestDistance = d;
                nearest = i;
            }
        }
        // The cube only covers one lamp range, so a lamp further than that from
        // the player cannot shadow anything the player is looking at.
        if (nearestDistance <= 40.0f) {
            pointShadow_.Update(lightSetup_.points[nearest].position,
                                lightSetup_.points[nearest].range);
            pointShadowActive = true;
        }
    }
    if (!pointShadowActive) pointShadow_.Disable();
    // Static lamps plus moving casters: the cube only has to be rebuilt when the
    // lamp changes, when the casters have moved enough to matter, or when the
    // frame is being captured (so a --snapshot run never reads a stale cube).
    // Six face renders of the whole caster set are the expensive part of this
    // pass, and on a frozen frame they would all produce identical pixels.
    static glm::vec3 lastShadowLight{0.0f};
    static glm::vec3 lastShadowFocus{0.0f};
    const bool lightMoved = !pointShadowActive
        || glm::distance(lastShadowLight, pointShadow_.position()) > 1e-3f;
    const bool castersMoved = glm::distance(lastShadowFocus, character_.position()) > 0.02f;
    if (pointShadowActive) {
        lastShadowLight = pointShadow_.position();
        lastShadowFocus = character_.position();
    }
    pointShadow_.SetDirty(lightMoved || castersMoved
                          || options_.freezeAt > 0.0 || !options_.snapshot.empty());
    lights_.Update(lightSetup_, camera.Position());
}

void GameApp::OnFrame(gldx::win::FrameInfo& info) {
    static const bool profile = std::getenv("GLDX_PROFILE") != nullptr;
    const auto profileStart = profile ? std::chrono::steady_clock::now()
                                      : std::chrono::steady_clock::time_point{};
    constexpr double kStep = 1.0 / 120.0;
    latestFrameTime_ = static_cast<double>(info.time);
    // info.time belongs to App::Run, not to this run. ResetGame moves the
    // epoch, so starting/restarting never simulates the menu interval at once.
    // simTime_ is elapsed simulation time for this run, not App uptime.
    // Both menu time and pause time are excluded from the target.
    const double elapsed = std::max(0.0, latestFrameTime_ - runStartedAt_);
    const double targetTime = options_.freezeAt > 0.0
        ? std::min(elapsed, options_.freezeAt) : elapsed;

    // Stream terrain around the player before fixed-step collision and combat.
    world_.SetFocus({character_.position().x, character_.position().z});
    // Compute the real orbit eye/target before any fixed-step attack. Rendering
    // updates it again after simulation below.
    UpdateCamera(info.fbWidth, info.fbHeight);
    input_.PumpScripted(info.time);
    CharacterIntent intent = input_.ReadIntent(window_);
    bool consumeEdges = false;
    while (menu_.screen() == Screen::Playing && simTime_ + kStep <= targetTime + 1e-9) {
        UpdateFixed(static_cast<float>(kStep), intent);
        if (!consumeEdges) {
            input_.ClearActionEdges();
            intent.attackPressed = false;
            intent.jumpPressed = false;
            consumeEdges = true;
        }
    }
    if (menu_.screen() != Screen::Playing) input_.ClearActionEdges();

    world_.SetFocus({character_.position().x, character_.position().z});
    UpdateCamera(info.fbWidth, info.fbHeight);
    UpdateEnvironment();
    water_->SetFocus(world_.terrain(), {character_.position().x, character_.position().z});
    water_->SetTime(simTime_);
    water_->SetEnabled(options_.water);
    if (deferred_) deferred_->SetSsaoEnabled(options_.ssao);
    UpdateMenuState();

    auto& camera = input_.camera().camera();
    world_.ApplyShading();
    gldx::RenderFrame frame;
    frame.camera = &camera;
    frame.scene = &world_.scene();
    frame.viewProj = camera.ViewProjection();
    frame.post = &post_;
    frame.lights = &lights_;
    frame.pbr = pbr_ ? &*pbr_ : nullptr;
    frame.lightSetup = lightSetup_;
    frame.shadow.enabled = options_.shadows;
    frame.shadow.map = &shadowMap_;
    // Attached regardless of --off shadows: the lamp cube has its own path.
    frame.shadow.point = &pointShadow_;
    frame.shadow.depth = depth_ ? &*depth_ : nullptr;
    frame.shadow.sunToward = -lightSetup_.sun.direction;
    frame.sky.box = &skybox_;
    frame.sky.env = &environment_;
    frame.ibl.enabled = options_.ibl && environment_.valid();
    frame.msaaSamples = options_.msaaSamples;
    frame.useFxaa = options_.fxaa;
    frame.useBloom = options_.bloom;
    frame.bloomStrength = options_.bloomStrength;
    frame.bloomThreshold = options_.bloomThreshold;
    frame.bloomIterations = 1;
    post_.SetAnimeStrength(options_.anime ? options_.animeStrength : 0.0f);
    post_.SetOutlineStrength(options_.outline ? options_.outlineStrength : 0.0f);
    if (deferred_ && deferred_->ready()) {
        post_.SetOutlineDepth(&deferred_->depthTexture());
    } else {
        post_.SetOutlineDepth(&post_.hdrDepth());
    }
    frame.fbWidth = info.fbWidth;
    frame.fbHeight = info.fbHeight;
    frame.renderWidth = std::max(1, static_cast<int>(info.fbWidth * options_.renderScale));
    frame.renderHeight = std::max(1, static_cast<int>(info.fbHeight * options_.renderScale));
    frame.smoothedFps = info.smoothedFps;
    frame.overlay.sprite = &sprite_;
    frame.overlay.font = &font_;
    frame.overlay.white = &white_;

    telemetry_.shadingObject = ShadingObjectName(shading_.selected);
    telemetry_.shading = ShadingModeName(ModeFor(shading_, shading_.selected));
    telemetry_.shadingLines[0] = CompactShadingLine(shading_,
        {ShadingObject::Terrain, ShadingObject::Trees, ShadingObject::Rocks, ShadingObject::Target0});
    telemetry_.shadingLines[1] = CompactShadingLine(shading_,
        {ShadingObject::Target1, ShadingObject::Target2, ShadingObject::Character, ShadingObject::Water});
    telemetry_.shadingLines[2] = CompactShadingLine(shading_, {ShadingObject::Enemies});
    telemetry_.action = character_.actionName();
    telemetry_.model = character_.status();
    telemetry_.position = character_.position();
    telemetry_.ground = character_.groundHeight();
    telemetry_.waterDepth = character_.waterDepth();
    telemetry_.time = simTime_;
    telemetry_.fps = info.smoothedFps;
    telemetry_.pipeline = options_.pipeline == RenderPipeline::Hybrid ? "hybrid" : "forward";
    telemetry_.msaa = post_.samples();
    telemetry_.ssao = options_.ssao && options_.pipeline == RenderPipeline::Hybrid;
    telemetry_.fxaa = options_.fxaa;
    telemetry_.collisions = character_.collisionCount();
    telemetry_.hits = world_.hitCount();
    telemetry_.health = health_;
    telemetry_.kills = zombies_.killCount();
    telemetry_.experience = experience_;
    telemetry_.aliveEnemies = zombies_.aliveCount();
    telemetry_.monsterCap = MonsterCapForXP();
    telemetry_.damageFlash = damageFlash_;
    telemetry_.grounded = character_.grounded();
    telemetry_.swimming = character_.swimming();
    telemetry_.captured = input_.captured();
    telemetry_.showHud = input_.showHud && options_.showHud && menu_.screen() == Screen::Playing;
    telemetry_.showVitals = input_.showVitals;
    telemetry_.showDebug = input_.showDebug;
    // Every presented frame must be complete. Skipping a render but still
    // swapping the back buffer causes blank/old-frame flicker on some drivers.
    const float weatherDt = std::max(0.0f, static_cast<float>(simTime_ - weatherTime_));
    weatherTime_ = simTime_;
    weatherPass_->Update(weatherDt, camera.Position());
    renderer_.Render(frame);

    if (!options_.snapshot.empty() && !snapped_ && info.time >= options_.snapAt) {
        snapped_ = true;
        if (window_.CaptureScreenshot(options_.snapshot))
            std::fprintf(stderr, "[game] snapshot %s\n", options_.snapshot.c_str());
        else
            std::fprintf(stderr, "[game] snapshot failed: %s\n", options_.snapshot.c_str());
        window_.Close();
    }
    if (profile) {
        static int frames = 0;
        static double cpuMs = 0.0;
        cpuMs += std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - profileStart).count();
        const int profileEvery = std::getenv("GLDX_PROFILE_EVERY") ? 1 : 120;
        if (++frames == profileEvery) {
            std::fprintf(stderr, "[profile] frame cpu %.2f ms | wall dt %.2f ms | smoothed fps %.1f | screen %d\n",
                         cpuMs / frames, info.dt * 1000.0, info.smoothedFps, static_cast<int>(menu_.screen()));
            frames = 0;
            cpuMs = 0.0;
        }
    }
}

int GameApp::Run() {
    if (!valid_) return 1;
    window_.OnFrame([this](gldx::win::FrameInfo& info) { OnFrame(info); });
    const int result = gldx::win::App::Get().Run({options_.quitAfter});
    std::fprintf(stderr,
                 "[game] final action=%s pos=(%.3f, %.3f, %.3f) ground=%.3f water=%.3f collisions=%d hits=%d hp=%d kills=%d/%d\n",
                 telemetry_.action.c_str(), telemetry_.position.x, telemetry_.position.y,
                 telemetry_.position.z, telemetry_.ground, telemetry_.waterDepth,
                 telemetry_.collisions, telemetry_.hits, health_, zombies_.killCount(), zombies_.totalCount());
    if (std::getenv("GLDX_GAME_TRACE"))
        std::fprintf(stderr, "[trace] final sim=%.3f app=%.3f run=%.3f\n",
                     simTime_, latestFrameTime_, runStartedAt_);
    return result;
}

} // namespace game
