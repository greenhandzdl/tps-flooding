module;

#include "gldx/gmf.hpp"

#include <cstdio>

module gldx;

namespace gldx {

bool PostProcessChain::Init() {
    RenderContext::AssertRenderThread("PostProcessChain::Init");

    auto compile = [](ShaderProgram& slot, const char* frag, const char* name) -> bool {
        auto p = ShaderProgram::CreateFromSource(shaders::kPostVertex, frag);
        if (!p) {
            std::fprintf(stderr, "[PostProcessChain] %s shader failed: %s\n", name, p.error().c_str());
            return false;
        }
        slot = std::move(*p);
        return true;
    };

    if (!compile(bright_,     shaders::kBrightPassFragment, "bright"))    return false;
    if (!compile(blur_,       shaders::kBlurFragment,       "blur"))      return false;
    if (!compile(composite_,  shaders::kCompositeFragment,  "composite")) return false;
    if (!compile(fxaa_,       shaders::kFxaaFragment,       "fxaa"))      return false;
    if (!compile(copy_,       shaders::kCopyFragment,       "copy"))      return false;

    emptyVao_.Create();

    GLint maxSamples = 0;
    GLint maxColorSamples = 0;
    GLint maxDepthSamples = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    glGetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &maxColorSamples);
    glGetIntegerv(GL_MAX_DEPTH_TEXTURE_SAMPLES, &maxDepthSamples);
    const int globalLimit = maxSamples > 0 ? static_cast<int>(maxSamples) : 1;
    const int colorLimit = maxColorSamples > 0 ? static_cast<int>(maxColorSamples) : globalLimit;
    const int depthLimit = maxDepthSamples > 0 ? static_cast<int>(maxDepthSamples) : globalLimit;
    maxSamples_ = std::max(1, std::min({globalLimit, colorLimit, depthLimit}));
    return true;
}

