#pragma once

#include <string>

namespace game::shaders {

inline constexpr const char* kZombieVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
uniform mat4 uModel;
uniform mat4 uViewProj;
out vec3 vWorldPos;
out vec3 vNormal;
void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPos = world.xyz;
    vNormal = normalize(transpose(inverse(mat3(uModel))) * aNormal);
    gl_Position = uViewProj * world;
}
)GLSL";

inline constexpr const char* kZombiePbrFragment = R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
out vec4 FragColor;
uniform vec3 uBaseColor;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uSkyColor;
uniform vec3 uBounceColor;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform float uHitFlash;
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
void main() {
    vec3 albedo = mix(uBaseColor, vec3(1.0, 0.12, 0.06), uHitFlash * 0.75);
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 L = normalize(-uSunDir);
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float NoV = max(dot(N, V), 1e-4);
    float NoH = max(dot(N, H), 0.0);
    float VoH = max(dot(V, H), 0.0);
    float roughness = 0.72;
    float a = roughness * roughness;
    vec3 F0 = vec3(0.035);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - VoH, 5.0);
    vec3 spec = D_GGX(NoH, a) * V_Smith(NoV, NoL, a) * F;
    vec3 direct = uSunColor * uSunIntensity * NoL * (albedo * (1.0 - F) / PI + spec);
    vec3 ambient = albedo * mix(uBounceColor, uSkyColor, N.y * 0.5 + 0.5);
    vec3 color = direct + ambient;
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float fog = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
    }
    FragColor = vec4(color, 1.0);
}
)GLSL";

inline const std::string kZombieGoochFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
out vec4 FragColor;
uniform vec3 uBaseColor;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uSkyColor;
uniform vec3 uBounceColor;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform float uHitFlash;
)GLSL") + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec3 albedo = mix(uBaseColor, vec3(1.0, 0.12, 0.06), uHitFlash * 0.75);
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 L = normalize(-uSunDir);
    albedo = ToonSaturate(albedo, 1.16);
    float NoL = max(dot(N, L), 0.0);
    vec3 color = ToonCoolTint(albedo, NoL) * (uSunColor * uSunIntensity * 0.42);
    color += albedo * mix(uBounceColor, uSkyColor, N.y * 0.5 + 0.5) * 0.65;
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0);
    color += rim * 0.024 * uSunColor * uSunIntensity * albedo;
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float fog = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
    }
    FragColor = vec4(color, 1.0);
}
)GLSL";

inline const std::string kZombieBlinnFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
out vec4 FragColor;
uniform vec3 uBaseColor;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uSkyColor;
uniform vec3 uBounceColor;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform float uHitFlash;
)GLSL") + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec3 albedo = mix(uBaseColor, vec3(1.0, 0.12, 0.06), uHitFlash * 0.75);
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 L = normalize(-uSunDir);
    vec3 H = normalize(V + L);
    albedo = ToonSaturate(albedo, 1.14);
    float NoL = max(dot(N, L), 0.0);
    float spec = ToonSpecular(N, H, NoL);
    vec3 color = albedo * mix(uBounceColor, uSkyColor, N.y * 0.5 + 0.5)
               + (ToonTint(albedo, NoL) * NoL / 3.14159265359 + vec3(spec))
                 * uSunColor * uSunIntensity;
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float fog = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
    }
    FragColor = vec4(color, 1.0);
}
)GLSL";

} // namespace game::shaders
