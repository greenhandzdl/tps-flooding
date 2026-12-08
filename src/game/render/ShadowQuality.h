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
    // Penumbra width in *shadow-map texels*, not world metres. A cascade's
    // texel footprint varies ~55x from cascade 0 to cascade 3, so a fixed
    // world-metre penumbra turns into a wildly different texel radius per
    // cascade: far cascades end up with a sub-texel kernel (no softening at
    // all, exposing the raw depth-map steps) while the near ones clamp out.
    // Specifying the kernel in texels keeps the soft edge visually consistent
    // across cascades and keeps the tap spacing tied to the map resolution.
    float penumbra;     // PCF kernel radius in texels
    float biasScale;    // depth bias multiplier
    int resolution;     // shadow map resolution
};

[[nodiscard]] constexpr ShadowQualityPreset ShadowPreset(ShadowQuality quality) noexcept {
    switch (quality) {
        // Hairline edge: a small kernel on the largest map.
        case ShadowQuality::Sharp:    return {1.5f, 0.55f, 2048};
        // A wide, obviously blurred edge. The map stays at full resolution:
        // "soft" must come from the kernel, never from a coarser map. A 512
        // map puts one texel at 0.86 m in cascade 3, so the shadow edge is a
        // row of texel-sized steps that no amount of PCF can smooth - that
        // shows up as grain over any large ground area (e.g. a top-down view).
        case ShadowQuality::Soft:     return {6.0f, 2.00f, 2048};
        default:                      return {3.0f, 1.00f, 1024};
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
