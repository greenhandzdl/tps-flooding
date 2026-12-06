#ifndef GLDX_SHADER_POSTPROCESSSHADERS_H
#define GLDX_SHADER_POSTPROCESSSHADERS_H

/**
 * @file PostProcessShaders.h
 * @brief Embedded GLSL (410 core) for the Phase 3 post-process chain.
 *
 * The geometry pass now renders linear HDR into an offscreen RGBA16F target
 * (MSAA-resolved), so tone mapping + gamma live here rather than in the PBR
 * shader. Passes:
 *   kBrightPass  -> extract pixels above a luminance threshold (bloom source)
 *   kBlur        -> separable gaussian blur (run horizontally then vertically)
 *   kComposite   -> scene + bloom, exposure, ACES filmic tone map, gamma
 *   kFxaa        -> antialias the gamma-encoded LDR image
 *   kCopy        -> copy the gamma-encoded LDR image unchanged
 *
 * All passes draw a single fullscreen triangle generated from gl_VertexID in
 * kPostVertex, so no vertex buffer is required.
 */

namespace gldx::shaders {

inline const char* kPostVertex = R"GLSL(#version 410 core
out vec2 vUV;
void main() {
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
)GLSL";

inline const char* kBrightPassFragment = R"GLSL(#version 410 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uImage;
uniform float uThreshold;   // linear luminance cut-off
uniform float uSoftKnee;

void main() {
    vec3 c = texture(uImage, vUV).rgb;
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float knee = max(uSoftKnee, 1e-4);
    // Bloom is the excess-energy contribution, not a second copy of every
    // bright pixel's full base colour. The soft knee joins lum-threshold
    // continuously and keeps c * (contribution/lum) energy-preserving.
    float soft = clamp(lum - uThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee);
    float contribution = max(max(lum - uThreshold, 0.0), soft);
    FragColor = vec4(c * (contribution / max(lum, 1e-4)), 1.0);
}
)GLSL";

inline const char* kBlurFragment = R"GLSL(#version 410 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uImage;
uniform vec2 uDirection;   // already scaled to texel size (and optional spread)

void main() {
    // 9-tap gaussian (sigma ~ 2): weights sum to 1.
    float w[5];
    w[0] = 0.227027; w[1] = 0.1945946; w[2] = 0.1216216;
    w[3] = 0.0540540; w[4] = 0.0162162;

    vec3 result = texture(uImage, vUV).rgb * w[0];
    for (int i = 1; i < 5; ++i) {
        vec2 off = uDirection * float(i);
        result += texture(uImage, vUV + off).rgb * w[i];
        result += texture(uImage, vUV - off).rgb * w[i];
    }
    FragColor = vec4(result, 1.0);
}
)GLSL";

inline const char* kCompositeFragment = R"GLSL(#version 410 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uScene;   // linear HDR (post-MSAA)
uniform sampler2D uBloom;   // blurred bright pass, linear HDR
uniform float     uBloomStrength;
uniform float     uExposure;
uniform float     uAnimeStrength;
uniform float     uOutlineStrength;
uniform vec2      uSceneTexel;
uniform sampler2D uSceneDepth;
uniform float     uUseDepthEdge;

float Luma(vec3 color) {
    return dot(color, vec3(0.2126, 0.7152, 0.0722));
}

vec3 DreamGrade(vec3 color, float strength) {
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    vec3 tint = mix(vec3(0.88, 0.96, 1.12), vec3(1.12, 0.92, 1.04),
                    smoothstep(0.08, 0.85, luma));
    vec3 lifted = color * tint + vec3(0.018, 0.008, 0.035);
    vec3 saturated = mix(vec3(luma), lifted, 1.12);
    return mix(color, saturated, clamp(strength, 0.0, 1.0));
}

