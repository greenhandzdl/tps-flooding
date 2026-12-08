#pragma once

namespace game::shaders {

inline constexpr const char* kCharacterVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aTexCoord;
layout(location=5) in uvec4 aBoneIndex;
layout(location=6) in vec4 aBoneWeight;

// 253 leaves room for uModel/uSkinned within macOS GL's 4096-component limit.
uniform mat4 uBones[253];
uniform mat4 uModel;
uniform mat4 uViewProj;
uniform int uSkinned;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;

void main() {
    mat4 skin = mat4(1.0);
    if (uSkinned != 0) {
        skin = aBoneWeight.x * uBones[aBoneIndex.x]
             + aBoneWeight.y * uBones[aBoneIndex.y]
             + aBoneWeight.z * uBones[aBoneIndex.z]
             + aBoneWeight.w * uBones[aBoneIndex.w];
    }
    vec4 world = uModel * skin * vec4(aPosition, 1.0);
    vWorldPos = world.xyz;
    vNormal = normalize(mat3(uModel) * mat3(skin) * aNormal);
    vUv = aTexCoord;
    gl_Position = uViewProj * world;
}
)GLSL";

inline const std::string kCharacterFragment = std::string(R"GLSL(#version 410 core

// ---- Local (point-light) contribution --------------------------------
// The character/zombie previously received only the directional sun/moon
// record, so at night a lamp lit the ground around them while the body itself
// stayed in pure moonlight. These declarations add the same point lights the
// world shaders use, including the nearest lamp's cube shadow.
struct PLCh { vec4 posRange; vec4 colorIntensity; };
layout(std140) uniform LightingBlock {
    vec4 cameraPos;
    vec4 dirColor;
    vec4 dirDirection;
    vec4 ambientTint;
    ivec4 pointCount;
    PLCh points[32];
    vec4 fogColor;
    vec4 fogParams;
};
layout(std140) uniform PointShadowBlock {
    mat4 pointShadowMat[6];
    vec4 pointShadowInfo;
    vec4 pointShadowLight;
};
uniform samplerCube uPointShadow;
float CharLightFalloff(float distance, float range) {
    float t = clamp(1.0 - distance / max(range, 0.001), 0.0, 1.0);
    return (t * t) / (1.0 + 0.09 * distance + 0.032 * distance * distance);
}
vec3 CharToonTint(vec3 albedo, float ndl) {
    float ramp = smoothstep(0.0, 0.35, ndl);
    return mix(albedo * vec3(0.55, 0.62, 0.78), albedo * vec3(1.06, 1.0, 0.94), ramp);
}
float CharPointShadow(vec3 worldPos, vec3 lightPos, float range) {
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
        vec3 sd = normalize(dir + (right * off.x + upv * off.y) * (text * 2.0));
        float stored = texture(uPointShadow, sd).r;
        acc += (projDist - bias <= stored) ? 1.0 : 0.0;
    }
    return acc / 5.0;
}
vec3 CharPointLightsToon(vec3 worldPos, vec3 N, vec3 V, vec3 albedo) {
    vec3 acc = vec3(0.0);
    for (int i = 0; i < pointCount.x; ++i) {
        vec3 p = points[i].posRange.xyz;
        float range = points[i].posRange.w;
        vec3 d = p - worldPos;
        float dist = length(d);
        vec3 pl = d / max(dist, 1e-4);
        float pNoL = max(dot(N, pl), 0.0);
        float atten = CharLightFalloff(dist, range);
        float shadow = CharPointShadow(worldPos, p, range);
        acc += CharToonTint(albedo, pNoL) * pNoL / 3.14159265359 * atten * shadow
             * points[i].colorIntensity.rgb * points[i].colorIntensity.w;
    }
    return acc;
}

