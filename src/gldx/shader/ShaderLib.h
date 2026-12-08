#ifndef GLDX_SHADER_SHADERLIB_H
#define GLDX_SHADER_SHADERLIB_H

/**
 * @file ShaderLib.h
 * @brief Embedded GLSL (410 core) for the Phase 2 forward renderer.
 *
 * Grouped families:
 *   - PBR:        metallic/roughment forward shader with IBL + cascaded shadows.
 *   - Styles:     per-node Gooch + Blinn-Phong alternatives, independently linked.
 *   - DepthOnly:  shadow-caster pass (writes only gl_FragDepth via fixed function).
 *   - Skybox:     samples the source environment cube as the background.
 *
 * Uniform-buffer binding points are assigned from C++ (GLSL 4.10 has no
 * layout(binding=...) on uniform blocks): ShaderProgram::SetBlockBinding maps
 *   LightingBlock -> 1 (gldx::LightBuffer::kBinding)
 *   ShadowBlock   -> 2 (gldx::CascadedShadowMap::kShadowBinding)
 * Texture unit conventions are documented on PbrMaterial.
 */

#include <glad/gl.h>

#include "gldx/shader/ToonShaders.h"

#include <string>

namespace gldx::shaders {

// ---------------------------------------------------------------------------
// PBR
// ---------------------------------------------------------------------------
inline const char* kPbrVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
layout(location=3) in vec3 aTangent;

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform mat3 uNormalMatrix;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec3 vTangent;

void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    vNormal   = uNormalMatrix * aNormal;
    vTangent  = uNormalMatrix * aTangent;
    vUV       = aUV;
    gl_Position = uViewProj * wp;
}
)GLSL";

inline const std::string kPbrFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vTangent;
out vec4 FragColor;

// Point-light struct (declared at global scope: GLSL forbids type definitions
// inside a uniform block). std140 lays two vec4 members out as 32 B/element,
// matching gldx::PointLightGpu's interleaved array in LightingBlockGpu.
struct PL { vec4 posRange; vec4 colorIntensity; };

layout(std140) uniform LightingBlock {
    vec4  cameraPos;
    vec4  dirColor;       // sun rgb, intensity in w
    vec4  dirDirection;   // sun travel direction xyz
    vec4  ambientTint;
    ivec4 pointCount;
    PL points[32];
    vec4  fogColor;       // linear HDR rgb + pad
    vec4  fogParams;      // x enabled, y start, z end
};
layout(std140) uniform ShadowBlock {
    mat4 lightMat[4];
    vec4 cascadeSplits;
    vec4 shadowParams;
    vec4 cascadeTexel;   // world size of one shadow texel per cascade    // x = cascade count
};

// Omnidirectional point-shadow for the single nearest lamp (night / dusk).
// Separate block and binding from the cascades so the two never interleave.
layout(std140) uniform PointShadowBlock {
    mat4 pointShadowMat[6];
    vec4 pointShadowInfo;   // x = valid (0/1)
    vec4 pointShadowLight;  // xyz = lamp position, w = range (m)
};
uniform samplerCube uPointShadow;

