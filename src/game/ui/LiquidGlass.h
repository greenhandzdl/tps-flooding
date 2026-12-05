#pragma once

class LiquidGlassRenderer {
public:
    bool Init();
    void Draw(GLuint sceneTexture, float x, float y, float width, float height,
              float corner, const glm::vec4& tint, int framebufferWidth,
              int framebufferHeight, double time) const;
    [[nodiscard]] bool ready() const noexcept { return ready_; }

private:
    gldx::ShaderProgram program_;
    gldx::VertexArray emptyVao_;
    bool ready_ = false;
};