// Self-contained GGX point light: kept independent of the fragment's own
// helpers because this block is spliced in before they are declared.
float CharD_GGX(float NoH, float a) {
    float a2 = a * a;
    float d = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / max(3.14159265359 * d * d, 1e-6);
}
float CharV_Smith(float NoV, float NoL, float a) {
    float a2 = a * a;
    float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1e-5);
}
vec3 CharF_Schlick(float u, vec3 f0) {
    return f0 + (vec3(1.0) - f0) * pow(1.0 - u, 5.0);
}
vec3 CharPointLightsPbr(vec3 worldPos, vec3 N, vec3 V, vec3 albedo, float metallic, vec3 f0, float a) {
    vec3 acc = vec3(0.0);
    for (int i = 0; i < pointCount.x; ++i) {
        vec3 p = points[i].posRange.xyz;
        float range = points[i].posRange.w;
        vec3 d = p - worldPos;
        float dist = length(d);
        vec3 pl = d / max(dist, 1e-4);
        vec3 ph = normalize(V + pl);
        float pNoL = max(dot(N, pl), 0.0);
        float pNoV = max(dot(N, V), 1e-4);
        float atten = CharLightFalloff(dist, range);
        vec3 pF = CharF_Schlick(max(dot(ph, V), 0.0), f0);
        vec3 pSpec = CharD_GGX(max(dot(N, ph), 0.0), a) * CharV_Smith(pNoV, pNoL, a) * pF;
        vec3 diffuse = albedo * (1.0 - metallic) * (1.0 - pF) / 3.14159265359;
        float shadow = CharPointShadow(worldPos, p, range);
        acc += (diffuse + pSpec) * points[i].colorIntensity.rgb
             * points[i].colorIntensity.w * atten * pNoL * shadow;
    }
    return acc;
}
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
out vec4 FragColor;

uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uSkyColor;
uniform vec3 uBounceColor;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;

uniform sampler2D uAlbedo;
uniform sampler2D uNormal;
uniform sampler2D uMetallic;
uniform sampler2D uRoughness;
uniform int uHasAlbedo;
uniform int uHasNormal;
uniform int uHasMetallic;
uniform int uHasRoughness;
uniform vec4 uBaseColor;
uniform float uMetallicFactor;
uniform float uRoughnessFactor;
uniform int uBlended;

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
mat3 CotangentFrame(vec3 N, vec3 p, vec2 uv) {
    vec3 dp1 = dFdx(p);
    vec3 dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)));
    return mat3(T * invmax, B * invmax, N);
}
)GLSL") + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec3 N = normalize(vNormal);
    if (uHasNormal != 0) {
        vec3 sampled = texture(uNormal, vUv).xyz * 2.0 - 1.0;
        N = normalize(CotangentFrame(N, vWorldPos, vUv) * sampled);
    }
    vec4 albedoTexel = texture(uAlbedo, vUv);
    vec3 albedo = uBaseColor.rgb;
    if (uHasAlbedo != 0) albedo *= albedoTexel.rgb;
    float metallic = uMetallicFactor;
    if (uHasMetallic != 0) metallic *= texture(uMetallic, vUv).b;
    float roughness = uRoughnessFactor;
    if (uHasRoughness != 0) roughness *= texture(uRoughness, vUv).g;
    roughness = clamp(roughness, 0.06, 1.0);

    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 L = normalize(-uSunDir);
    vec3 H = normalize(L + V);
    float NoL = max(dot(N, L), 0.0);
    float NoV = max(dot(N, V), 1e-4);
    float NoH = max(dot(N, H), 0.0);
    float VoH = max(dot(V, H), 0.0);
    float a = roughness * roughness;
    vec3 f0 = mix(vec3(0.04), albedo, metallic);
    vec3 F = F_Schlick(VoH, f0);
    vec3 spec = D_GGX(NoH, a) * V_Smith(NoV, NoL, a) * F;
    vec3 diffuse = albedo * (1.0 - metallic) * (1.0 - F) / PI;
    vec3 direct = uSunColor * uSunIntensity * NoL * (diffuse + spec);
    vec3 ambient = albedo * mix(uBounceColor, uSkyColor, N.y * 0.5 + 0.5);
    float rim = pow(1.0 - NoV, 3.0) * 0.25;
    vec3 color = direct + ambient + rim * uSkyColor * albedo;
    color += CharPointLightsPbr(vWorldPos, N, V, albedo, metallic, f0, a);

    float dist = length(uCamPos - vWorldPos);
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float fog = clamp((dist - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
    }
    float alpha = (uBlended != 0) ? albedoTexel.a * uBaseColor.a : 1.0;
    FragColor = vec4(color, alpha);
}
)GLSL";