// Cube depth compare done by hand (a driver compare sampler is unreliable on
// this project's targets, same reason the cascades compare manually). The
// lamp position is matched against the UBO's point list so only the lamp that
// owns the shadow cube is darkened; every other lamp stays unshadowed.
float PointShadowFactor(vec3 worldPos, vec3 lightPos, float range) {
    if (pointShadowInfo.x < 0.5) return 1.0;
    float distLight = distance(pointShadowLight.xyz, lightPos);
    if (distLight > 0.01) return 1.0;   // this lamp is not the shadowed one
    vec3 toLight = lightPos - worldPos;
    float dist = length(toLight);
    if (dist >= range) return 1.0;
    // The cube depth was rendered from the lamp, so a sample direction
    // must point from the lamp toward the fragment. Using toLight (fragment ->
    // lamp) samples the opposite hemisphere: the shadow lands on the wrong
    // side, or reads sky depth and disappears entirely.
    vec3 dir = -toLight / max(dist, 1e-4);
    // Depth stored by the face render is normalised over the same [0.1,range]
    // frustum, so compare a normalised distance against it.
    float projDist = clamp(dist / max(range, 1e-3), 0.0, 1.0);
    float text = 1.0 / 512.0;
    // Bias scales with distance: the cube texel footprint grows with distance
    // from the lamp, so a fixed bias is acne up close and detached far away.
    float bias = 0.0025 * (0.4 + dist / max(range, 1e-3) * 1.6);
    vec3 up = abs(dir.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 right = normalize(cross(dir, up));
    vec3 upv = cross(right, dir);
    float s = 0.0;
    for (int i = 0; i < 5; ++i) {
        vec2 off;
        if (i == 0) off = vec2(0.0, 0.0);
        else if (i == 1) off = vec2(1.0, 0.0);
        else if (i == 2) off = vec2(-1.0, 0.0);
        else if (i == 3) off = vec2(0.0, 1.0);
        else off = vec2(0.0, -1.0);
        vec3 sampleDir = normalize(dir + (right * off.x + upv * off.y) * (text * 2.0));
        float stored = texture(uPointShadow, sampleDir).r;
        s += (projDist - bias <= stored) ? 1.0 : 0.0;
    }
    return s / 5.0;
}

uniform sampler2D uAlbedo;
uniform sampler2D uMetalRough;   // G = roughness, B = metallic
uniform sampler2D uAo;
uniform sampler2D uNormal;       // tangent-space, sRGB off
uniform sampler2DArray uShadowMap;
uniform samplerCube uIrradiance;
uniform samplerCube uPrefilter;
uniform sampler2D   uBrdfLut;

uniform int   uHasAlbedo;
uniform int   uHasMetalRough;
uniform int   uHasNormal;
uniform int   uHasAo;
uniform int   uUseShadow;
uniform int   uUseIbl;
uniform vec3  uEmission;
uniform vec4  uBaseColor;        // rgba fallback
uniform float uMetallic;
uniform float uRoughness;
uniform float uNormalScale;
uniform float uAlphaCutoff;

const float PI = 3.14159265359;

vec3 GetNormal() {
    vec3 n = normalize(vNormal);
    if (uHasNormal == 1) {
        vec3 t = normalize(vTangent);
        t = normalize(t - dot(t, n) * n);
        vec3 b = cross(n, t);
        mat3 tbn = mat3(t, b, n);
        vec3 mapped = texture(uNormal, vUV).rgb * 2.0 - 1.0;
        mapped.xy *= uNormalScale;
        n = normalize(tbn * mapped);
    }
    return n;
}

// Linear distance fog in world space. A no-op branch when the CPU side left
// fog disabled, so the default look of every program is unchanged; the mix
// happens in linear HDR before the composite tone map, which keeps far
// geometry fading into the sky instead of into a tone-mapped grey.
vec3 ApplyFog(vec3 color, vec3 worldPos) {
    if (fogParams.x < 0.5) return color;
    float dist = length(cameraPos.xyz - worldPos);
    float t = clamp((dist - fogParams.y) / max(fogParams.z - fogParams.y, 1e-4), 0.0, 1.0);
    return mix(color, fogColor.rgb, t);
}

float DistributionGGX(vec3 N, vec3 H, float rough) {
    float a = rough * rough;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float d = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / (PI * d * d + 1e-7);
}
float GeometrySchlickGGX(float NdotV, float rough) {
    float r = (rough + 1.0);
    float k = (r * r) / 8.0;
    return NdotV / (NdotV * (1.0 - k) + k);
}
float GeometrySmith(vec3 N, vec3 V, vec3 L, float rough) {
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return GeometrySchlickGGX(NdotV, rough) * GeometrySchlickGGX(NdotL, rough);
}
vec3 FresnelSchlick(float cosT, vec3 F0) {
    cosT = clamp(cosT, 0.0, 1.0);
    return F0 + (1.0 - F0) * pow(1.0 - cosT, 5.0);
}
vec3 FresnelSchlickRoughness(float cosT, vec3 F0, float rough) {
    cosT = clamp(cosT, 0.0, 1.0);
    return F0 + (max(vec3(1.0 - rough), F0) - F0) * pow(1.0 - cosT, 5.0);
}

// Choose cascade by view-space depth vs split distances.
float CascadeLayer(float viewDepth) {
    if (viewDepth < cascadeSplits.x) return 0.0;
    if (viewDepth < cascadeSplits.y) return 1.0;
    if (viewDepth < cascadeSplits.z) return 2.0;
    return 3.0;
}

float SampleCascade(vec3 worldPos, vec3 N, vec3 L, float layer) {
    float texelWorld = cascadeTexel[int(layer)];
    vec4 lp = lightMat[int(layer)] * vec4(worldPos + N * texelWorld * 1.5, 1.0);
    vec3 proj = lp.xyz / lp.w * 0.5 + 0.5;
    if (proj.z > 1.0) return 1.0;
    ivec3 sz = textureSize(uShadowMap, 0);
    vec2 texel = 1.0 / vec2(sz.xy);
    // shadowParams.z is the penumbra width in *texels* (see
    // ShadowQualityPreset). Staying in texel space is what keeps the soft edge
    // consistent across cascades: their texel footprints differ by more than
    // 50x, so a world-metre kernel would leave the far cascades with a
    // sub-texel radius (raw depth-map steps, visible as grain on large ground
    // areas) and the near ones clamped out.
    float radius = shadowParams.z > 0.0 ? clamp(shadowParams.z, 0.25, 16.0) : 0.85;
    float biasScale = shadowParams.w > 0.0 ? shadowParams.w : 1.0;
    // proj.z lives in [0,1] over the cascade's 2.5*radius depth range, so a
    // world-metre bias must be divided by that range (texelWorld = 2*radius/res,
    // hence depthRange = 1.25*texelWorld*res). Skipping that makes the effective
    // world bias grow with radius^2: far cascades peter-pan and the shadow
    // detaches from its caster (doubled/ghosted edges).
    float depthRange = 1.25 * texelWorld * float(sz.x);   // == 2.5 * radius
    float bias = max(texelWorld * 0.08 * (1.0 - dot(N, L)), texelWorld * 0.02)
               * biasScale / max(depthRange, 1.0e-5);
    // Vogel-disk PCF: taps are spread uniformly over the kernel disk at *any*
    // radius, so a wide penumbra stays a continuous gradient. A fixed 3x3/5x5
    // grid advances one full `radius` per tap, which at the soft preset's wide
    // kernel skips whole occluders and breaks the shadow into disconnected
    // patches. Tap count grows with the kernel so small kernels stay cheap.
    // Enough taps that the disk is sampled on a sub-2-texel pitch: below that
    // the bilinear filter blends neighbouring taps and the penumbra reads as a
    // clean gradient. The spiral is deterministic (no per-pixel jitter), so a
    // frozen frame is bit-reproducible and the flat ground stays noise-free -
    // jitter would trade the regular spiral pattern for measurable grain
    // (0.75 vs 0.05 grey levels of adjacent-pixel difference).
    int taps = radius > 4.0 ? 32 : (radius > 2.0 ? 20 : 12);
    float s = 0.0;
    for (int i = 0; i < 32; ++i) {
        if (i >= taps) break;
        float fi = float(i);
        float diskRadius = sqrt((fi + 0.5) / float(taps));
        float theta = fi * 2.39996322972865332;   // golden angle
        vec2 uv = proj.xy + vec2(cos(theta), sin(theta)) * (diskRadius * radius * texel);
        // Samples outside the light frustum count as lit: clamping them to the
        // border texel would otherwise fabricate shadows everywhere.
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) { s += 1.0; continue; }
        float stored = textureLod(uShadowMap, vec3(uv, layer), 0.0).r;
        s += (proj.z - bias <= stored) ? 1.0 : 0.0;
    }
    return s / float(taps);
}

