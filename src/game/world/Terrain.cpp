#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

import gldx;

#include "game/world/Terrain.h"

namespace game {
namespace {

constexpr int kSide = Terrain::kCells + 1;

std::size_t IndexOf(int x, int z) {
    return static_cast<std::size_t>(z) * kSide + static_cast<std::size_t>(x);
}

float Smooth01(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return v * v * (3.0f - 2.0f * v);
}

glm::vec3 Mix(const glm::vec3& a, const glm::vec3& b, float t) {
    return a + (b - a) * std::clamp(t, 0.0f, 1.0f);
}

} // namespace

void Terrain::Generate(std::uint32_t seed) {
    heights_.resize(static_cast<std::size_t>(kSide * kSide));
    const gldx::Noise noise(seed);
    minHeight_ = 100.0f;
    maxHeight_ = -100.0f;

    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            const float wx = -kHalfSize + static_cast<float>(x) * kCellSize;
            const float wz = -kHalfSize + static_cast<float>(z) * kCellSize;
            const float nx = wx / kHalfSize;
            const float nz = wz / kHalfSize;
            const float radius = std::sqrt(nx * nx + nz * nz);

            const double broad = noise.Fbm2(wx * 0.022, wz * 0.022, 5, 2.0, 0.52);
            const double detail = noise.Fbm2(wx * 0.085 + 31.0, wz * 0.085 - 17.0, 3);
            const float hill = 1.8f * std::exp(-radius * radius * 9.0f);
            const float edgeFalloff = 6.6f * Smooth01((radius - 0.42f) / 0.58f);
            float height = 3.0f + hill + static_cast<float>(broad) * 2.0f
                         + static_cast<float>(detail) * 0.35f - edgeFalloff;

            // The outermost cells always remain submerged, so there is no hard
            // vertical wall where the finite terrain meets the water grid.
            const float rim = Smooth01((radius - 0.88f) / 0.12f);
            height = height * (1.0f - rim) + (-4.2f) * rim;
            height = std::clamp(height, kEncodeMin + 0.1f, kEncodeMax - 0.1f);
            heights_[IndexOf(x, z)] = height;
            minHeight_ = std::min(minHeight_, height);
            maxHeight_ = std::max(maxHeight_, height);
        }
    }
}

float Terrain::GridHeight(int x, int z) const noexcept {
    x = std::clamp(x, 0, kCells);
    z = std::clamp(z, 0, kCells);
    return heights_[IndexOf(x, z)];
}

bool Terrain::Inside(float x, float z, float margin) const noexcept {
    const float limit = kHalfSize - margin;
    return x >= -limit && x <= limit && z >= -limit && z <= limit;
}

float Terrain::HeightAt(float x, float z) const noexcept {
    if (heights_.empty()) return kEncodeMin;
    const float gx = std::clamp((x + kHalfSize) / kCellSize, 0.0f, static_cast<float>(kCells) - 1e-5f);
    const float gz = std::clamp((z + kHalfSize) / kCellSize, 0.0f, static_cast<float>(kCells) - 1e-5f);
    const int ix = static_cast<int>(gx);
    const int iz = static_cast<int>(gz);
    const float tx = gx - static_cast<float>(ix);
    const float tz = gz - static_cast<float>(iz);
    const float h00 = GridHeight(ix, iz);
    const float h10 = GridHeight(ix + 1, iz);
    const float h01 = GridHeight(ix, iz + 1);
    const float h11 = GridHeight(ix + 1, iz + 1);
    // Match the exact two triangles emitted by MakeMesh, rather than a
    // bilinear surface that can disagree with the rendered slope.
    if (tx + tz <= 1.0f)
        return h00 + (h10 - h00) * tx + (h01 - h00) * tz;
    return h11 + (h01 - h11) * (1.0f - tx) + (h10 - h11) * (1.0f - tz);
}

glm::vec3 Terrain::NormalAt(float x, float z) const noexcept {
    const float e = kCellSize;
    const float dx = HeightAt(x + e, z) - HeightAt(x - e, z);
    const float dz = HeightAt(x, z + e) - HeightAt(x, z - e);
    return glm::normalize(glm::vec3(-dx, 2.0f * e, -dz));
}

