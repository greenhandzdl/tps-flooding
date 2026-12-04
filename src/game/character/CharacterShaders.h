#pragma once

#include <string>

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
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float f = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, f);
    }
    float alpha = (uBlended != 0) ? texel.a * uBaseColor.a : 1.0;
    FragColor = vec4(color, alpha);
}
)GLSL";

inline const std::string kCharacterBlinnPhongFragment = std::string(R"GLSL(#version 410 core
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
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float f = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, f);
    }
    float alpha = (uBlended != 0) ? texel.a * uBaseColor.a : 1.0;
    FragColor = vec4(color, alpha);
}
)GLSL";

} // namespace game::shaders
