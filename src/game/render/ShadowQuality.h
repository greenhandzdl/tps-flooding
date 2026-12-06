#pragma once

namespace game {

// Shadow filtering presets. "Sharp" uses a tight PCF kernel and a high
// resolution map, "Soft" widens the kernel and enlarges the map so the
// penumbra grows with the texel footprint.
enum class ShadowQuality {
    Sharp = 0,
    Standard = 1,
    Soft = 2,
};

struct ShadowQualityPreset {
    float penumbra;     // half-shadow width in metres
    float biasScale;    // depth bias multiplier
    int resolution;     // shadow map resolution
};

[[nodiscard]] constexpr ShadowQualityPreset ShadowPreset(ShadowQuality quality) noexcept {
    switch (quality) {
        // A hairline edge on a large map.
        case ShadowQuality::Sharp:    return {0.015f, 0.55f, 2048};
        // A wide, obviously blurred edge on a small map.
        case ShadowQuality::Soft:     return {0.800f, 2.00f, 512};
        default:                      return {0.080f, 1.00f, 1024};
    }
}

[[nodiscard]] constexpr const char* ShadowQualityName(ShadowQuality quality) noexcept {
    switch (quality) {
        case ShadowQuality::Sharp: return "sharp";
        case ShadowQuality::Soft:  return "soft";
        default:                   return "standard";
    }
}

} // namespace game
