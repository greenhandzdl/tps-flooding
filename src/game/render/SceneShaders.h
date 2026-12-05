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

// True metallic/roughness Cook-Torrance direct lighting for instanced draws.
// The template's kInstancedFragment is Blinn-Phong and is used separately.
inline const std::string kInstancePbrFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;
out vec4 FragColor;
uniform vec3 uEmission;
)GLSL") + kLightingBlock + R"GLSL(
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
    vec3 color = ambientTint.rgb * albedo
               + (diffuse + spec) * dirColor.rgb * dirColor.w * NoL;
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
        color += (albedo * (1.0 - pF) / PI + pSpec)
               * points[i].colorIntensity.rgb * points[i].colorIntensity.w * atten * pNoL;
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
)GLSL") + kLightingBlock + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    vec3 L = normalize(-dirDirection.xyz);
    float NoL = max(dot(N, L), 0.0);
    vec3 albedo = ToonSaturate(vColor.rgb, 1.16);
    vec3 color = ToonCoolTint(albedo, NoL) * (ambientTint.rgb + dirColor.rgb * dirColor.w * 0.42);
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
)GLSL") + kLightingBlock + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    vec3 L = normalize(-dirDirection.xyz);
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float spec = ToonSpecular(N, H, NoL);
    vec3 albedo = ToonSaturate(vColor.rgb, 1.14);
    vec3 sun = dirColor.rgb * dirColor.w;
    vec3 color = ambientTint.rgb * albedo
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
        color += (ToonTint(albedo, pNoL) * pNoL / 3.14159265359 + pSpec)
               * points[i].colorIntensity.rgb * points[i].colorIntensity.w * atten;
    }
    FragColor = vec4(StyleFog(color + uEmission, vWorldPos), 1.0);
}
)GLSL";

} // namespace game::shaders