inline const std::string kCharacterGoochFragment = std::string(R"GLSL(#version 410 core

// ---- Local (point-light) contribution --------------------------------
// The character/zombie previously received only the directional sun/moon
// record, so at night a lamp lit the ground around them while the body itself
// stayed in pure moonlight. These declarations add the same point lights the
// world shaders use, including the nearest lamp's cube shadow.
struct PLCh { vec4 posRange; vec4 colorIntensity; };
layout(std140) uniform LightingBlock {
    vec4 cameraPos;
    vec4 dirColor;
    vec4 dirDirection;
    vec4 ambientTint;
    ivec4 pointCount;
    PLCh points[32];
    vec4 fogColor;
    vec4 fogParams;
};
layout(std140) uniform PointShadowBlock {
    mat4 pointShadowMat[6];
    vec4 pointShadowInfo;
    vec4 pointShadowLight;
};
uniform samplerCube uPointShadow;
float CharLightFalloff(float distance, float range) {
    float t = clamp(1.0 - distance / max(range, 0.001), 0.0, 1.0);
    return (t * t) / (1.0 + 0.09 * distance + 0.032 * distance * distance);
}
vec3 CharToonTint(vec3 albedo, float ndl) {
    float ramp = smoothstep(0.0, 0.35, ndl);
    return mix(albedo * vec3(0.55, 0.62, 0.78), albedo * vec3(1.06, 1.0, 0.94), ramp);
}
float CharPointShadow(vec3 worldPos, vec3 lightPos, float range) {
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
        vec3 sd = normalize(dir + (right * off.x + upv * off.y) * (text * 2.0));
        float stored = texture(uPointShadow, sd).r;
        acc += (projDist - bias <= stored) ? 1.0 : 0.0;
    }
    return acc / 5.0;
}
vec3 CharPointLightsToon(vec3 worldPos, vec3 N, vec3 V, vec3 albedo) {
    vec3 acc = vec3(0.0);
    for (int i = 0; i < pointCount.x; ++i) {
        vec3 p = points[i].posRange.xyz;
        float range = points[i].posRange.w;
        vec3 d = p - worldPos;
        float dist = length(d);
        vec3 pl = d / max(dist, 1e-4);
        float pNoL = max(dot(N, pl), 0.0);
        float atten = CharLightFalloff(dist, range);
        float shadow = CharPointShadow(worldPos, p, range);
        acc += CharToonTint(albedo, pNoL) * pNoL / 3.14159265359 * atten * shadow
             * points[i].colorIntensity.rgb * points[i].colorIntensity.w;
    }
    return acc;
}
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uAlbedo;
uniform int uHasAlbedo;
uniform vec4 uBaseColor;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uSkyColor;
uniform vec3 uBounceColor;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform int uBlended;
)GLSL") + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec4 texel = texture(uAlbedo, vUv);
    vec3 albedo = uBaseColor.rgb;
    if (uHasAlbedo != 0) albedo *= texel.rgb;
    albedo = ToonSaturate(albedo, 1.16);
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 L = normalize(-uSunDir);
    float NoL = max(dot(N, L), 0.0);
    vec3 color = ToonCoolTint(albedo, NoL) * (uSunColor * uSunIntensity * 0.42);
    color += albedo * mix(uBounceColor, uSkyColor, N.y * 0.5 + 0.5) * 0.65;
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0);
    color += rim * 0.024 * uSunColor * uSunIntensity * albedo;
    color += CharPointLightsToon(vWorldPos, N, V, albedo);
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float f = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, f);
    }
    float alpha = (uBlended != 0) ? texel.a * uBaseColor.a : 1.0;
    FragColor = vec4(color, alpha);
}
)GLSL";

