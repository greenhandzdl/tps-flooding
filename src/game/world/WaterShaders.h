#pragma once

namespace game::shaders {

inline constexpr const char* kWaterVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;

uniform mat4 uViewProj;
uniform float uTime;
uniform float uWaterLevel;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;

float Wave(vec2 p) {
    return 0.045 * sin(p.x * 0.52 + p.y * 0.21 + uTime * 1.45)
         + 0.025 * sin(p.x * -0.27 + p.y * 0.73 + uTime * 1.05)
         + 0.012 * sin(p.x * 1.34 + p.y * -0.91 + uTime * 2.10);
}
float WaveDx(vec2 p) {
    return 0.045 * 0.52 * cos(p.x * 0.52 + p.y * 0.21 + uTime * 1.45)
         + 0.025 * -0.27 * cos(p.x * -0.27 + p.y * 0.73 + uTime * 1.05)
         + 0.012 * 1.34 * cos(p.x * 1.34 + p.y * -0.91 + uTime * 2.10);
}
float WaveDz(vec2 p) {
    return 0.045 * 0.21 * cos(p.x * 0.52 + p.y * 0.21 + uTime * 1.45)
         + 0.025 * 0.73 * cos(p.x * -0.27 + p.y * 0.73 + uTime * 1.05)
         + 0.012 * -0.91 * cos(p.x * 1.34 + p.y * -0.91 + uTime * 2.10);
}
void main() {
    vec3 p = vec3(aPos.x, uWaterLevel + Wave(aPos.xz), aPos.z);
    vWorldPos = p;
    vNormal = normalize(vec3(-WaveDx(aPos.xz), 1.0, -WaveDz(aPos.xz)));
    vUV = aUV;
    gl_Position = uViewProj * vec4(p, 1.0);
}
)GLSL";

inline constexpr const char* kWaterFragment = R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
out vec4 FragColor;

uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uTime;
uniform float uWaterLevel;
uniform float uHalfSize;
uniform vec2 uCenter;
uniform vec2 uHeightBounds;
uniform sampler2D uHeightMap;
uniform samplerCube uEnvironment;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;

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
    vec2 heightUV = (vWorldPos.xz - uCenter + vec2(uHalfSize)) / (2.0 * uHalfSize);
    float encoded = texture(uHeightMap, heightUV).r;
    float floorHeight = mix(uHeightBounds.x, uHeightBounds.y, encoded);
    float depth = max(vWorldPos.y - floorHeight, 0.0);

    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    if (dot(N, V) < 0.0) N = -N;
    vec3 L = normalize(-uSunDir);
    vec3 H = normalize(V + L);
    float NoV = max(dot(N, V), 0.02);
    float NoL = max(dot(N, L), 0.0);
    float NoH = max(dot(N, H), 0.0);
    float VoH = max(dot(V, H), 0.0);

    const float ior = 1.333;
    float f0Scalar = (ior - 1.0) / (ior + 1.0);
    f0Scalar *= f0Scalar;
    vec3 F0 = vec3(f0Scalar);
    float roughness = 0.075;
    float a = roughness * roughness;
    vec3 F = F_Schlick(VoH, F0);
    vec3 spec = D_GGX(NoH, a) * V_Smith(NoV, NoL, a) * F;
    spec *= uSunColor * uSunIntensity * NoL;

    vec3 R = reflect(-V, N);
    vec3 environment = textureLod(uEnvironment, R, 0.0).rgb;
    vec3 reflection = environment * F_Schlick(NoV, F0) * 0.55;

    // Beer-Lambert absorption through the slanted water path. The depth comes
    // from the same height field used by the terrain and character collision.
    vec3 absorption = vec3(0.34, 0.075, 0.035);
    vec3 transmittance = exp(-absorption * depth / max(NoV, 0.15));
    vec3 shallowColor = vec3(0.015, 0.26, 0.30);
    vec3 deepColor = vec3(0.004, 0.055, 0.10);
    vec3 body = mix(shallowColor, deepColor, clamp(depth / 7.0, 0.0, 1.0));
    vec3 refracted = body * (vec3(0.55) + 0.45 * transmittance);

    float foamBand = 1.0 - smoothstep(0.035, 0.34, depth);
    float foamNoise = 0.5 + 0.5 * sin(vWorldPos.x * 3.7 + vWorldPos.z * 2.9 + uTime * 2.2);
    float foam = foamBand * smoothstep(0.28, 0.78, foamNoise) * 0.42;

    vec3 color = reflection + refracted * transmittance + spec + foam * vec3(0.75, 0.90, 0.92);
    float coverage = 1.0 - (1.0 - F_Schlick(NoV, F0).r) *
                       dot(transmittance, vec3(0.2126, 0.7152, 0.0722));
    coverage = clamp(coverage + foam * 0.35, 0.12, 0.985);

    float dist = length(uCamPos - vWorldPos);
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float fog = clamp((dist - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
    }
    // The pass is premultiplied-alpha only. Tone mapping happens once later.
    FragColor = vec4(color * coverage, coverage);
}
)GLSL";