float ShadowFactor(vec3 worldPos, vec3 N, vec3 L) {
    if (uUseShadow != 1) return 1.0;
    float viewDepth = length(worldPos - cameraPos.xyz);
    float layer = CascadeLayer(viewDepth);
    float shadow = SampleCascade(worldPos, N, L, layer);
    // Cascade blending: near a split, also sample the next cascade and lerp.
    // Without this the same caster is projected with two different light
    // matrices and shows up as two displaced shadows (ghosting).
    float splitDist = cascadeSplits[int(layer)];
    float blendStart = splitDist * 0.85;
    if (layer < 3.0 && viewDepth > blendStart) {
        float nextShadow = SampleCascade(worldPos, N, L, layer + 1.0);
        shadow = mix(shadow, nextShadow, smoothstep(blendStart, splitDist, viewDepth));
    }
    return shadow;
}

)GLSL") + kToonLighting + kLightFalloff + R"GLSL(
void main() {
    vec3 albedo = uBaseColor.rgb;
    float alpha = uBaseColor.a;
    if (uHasAlbedo == 1) {
        vec4 t = texture(uAlbedo, vUV);
        albedo *= t.rgb;
        alpha *= t.a;
    }
    if (alpha < uAlphaCutoff) discard;

    float metallic  = uMetallic;
    float roughness = uRoughness;
    if (uHasMetalRough == 1) {
        vec2 mr = texture(uMetalRough, vUV).gb;
        metallic  = mr.y;
        roughness = mr.x;
    }
    roughness = clamp(roughness, 0.035, 1.0);
    float ao = (uHasAo == 1) ? texture(uAo, vUV).r : 1.0;

    vec3 N = GetNormal();
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    vec3 Lo = vec3(0.0);

    // Directional (sun).
    float sunShadow = 1.0;
    {
        vec3 L = normalize(-dirDirection.xyz);
        vec3 H = normalize(V + L);
        float NdotL = max(dot(N, L), 0.0);
        vec3 radiance = dirColor.rgb * dirColor.w;
        vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);
        float D = DistributionGGX(N, H, roughness);
        float G = GeometrySmith(N, V, L, roughness);
        vec3 spec = (D * G * F) / max(4.0 * max(dot(N, V), 0.0) * NdotL + 1e-4, 1e-4);
        vec3 kD = (1.0 - F) * (1.0 - metallic);
        spec *= 1.6;   // restrained HDR highlight; rough ground should stay matte
        sunShadow = ShadowFactor(vWorldPos, N, L);
        Lo += (kD * albedo / PI + spec) * radiance * NdotL * sunShadow;
    }

    // Point lights.
    for (int i = 0; i < pointCount.x; ++i) {
        vec3 p = points[i].posRange.xyz;
        float range = points[i].posRange.w;
        vec3 color = points[i].colorIntensity.rgb * points[i].colorIntensity.w;
        // Local shadow: the shadowed lamp occludes what it cannot reach, so a
        // surface the lamp loses sight of stops receiving its warm light even
        // while the moon's cascade shadow says otherwise.
        float pointShadow = PointShadowFactor(vWorldPos, p, range);
        vec3 d = p - vWorldPos;
        float dist = length(d);
        vec3 L = d / max(dist, 1e-4);
        float atten = LightFalloff(dist, range);
        vec3 H = normalize(V + L);
        float NdotL = max(dot(N, L), 0.0);
        vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);
        float D = DistributionGGX(N, H, roughness);
        float G = GeometrySmith(N, V, L, roughness);
        vec3 spec = (D * G * F) / max(4.0 * max(dot(N, V), 0.0) * NdotL + 1e-4, 1e-4);
        vec3 kD = (1.0 - F) * (1.0 - metallic);
        Lo += (kD * albedo / PI + spec) * color * atten * NdotL * pointShadow;
    }

    // Image-based ambient + specular.
    vec3 ambient = ambientTint.rgb * albedo * ao;
    if (uUseIbl == 1) {
        vec3 kS = FresnelSchlickRoughness(max(dot(N, V), 0.0), F0, roughness);
        vec3 kD = (1.0 - kS) * (1.0 - metallic);
        vec3 irradiance = texture(uIrradiance, N).rgb;
        vec3 diffuse = irradiance * albedo;
        float maxMip = float(textureQueryLod(uPrefilter, N).y);
        vec3 R = reflect(-V, N);
        vec3 prefiltered = textureLod(uPrefilter, R, roughness * maxMip).rgb;
        vec2 brdf = texture(uBrdfLut, vec2(max(dot(N, V), 0.0), roughness)).rg;
        vec3 specular = prefiltered * (F0 * brdf.x + brdf.y);
        ambient = kD * diffuse + specular;
        ambient *= ao;
    }

    // Ambient/IBL is not occluded by the shadow map, so without this term a
    // fully shadowed surface stays almost as bright as a lit one and the
    // shadow becomes invisible. Darken ambient in shadow to keep a readable
    // penumbra contrast while preserving the environment's colour.
    vec3 color = ambient * mix(0.30, 1.0, sunShadow) + Lo + uEmission;
    // Linear HDR output; exposure + ACES tone map + gamma live in the Phase 3
    // post-process composite (see PostProcessShaders.h / PostProcessChain).
    color = ApplyFog(color, vWorldPos);
    FragColor = vec4(color, alpha);
}
)GLSL";