inline const std::string kCharacterBlinnPhongFragment = std::string(R"GLSL(#version 410 core

// ---- Local (point-light) contribution --------------------------------
// The character/zombie previously received only the directional sun/moon
// record, so at night a lamp lit the ground around them while the body itself
// stayed in pure moonlight. These declarations add the same point lights the
// world shaders use, including the nearest lamp's cube shadow.
struct PLCh { vec4 posRange; vec4 colorIntensity; };
layout(std140) uniform LightingBlock {
    vec4 cameraPos;
    vec4 dirColor;
    vec4 dirDirection;
    vec4 ambientTint;
    ivec4 pointCount;
    PLCh points[32];
    vec4 fogColor;
    vec4 fogParams;
};
layout(std140) uniform PointShadowBlock {
    mat4 pointShadowMat[6];
    vec4 pointShadowInfo;
    vec4 pointShadowLight;
};
uniform samplerCube uPointShadow;
float CharLightFalloff(float distance, float range) {
    float t = clamp(1.0 - distance / max(range, 0.001), 0.0, 1.0);
    return (t * t) / (1.0 + 0.09 * distance + 0.032 * distance * distance);
}
vec3 CharToonTint(vec3 albedo, float ndl) {
    float ramp = smoothstep(0.0, 0.35, ndl);
    return mix(albedo * vec3(0.55, 0.62, 0.78), albedo * vec3(1.06, 1.0, 0.94), ramp);
}
float CharPointShadow(vec3 worldPos, vec3 lightPos, float range) {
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
        vec3 sd = normalize(dir + (right * off.x + upv * off.y) * (text * 2.0));
        float stored = texture(uPointShadow, sd).r;
        acc += (projDist - bias <= stored) ? 1.0 : 0.0;
    }
    return acc / 5.0;
}
vec3 CharPointLightsToon(vec3 worldPos, vec3 N, vec3 V, vec3 albedo) {
    vec3 acc = vec3(0.0);
    for (int i = 0; i < pointCount.x; ++i) {
        vec3 p = points[i].posRange.xyz;
        float range = points[i].posRange.w;
        vec3 d = p - worldPos;
        float dist = length(d);
        vec3 pl = d / max(dist, 1e-4);
        float pNoL = max(dot(N, pl), 0.0);
        float atten = CharLightFalloff(dist, range);
        float shadow = CharPointShadow(worldPos, p, range);
        acc += CharToonTint(albedo, pNoL) * pNoL / 3.14159265359 * atten * shadow
             * points[i].colorIntensity.rgb * points[i].colorIntensity.w;
    }
    return acc;
}
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uAlbedo;
uniform sampler2D uNormal;
uniform sampler2D uMetallic;
uniform sampler2D uRoughness;
uniform int uHasAlbedo;
uniform int uHasNormal;
uniform int uHasMetallic;
uniform int uHasRoughness;
uniform vec4 uBaseColor;
uniform float uMetallicFactor;
uniform float uRoughnessFactor;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uSkyColor;
uniform vec3 uBounceColor;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform int uBlended;
mat3 CotangentFrame(vec3 N, vec3 p, vec2 uv) {
    vec3 dp1 = dFdx(p);
    vec3 dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)));
    return mat3(T * invmax, B * invmax, N);
}
)GLSL") + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec4 texel = texture(uAlbedo, vUv);
    vec3 albedo = uBaseColor.rgb;
    if (uHasAlbedo != 0) albedo *= texel.rgb;
    float metallic = uMetallicFactor;
    if (uHasMetallic != 0) metallic *= texture(uMetallic, vUv).b;
    float roughness = uRoughnessFactor;
    if (uHasRoughness != 0) roughness *= texture(uRoughness, vUv).g;
    roughness = clamp(roughness, 0.06, 1.0);
    albedo = ToonSaturate(albedo, 1.14);
    vec3 N = normalize(vNormal);
    if (uHasNormal != 0) {
        vec3 sampled = texture(uNormal, vUv).xyz * 2.0 - 1.0;
        N = normalize(CotangentFrame(N, vWorldPos, vUv) * sampled);
    }
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 L = normalize(-uSunDir);
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float spec = ToonSpecular(N, H, NoL);
    vec3 specularTint = mix(vec3(0.04), albedo, metallic);
    vec3 direct = ToonTint(albedo, NoL) * NoL / 3.14159265359
                + specularTint * spec;
    vec3 color = albedo * mix(uBounceColor, uSkyColor, N.y * 0.5 + 0.5)
               + direct * uSunColor * uSunIntensity;
    color += CharPointLightsToon(vWorldPos, N, V, albedo);
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float f = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, f);
    }
    float alpha = (uBlended != 0) ? texel.a * uBaseColor.a : 1.0;
    FragColor = vec4(color, alpha);
}
)GLSL";

} // namespace game::shaders
