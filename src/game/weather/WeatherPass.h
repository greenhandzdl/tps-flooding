#pragma once

// World-space weather is a scene effect, not an overlay. Add it before
// PostProcessPass (and therefore before every HUD/menu pass) so it uses the
// scaled scene target and its depth buffer; no framebuffer/viewport is changed
// by this pass. Init/Execute are render-thread entry points.
namespace game {

enum class WeatherType { Clear, Rain, Snow };

class WeatherPass final : public gldx::RenderPass {
public:
    WeatherPass();

    // Loads both textures (with deterministic 64x64 RGBA fallbacks), compiles
    // the shader, and uploads the fixed-size rain/snow meshes.
    [[nodiscard]] bool Init();

    // Changing type resets the deterministic weather clock. Clear stops both
    // simulation and drawing; setting the current type again is a no-op.
    void SetWeather(WeatherType type) noexcept;
    [[nodiscard]] WeatherType weather() const noexcept { return weather_; }

    // CPU-only. A zero dt freezes every particle exactly; no RNG is consumed.
    void Update(float dt, const glm::vec3& cameraPos);

    void Execute(gldx::RenderFrame& frame) override;

private:
    gldx::ShaderProgram program_;
    gldx::Texture2D rainTexture_;
    gldx::Texture2D snowTexture_;
    gldx::Mesh rainMesh_;
    gldx::Mesh snowMesh_;
    glm::vec3 cameraPos_{0.0f};
    double time_ = 0.0;
    WeatherType weather_ = WeatherType::Clear;
    bool ready_ = false;
};

} // namespace game
