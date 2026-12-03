#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "game/render/Shading.h"
#include "game/app/GameHud.h"
#include "game/app/Input.h"
#include "game/character/Character.h"
#include "game/world/Water.h"
#include "game/world/World.h"

namespace game {

enum class RenderPipeline { Forward, Hybrid };

struct GameOptions {
    std::string model = "src/assets/models/aigei/Lamy_Idol_Mark2_1.0.pmx";
    std::string action;
    std::string snapshot;
    std::uint32_t seed = 1337;
    double quitAfter = 0.0;
    double freezeAt = 0.0;
    double snapAt = 2.0;
    float spawnX = 0.0f;
    float spawnZ = 8.0f;
    float yaw = 0.45f;
    float pitch = 0.32f;
    float distance = 6.0f;
    bool showHud = true;
    bool water = true;
    RenderPipeline pipeline = RenderPipeline::Hybrid;
    int msaaSamples = 1; // hybrid is single-sample; forward defaults to 4
    bool ssao = true;
    bool fxaa = true;
    bool bloom = true;
    float bloomStrength = 0.25f;
    float bloomThreshold = 1.0f;
    bool scripted = false;
    ShadingMode shading = ShadingMode::Pbr; // initial mode for every object
    ShadingObject shadingObject = ShadingObject::Character;
};

class GameApp {
public:
    GameApp(gldx::win::Window& window, GameOptions options);
    ~GameApp();

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    int Run();

private:
    void UpdateFixed(float dt, const CharacterIntent& intent);
    void UpdateCamera(int fbWidth, int fbHeight);
    void OnFrame(gldx::win::FrameInfo& info);

    gldx::win::Window& window_;
    GameOptions options_;
    Input input_;
    ShadingState shading_;
    bool valid_ = true;

    gldx::Renderer renderer_;
    std::optional<gldx::ShaderProgram> pbr_;
    gldx::EnvironmentMap environment_;
    gldx::SkyboxRenderer skybox_;
    gldx::PostProcessChain post_;
    gldx::LightBuffer lights_;
    gldx::LightSetup lightSetup_;
    gldx::SpriteBatch sprite_;
    gldx::Font font_;
    gldx::Texture2D white_;

    World world_;
    Character character_;
    Water* water_ = nullptr;
    Telemetry telemetry_;

    double simTime_ = 0.0;
    bool snapped_ = false;
};

} // namespace game
