#ifndef GLDX_SHADER_TOONSHADERS_H
#define GLDX_SHADER_TOONSHADERS_H

namespace gldx::shaders {

inline constexpr const char* kToonLighting = R"GLSL(
float ToonRamp(float ndl) {
    float x = clamp(ndl * 0.5 + 0.5, 0.0, 1.0) * 3.0;
    float cell = floor(x);
    float edge = smoothstep(0.72, 1.0, fract(x));
    return clamp((cell + edge) / 3.0, 0.0, 1.0);
}
vec3 ToonSaturate(vec3 color, float saturation) {
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    return max(mix(vec3(luma), color, saturation), vec3(0.0));
}
vec3 ToonTint(vec3 albedo, float ndl) {
    vec3 cool = albedo * vec3(0.50, 0.48, 0.86);
    vec3 warm = albedo * vec3(1.18, 0.90, 1.02);
    return mix(cool, warm, ToonRamp(ndl));
}
float ToonSpecular(vec3 N, vec3 H, float NoL) {
    return smoothstep(0.68, 0.88, max(dot(N, H), 0.0)) * NoL * 0.18;
}
vec3 ToonCoolTint(vec3 albedo, float ndl) {
    vec3 cool = albedo * vec3(0.34, 0.44, 0.84);
    vec3 lit = albedo * vec3(0.80, 0.94, 1.16);
    return mix(cool, lit, ToonRamp(ndl));
}
)GLSL";

inline constexpr const char* kLightFalloff = R"GLSL(
float LightFalloff(float distance, float range) {
    float t = clamp(1.0 - distance / max(range, 0.001), 0.0, 1.0);
    float window = t * t;
    return window / (1.0 + 0.09 * distance + 0.032 * distance * distance);
}
)GLSL";

} // namespace gldx::shaders

#endif // GLDX_SHADER_TOONSHADERS_H