// ---------------------------------------------------------------------------
// Per-node non-PBR alternatives. They share PBR's vertex stage, material
// uniform names, LightingBlock/ShadowBlock layouts and linear-HDR contract.
// Each is linked as its own program; switching a node never recompiles GLSL.
// ---------------------------------------------------------------------------
inline constexpr const char* kStyleFragmentCommon = R"GLSL(
struct PL { vec4 posRange; vec4 colorIntensity; };
layout(std140) uniform LightingBlock {
    vec4 cameraPos;
    vec4 dirColor;
    vec4 dirDirection;
    vec4 ambientTint;
    ivec4 pointCount;
    PL points[32];
    vec4 fogColor;
    vec4 fogParams;
};
layout(std140) uniform ShadowBlock {
    mat4 lightMat[4];
    vec4 cascadeSplits;
    vec4 shadowParams;
    vec4 cascadeTexel;   // world size of one shadow texel per cascade
};
// Point shadow for the single nearest lamp (see the PBR block for the rationale).
layout(std140) uniform PointShadowBlock {
    mat4 pointShadowMat[6];
    vec4 pointShadowInfo;   // x = valid (0/1)
    vec4 pointShadowLight;  // xyz = lamp position, w = range (m)
};
uniform samplerCube uPointShadow;
float PointShadowFactor(vec3 worldPos, vec3 lightPos, float range) {
    if (pointShadowInfo.x < 0.5) return 1.0;
    if (distance(pointShadowLight.xyz, lightPos) > 0.01) return 1.0;
    vec3 toLight = lightPos - worldPos;
    float dist = length(toLight);
    if (dist >= range) return 1.0;
    // The cube depth was rendered from the lamp, so a sample direction
    // must point from the lamp toward the fragment. Using toLight (fragment ->
    // lamp) samples the opposite hemisphere: the shadow lands on the wrong
    // side, or reads sky depth and disappears entirely.
    vec3 dir = -toLight / max(dist, 1e-4);
    float projDist = clamp(dist / max(range, 1e-3), 0.0, 1.0);
    float text = 1.0 / 512.0;
    float bias = 0.0025 * (0.4 + dist / max(range, 1e-3) * 1.6);
    vec3 up = abs(dir.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 right = normalize(cross(dir, up));
    vec3 upv = cross(right, dir);
    float s = 0.0;
    for (int i = 0; i < 5; ++i) {
        vec2 off;
        if (i == 0) off = vec2(0.0, 0.0);
        else if (i == 1) off = vec2(1.0, 0.0);
        else if (i == 2) off = vec2(-1.0, 0.0);
        else if (i == 3) off = vec2(0.0, 1.0);
        else off = vec2(0.0, -1.0);
        vec3 sampleDir = normalize(dir + (right * off.x + upv * off.y) * (text * 2.0));
        float stored = texture(uPointShadow, sampleDir).r;
        s += (projDist - bias <= stored) ? 1.0 : 0.0;
    }
    return s / 5.0;
}
uniform sampler2D uAlbedo;
uniform sampler2D uMetalRough;
uniform sampler2D uAo;
uniform sampler2D uNormal;
uniform sampler2DArray uShadowMap;
uniform int uHasAlbedo;
uniform int uHasMetalRough;
uniform int uHasNormal;
uniform int uHasAo;
uniform int uUseShadow;
uniform vec3 uEmission;
uniform vec4 uBaseColor;
uniform float uMetallic;
uniform float uRoughness;
uniform float uNormalScale;
uniform float uAlphaCutoff;

vec3 StyleNormal() {
    vec3 n = normalize(vNormal);
    if (uHasNormal == 1) {
        vec3 t = normalize(vTangent);
        t = normalize(t - dot(t, n) * n);
        vec3 b = cross(n, t);
        vec3 mapped = texture(uNormal, vUV).rgb * 2.0 - 1.0;
        mapped.xy *= uNormalScale;
        n = normalize(mat3(t, b, n) * mapped);
    }
    return n;
}
vec4 StyleAlbedoAlpha() {
    vec4 result = uBaseColor;
    if (uHasAlbedo == 1) {
        vec4 texel = texture(uAlbedo, vUV);
        result.rgb *= texel.rgb;
        result.a *= texel.a;
    }
    return result;
}
vec3 StyleFog(vec3 color, vec3 worldPos) {
    if (fogParams.x < 0.5) return color;
    float dist = length(cameraPos.xyz - worldPos);
    float t = clamp((dist - fogParams.y) / max(fogParams.z - fogParams.y, 1e-4), 0.0, 1.0);
    return mix(color, fogColor.rgb, t);
}
float StyleSampleCascade(vec3 worldPos, vec3 N, vec3 L, float layer) {
    float texelWorld = cascadeTexel[int(layer)];
    vec4 lp = lightMat[int(layer)] * vec4(worldPos + N * texelWorld * 1.5, 1.0);
    vec3 proj = lp.xyz / lp.w * 0.5 + 0.5;
    if (proj.z > 1.0) return 1.0;
    ivec3 sz = textureSize(uShadowMap, 0);
    vec2 texel = 1.0 / vec2(sz.xy);
    // The penumbra width is given in metres, so it stays visually the same
    // across cascades and resolutions. Convert it to texels for this layer.
    // shadowParams.z is the penumbra width in *texels* (see
    // ShadowQualityPreset). Staying in texel space is what keeps the soft edge
    // consistent across cascades: their texel footprints differ by more than
    // 50x, so a world-metre kernel would leave the far cascades with a
    // sub-texel radius (raw depth-map steps, visible as grain on large ground
    // areas) and the near ones clamped out.
    float radius = shadowParams.z > 0.0 ? clamp(shadowParams.z, 0.25, 16.0) : 0.85;
    float biasScale = shadowParams.w > 0.0 ? shadowParams.w : 1.0;
    // proj.z lives in [0,1] over the cascade's 2.5*radius depth range, so a
    // world-metre bias must be divided by that range (texelWorld = 2*radius/res,
    // hence depthRange = 1.25*texelWorld*res). Skipping that makes the effective
    // world bias grow with radius^2: far cascades peter-pan and the shadow
    // detaches from its caster (doubled/ghosted edges).
    float depthRange = 1.25 * texelWorld * float(sz.x);   // == 2.5 * radius
    float bias = max(texelWorld * 0.08 * (1.0 - dot(N, L)), texelWorld * 0.02)
               * biasScale / max(depthRange, 1.0e-5);
    // Vogel-disk PCF: taps are spread uniformly over the kernel disk at *any*
    // radius, so a wide penumbra stays a continuous gradient. A fixed 3x3/5x5
    // grid advances one full `radius` per tap, which at the soft preset's wide
    // kernel skips whole occluders and breaks the shadow into disconnected
    // patches. Tap count grows with the kernel so small kernels stay cheap.
    // Enough taps that the disk is sampled on a sub-2-texel pitch: below that
    // the bilinear filter blends neighbouring taps and the penumbra reads as a
    // clean gradient. The spiral is deterministic (no per-pixel jitter), so a
    // frozen frame is bit-reproducible and the flat ground stays noise-free -
    // jitter would trade the regular spiral pattern for measurable grain
    // (0.75 vs 0.05 grey levels of adjacent-pixel difference).
    int taps = radius > 4.0 ? 32 : (radius > 2.0 ? 20 : 12);
    float s = 0.0;
    for (int i = 0; i < 32; ++i) {
        if (i >= taps) break;
        float fi = float(i);
        float diskRadius = sqrt((fi + 0.5) / float(taps));
        float theta = fi * 2.39996322972865332;   // golden angle
        vec2 uv = proj.xy + vec2(cos(theta), sin(theta)) * (diskRadius * radius * texel);
        // Samples outside the light frustum count as lit: clamping them to the
        // border texel would otherwise fabricate shadows everywhere.
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) { s += 1.0; continue; }
        float stored = textureLod(uShadowMap, vec3(uv, layer), 0.0).r;
        s += (proj.z - bias <= stored) ? 1.0 : 0.0;
    }
    return s / float(taps);
}
float StyleShadow(vec3 worldPos, vec3 N, vec3 L) {
    if (uUseShadow != 1) return 1.0;
    float viewDepth = length(worldPos - cameraPos.xyz);
    float layer = 3.0;
    if (viewDepth < cascadeSplits.x) layer = 0.0;
    else if (viewDepth < cascadeSplits.y) layer = 1.0;
    else if (viewDepth < cascadeSplits.z) layer = 2.0;
    float shadow = StyleSampleCascade(worldPos, N, L, layer);
    // Cascade blending near a split: the same caster is projected with two
    // different light matrices across the boundary and shows up as two
    // displaced shadow edges (ghosting) without this lerp.
    float splitDist = cascadeSplits[int(layer)];
    float blendStart = splitDist * 0.85;
    if (layer < 3.0 && viewDepth > blendStart) {
        float nextShadow = StyleSampleCascade(worldPos, N, L, layer + 1.0);
        shadow = mix(shadow, nextShadow, smoothstep(blendStart, splitDist, viewDepth));
    }
    return shadow;
}
)GLSL";

