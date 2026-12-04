#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace game {

using ShadingMode = gldx::ShadingModel;

// Static scene nodes can differ down to each training target. Instanced trees
// and rocks switch per draw batch; the character and water each own one mode.
enum class ShadingObject : int {
    Terrain = 0,
    Trees = 1,
    Rocks = 2,
    Target0 = 3,
    Target1 = 4,
    Target2 = 5,
    Character = 6,
    Water = 7,
    Enemies = 8,
    Count = 9,
};

struct ShadingState {
    std::array<ShadingMode, static_cast<std::size_t>(ShadingObject::Count)> modes{};
    ShadingObject selected = ShadingObject::Character;
};

[[nodiscard]] constexpr int ShadingIndex(ShadingMode mode) noexcept {
    return static_cast<int>(mode);
}
[[nodiscard]] constexpr std::size_t ShadingObjectIndex(ShadingObject object) noexcept {
    return static_cast<std::size_t>(object);
}
[[nodiscard]] constexpr ShadingMode ModeFor(const ShadingState& state,
                                             ShadingObject object) noexcept {
    return state.modes[ShadingObjectIndex(object)];
}
inline void SetModeFor(ShadingState& state, ShadingObject object, ShadingMode mode) noexcept {
    state.modes[ShadingObjectIndex(object)] = mode;
}
inline void SetAllModes(ShadingState& state, ShadingMode mode) noexcept {
    state.modes.fill(mode);
}
[[nodiscard]] constexpr ShadingObject NextShadingObject(ShadingObject object) noexcept {
    const int next = (static_cast<int>(object) + 1) % static_cast<int>(ShadingObject::Count);
    return static_cast<ShadingObject>(next);
}

[[nodiscard]] constexpr const char* ShadingModeName(ShadingMode mode) noexcept {
    switch (mode) {
        case ShadingMode::Pbr: return "PBR";
        case ShadingMode::Gooch: return "Gooch";
        case ShadingMode::BlinnPhong: return "Blinn-Phong";
        default: return "Unknown";
    }
}
[[nodiscard]] constexpr const char* ShadingModeShortName(ShadingMode mode) noexcept {
    switch (mode) {
        case ShadingMode::Pbr: return "PBR";
        case ShadingMode::Gooch: return "Gooch";
        case ShadingMode::BlinnPhong: return "Blinn";
        default: return "Unknown";
    }
}
[[nodiscard]] constexpr const char* ShadingObjectName(ShadingObject object) noexcept {
    switch (object) {
        case ShadingObject::Terrain: return "Terrain";
        case ShadingObject::Trees: return "Trees";
        case ShadingObject::Rocks: return "Rocks";
        case ShadingObject::Target0: return "Target 0";
        case ShadingObject::Target1: return "Target 1";
        case ShadingObject::Target2: return "Target 2";
        case ShadingObject::Character: return "Character";
        case ShadingObject::Water: return "Water";
        case ShadingObject::Enemies: return "Enemies";
        default: return "Unknown";
    }
}

[[nodiscard]] inline std::optional<ShadingMode>
ParseShadingMode(std::string_view value) noexcept {
    if (value == "pbr") return ShadingMode::Pbr;
    if (value == "gooch") return ShadingMode::Gooch;
    if (value == "blinn" || value == "blinn-phong" || value == "phong")
        return ShadingMode::BlinnPhong;
    return std::nullopt;
}
[[nodiscard]] inline std::optional<ShadingObject>
ParseShadingObject(std::string_view value) noexcept {
    if (value == "terrain") return ShadingObject::Terrain;
    if (value == "trees") return ShadingObject::Trees;
    if (value == "rocks") return ShadingObject::Rocks;
    if (value == "target0" || value == "target-0") return ShadingObject::Target0;
    if (value == "target1" || value == "target-1") return ShadingObject::Target1;
    if (value == "target2" || value == "target-2") return ShadingObject::Target2;
    if (value == "character") return ShadingObject::Character;
    if (value == "water") return ShadingObject::Water;
    if (value == "enemies" || value == "zombies") return ShadingObject::Enemies;
    return std::nullopt;
}

} // namespace game
