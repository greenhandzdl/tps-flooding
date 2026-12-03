#pragma once

namespace game::deferred_shaders {

inline constexpr const char* kSceneGBufferFragment = R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vTangent;
layout(location=0) out vec4 outAlbedoRough;
layout(location=1) out vec4 outNormalMetal;
layout(location=2) out vec4 outMaterialKind;
uniform sampler2D uAlbedo;
uniform sampler2D uMetalRough;
uniform sampler2D uAo;
uniform sampler2D uNormal;
uniform int uHasAlbedo;
uniform int uHasMetalRough;
uniform int uHasNormal;
uniform int uHasAo;
uniform vec4 uBaseColor;
uniform float uMetallic;
uniform float uRoughness;
uniform float uNormalScale;
uniform float uAlphaCutoff;
uniform int uKind;
void main() {
    vec3 albedo = uBaseColor.rgb;
    float alpha = uBaseColor.a;
    if (uHasAlbedo == 1) {
        vec4 texel = texture(uAlbedo, vUV);
        albedo *= texel.rgb;
        alpha *= texel.a;
    }
    if (alpha < uAlphaCutoff) discard;
    float metallic = uMetallic;
    float roughness = uRoughness;
    if (uHasMetalRough == 1) {
        vec2 mr = texture(uMetalRough, vUV).gb;
        metallic = mr.y;
        roughness = mr.x;
    }
    float ao = (uHasAo == 1) ? texture(uAo, vUV).r : 1.0;
    vec3 N = normalize(vNormal);
    if (uHasNormal == 1) {
        vec3 T = normalize(vTangent);
        T = normalize(T - dot(T, N) * N);
        vec3 B = cross(N, T);
        vec3 mapped = texture(uNormal, vUV).rgb * 2.0 - 1.0;
        mapped.xy *= uNormalScale;
        N = normalize(mat3(T, B, N) * mapped);
    }
    outAlbedoRough = vec4(albedo, clamp(roughness, 0.035, 1.0));
    outNormalMetal = vec4(N, metallic);
    outMaterialKind = vec4(ao, float(uKind), 0.0, 0.0);
}
)GLSL";

inline constexpr const char* kInstanceGBufferFragment = R"GLSL(#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;
layout(location=0) out vec4 outAlbedoRough;
layout(location=1) out vec4 outNormalMetal;
layout(location=2) out vec4 outMaterialKind;
uniform int uKind;
void main() {
    outAlbedoRough = vec4(vColor.rgb, 0.72);
    outNormalMetal = vec4(normalize(vNormal), 0.0);
    outMaterialKind = vec4(1.0, float(uKind), 0.0, 0.0);
}
)GLSL";

inline constexpr const char* kSsaoFragment = R"GLSL(#version 410 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uDepthTex;
uniform sampler2D uNormalTex;
uniform mat4 uInvProj;
uniform mat4 uView;
uniform mat4 uProj;
uniform float uRadius;
uniform float uStrength;
vec3 ViewPos(vec2 uv) {
    float depth = texture(uDepthTex, uv).r;
    vec4 clip = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 view = uInvProj * clip;
    return view.xyz / view.w;
}
void main() {
    float depth = texture(uDepthTex, vUV).r;
    if (depth >= 0.999999) { FragColor = vec4(1.0); return; }
    vec3 pos = ViewPos(vUV);
    vec3 N = normalize(mat3(uView) * normalize(texture(uNormalTex, vUV).xyz));
    vec3 kernel[12];
    kernel[0] = vec3(0.10, 0.05, 0.20);
    kernel[1] = vec3(-0.18, 0.12, 0.28);
    kernel[2] = vec3(0.22, -0.16, 0.36);
    kernel[3] = vec3(-0.28, -0.20, 0.44);
    kernel[4] = vec3(0.38, 0.24, 0.52);
    kernel[5] = vec3(-0.42, 0.28, 0.58);
    kernel[6] = vec3(0.48, -0.34, 0.64);
    kernel[7] = vec3(-0.52, -0.38, 0.70);
    kernel[8] = vec3(0.62, 0.42, 0.76);
    kernel[9] = vec3(-0.68, 0.46, 0.82);
    kernel[10] = vec3(0.74, -0.52, 0.88);
    kernel[11] = vec3(-0.80, -0.58, 0.94);
    float angle = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;
    vec3 up = abs(N.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    vec3 Tr = T * cos(angle) + B * sin(angle);
    vec3 Br = -T * sin(angle) + B * cos(angle);
    mat3 tbn = mat3(Tr, Br, N);
    float occlusion = 0.0;
    for (int i = 0; i < 12; ++i) {
        vec3 samplePos = pos + tbn * kernel[i] * uRadius;
        vec4 clip = uProj * vec4(samplePos, 1.0);
        vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) continue;
        float sampleZ = ViewPos(uv).z;
        float range = clamp(uRadius / max(abs(pos.z - sampleZ), 1e-4), 0.0, 1.0);
        occlusion += step(samplePos.z + 0.025, sampleZ) * range;
    }
    float ao = clamp(1.0 - occlusion * (uStrength / 12.0), 0.0, 1.0);
    FragColor = vec4(ao, ao, ao, 1.0);
}
)GLSL";