inline const std::string kGoochFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vTangent;
out vec4 FragColor;
)GLSL") + kStyleFragmentCommon + kToonLighting + kLightFalloff + R"GLSL(
void main() {
    vec4 surface = StyleAlbedoAlpha();
    if (surface.a < uAlphaCutoff) discard;
    vec3 albedo = ToonSaturate(surface.rgb, 1.16);
    vec3 N = StyleNormal();
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    vec3 L = normalize(-dirDirection.xyz);
    float NoL = max(dot(N, L), 0.0);
    vec3 color = ToonCoolTint(albedo, NoL) * (ambientTint.rgb + dirColor.rgb * dirColor.w * 0.42);
    color += ambientTint.rgb * albedo * 0.22;
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0);
    color += rim * 0.025 * dirColor.rgb * dirColor.w * albedo;
    color *= mix(0.70, 1.0, StyleShadow(vWorldPos, N, L));
    for (int i = 0; i < pointCount.x; ++i) {
        vec3 d = points[i].posRange.xyz - vWorldPos;
        float dist = length(d);
        float range = points[i].posRange.w;
        vec3 pl = d / max(dist, 1e-4);
        float atten = LightFalloff(dist, range);
        float dWrapped = ToonRamp(dot(N, pl));
        float pointShadow = PointShadowFactor(vWorldPos, points[i].posRange.xyz, range);
        color += albedo * points[i].colorIntensity.rgb * points[i].colorIntensity.w
               * atten * dWrapped * 0.18 * pointShadow;
    }
    FragColor = vec4(StyleFog(color + uEmission, vWorldPos), surface.a);
}
)GLSL";

