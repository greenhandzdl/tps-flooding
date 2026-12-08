#pragma once

#include "game/render/Shading.h"
#include "game/render/ShadowQuality.h"
#include "game/app/GameHud.h"
#include "game/app/Input.h"
#include "game/audio/AudioManager.h"
#include "game/character/Character.h"
#include "game/enemies/ZombieManager.h"
#include "game/ui/GameMenu.h"
#include "game/world/Water.h"
#include "game/map/MapWindow.h"
#include "game/world/World.h"
#include "game/weather/WeatherPass.h"

namespace game {

class DeferredScenePass;
class PointShadowPass;
class SlashEffect;

enum class RenderPipeline { Forward, Hybrid };
enum class SceneTime { Day, Sunset, Night };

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
    bool shadows = true;
    // 0 = derive from the quality preset. A non-zero value is an explicit
    // --shadow-size override and wins over the preset, which is what CI relies
    // on to force a 512 map under software rendering.
    int shadowResolution = 0;
    RenderPipeline pipeline = RenderPipeline::Forward;
    int msaaSamples = 1; // smooth default; forward also supports 2x/4x
    float renderScale = 0.55f;
    SceneTime scene = SceneTime::Day;
    WeatherType weather = WeatherType::Clear;
    bool ibl = true;    // disable to skip the expensive environment convolution
    bool pointShadow = true;   // lamps cast omnidirectional shadows at night/dusk
    bool ssao = true;
    bool fxaa = true;
    bool bloom = true;
    bool anime = true;
    float animeStrength = 0.35f;
    bool outline = true;
    ShadowQuality shadowQuality = ShadowQuality::Standard;
    float outlineStrength = 0.55f;
    float bloomStrength = 0.25f;
    float bloomThreshold = 1.0f;
    float regenRate = 3.0f;
    float regenCap = 100.0f;
    float regenDelay = 4.0f;
    int monsterCap = 12;
    float spawnInterval = 4.0f;
    float spawnRadius = 18.0f;
    bool scripted = false;
    bool forceMenu = false;
    ShadingMode shading = ShadingMode::Pbr;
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
    void SetScreen(Screen screen);
    void ResetGame();
    void DamagePlayer(int amount, bool force = false);
    [[nodiscard]] int MonsterCapForXP() const noexcept;
    void HandleEscape();
    void HandleMenuAction(MenuAction action);
    void HandleCommand(int command);
    void UpdateMenuState();
    void UpdateEnvironment();
    [[nodiscard]] const char* EnvironmentMusic() const noexcept;
    void ApplyShadowQuality(ShadowQuality quality);
    void ToggleMap();
    void CloseMap();
    void TeleportToAnchor(glm::vec2 anchor);
    [[nodiscard]] bool LoadSkyTexture(SceneTime scene);

    gldx::win::Window& window_;
    GameOptions options_;
    Input input_;
    ShadingState shading_;
    ShadingMode globalShading_ = ShadingMode::Pbr;
    ShadowQuality shadowQuality_ = ShadowQuality::Standard;
    bool valid_ = true;

    gldx::Renderer renderer_;
    std::optional<gldx::ShaderProgram> pbr_;
    std::optional<gldx::ShaderProgram> depth_;
    std::optional<gldx::ShaderProgram> instanceDepth_;
    // Point-light depth: linear-distance variants for the lamp cube.
    std::optional<gldx::ShaderProgram> pointMeshDepth_;
    std::optional<gldx::ShaderProgram> pointInstancedDepth_;
    gldx::CascadedShadowMap shadowMap_;
    // Omnidirectional shadow for the nearest lamp (night / dusk only).
    gldx::PointLightShadow pointShadow_;
    gldx::EnvironmentMap environment_;
    gldx::Texture2D skyImage_;
    gldx::SkyboxRenderer skybox_;
    gldx::PostProcessChain post_;
    gldx::LightBuffer lights_;
    gldx::LightSetup lightSetup_;
    gldx::SpriteBatch sprite_;
    gldx::Font font_;
    gldx::Texture2D white_;

    World world_;
    Character character_;
    ZombieManager zombies_;
    AudioManager audio_;
    GameMenu menu_;
    std::unique_ptr<MapWindow> map_;
    Screen mapReturnScreen_ = Screen::Playing;
    MenuVisualState menuState_;
    Screen settingsReturn_ = Screen::MainMenu;
    Screen bindingsReturn_ = Screen::Settings;
    DeferredScenePass* deferred_ = nullptr;
    PointShadowPass* pointShadowPass_ = nullptr;
    SlashEffect* slash_ = nullptr;
    Water* water_ = nullptr;
    WeatherPass* weatherPass_ = nullptr;
    SceneTime scene_ = SceneTime::Day;
    SceneTime lastEnvironmentScene_ = SceneTime::Day;
    WeatherType weatherType_ = WeatherType::Clear;
    double weatherTime_ = 0.0;
    Telemetry telemetry_;
    int health_ = 100;
    float damageFlash_ = 0.0f;
    float spawnInvulnerability_ = 0.0f;
    bool wasSwimming_ = false;
    float swimSfxClock_ = 0.0f;
    float regenCooldown_ = 0.0f;
    float regenAccumulator_ = 0.0f;
    int experience_ = 0;
    int lastExperienceKillCount_ = 0;
    float spawnCooldown_ = 0.0f;
    std::uint32_t spawnSerial_ = 0;

    double simTime_ = 0.0;
    double runStartedAt_ = 0.0;
    double latestFrameTime_ = 0.0;
    double nonPlayingStartedAt_ = -1.0;
    bool snapped_ = false;
};

} // namespace game
