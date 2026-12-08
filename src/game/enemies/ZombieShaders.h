#pragma once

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
    color += CharPointLightsToon(vWorldPos, N, V, albedo);
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float fog = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
    }
    FragColor = vec4(color, 1.0);
}
)GLSL";

inline const std::string kZombieGoochFragment = std::string(R"GLSL(#version 410 core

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
    color += CharPointLightsToon(vWorldPos, N, V, albedo);
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float fog = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
    }
    FragColor = vec4(color, 1.0);
}
)GLSL";

inline const std::string kZombieBlinnFragment = std::string(R"GLSL(#version 410 core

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
    color += CharPointLightsToon(vWorldPos, N, V, albedo);
    if (uFogEnd > uFogStart && uFogStart > 0.0) {
        float fog = clamp((length(uCamPos - vWorldPos) - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
    }
    FragColor = vec4(color, 1.0);
}
)GLSL";

} // namespace game::shaders
