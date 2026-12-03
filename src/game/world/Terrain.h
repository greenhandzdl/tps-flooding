#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace game {

// The single source of truth for terrain height. Rendering, character
// collision, camera clearance and water depth all sample this same grid.
class Terrain {
public:
    static constexpr int kCells = 128;
    static constexpr float kHalfSize = 72.0f;
    static constexpr float kCellSize = (2.0f * kHalfSize) / kCells;
    static constexpr float kWaterLevel = 0.0f;
    static constexpr float kEncodeMin = -6.0f;
    static constexpr float kEncodeMax = 10.0f;

    void Generate(std::uint32_t seed);

    [[nodiscard]] float HeightAt(float x, float z) const noexcept;
    [[nodiscard]] glm::vec3 NormalAt(float x, float z) const noexcept;
    [[nodiscard]] float WaterDepthAt(float x, float z) const noexcept {
        return kWaterLevel - HeightAt(x, z);
    }
    [[nodiscard]] bool Inside(float x, float z, float margin = 0.0f) const noexcept;

    [[nodiscard]] gldx::MeshData MakeMesh() const;
    [[nodiscard]] gldx::Texture2DDesc MakeAlbedoDesc() const;
    [[nodiscard]] gldx::Texture2DDesc MakeHeightDesc() const;

    [[nodiscard]] float MinHeight() const noexcept { return minHeight_; }
    [[nodiscard]] float MaxHeight() const noexcept { return maxHeight_; }
    [[nodiscard]] std::size_t VertexCount() const noexcept { return heights_.size(); }

private:
    [[nodiscard]] float GridHeight(int x, int z) const noexcept;

    std::vector<float> heights_;
    float minHeight_ = 0.0f;
    float maxHeight_ = 0.0f;
};

} // namespace game