void PostProcessChain::Resize(int width, int height, int msaaSamples) {
    RenderContext::AssertRenderThread("PostProcessChain::Resize");
    if (width <= 0 || height <= 0) return;

    // Only allocate the portable 1/2/4 modes. Normalise before the no-op test
    // so repeatedly requesting (for example) 8 on a 4-sample driver does not
    // reallocate every frame, and step down if any attachment class has a
    // lower driver limit than GL_MAX_SAMPLES.
    msaaSamples = msaaSamples >= 4 ? 4 : (msaaSamples >= 2 ? 2 : 1);
    while (msaaSamples > maxSamples_ && msaaSamples > 1) msaaSamples /= 2;

    if (width == width_ && height == height_ && msaaSamples == msaaSamples_ && hdrColor_.valid())
        return;   // no change

    width_ = width;
    height_ = height;
    // Half-resolution bloom. Full-res preserved the 1-2px sun glints through
    // the bright pass, but the blur taps are spaced spread/bloomW_ apart, so at
    // native res the halo was only a few pixels wide and invisible. Half res
    // doubles every texel's screen coverage so the same blur spreads a glint
    // into a readable soft glow; the low bright-pass threshold (see
    // PostProcessPass) keeps the glints' HDR energy above the cut-off even after
    // the 2x2 downsample averaging.
    bloomW_ = std::max(1, width / 2);
    bloomH_ = std::max(1, height / 2);
    msaaSamples_ = msaaSamples;

    hdrColor_.Allocate(RenderTexture::Format::Rgba16F, width_, height_, 1, false);
    hdrDepth_.Allocate(RenderTexture::Format::Depth24, width_, height_, 1, false);
    ldrColor_.Allocate(RenderTexture::Format::Rgba8, width_, height_, 1, false);
    bloomA_.Allocate(RenderTexture::Format::Rgba16F, bloomW_, bloomH_, 1, false);
    bloomB_.Allocate(RenderTexture::Format::Rgba16F, bloomW_, bloomH_, 1, false);

    if (msaaSamples_ > 1) {
        msaaColor_.AllocateMultisample(RenderTexture::Format::Rgba16F, width_, height_, msaaSamples_);
        msaaDepth_.AllocateMultisample(RenderTexture::Format::Depth24, width_, height_, msaaSamples_);
    }

    // Attachments (Create() is idempotent, so these survive repeated resizes).
    hdrFbo_.Create();
    hdrFbo_.AttachColor(hdrColor_, 0, 0);
    hdrFbo_.AttachDepth(hdrDepth_);
    ldrFbo_.Create();
    ldrFbo_.AttachColor(ldrColor_, 0, 0);
    bloomFboA_.Create();
    bloomFboA_.AttachColor(bloomA_, 0, 0);
    bloomFboB_.Create();
    bloomFboB_.AttachColor(bloomB_, 0, 0);
    if (msaaSamples_ > 1) {
        msaaFbo_.Create();
        msaaFbo_.AttachColorMultisample(msaaColor_, 0);
        msaaFbo_.AttachDepthMultisample(msaaDepth_);
    }

    // Defensive completeness check: an attachment mistake (e.g. a mismatched
    // multisample count between colour and depth) would otherwise only surface
    // as a black frame with no diagnostic.
    auto check = [](Framebuffer& fbo, const char* name) {
        fbo.Bind();
        if (const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
            st != GL_FRAMEBUFFER_COMPLETE) {
            std::fprintf(stderr, "[PostProcessChain] %s incomplete: 0x%x\n", name, st);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    };
    check(hdrFbo_, "hdr");
    check(ldrFbo_, "ldr");
    check(bloomFboA_, "bloomA");
    check(bloomFboB_, "bloomB");
    if (msaaSamples_ > 1) check(msaaFbo_, "msaa");
}

void PostProcessChain::BeginScene() {
    RenderContext::AssertRenderThread("PostProcessChain::BeginScene");
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    // Own the raster state the scene relies on: prior passes (env generation,
    // bloom, composite, HUD) toggle GL_CULL_FACE without a guaranteed restore,
    // so the geometry pass must set it explicitly. Mesh windings are authored
    // for back-face culling (see GeometryFactory::Plane), so this halves the
    // fragment load rather than changing the image.
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    if (msaaSamples_ > 1) {
        msaaFbo_.Bind();
    } else {
        // BeginSceneWithDepth temporarily replaces this attachment. Restore the
        // owned depth buffer before a normal scene clear.
        hdrFbo_.AttachDepth(hdrDepth_);
        hdrFbo_.Bind();
    }
    glViewport(0, 0, width_, height_);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void PostProcessChain::BeginSceneWithDepth(const RenderTexture& externalDepth) {
    RenderContext::AssertRenderThread("PostProcessChain::BeginSceneWithDepth");
    if (msaaSamples_ != 1 || !externalDepth.valid() ||
        externalDepth.target() != GL_TEXTURE_2D || externalDepth.samples() != 1 ||
        externalDepth.width() != width_ || externalDepth.height() != height_) {
        std::fprintf(stderr,
                     "[PostProcessChain] BeginSceneWithDepth requires single-sample mode "
                     "and a matching single-sample 2D depth texture\n");
        return;
    }

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    hdrFbo_.AttachDepth(externalDepth);
    if (!hdrFbo_.CheckComplete()) {
        hdrFbo_.AttachDepth(hdrDepth_);
        return;
    }
    hdrFbo_.Bind();
    glViewport(0, 0, width_, height_);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    // The external depth is an input as well as a depth-write target: never
    // clear it here. A subsequent ordinary BeginScene restores owned depth.
    glClear(GL_COLOR_BUFFER_BIT);
}

void PostProcessChain::EndScene() {
    RenderContext::AssertRenderThread("PostProcessChain::EndScene");
    if (msaaSamples_ > 1) {
        Framebuffer::ResolveColorTo(msaaFbo_, hdrFbo_, width_, height_);
    }
}

void PostProcessChain::DrawFullscreen() {
    emptyVao_.Bind();
    emptyVao_.DrawArrays(GL_TRIANGLES, 0, 3);
    emptyVao_.Unbind();
}

void PostProcessChain::RenderBloom() {
    RenderContext::AssertRenderThread("PostProcessChain::RenderBloom");
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    // Bright pass: HDR resolve -> bloomA (half res).
    bloomFboA_.Bind();
    glViewport(0, 0, bloomW_, bloomH_);
    bright_.Use();
    hdrColor_.Bind(0);
    bright_.Set("uImage", 0);
    bright_.Set("uThreshold", bloomThreshold_);
    bright_.Set("uSoftKnee", bloomSoftKnee_);
    DrawFullscreen();

    // Separable gaussian blur, ping-ponged bloomA <-> bloomB. Final result ends
    // up back in bloomA after each full H+V pair. Spread >1 pushes the kernel
    // taps past adjacent texels so a 1-2px specular hot spot grows into a soft,
    // visible halo rather than blurring away to nothing.
    const float spread = 2.2f;
    blur_.Use();
    blur_.Set("uImage", 0);
    for (int i = 0; i < bloomIterations_; ++i) {
        bloomFboB_.Bind();
        bloomA_.Bind(0);
        blur_.Set("uDirection", glm::vec2(spread / static_cast<float>(bloomW_), 0.0f));
        DrawFullscreen();

        bloomFboA_.Bind();
        bloomB_.Bind(0);
        blur_.Set("uDirection", glm::vec2(0.0f, spread / static_cast<float>(bloomH_)));
        DrawFullscreen();
    }

    glEnable(GL_CULL_FACE);
}

void PostProcessChain::CompositeToLdr() {
    RenderContext::AssertRenderThread("PostProcessChain::CompositeToLdr");
    ldrFbo_.Bind();
    glViewport(0, 0, width_, height_);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    composite_.Use();
    hdrColor_.Bind(0);
    bloomA_.Bind(1);
    composite_.Set("uScene", 0);
    composite_.Set("uBloom", 1);
    composite_.Set("uSceneDepth", 2);
    composite_.Set("uBloomStrength", bloomStrength_);
    composite_.Set("uExposure", exposure_);
    composite_.Set("uAnimeStrength", animeStrength_);
    composite_.Set("uOutlineStrength", outlineStrength_);
    composite_.Set("uSceneTexel", glm::vec2(1.0f / static_cast<float>(width_),
                                           1.0f / static_cast<float>(height_)));
    if (outlineDepth_) {
        composite_.Set("uSceneDepth", 2);
        composite_.Set("uUseDepthEdge", 1.0f);
        outlineDepth_->Bind(2);
    } else {
        composite_.Set("uUseDepthEdge", 0.0f);
    }
    DrawFullscreen();

    ShaderProgram::Unuse();
}

void PostProcessChain::Present(bool fxaa) {
    Present(fxaa, width_, height_);
}

void PostProcessChain::Present(bool fxaa, int displayWidth, int displayHeight) {
    RenderContext::AssertRenderThread("PostProcessChain::Present");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, displayWidth, displayHeight);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    // In particular, do not let blending read the default framebuffer: the
    // presentation source is exclusively the separate gamma-encoded LDR target.
    glDisable(GL_BLEND);

    if (fxaa) {
        fxaa_.Use();
        fxaa_.Set("uImage", 0);
        fxaa_.Set("uTexelSize", glm::vec2(1.0f / static_cast<float>(width_),
                                          1.0f / static_cast<float>(height_)));
    } else {
        copy_.Use();
        copy_.Set("uImage", 0);
    }
    ldrColor_.Bind(0);
    DrawFullscreen();

    ShaderProgram::Unuse();
}

void PostProcessChain::Composite() {
    RenderContext::AssertRenderThread("PostProcessChain::Composite");
    CompositeToLdr();
    Present(false);
}

} // namespace gldx
