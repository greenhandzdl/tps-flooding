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
    vec3 cool = albedo * vec3(0.42, 0.62, 0.90);
    vec3 warm = albedo * vec3(1.15, 1.02, 0.78);
    return mix(cool, warm, ToonRamp(ndl));
}
float ToonSpecular(vec3 N, vec3 H, float NoL) {
    return smoothstep(0.68, 0.88, max(dot(N, H), 0.0)) * NoL * 0.14;
}
vec3 ToonCoolTint(vec3 albedo, float ndl) {
    vec3 cool = albedo * vec3(0.30, 0.52, 0.86);
    vec3 lit = albedo * vec3(0.72, 0.90, 1.10);
    return mix(cool, lit, ToonRamp(ndl));
}
)GLSL";

inline constexpr const char* kLightFalloff = R"GLSL(
float LightFalloff(float distance, float range) {
    float t = clamp(1.0 - distance / max(range, 0.001), 0.0, 1.0);
    return (t * t) / (1.0 + 2.0 * distance * distance);
}
)GLSL";

} // namespace gldx::shaders

#endif // GLDX_SHADER_TOONSHADERS_H