inline const std::string kBlinnPhongFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vTangent;
out vec4 FragColor;
)GLSL") + kStyleFragmentCommon + kToonLighting + kLightFalloff + R"GLSL(
void main() {
    vec4 surface = StyleAlbedoAlpha();
    if (surface.a < uAlphaCutoff) discard;
    vec3 albedo = surface.rgb;
    float metallic = uMetallic;
    float roughness = uRoughness;
    if (uHasMetalRough == 1) {
        vec2 mr = texture(uMetalRough, vUV).gb;
        metallic = mr.y;
        roughness = mr.x;
    }
    roughness = clamp(roughness, 0.035, 1.0);
    float ao = (uHasAo == 1) ? texture(uAo, vUV).r : 1.0;
    albedo = ToonSaturate(albedo, 1.14);
    vec3 specularTint = mix(vec3(0.04), albedo, metallic);
    vec3 N = StyleNormal();
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    vec3 color = ambientTint.rgb * albedo * ao;

    vec3 L = normalize(-dirDirection.xyz);
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float spec = ToonSpecular(N, H, NoL);
    // Banded diffuse and a bounded toon highlight replace the harsh white
    // specular points, while Lambert still keeps the same energy scale as PBR.
    vec3 diffuse = ToonTint(albedo, NoL) * NoL / 3.14159265359;
    float shadow = StyleShadow(vWorldPos, N, L);
    color += (diffuse + specularTint * spec * 0.35)
           * dirColor.rgb * dirColor.w * shadow;

    for (int i = 0; i < pointCount.x; ++i) {
        vec3 d = points[i].posRange.xyz - vWorldPos;
        float dist = length(d);
        float range = points[i].posRange.w;
        vec3 pl = d / max(dist, 1e-4);
        vec3 ph = normalize(V + pl);
        float atten = LightFalloff(dist, range);
        float pNoL = max(dot(N, pl), 0.0);
        float pSpec = ToonSpecular(N, ph, pNoL);
        float pointShadow = PointShadowFactor(vWorldPos, points[i].posRange.xyz, range);
        color += (albedo * (1.0 - metallic) * pNoL / 3.14159265359
                  + specularTint * pSpec * 0.35)
               * points[i].colorIntensity.rgb * points[i].colorIntensity.w * atten * pointShadow;
    }
    FragColor = vec4(StyleFog(color + uEmission, vWorldPos), surface.a);
}
)GLSL";

