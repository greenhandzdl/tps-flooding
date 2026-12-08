#pragma once

namespace game::shaders {

// Shared std140 declaration for the game's instanced lighting variants.
inline constexpr const char* kLightingBlock = R"GLSL(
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
vec3 StyleFog(vec3 color, vec3 worldPos) {
    if (fogParams.x < 0.5) return color;
    float f = clamp((length(cameraPos.xyz - worldPos) - fogParams.y) /
                    max(fogParams.z - fogParams.y, 1e-4), 0.0, 1.0);
    return mix(color, fogColor.rgb, f);
}
float LightFalloff(float distance, float range) {
    float t = clamp(1.0 - distance / max(range, 0.001), 0.0, 1.0);
    float window = t * t;
    return window / (1.0 + 0.09 * distance + 0.032 * distance * distance);
}
)GLSL";

// Shadow sampling shared by the game's world / instance shaders. The engine's
// ShaderLib copy is used by the character and zombie paths; the game keeps its
// own shader copies, so the same block and PCF kernel are repeated here.
inline constexpr const char* kShadowBlock = R"GLSL(
layout(std140) uniform ShadowBlock {
    mat4 lightMat[4];
    vec4 cascadeSplits;
    vec4 shadowParams;
    vec4 cascadeTexel;   // world size of one shadow texel per cascade   // x = cascade count, z = PCF radius, w = bias scale
};
uniform sampler2DArray uShadowMap;
uniform int uUseShadow;
// Point shadow for the single nearest lamp (night / dusk). Same contract as the
// engine PBR copy: its own block/binding, manual cube compare.
layout(std140) uniform PointShadowBlock {
    mat4 pointShadowMat[6];
    vec4 pointShadowInfo;
    vec4 pointShadowLight;  // xyz = lamp position, w = range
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
    float acc = 0.0;
    for (int k = 0; k < 5; ++k) {
        vec2 off;
        if (k == 0) off = vec2(0.0, 0.0);
        else if (k == 1) off = vec2(1.0, 0.0);
        else if (k == 2) off = vec2(-1.0, 0.0);
        else if (k == 3) off = vec2(0.0, 1.0);
        else off = vec2(0.0, -1.0);
        vec3 sampleDir = normalize(dir + (right * off.x + upv * off.y) * (text * 2.0));
        float stored = texture(uPointShadow, sampleDir).r;
        acc += (projDist - bias <= stored) ? 1.0 : 0.0;
    }
    return acc / 5.0;
}
float GameSampleCascade(vec3 worldPos, vec3 N, vec3 L, float layer) {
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
float GameShadowFactor(vec3 worldPos, vec3 N, vec3 L) {
    if (uUseShadow != 1) return 1.0;
    float viewDepth = length(worldPos - cameraPos.xyz);
    float layer = 3.0;
    if (viewDepth < cascadeSplits.x) layer = 0.0;
    else if (viewDepth < cascadeSplits.y) layer = 1.0;
    else if (viewDepth < cascadeSplits.z) layer = 2.0;
    float shadow = GameSampleCascade(worldPos, N, L, layer);
    // Cascade blending near a split: the same caster is projected with two
    // different light matrices across the boundary and shows up as two
    // displaced shadow edges (ghosting) without this lerp.
    float splitDist = cascadeSplits[int(layer)];
    float blendStart = splitDist * 0.85;
    if (layer < 3.0 && viewDepth > blendStart) {
        float nextShadow = GameSampleCascade(worldPos, N, L, layer + 1.0);
        shadow = mix(shadow, nextShadow, smoothstep(blendStart, splitDist, viewDepth));
    }
    return shadow;
}
)GLSL";

