#ifndef GLDX_SHADOW_SHADOWDATA_H
#define GLDX_SHADOW_SHADOWDATA_H

/**
 * @file ShadowData.h
 * @brief std140 GPU block describing cascaded shadow maps (no GL).
 *
 * Mirrors the GLSL `layout(std140, binding = kBinding) uniform ShadowBlock`.
 * Each cascade contributes a light-space bias-adjusted view-projection matrix
 * plus its view-space far split. A mat4 array is 64 B/element in both std140
 * and the C++ layout below, so no manual padding is required.
 */

#include <array>
#include <glm/glm.hpp>

namespace gldx {

inline constexpr int kCascadeCount = 4;

struct alignas(16) ShadowBlockGpu {
    std::array<glm::mat4, kCascadeCount> lightMat{};  // world -> light-clip
    glm::vec4 cascadeSplits{0.0f};                     // view-space far distance per cascade
    glm::vec4 params{0.0f};                            // x = cascade count, y = texel size
    // z = penumbra width in metres, w = depth bias scale (quality setting).
    glm::vec4 cascadeTexel{0.0f};                      // world size of one texel per cascade
};

// Omnidirectional (point-light) shadow for the single nearest lamp at night and
// dusk. Kept in its own block/binding so it never interleaves with the CSM
// block the cascades own. Mirrors the GLSL PointShadowBlock.
inline constexpr int kPointShadowBinding = 3;          // one past the CSM block

struct alignas(16) PointShadowBlockGpu {
    std::array<glm::mat4, 6> pointShadowMat{};         // one view-projection per cube face
    glm::vec4 info{0.0f};                              // x = valid (0/1)
    glm::vec4 light{0.0f};                             // xyz = lamp position, w = range (m)
};

} // namespace gldx

#endif // GLDX_SHADOW_SHADOWDATA_H