// ---------------------------------------------------------------------------
// Depth-only (shadow casters)
// ---------------------------------------------------------------------------
inline const char* kDepthVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
uniform mat4 uModel;
uniform mat4 uLightMat;
void main() { gl_Position = uLightMat * uModel * vec4(aPos, 1.0); }
)GLSL";

inline const char* kDepthFragment = R"GLSL(#version 410 core
void main() { }
)GLSL";

// ---------------------------------------------------------------------------
// Point-light (omnidirectional) depth: writes LINEAR distance/range into
// gl_FragDepth so the shader can compare a linear distance against it. The
// cascade depth above keeps the perspective depth buffer verbatim, which is
// non-linear; comparing it against length(light - world)/range is wrong and
// makes lit fragments look occluded (the lamp appears to switch off) or
// leaves the shadow without any soft falloff.
// ---------------------------------------------------------------------------
inline const char* kPointDepthVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
uniform mat4 uViewProj;
uniform mat4 uModel;
out vec3 vWorldPos;
void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    gl_Position = uViewProj * world;
}
)GLSL";

inline const char* kPointDepthInstancedVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
layout(location=4) in mat4 aInstance;   // instance transform (locations 4-7)
uniform mat4 uViewProj;
uniform vec3 uLightPos;                 // the lamp this cube belongs to
uniform float uRange;                   // its reach in metres
out vec3 vWorldPos;
void main() {
    vec4 world = aInstance * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    gl_Position = uViewProj * world;
    // A lamp reaches uRange metres and the cube is written for that lamp alone,
    // so an instance beyond it can never appear in the depth map. The vegetation
    // field is ~1400 trees spread over 400 m while a lamp covers 24 m, so without
    // this test better than 99% of the instances are transform+rasterised six
    // times per frame for nothing. Collapsing them to a degenerate clip position
    // keeps one draw call and lets the hardware discard them before
    // rasterisation.
    if (distance(world.xyz, uLightPos) > uRange) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);  // outside the clip volume
    }
}
)GLSL";

