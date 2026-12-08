#ifndef GLDX_SHADOW_POINTLIGHTSHADOW_H
#define GLDX_SHADOW_POINTLIGHTSHADOW_H

/**
 * @file PointLightShadow.h
 * @brief Omnidirectional (point-light) shadow map for the nearest lamp.
 *
 * A single depth cube (GL_DEPTH_COMPONENT32F, six 90-degree faces) plus a
 * std140 block mirroring the GLSL PointShadowBlock. The app picks the lamp
 * closest to the camera, calls Update() to build the six face view-projection
 * matrices, renders the casters into each face through BeginFace/EndFace, then
 * Upload() publishes the block. A depth-only FBO with no colour attachment is
 * complete in GL 4.1 core; the draw buffer is set to GL_NONE so a colour write
 * is never attempted.
 *
 * One lamp is shadowed at a time to keep the frame cost bounded (six depth
 * renders of every caster). The block carries the lamp position and range so a
 * shading point can tell which of the UBO point lights owns the shadow.
 */

#include <glad/gl.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>

#include "gldx/core/UniformBuffer.h"
#include "gldx/render/Framebuffer.h"
#include "gldx/shadow/ShadowData.h"
#include "gldx/texture/TextureCubeMap.h"

namespace gldx {

class PointLightShadow {
public:
    PointLightShadow() = default;
    ~PointLightShadow();

    PointLightShadow(const PointLightShadow&)            = delete;
    PointLightShadow& operator=(const PointLightShadow&) = delete;
    PointLightShadow(PointLightShadow&&) noexcept;
    PointLightShadow& operator=(PointLightShadow&&) noexcept;

    void Init(int resolution = 512);
    void Update(const glm::vec3& position, float range);
    // Drop the shadow (daytime, or no lamp in range). The pass then early-outs.
    void Disable() noexcept { active_ = false; }

    // Whether Execute() has to re-render the six faces this frame. The cube is
    // only a function of the lamp transform and whatever was drawn into it, so a
    // caller whose casters and lamp have not moved can leave the previous cube in
    // place: the six face renders are the whole cost of the pass and a static
    // frame would reproduce them byte for byte.
    void SetDirty(bool dirty) noexcept { dirty_ = dirty; }
    [[nodiscard]] bool dirty() const noexcept { return dirty_; }
    void BeginFace(int face);
    void EndFace();
    void Upload();
    void BindUniform() const;
    void Bind(unsigned unit) const;
    static void Unbind(unsigned unit);

    [[nodiscard]] bool valid()  const noexcept { return valid_; }
    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] int   resolution() const noexcept { return resolution_; }
    [[nodiscard]] float range() const noexcept { return range_; }
    [[nodiscard]] const glm::vec3& position() const noexcept { return position_; }
    [[nodiscard]] const glm::mat4& faceMatrix(int face) const noexcept {
        return faceMat_[static_cast<std::size_t>(face)];
    }

private:
    TextureCubeMap depthCube_;
    Framebuffer     fbo_;
    UniformBuffer   ubo_;
    std::array<glm::mat4, 6> faceMat_{};
    glm::vec3 position_{0.0f};
    float range_ = 0.0f;
    bool active_ = false;
    // Default true: a freshly created cube has never been rendered, so the first
    // Execute() must fill it even if the caller forgets to mark it.
    bool dirty_ = true;
    int  resolution_ = 0;
    bool valid_ = false;
};
} // namespace gldx

#endif // GLDX_SHADOW_POINTLIGHTSHADOW_H