inline constexpr const char* kSsaoBlurFragment = R"GLSL(#version 410 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uImage;
uniform sampler2D uDepthTex;
uniform vec2 uTexel;
void main() {
    float centerDepth = texture(uDepthTex, vUV).r;
    if (centerDepth >= 0.999999) { FragColor = vec4(1.0); return; }
    float sum = 0.0;
    float weightSum = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec2 uv = vUV + vec2(float(x), float(y)) * uTexel;
            float d = texture(uDepthTex, uv).r;
            float w = 1.0 / (1.0 + abs(d - centerDepth) * 500.0);
            sum += texture(uImage, uv).r * w;
            weightSum += w;
        }
    }
    float ao = sum / max(weightSum, 1e-4);
    FragColor = vec4(ao, ao, ao, 1.0);
}
)GLSL";

inline constexpr const char* kDeferredFragment = R"GLSL(#version 410 core
in vec2 vUV;
out vec4 FragColor;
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
uniform sampler2D uAlbedoTex;
uniform sampler2D uNormalTex;
uniform sampler2D uMaterialTex;
uniform sampler2D uDepthTex;
uniform sampler2D uAo;
uniform samplerCube uIrradiance;
uniform samplerCube uPrefilter;
uniform sampler2D uBrdfLut;
uniform mat4 uInvViewProj;
uniform int uUseIbl;
uniform int uSsaoEnabled;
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
vec3 F_Rough(float u, vec3 f0, float roughness) {
    return f0 + (max(vec3(1.0 - roughness), f0) - f0) * pow(1.0 - u, 5.0);
}
vec3 Fog(vec3 color, vec3 worldPos) {
    if (fogParams.x < 0.5) return color;
    float f = clamp((length(cameraPos.xyz - worldPos) - fogParams.y) /
                    max(fogParams.z - fogParams.y, 1e-4), 0.0, 1.0);
    return mix(color, fogColor.rgb, f);
}
void main() {
    float depth = texelFetch(uDepthTex, ivec2(gl_FragCoord.xy), 0).r;
    vec4 material = texelFetch(uMaterialTex, ivec2(gl_FragCoord.xy), 0);
    int kind = int(material.y + 0.5);
    if (depth >= 0.999999 || kind == 0) discard;
    vec4 clip = vec4(vUV * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 world = uInvViewProj * clip;
    vec3 worldPos = world.xyz / world.w;
    vec4 albedoRough = texelFetch(uAlbedoTex, ivec2(gl_FragCoord.xy), 0);
    vec3 albedo = albedoRough.rgb;
    float roughness = clamp(albedoRough.a, 0.035, 1.0);
    vec4 normalMetal = texelFetch(uNormalTex, ivec2(gl_FragCoord.xy), 0);
    vec3 N = normalize(normalMetal.xyz);
    float metallic = normalMetal.w;
    float materialAo = material.x;
    float ssao = uSsaoEnabled != 0 ? texture(uAo, vUV).r : 1.0;
    vec3 V = normalize(cameraPos.xyz - worldPos);
    vec3 L = normalize(-dirDirection.xyz);
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    float NoV = max(dot(N, V), 1e-4);
    vec3 color = vec3(0.0);

    if (kind == 1 || kind == 4) {
        float a = roughness * roughness;
        vec3 f0 = mix(vec3(0.04), albedo, metallic);
        vec3 F = F_Schlick(max(dot(H, V), 0.0), f0);
        vec3 spec = D_GGX(max(dot(N, H), 0.0), a) * V_Smith(NoV, NoL, a) * F;
        vec3 diffuse = albedo * (1.0 - metallic) * (1.0 - F) / PI;
        color += (diffuse + spec) * dirColor.rgb * dirColor.w * NoL;
        for (int i = 0; i < pointCount.x; ++i) {
            vec3 d = points[i].posRange.xyz - worldPos;
            float dist = length(d);
            float range = points[i].posRange.w;
            vec3 pl = d / max(dist, 1e-4);
            vec3 ph = normalize(V + pl);
            float pNoL = max(dot(N, pl), 0.0);
            float atten = clamp(1.0 - dist / range, 0.0, 1.0);
            atten *= atten;
            vec3 pF = F_Schlick(max(dot(ph, V), 0.0), f0);
            vec3 pSpec = D_GGX(max(dot(N, ph), 0.0), a) * V_Smith(NoV, pNoL, a) * pF;
            color += (albedo * (1.0 - metallic) * (1.0 - pF) / PI + pSpec)
                   * points[i].colorIntensity.rgb * points[i].colorIntensity.w * atten * pNoL;
        }
        vec3 ambient = ambientTint.rgb * albedo * materialAo * ssao;
        if (kind == 1 && uUseIbl == 1) {
            vec3 kS = F_Rough(max(dot(N, V), 0.0), f0, roughness);
            vec3 kD = (1.0 - kS) * (1.0 - metallic);
            vec3 diffuseIbl = texture(uIrradiance, N).rgb * albedo * materialAo * ssao;
            float maxMip = float(textureQueryLod(uPrefilter, N).y);
            vec3 R = reflect(-V, N);
            vec3 prefiltered = textureLod(uPrefilter, R, roughness * maxMip).rgb;
            vec2 brdf = texture(uBrdfLut, vec2(NoV, roughness)).rg;
            vec3 specIbl = prefiltered * (f0 * brdf.x + brdf.y) * materialAo;
            ambient = kD * diffuseIbl + specIbl;
        }
        color += ambient;
    } else if (kind == 2 || kind == 5) {
        float wrapped = clamp(dot(N, L) * 0.5 + 0.5, 0.0, 1.0);
        vec3 tint = kind == 2 ? mix(vec3(0.46, 0.64, 0.94), vec3(1.12, 0.98, 0.74), wrapped)
                              : mix(vec3(0.58, 0.74, 1.08), vec3(1.16, 1.02, 0.78), wrapped);
        vec3 ramp = albedo * tint;
        color = ramp * (ambientTint.rgb * ssao + dirColor.rgb * dirColor.w * 0.32);
        if (kind == 2) color += ambientTint.rgb * albedo * materialAo * ssao * 0.30;
        float rim = pow(1.0 - NoV, 3.0);
        color += rim * (kind == 2 ? 0.12 : 0.12) * dirColor.rgb * dirColor.w * albedo;
    } else {
        float shininess = exp2(mix(10.0, 3.0, roughness));
        float specWeight = kind == 3 ? 0.35 : 0.25;
        vec3 specularTint = mix(vec3(0.04), albedo, metallic);
        float spec = pow(max(dot(N, H), 0.0), shininess) * NoL;
        color = ambientTint.rgb * albedo * materialAo * ssao
              + (albedo * (1.0 - metallic) * NoL / PI + specularTint * spec * specWeight)
              * dirColor.rgb * dirColor.w;
        for (int i = 0; i < pointCount.x; ++i) {
            vec3 d = points[i].posRange.xyz - worldPos;
            float dist = length(d);
            float range = points[i].posRange.w;
            vec3 pl = d / max(dist, 1e-4);
            vec3 ph = normalize(V + pl);
            float pNoL = max(dot(N, pl), 0.0);
            float atten = clamp(1.0 - dist / range, 0.0, 1.0);
            atten *= atten;
            float pSpec = pow(max(dot(N, ph), 0.0), shininess) * pNoL;
            color += (albedo * (1.0 - metallic) * pNoL / PI + specularTint * pSpec * specWeight)
                   * points[i].colorIntensity.rgb * points[i].colorIntensity.w * atten;
        }
    }
    FragColor = vec4(Fog(color, worldPos), 1.0);
}
)GLSL";

} // namespace game::deferred_shaders