inline const char* kPointDepthFragment = R"GLSL(#version 410 core
in vec3 vWorldPos;
uniform vec3 uLightPos;
uniform float uRange;
void main() {
    // Linear 0..1 over the lamp range, matching the sampler comparison.
    gl_FragDepth = clamp(distance(vWorldPos, uLightPos) / max(uRange, 0.001), 0.0, 1.0);
}
)GLSL";

// ---------------------------------------------------------------------------
// Skybox background
// ---------------------------------------------------------------------------
inline const char* kSkyboxVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
uniform mat4 uViewProj;
out vec3 vDir;
void main() {
    vDir = aPos;
    vec4 p = uViewProj * vec4(aPos, 1.0);
    gl_Position = p.xyww;   // force max depth
}
)GLSL";

inline const char* kSkyboxFragment = R"GLSL(#version 410 core
in vec3 vDir;
out vec4 FragColor;
uniform samplerCube uEnv;
void main() {
    // Linear HDR sky; the post composite tone-maps it like the rest of the
    // scene so the sun disc blooms consistently with emissive geometry.
    vec3 c = texture(uEnv, normalize(vDir)).rgb;
    FragColor = vec4(c, 1.0);
}
)GLSL";

// ---------------------------------------------------------------------------
// Instanced (Phase 4): per-instance model matrix + colour, lit by the sun from
// the shared LightingBlock UBO. No textures are sampled, so it sidesteps the
// sampler-type / placeholder concerns entirely and stays a cheap perf demo.
// ---------------------------------------------------------------------------
inline const char* kInstancedVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=4) in mat4 aInstance;   // consumes locations 4,5,6,7
layout(location=8) in vec4 aColor;
layout(location=9) in vec4 aVertexColor;

uniform mat4 uViewProj;

out vec3 vWorldPos;
out vec3 vNormal;
out vec4 vColor;

void main() {
    vec4 wp = aInstance * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    // Rigid instance transform (rotation + uniform scale): the normal matrix is
    // just the upper 3x3 with the scale factored out by normalise(); GLSL 4.10
    // has no inverse(), so we avoid it deliberately.
    vNormal   = normalize(mat3(aInstance) * aNormal);
    // Instance tone times the vertex's own. Multiplying rather than picking one
    // keeps a colourless (all-white) mesh drawing exactly as before while a
    // multi-toned one - bark, canopy - still answers the instance tint.
    vColor    = aColor * aVertexColor;
    gl_Position = uViewProj * wp;
}
)GLSL";

inline const char* kInstancedFragment = R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;
out vec4 FragColor;

struct PL { vec4 posRange; vec4 colorIntensity; };
layout(std140) uniform LightingBlock {
    vec4  cameraPos;
    vec4  dirColor;       // sun rgb, intensity in w
    vec4  dirDirection;   // sun travel direction xyz
    vec4  ambientTint;
    ivec4 pointCount;
    PL points[32];
    vec4  fogColor;       // linear HDR rgb + pad
    vec4  fogParams;      // x enabled, y start, z end
};

vec3 ApplyFog(vec3 color, vec3 worldPos) {
    if (fogParams.x < 0.5) return color;
    float dist = length(cameraPos.xyz - worldPos);
    float t = clamp((dist - fogParams.y) / max(fogParams.z - fogParams.y, 1e-4), 0.0, 1.0);
    return mix(color, fogColor.rgb, t);
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 L = normalize(-dirDirection.xyz);           // toward the sun
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    float ndl = max(dot(N, L), 0.0);
    vec3  H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), 48.0) * ndl;

    vec3 sun = dirColor.rgb * dirColor.w;
    vec3 color = vColor.rgb * (ambientTint.xyz + sun * ndl) + sun * spec;
    color = ApplyFog(color, vWorldPos);
    FragColor = vec4(color, 1.0);                     // linear HDR; composite tone-maps
}
)GLSL";

} // namespace gldx::shaders

#endif // GLDX_SHADER_SHADERLIB_H
