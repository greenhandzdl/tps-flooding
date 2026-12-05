#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cstdio>
#include <utility>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_inverse.hpp>

import gldx;

#include "game/render/DeferredScenePass.h"
#include "game/render/DeferredShaders.h"
#include "game/world/World.h"

namespace game {
namespace {

bool Compile(std::optional<gldx::ShaderProgram>& slot,
             const std::string& vertex, const std::string& fragment,
             const char* label) {
    auto program = gldx::ShaderProgram::CreateFromSource(vertex, fragment);
    if (!program) {
        std::fprintf(stderr, "[game] %s shader: %s\n", label, program.error().c_str());
        return false;
    }
    slot.emplace(std::move(*program));
    return true;
}

} // namespace

DeferredScenePass::DeferredScenePass(World& world,
                                     const gldx::EnvironmentMap& environment,
                                     bool ssao)
    : RenderPass("DeferredScene"), world_(world), environment_(environment),
      ssaoEnabled_(ssao) {}

bool DeferredScenePass::Init() {
    bool ok = Compile(sceneGBuffer_, gldx::shaders::kPbrVertex,
                      deferred_shaders::kSceneGBufferFragment, "scene G-buffer");
    ok = Compile(instanceGBuffer_, gldx::shaders::kInstancedVertex,
                 deferred_shaders::kInstanceGBufferFragment, "instanced G-buffer") && ok;
    ok = Compile(ssao_, gldx::shaders::kPostVertex,
                 deferred_shaders::kSsaoFragment, "SSAO") && ok;
    ok = Compile(blur_, gldx::shaders::kPostVertex,
                 deferred_shaders::kSsaoBlurFragment, "SSAO blur") && ok;
    ok = Compile(deferred_, gldx::shaders::kPostVertex,
                 deferred_shaders::kDeferredFragment, "deferred lighting") && ok;
    if (!ok) return false;
    deferred_->Use();
    deferred_->SetBlockBinding("LightingBlock", gldx::LightBuffer::kBinding);
    fullscreenVao_.Create();
    ready_ = true;
    return true;
}

void DeferredScenePass::Resize(int width, int height) {
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    albedoRough_.Allocate(gldx::RenderTexture::Format::Rgba16F, width, height, 1, false);
    normalMetal_.Allocate(gldx::RenderTexture::Format::Rgba16F, width, height, 1, false);
    materialKind_.Allocate(gldx::RenderTexture::Format::Rgba16F, width, height, 1, false);
    depth_.Allocate(gldx::RenderTexture::Format::Depth24, width, height, 1, false);
    aoRaw_.Allocate(gldx::RenderTexture::Format::Rgba16F,
                    std::max(1, width / 2), std::max(1, height / 2), 1, false);
    aoBlur_.Allocate(gldx::RenderTexture::Format::Rgba16F,
                     std::max(1, width / 2), std::max(1, height / 2), 1, false);

    gbufferFbo_.Create();
    gbufferFbo_.AttachColor(albedoRough_, 0, 0);
    gbufferFbo_.AttachColor(normalMetal_, 0, 1);
    gbufferFbo_.AttachColor(materialKind_, 0, 2);
    gbufferFbo_.AttachDepth(depth_);
    const GLenum buffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
    gbufferFbo_.SetDrawBuffers(3, buffers);
    if (!gbufferFbo_.CheckComplete()) ready_ = false;

    aoFbo_.Create();
    aoFbo_.AttachColor(aoRaw_, 0, 0);
    if (!aoFbo_.CheckComplete()) ready_ = false;
    blurFbo_.Create();
    blurFbo_.AttachColor(aoBlur_, 0, 0);
    if (!blurFbo_.CheckComplete()) ready_ = false;
}

void DeferredScenePass::DrawFullscreen() {
    fullscreenVao_.Bind();
    fullscreenVao_.DrawArrays(GL_TRIANGLES, 0, 3);
    fullscreenVao_.Unbind();
}

void DeferredScenePass::DrawGBuffer(gldx::RenderFrame& frame) {
    gbufferFbo_.Bind();
    glViewport(0, 0, width_, height_);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    sceneGBuffer_->Use();
    sceneGBuffer_->Set("uViewProj", frame.viewProj);
    for (auto* node : world_.scene().Renderables()) {
        sceneGBuffer_->Set("uKind", 1 + static_cast<int>(node->shading));
        sceneGBuffer_->Set("uModel", node->world());
        sceneGBuffer_->Set("uNormalMatrix",
                           glm::transpose(glm::inverse(glm::mat3(node->world()))));
        node->material()->Apply(*sceneGBuffer_);
        sceneGBuffer_->Set("uEmission", node->material()->emission);
        node->mesh()->Draw();
    }
    world_.DrawInstancesGBuffer(*instanceGBuffer_, frame);
}

void DeferredScenePass::DrawSsao(const gldx::Camera& camera) {
    aoFbo_.Bind();
    glViewport(0, 0, aoRaw_.width(), aoRaw_.height());
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    ssao_->Use();
    depth_.Bind(0);
    normalMetal_.Bind(1);
    ssao_->Set("uDepthTex", 0);
    ssao_->Set("uNormalTex", 1);
    ssao_->Set("uInvProj", glm::inverse(camera.ProjectionMatrix()));
    ssao_->Set("uView", camera.ViewMatrix());
    ssao_->Set("uProj", camera.ProjectionMatrix());
    ssao_->Set("uRadius", 0.65f);
    ssao_->Set("uStrength", 1.0f);
    DrawFullscreen();

    blurFbo_.Bind();
    glViewport(0, 0, aoBlur_.width(), aoBlur_.height());
    blur_->Use();
    aoRaw_.Bind(0);
    depth_.Bind(1);
    blur_->Set("uImage", 0);
    blur_->Set("uDepthTex", 1);
    blur_->Set("uTexel", glm::vec2(1.0f / aoRaw_.width(), 1.0f / aoRaw_.height()));
    DrawFullscreen();
}

void DeferredScenePass::DrawDeferred(gldx::RenderFrame& frame) {
    frame.post->BeginSceneWithDepth(depth_);
    deferred_->Use();
    albedoRough_.Bind(0);
    normalMetal_.Bind(1);
    materialKind_.Bind(2);
    depth_.Bind(3);
    aoBlur_.Bind(4);
    deferred_->Set("uAlbedoTex", 0);
    deferred_->Set("uNormalTex", 1);
    deferred_->Set("uMaterialTex", 2);
    deferred_->Set("uDepthTex", 3);
    deferred_->Set("uAo", 4);
    deferred_->Set("uIrradiance", static_cast<int>(gldx::texunit::irradiance));
    deferred_->Set("uPrefilter", static_cast<int>(gldx::texunit::prefilter));
    deferred_->Set("uBrdfLut", static_cast<int>(gldx::texunit::brdfLut));
    unsigned unit = gldx::texunit::irradiance;
    environment_.BindIrradiance(unit);
    environment_.BindPrefilter(unit);
    environment_.BindBrdf(unit);
    deferred_->Set("uInvViewProj", frame.camera->InverseViewProjection());
    deferred_->Set("uUseIbl", environment_.valid() ? 1 : 0);
    deferred_->Set("uSsaoEnabled", ssaoEnabled_ ? 1 : 0);
    if (frame.lights) frame.lights->Bind();

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    DrawFullscreen();
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
}

void DeferredScenePass::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("DeferredScenePass::Execute");
    if (!ready_ || !frame.camera || !frame.post) return;
    const int width = frame.renderWidth > 0 ? frame.renderWidth : frame.fbWidth;
    const int height = frame.renderHeight > 0 ? frame.renderHeight : frame.fbHeight;
    Resize(width, height);
    if (!ready_) return;
    frame.post->Resize(width, height, 1);
    DrawGBuffer(frame);
    if (ssaoEnabled_) DrawSsao(*frame.camera);
    DrawDeferred(frame);
}

} // namespace game
