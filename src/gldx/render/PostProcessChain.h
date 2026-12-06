#ifndef GLDX_RENDER_POSTPROCESSCHAIN_H
#define GLDX_RENDER_POSTPROCESSCHAIN_H

/**
 * @file PostProcessChain.h
 * @brief HDR + MSAA + Bloom + ACES tone-map chain (plan "PostProcessChain").
 *
 * Frame flow, driven by the owner each frame (all render-thread):
 *   chain.Resize(fbw, fbh, samples);      // once, on (re)size
 *   chain.BeginScene();                   // bind (MSAA) HDR target, clear
 *   ...draw the 3D PBR scene...            // shadow pass may bind its own FBO
 *   chain.EndScene();                     // resolve MSAA -> single-sample HDR
 *   chain.RenderBloom();                  // bright pass + separable blur ping-pong
 *   chain.Composite();                    // compatibility: LDR composite + copy
 *   ...draw 2D HUD (SpriteBatch) onto the default FBO...
 *
 * New code may split presentation into CompositeToLdr() + Present(useFxaa).
 * Present always samples the LDR texture and writes only the default FBO.
 *
 * The 3D pass writes linear HDR (PBR/skybox shaders no longer tone-map); the
 * composite pass applies exposure + ACES filmic + gamma, so bloom interacts
 * with real HDR values (e.g. the sun disc).
 */

#include "gldx/render/Framebuffer.h"
#include "gldx/shader/ShaderProgram.h"
#include "gldx/core/VertexArray.h"
#include "gldx/texture/RenderTexture.h"

namespace gldx {

class PostProcessChain {
public:
    // Compile the pass shaders + create the shared fullscreen VAO. Render-thread.
    bool Init();

    // (Re)allocate every offscreen target for the given pixel size. The requested
    // mode is normalised to 1/2/4, then reduced to the shared driver limit;
    // samples() reports the actual selection. <=1 disables MSAA (direct HDR).
    void Resize(int width, int height, int msaaSamples);

    void BeginScene();

    // Single-sample mode only: use the caller's single-sample depth attachment
    // without clearing it. The HDR colour attachment is still cleared. The
    // external texture must match the chain's dimensions.
    void BeginSceneWithDepth(const RenderTexture& externalDepth);

    void EndScene();
    void RenderBloom();

    // HDR + bloom -> exposure -> ACES -> gamma, into the owned RGBA8 target.
    void CompositeToLdr();
    // Optional depth source for silhouette outlines. The chain owns the HDR
    // depth in Forward mode; Hybrid supplies its G-buffer depth instead.
    void SetOutlineDepth(const RenderTexture* depth) { outlineDepth_ = depth; }
    [[nodiscard]] const RenderTexture* outlineDepth() const noexcept { return outlineDepth_; }
    [[nodiscard]] const RenderTexture& hdrDepth() const noexcept { return hdrDepth_; }

    // LDR -> default framebuffer. FXAA runs in display/gamma space; false is a
    // plain copy. Neither path samples from the default framebuffer.
    void Present(bool fxaa);
    void Present(bool fxaa, int displayWidth, int displayHeight);

    // Backwards-compatible tonemap + plain present path.
    void Composite();

    void SetExposure(float e) noexcept { exposure_ = e; }
    void SetBloomStrength(float s) noexcept { bloomStrength_ = s; }
    void SetBloomThreshold(float t) noexcept { bloomThreshold_ = t; }
    void SetBloomIterations(int n) noexcept { bloomIterations_ = n < 1 ? 1 : (n > 6 ? 6 : n); }
    void SetAnimeStrength(float strength) noexcept { animeStrength_ = strength; }
    void SetOutlineStrength(float strength) noexcept { outlineStrength_ = strength; }

    [[nodiscard]] bool   msaaEnabled() const noexcept { return msaaSamples_ > 1; }
    [[nodiscard]] int    samples() const noexcept { return msaaSamples_; }
    [[nodiscard]] int    width()  const noexcept { return width_; }
    [[nodiscard]] int    height() const noexcept { return height_; }
    [[nodiscard]] bool   valid()  const noexcept { return hdrColor_.valid(); }
    [[nodiscard]] const RenderTexture& ldrColor() const noexcept { return ldrColor_; }

private:
    void DrawFullscreen();   // binds the empty VAO + issues a 3-vertex triangle

    // Scene targets.
    RenderTexture msaaColor_, msaaDepth_;   // multisampled (only when msaaSamples_ > 1)
    RenderTexture hdrColor_, hdrDepth_;      // single-sample HDR resolve + owned depth
    Framebuffer   msaaFbo_, hdrFbo_;

    // Gamma-encoded LDR target keeps the default framebuffer write-only.
    RenderTexture ldrColor_;
    Framebuffer   ldrFbo_;

    // Bloom targets (half resolution).
    RenderTexture bloomA_, bloomB_;
    Framebuffer   bloomFboA_, bloomFboB_;

    ShaderProgram bright_, blur_, composite_, fxaa_, copy_;
    VertexArray   emptyVao_;

    int width_ = 0, height_ = 0;
    int bloomW_ = 0, bloomH_ = 0;
    int msaaSamples_ = 1;
    int maxSamples_ = 1;                    // min(global, colour, depth) driver cap
    int bloomIterations_ = 2;

    float exposure_ = 1.0f;
    float animeStrength_ = 0.0f;
    float outlineStrength_ = 0.0f;
    const RenderTexture* outlineDepth_ = nullptr;
    float bloomStrength_ = 0.4f;
    float bloomThreshold_ = 1.0f;
    float bloomSoftKnee_ = 0.5f;
};

} // namespace gldx

#endif // GLDX_RENDER_POSTPROCESSCHAIN_H