vec3 ACESFilm(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 color = texture(uScene, vUV).rgb;
    float centerLuma = Luma(color);

    // Roberts-cross style edge detect. The four extra samples are skipped
    // entirely when the outline is disabled, so the toggle costs nothing in
    // the default path and the visible difference is unmistakable.
    float ink = 0.0;
    if (uOutlineStrength > 0.0) {
        vec2 t = uSceneTexel * 1.25;
        float l0 = Luma(texture(uScene, vUV + vec2( t.x,  t.y)).rgb);
        float l1 = Luma(texture(uScene, vUV + vec2(-t.x,  t.y)).rgb);
        float l2 = Luma(texture(uScene, vUV + vec2( t.x, -t.y)).rgb);
        float l3 = Luma(texture(uScene, vUV + vec2(-t.x, -t.y)).rgb);
        float diff = max(max(abs(centerLuma - l0), abs(centerLuma - l1)),
                         max(abs(centerLuma - l2), abs(centerLuma - l3)));
        // Two-scale response: a narrow core for the drawn contour plus a wide,
        // faint halo that fades out gradually instead of ending on a hard edge.
        float core = smoothstep(0.045, 0.16, diff);
        float halo = smoothstep(0.012, 0.13, diff);
        ink = (core * 0.62 + halo * 0.38) * clamp(uOutlineStrength, 0.0, 1.0);

        // Depth discontinuities catch silhouettes that share the background
        // colour, such as tree canopies against the forest behind them.
        if (uUseDepthEdge > 0.5) {
            float d0 = texture(uSceneDepth, vUV).r;
            float d1 = texture(uSceneDepth, vUV + vec2( t.x, 0.0)).r;
            float d2 = texture(uSceneDepth, vUV - vec2( t.x, 0.0)).r;
            float d3 = texture(uSceneDepth, vUV + vec2(0.0,  t.y)).r;
            float d4 = texture(uSceneDepth, vUV - vec2(0.0,  t.y)).r;
            float width = max(fwidth(d0), 1.0e-6);
            float depthEdge = max(max(abs(d0 - d1), abs(d0 - d2)),
                                 max(abs(d0 - d3), abs(d0 - d4))) / width;
            // Gradient fade: full strength right on the silhouette, fading
            // smoothly over the next couple of pixels.
            float depthInk = smoothstep(1.1, 5.0, depthEdge) * 0.85
                           + smoothstep(0.6, 1.6, depthEdge) * 0.15;
            ink = max(ink, depthInk * clamp(uOutlineStrength, 0.0, 1.0));
        }
    }

    color += texture(uBloom, vUV).rgb * uBloomStrength;
    color *= uExposure;
    color = DreamGrade(color, uAnimeStrength);
    color = ACESFilm(color);
    color = pow(color, vec3(1.0 / 2.2));
    // Deep indigo ink reads as a drawn contour over both bright and dark areas.
    color = mix(color, vec3(0.10, 0.12, 0.22), clamp(ink, 0.0, 1.0));
    FragColor = vec4(color, 1.0);
}
)GLSL";

// FXAA operates on the gamma-encoded RGBA8 result, not on linear HDR. This is
// the classic five-neighbour edge-direction implementation with an eight-pixel
// search cap; clamp-to-edge on the source texture handles screen boundaries.
inline const char* kFxaaFragment = R"GLSL(#version 410 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uImage;
uniform vec2 uTexelSize;

float FxaaLuma(vec3 rgb) {
    return dot(rgb, vec3(0.299, 0.587, 0.114));
}

void main() {
    vec3 rgbNW = texture(uImage, vUV + vec2(-1.0, -1.0) * uTexelSize).rgb;
    vec3 rgbNE = texture(uImage, vUV + vec2( 1.0, -1.0) * uTexelSize).rgb;
    vec3 rgbSW = texture(uImage, vUV + vec2(-1.0,  1.0) * uTexelSize).rgb;
    vec3 rgbSE = texture(uImage, vUV + vec2( 1.0,  1.0) * uTexelSize).rgb;
    vec3 rgbM  = texture(uImage, vUV).rgb;

    float lumaNW = FxaaLuma(rgbNW);
    float lumaNE = FxaaLuma(rgbNE);
    float lumaSW = FxaaLuma(rgbSW);
    float lumaSE = FxaaLuma(rgbSE);
    float lumaM  = FxaaLuma(rgbM);
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));

    vec2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125,
                          0.0078125);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, vec2(-8.0), vec2(8.0)) * uTexelSize;

    vec3 rgbA = 0.5 * (
        texture(uImage, vUV + dir * (1.0 / 3.0 - 0.5)).rgb +
        texture(uImage, vUV + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 rgbB = rgbA * 0.5 + 0.25 * (
        texture(uImage, vUV + dir * -0.5).rgb +
        texture(uImage, vUV + dir *  0.5).rgb);

    float lumaB = FxaaLuma(rgbB);
    FragColor = vec4((lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB, 1.0);
}
)GLSL";

inline const char* kCopyFragment = R"GLSL(#version 410 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uImage;

void main() {
    FragColor = texture(uImage, vUV);
}
)GLSL";

} // namespace gldx::shaders

#endif // GLDX_SHADER_POSTPROCESSSHADERS_H
