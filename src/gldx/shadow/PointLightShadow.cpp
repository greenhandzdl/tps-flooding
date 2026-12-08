module;

#include "gldx/gmf.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

module gldx;

namespace gldx {

PointLightShadow::~PointLightShadow() {
    RenderContext::AssertRenderThread("PointLightShadow::~PointLightShadow");
}

PointLightShadow::PointLightShadow(PointLightShadow&& other) noexcept
    : depthCube_(std::move(other.depthCube_)), fbo_(std::move(other.fbo_)),
      ubo_(std::move(other.ubo_)), faceMat_(other.faceMat_),
      position_(other.position_), range_(other.range_), active_(other.active_),
      resolution_(other.resolution_), valid_(other.valid_) {
    other.active_ = false;
    other.valid_ = false;
}

PointLightShadow& PointLightShadow::operator=(PointLightShadow&& other) noexcept {
    if (this == &other) return *this;
    depthCube_ = std::move(other.depthCube_);
    fbo_ = std::move(other.fbo_);
    ubo_ = std::move(other.ubo_);
    faceMat_ = other.faceMat_;
    position_ = other.position_;
    range_ = other.range_;
    active_ = other.active_;
    resolution_ = other.resolution_;
    valid_ = other.valid_;
    other.active_ = false;
    other.valid_ = false;
    return *this;
}

void PointLightShadow::Init(int resolution) {
    RenderContext::AssertRenderThread("PointLightShadow::Init");
    resolution_ = resolution;
    depthCube_.AllocateCube(GL_DEPTH_COMPONENT32F, resolution_, 1, GL_DEPTH_COMPONENT, GL_FLOAT);
    fbo_.Create();
    ubo_.Create(static_cast<GLsizeiptr>(sizeof(PointShadowBlockGpu)), GL_DYNAMIC_DRAW);
    valid_ = depthCube_.valid() && fbo_.valid() && ubo_.valid();
}

void PointLightShadow::Update(const glm::vec3& position, float range) {
    RenderContext::AssertRenderThread("PointLightShadow::Update");
    position_ = position;
    range_ = range;
    active_ = range > 0.01f;
    if (!active_) return;
    // Six 90-degree frusta, one per cube face. CubeFaceAxis gives the basis
    // the sampler and the FBO attachment share, so a direction sampled in the
    // shader lands on the face it was rendered from.
    for (int face = 0; face < 6; ++face) {
        const glm::vec3 f = CubeFaceAxis(face, 2);
        const glm::vec3 up = CubeFaceAxis(face, 1);
        const glm::mat4 view = glm::lookAt(position_, position_ + f, up);
        const glm::mat4 proj = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, range);
        faceMat_[face] = proj * view;
    }
}

void PointLightShadow::BeginFace(int face) {
    RenderContext::AssertRenderThread("PointLightShadow::BeginFace");
    // AttachCubeFaceDepth binds the FBO, attaches the face and then unbinds it
    // (glBindFramebuffer(..., 0)). Binding first and attaching second would
    // therefore leave the *default* framebuffer bound: the clear, the
    // glDrawBuffer(GL_NONE) and every draw would land on the window, the cube
    // face would stay at its cleared value, and GL_NONE would leak into the
    // default draw buffer. Attach first, then bind.
    fbo_.AttachCubeFaceDepth(depthCube_, kCubeFaceTargets[face]);
    fbo_.Bind();
    glViewport(0, 0, resolution_, resolution_);
    // Depth-only target: no colour attachment, so nothing is drawn to a slot.
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glClearDepth(1.0f);
    glClear(GL_DEPTH_BUFFER_BIT);
    if (std::getenv("GLDX_POINTSHADOW_TRACE")) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            std::fprintf(stderr, "[pshadow] fbo complete=%d glerr=0x%x\n",
                         fbo_.CheckComplete() ? 1 : 0, glGetError());
        }
    }
}

void PointLightShadow::EndFace() {
    RenderContext::AssertRenderThread("PointLightShadow::EndFace");
    fbo_.Unbind();
}

void PointLightShadow::Upload() {
    PointShadowBlockGpu block{};
    if (active_) {
        for (int i = 0; i < 6; ++i) block.pointShadowMat[i] = faceMat_[i];
        block.info = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);   // x = valid
        block.light = glm::vec4(position_, range_);
    }
    ubo_.Replace(block);
}

void PointLightShadow::BindUniform() const {
    ubo_.BindBase(kPointShadowBinding);
}

void PointLightShadow::Bind(unsigned unit) const {
    depthCube_.Bind(unit);
}

void PointLightShadow::Unbind(unsigned unit) {
    TextureCubeMap::Unbind(unit);
}

} // namespace gldx