inline const std::string kWaterGoochFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
out vec4 FragColor;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uTime;
uniform float uHalfSize;
uniform vec2 uCenter;
uniform vec2 uHeightBounds;
uniform sampler2D uHeightMap;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
)GLSL") + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec2 uv = (vWorldPos.xz - uCenter + vec2(uHalfSize)) / (2.0 * uHalfSize);
    float floorHeight = mix(uHeightBounds.x, uHeightBounds.y, texture(uHeightMap, uv).r);
    float depth = max(vWorldPos.y - floorHeight, 0.0);
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 L = normalize(-uSunDir);
    float NoL = max(dot(N, L), 0.0);
    vec3 base = mix(vec3(0.02, 0.24, 0.30), vec3(0.01, 0.08, 0.15), clamp(depth / 6.0, 0.0, 1.0));
    base = ToonSaturate(base, 1.14);
    vec3 color = ToonCoolTint(base, NoL) * (uSunColor * uSunIntensity * 0.42);
    color += base * 0.22;
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0);
    color += rim * 0.025 * uSunColor * uSunIntensity * vec3(0.08, 0.32, 0.36);
    float foam = (1.0 - smoothstep(0.035, 0.30, depth)) * 0.30;
    color += foam * vec3(0.65, 0.82, 0.85);
    float alpha = clamp(0.24 + depth * 0.12 + foam, 0.20, 0.90);
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float f = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, f);
    }
    FragColor = vec4(color * alpha, alpha);
}
)GLSL";

inline const std::string kWaterBlinnPhongFragment = std::string(R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
out vec4 FragColor;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform float uHalfSize;
uniform vec2 uCenter;
uniform vec2 uHeightBounds;
uniform sampler2D uHeightMap;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
)GLSL") + gldx::shaders::kToonLighting + R"GLSL(
void main() {
    vec2 uv = (vWorldPos.xz - uCenter + vec2(uHalfSize)) / (2.0 * uHalfSize);
    float floorHeight = mix(uHeightBounds.x, uHeightBounds.y, texture(uHeightMap, uv).r);
    float depth = max(vWorldPos.y - floorHeight, 0.0);
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 L = normalize(-uSunDir);
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float spec = ToonSpecular(N, H, NoL);
    vec3 base = mix(vec3(0.025, 0.30, 0.38), vec3(0.01, 0.08, 0.16), clamp(depth / 7.0, 0.0, 1.0));
    base = ToonSaturate(base, 1.14);
    vec3 color = ToonTint(base, NoL) * (0.38 + uSunColor * uSunIntensity * NoL * 0.18)
               + spec * uSunColor * uSunIntensity;
    float foam = (1.0 - smoothstep(0.035, 0.30, depth)) * 0.30;
    color += foam * vec3(0.65, 0.82, 0.85);
    float alpha = clamp(0.26 + depth * 0.10 + foam, 0.22, 0.90);
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float f = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, f);
    }
    // Same premultiplied-alpha contract as the PBR and Gooch water programs.
    FragColor = vec4(color * alpha, alpha);
}
)GLSL";

} // namespace game::shaders