gldx::MeshData Terrain::MakeMesh() const {
    gldx::MeshData mesh;
    mesh.vertices.resize(static_cast<std::size_t>(kSide * kSide));
    mesh.indices.reserve(static_cast<std::size_t>(kCells * kCells * 6));

    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            const float wx = -kHalfSize + static_cast<float>(x) * kCellSize;
            const float wz = -kHalfSize + static_cast<float>(z) * kCellSize;
            auto& v = mesh.vertices[IndexOf(x, z)];
            v.position = glm::vec3(wx, GridHeight(x, z), wz);
            v.normal = NormalAt(wx, wz);
            v.uv = glm::vec2(static_cast<float>(x) / kCells,
                             static_cast<float>(z) / kCells);
            v.tangent = glm::vec3(1.0f, 0.0f, 0.0f);
            v.color = glm::vec4(1.0f);
        }
    }
    for (int z = 0; z < kCells; ++z) {
        for (int x = 0; x < kCells; ++x) {
            const auto i00 = static_cast<std::uint32_t>(IndexOf(x, z));
            const auto i10 = static_cast<std::uint32_t>(IndexOf(x + 1, z));
            const auto i01 = static_cast<std::uint32_t>(IndexOf(x, z + 1));
            const auto i11 = static_cast<std::uint32_t>(IndexOf(x + 1, z + 1));
            mesh.indices.insert(mesh.indices.end(), {i00, i01, i10, i10, i01, i11});
        }
    }
    return mesh;
}

gldx::Texture2DDesc Terrain::MakeAlbedoDesc() const {
    gldx::Texture2DDesc desc;
    desc.width = kSide;
    desc.height = kSide;
    desc.channels = 4;
    desc.srgb = true;
    desc.pixels.resize(static_cast<std::size_t>(kSide * kSide * 4));

    const glm::vec3 sand(0.70f, 0.62f, 0.40f);
    const glm::vec3 grass(0.18f, 0.40f, 0.15f);
    const glm::vec3 highGrass(0.25f, 0.34f, 0.17f);
    const glm::vec3 rock(0.34f, 0.33f, 0.31f);
    const glm::vec3 paleRock(0.64f, 0.65f, 0.61f);

    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            const float wx = -kHalfSize + static_cast<float>(x) * kCellSize;
            const float wz = -kHalfSize + static_cast<float>(z) * kCellSize;
            const float h = GridHeight(x, z);
            const float slope = 1.0f - NormalAt(wx, wz).y;
            glm::vec3 color = Mix(grass, highGrass, Smooth01((h - 1.2f) / 3.0f));
            color = Mix(color, rock, Smooth01((slope - 0.10f) / 0.32f));
            color = Mix(color, paleRock, Smooth01((h - 5.0f) / 2.4f));
            color = Mix(sand, color, Smooth01((h - kWaterLevel - 0.05f) / 0.65f));
            const float grain = 0.94f + 0.06f * std::sin(wx * 2.31f + wz * 1.77f);
            color *= grain;
            const std::size_t i = IndexOf(x, z) * 4;
            for (int c = 0; c < 3; ++c)
                desc.pixels[i + c] = static_cast<std::uint8_t>(std::clamp(color[c], 0.0f, 1.0f) * 255.0f + 0.5f);
            desc.pixels[i + 3] = 255;
        }
    }
    return desc;
}

gldx::Texture2DDesc Terrain::MakeHeightDesc() const {
    gldx::Texture2DDesc desc;
    desc.width = kSide;
    desc.height = kSide;
    desc.channels = 1;
    desc.srgb = false;
    desc.pixels.resize(heights_.size());
    for (std::size_t i = 0; i < heights_.size(); ++i) {
        const float unit = std::clamp((heights_[i] - kEncodeMin) / (kEncodeMax - kEncodeMin), 0.0f, 1.0f);
        desc.pixels[i] = static_cast<std::uint8_t>(unit * 255.0f + 0.5f);
    }
    return desc;
}

} // namespace game
