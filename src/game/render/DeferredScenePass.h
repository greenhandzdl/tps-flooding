#pragma once

#include "game/render/Shading.h"

namespace game {

class World;

class DeferredScenePass final : public gldx::RenderPass {
public:
    DeferredScenePass(World& world, const gldx::EnvironmentMap& environment, bool ssao);
    [[nodiscard]] bool Init();
    void Execute(gldx::RenderFrame& frame) override;
    void SetSsaoEnabled(bool enabled) noexcept { ssaoEnabled_ = enabled; }
    [[nodiscard]] bool ready() const noexcept { return ready_; }
    [[nodiscard]] const gldx::RenderTexture& depthTexture() const noexcept { return depth_; }

private:
    void Resize(int width, int height);
    void DrawFullscreen();
    void DrawGBuffer(gldx::RenderFrame& frame);
    void DrawSsao(const gldx::Camera& camera);
    void DrawDeferred(gldx::RenderFrame& frame);

    World& world_;
    const gldx::EnvironmentMap& environment_;
    bool ssaoEnabled_ = true;
    bool ready_ = false;
    int width_ = 0;
    int height_ = 0;

    gldx::RenderTexture albedoRough_;
    gldx::RenderTexture normalMetal_;
    gldx::RenderTexture materialKind_;
    gldx::RenderTexture depth_;
    gldx::RenderTexture aoRaw_;
    gldx::RenderTexture aoBlur_;
    gldx::Framebuffer gbufferFbo_;
    gldx::Framebuffer aoFbo_;
    gldx::Framebuffer blurFbo_;
    std::optional<gldx::ShaderProgram> sceneGBuffer_;
    std::optional<gldx::ShaderProgram> instanceGBuffer_;
    std::optional<gldx::ShaderProgram> ssao_;
    std::optional<gldx::ShaderProgram> blur_;
    std::optional<gldx::ShaderProgram> deferred_;
    gldx::VertexArray fullscreenVao_;
};

} // namespace game