// True metallic/roughness Cook-Torrance direct lighting for instanced draws.
// The template's kInstancedFragment is Blinn-Phong and is used separately.
inline const std::string kInstancePbrFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;
out vec4 FragColor;
uniform vec3 uEmission;
)GLSL") + kLightingBlock + kShadowBlock + R"GLSL(
const float PI = 3.14159265359;
float D_GGX(float NoH, float a) {
    float a2 = a * a;
    float d = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / max(PI * d * d, 1e-6);
}
float V_Smith(float NoV, float NoL, float a) {
    float a2 = a * a;
    float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1e-5);
}
vec3 F_Schlick(float u, vec3 f0) {
    return f0 + (vec3(1.0) - f0) * pow(1.0 - u, 5.0);
}
void main() {
    vec3 albedo = vColor.rgb;
    float roughness = 0.72;
    float a = roughness * roughness;
    vec3 N = normalize(vNormal);
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    vec3 L = normalize(-dirDirection.xyz);
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float NoV = max(dot(N, V), 1e-4);
    vec3 F = F_Schlick(max(dot(H, V), 0.0), vec3(0.04));
    vec3 spec = D_GGX(max(dot(N, H), 0.0), a) * V_Smith(NoV, NoL, a) * F;
    vec3 diffuse = albedo * (1.0 - F) / PI;
    float shadow = GameShadowFactor(vWorldPos, N, L);
    vec3 color = ambientTint.rgb * albedo * mix(0.30, 1.0, shadow)
               + (diffuse + spec) * dirColor.rgb * dirColor.w * NoL * shadow;
    for (int i = 0; i < pointCount.x; ++i) {
        vec3 d = points[i].posRange.xyz - vWorldPos;
        float dist = length(d);
        float range = points[i].posRange.w;
        vec3 pl = d / max(dist, 1e-4);
        vec3 ph = normalize(V + pl);
        float pNoL = max(dot(N, pl), 0.0);
        float atten = LightFalloff(dist, range);
        vec3 pF = F_Schlick(max(dot(ph, V), 0.0), vec3(0.04));
        vec3 pSpec = D_GGX(max(dot(N, ph), 0.0), a) * V_Smith(NoV, pNoL, a) * pF;
        float pointShadow = PointShadowFactor(vWorldPos, points[i].posRange.xyz, range);
        color += (albedo * (1.0 - pF) / PI + pSpec)
               * points[i].colorIntensity.rgb * points[i].colorIntensity.w * atten * pNoL * pointShadow;
    }
    FragColor = vec4(StyleFog(color + uEmission, vWorldPos), 1.0);
}
)GLSL";

inline const std::string kInstanceGoochFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;
out vec4 FragColor;
uniform vec3 uEmission;
)GLSL") + kLightingBlock + kShadowBlock + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    vec3 L = normalize(-dirDirection.xyz);
    float NoL = max(dot(N, L), 0.0);
    vec3 albedo = ToonSaturate(vColor.rgb, 1.16);
    float shadow = GameShadowFactor(vWorldPos, N, L);
    vec3 color = ToonCoolTint(albedo, NoL) * (ambientTint.rgb * mix(0.35, 1.0, shadow) + dirColor.rgb * dirColor.w * 0.42 * shadow);
    color += ambientTint.rgb * albedo * 0.22;
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0);
    color += rim * 0.025 * dirColor.rgb * dirColor.w * albedo;
    FragColor = vec4(StyleFog(color + uEmission, vWorldPos), 1.0);
}
)GLSL";

inline const std::string kInstanceBlinnPhongFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;
out vec4 FragColor;
uniform vec3 uEmission;
)GLSL") + kLightingBlock + kShadowBlock + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    vec3 L = normalize(-dirDirection.xyz);
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float spec = ToonSpecular(N, H, NoL);
    vec3 albedo = ToonSaturate(vColor.rgb, 1.14);
    float shadow = GameShadowFactor(vWorldPos, N, L);
    vec3 sun = dirColor.rgb * dirColor.w * shadow;
    vec3 color = ambientTint.rgb * albedo * mix(0.35, 1.0, shadow)
               + (ToonTint(albedo, NoL) * NoL / 3.14159265359 + spec) * sun;
    for (int i = 0; i < pointCount.x; ++i) {
        vec3 d = points[i].posRange.xyz - vWorldPos;
        float dist = length(d);
        float range = points[i].posRange.w;
        vec3 pl = d / max(dist, 1e-4);
        vec3 ph = normalize(V + pl);
        float pNoL = max(dot(N, pl), 0.0);
        float atten = LightFalloff(dist, range);
        float pSpec = ToonSpecular(N, ph, pNoL);
        float pointShadow = PointShadowFactor(vWorldPos, points[i].posRange.xyz, range);
        color += (ToonTint(albedo, pNoL) * pNoL / 3.14159265359 + pSpec)
               * points[i].colorIntensity.rgb * points[i].colorIntensity.w * atten * pointShadow;
    }
    FragColor = vec4(StyleFog(color + uEmission, vWorldPos), 1.0);
}
)GLSL";

} // namespace game::shaders
