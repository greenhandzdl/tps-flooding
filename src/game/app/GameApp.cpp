#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>

#include <glm/glm.hpp>

import gldx;
import gldxwin;
import gldxcli;

#include "game/app/GameApp.h"
#include "game/character/CharacterPass.h"
#include "game/render/DeferredScenePass.h"
#include "game/render/ScenePass.h"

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
    shading_.selected = options_.shadingObject;
    input_.onShadingMode = [this](ShadingMode mode) {
        SetModeFor(shading_, shading_.selected, mode);
        std::fprintf(stderr, "[game] shading %s = %s\n",
                     ShadingObjectName(shading_.selected), ShadingModeName(mode));
    };
    input_.onShadingAll = [this](ShadingMode mode) {
        SetAllModes(shading_, mode);
        std::fprintf(stderr, "[game] shading all = %s\n", ShadingModeName(mode));
    };
    input_.onNextObject = [this] {
        shading_.selected = NextShadingObject(shading_.selected);
        std::fprintf(stderr, "[game] shading object %s (%s)\n",
                     ShadingObjectName(shading_.selected),
                     ShadingModeName(ModeFor(shading_, shading_.selected)));
    };
    world_.SetShadingState(shading_);
    input_.showHud = options_.showHud;
    input_.camera().SetYawPitch(options_.yaw, options_.pitch);
    input_.camera().SetDistance(options_.distance);

    // Stage A starts first. Environment and procedural world creation give the
    // worker time to decode before Stage B waits for the result below.
    character_.StartLoad(options_.model);

    lightSetup_.sun.direction = glm::normalize(glm::vec3(0.42f, -1.0f, 0.28f));
    lightSetup_.sun.color = glm::vec3(1.0f, 0.91f, 0.76f);
    lightSetup_.sun.intensity = 3.1f;
    lightSetup_.ambient = glm::vec3(0.18f, 0.22f, 0.28f);
    lightSetup_.fogColor = glm::vec3(0.34f, 0.48f, 0.62f);
    lightSetup_.fogStart = 48.0f;
    lightSetup_.fogEnd = 118.0f;

    renderer_.Init();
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
    pbr_->Set("uShadowMap", static_cast<int>(gldx::texunit::shadowArray));
    pbr_->Set("uIrradiance", static_cast<int>(gldx::texunit::irradiance));
    pbr_->Set("uPrefilter", static_cast<int>(gldx::texunit::prefilter));
    pbr_->Set("uBrdfLut", static_cast<int>(gldx::texunit::brdfLut));

    if (!skybox_.Init() || !environment_.Generate(lightSetup_.sun.direction, 256, 32, 256)) {
        std::fprintf(stderr, "[game] sky/environment initialization failed\n");
        valid_ = false;
        return;
    }
    if (!post_.Init() || !sprite_.Init()) {
        std::fprintf(stderr, "[game] post/sprite initialization failed\n");
        valid_ = false;
        return;
    }
    post_.SetExposure(1.0f);
    lights_.Init();
    white_.Upload(WhitePixel());
    if (auto loadedFont = font_.LoadSystem(48.0f); !loadedFont) {
        std::fprintf(stderr, "[game] HUD font disabled: %s\n", loadedFont.error().c_str());
    }

    if (!world_.Build(options_.seed, white_)) {
        valid_ = false;
        return;
    }
    character_.SetSpawn(glm::vec2(options_.spawnX, options_.spawnZ));

    if (options_.pipeline == RenderPipeline::Hybrid) {
        auto deferred = std::make_unique<DeferredScenePass>(world_, environment_, options_.ssao);
        if (!deferred->Init()) valid_ = false;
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

    auto waterPass = std::make_unique<Water>(shading_);
    water_ = waterPass.get();
    if (!waterPass->Init(world_.terrain(), environment_)) valid_ = false;
    waterPass->SetEnabled(options_.water);
    renderer_.AddPass(std::move(waterPass));
    renderer_.AddPass(std::make_unique<gldx::PostProcessPass>());
    renderer_.AddPass(std::make_unique<GameHudPass>(telemetry_));

    // Stage B is completed before the frame clock starts, so load latency never
    // changes animation phase or a frozen verification frame.
    character_.WaitAndUpload();
    if (!options_.action.empty()) character_.ForceAction(options_.action);
    telemetry_.model = character_.status();
    telemetry_.trees = world_.treeCount();
    telemetry_.rocks = world_.rockCount();
}

GameApp::~GameApp() {
    window_.OnFrame({});
}

void GameApp::UpdateFixed(float dt, const CharacterIntent& intent) {
    simTime_ += dt;
    character_.Update(world_, intent, dt, simTime_);
    if (character_.ConsumeAttackHit()) {
        if (world_.Attack(character_.position(), character_.forward()))
            std::fprintf(stderr, "[game] target hit %d\n", world_.hitCount());
    }
    world_.Update(dt, simTime_);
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
    lights_.Update(lightSetup_, camera.Position());
}

void GameApp::OnFrame(gldx::win::FrameInfo& info) {
    constexpr double kStep = 1.0 / 120.0;
    const double targetTime = options_.freezeAt > 0.0
        ? std::min(static_cast<double>(info.time), options_.freezeAt)
        : static_cast<double>(info.time);

    input_.PumpScripted(info.time);
    CharacterIntent intent = input_.ReadIntent(window_);
    bool consumeEdges = false;
    while (simTime_ + kStep <= targetTime + 1e-9) {
        UpdateFixed(static_cast<float>(kStep), intent);
        if (!consumeEdges) {
            input_.ClearActionEdges();
            intent.attackPressed = false;
            intent.jumpPressed = false;
            consumeEdges = true;
        }
    }

    UpdateCamera(info.fbWidth, info.fbHeight);
    water_->SetTime(simTime_);
    water_->SetEnabled(options_.water);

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
    frame.sky.box = &skybox_;
    frame.sky.env = &environment_;
    frame.ibl.enabled = environment_.valid();
    frame.msaaSamples = options_.msaaSamples;
    frame.useFxaa = options_.fxaa;
    frame.useBloom = options_.bloom;
    frame.bloomStrength = options_.bloomStrength;
    frame.bloomThreshold = options_.bloomThreshold;
    frame.bloomIterations = 4;
    frame.fbWidth = info.fbWidth;
    frame.fbHeight = info.fbHeight;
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
    telemetry_.grounded = character_.grounded();
    telemetry_.swimming = character_.swimming();
    telemetry_.captured = input_.captured();
    telemetry_.showHud = input_.showHud && options_.showHud;
    renderer_.Render(frame);

    if (!options_.snapshot.empty() && !snapped_ && info.time >= options_.snapAt) {
        snapped_ = true;
        if (window_.CaptureScreenshot(options_.snapshot))
            std::fprintf(stderr, "[game] snapshot %s\n", options_.snapshot.c_str());
        else
            std::fprintf(stderr, "[game] snapshot failed: %s\n", options_.snapshot.c_str());
        window_.Close();
    }
}

int GameApp::Run() {
    if (!valid_) return 1;
    window_.OnFrame([this](gldx::win::FrameInfo& info) { OnFrame(info); });
    const int result = gldx::win::App::Get().Run({options_.quitAfter});
    std::fprintf(stderr,
                 "[game] final action=%s pos=(%.3f, %.3f, %.3f) ground=%.3f water=%.3f collisions=%d hits=%d\n",
                 telemetry_.action.c_str(), telemetry_.position.x, telemetry_.position.y,
                 telemetry_.position.z, telemetry_.ground, telemetry_.waterDepth,
                 telemetry_.collisions, telemetry_.hits);
    return result;
}

} // namespace game
