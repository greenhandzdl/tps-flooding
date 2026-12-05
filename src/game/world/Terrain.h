#pragma once

#include <glm/glm.hpp>

namespace game {

// The single source of truth for terrain height. Rendering, character
// collision, camera clearance and water depth all sample this continuous,
// seeded world-space field; there is no finite height-array boundary.
class Terrain {
public:
    // Kept for Water's legacy local height texture and mesh conventions.
    static constexpr int kCells = 128;
    static constexpr float kHalfSize = 72.0f;
    static constexpr float kCellSize = (2.0f * kHalfSize) / kCells;
    static constexpr float kWaterLevel = 0.0f;
    static constexpr float kEncodeMin = -20.0f;
    static constexpr float kEncodeMax = 72.0f;

    static constexpr float kChunkSize = 24.0f;
    static constexpr float kNearRadius = 56.0f;
    static constexpr float kMidRadius = 112.0f;
    static constexpr float kViewRadius = 204.0f;
    static constexpr float kSnowLevel = 12.0f;

    void Generate(std::uint32_t seed);

    [[nodiscard]] float HeightAt(float x, float z) const noexcept;
    [[nodiscard]] glm::vec3 NormalAt(float x, float z) const noexcept;
    [[nodiscard]] float WaterDepthAt(float x, float z) const noexcept {
        return kWaterLevel - HeightAt(x, z);
    }
    [[nodiscard]] bool Inside(float x, float z, float margin = 0.0f) const noexcept;

    // The no-argument overload retains the original API and builds around the
    // origin. The focus overload makes independent chunk tiles at three LODs.
    [[nodiscard]] gldx::MeshData MakeMesh() const;
    [[nodiscard]] gldx::MeshData MakeMesh(glm::vec2 focus) const;
    [[nodiscard]] gldx::Texture2DDesc MakeAlbedoDesc() const;
    [[nodiscard]] gldx::Texture2DDesc MakeHeightDesc() const;

    [[nodiscard]] float MinHeight() const noexcept { return minHeight_; }
    [[nodiscard]] float MaxHeight() const noexcept { return maxHeight_; }
    [[nodiscard]] std::size_t VertexCount() const noexcept { return vertexCount_; }

private:
    std::uint32_t seed_ = 0;
    gldx::Noise noise_;
    mutable float minHeight_ = 0.0f;
    mutable float maxHeight_ = 0.0f;
    mutable std::size_t vertexCount_ = 0;
};

} // namespace game
