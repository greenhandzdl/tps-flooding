#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

import gldx;

#include "game/world/Terrain.h"

namespace game {
namespace {

constexpr float kPaletteMaxHeight = 64.0f;
constexpr float kPaletteMaxSlope = 0.65f;

float Smooth01(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return v * v * (3.0f - 2.0f * v);
}

glm::vec3 Mix(const glm::vec3& a, const glm::vec3& b, float t) {
    return a + (b - a) * std::clamp(t, 0.0f, 1.0f);
}

glm::vec3 BiomeColor(float height, float slope) {
    const glm::vec3 sand(0.70f, 0.62f, 0.40f);
    const glm::vec3 grass(0.18f, 0.40f, 0.15f);
    const glm::vec3 highGrass(0.25f, 0.34f, 0.17f);
    const glm::vec3 rock(0.34f, 0.33f, 0.31f);
    const glm::vec3 snowRock(0.52f, 0.54f, 0.55f);
    const glm::vec3 snow(0.91f, 0.94f, 0.98f);

    glm::vec3 color = Mix(grass, highGrass, Smooth01((height - 2.0f) / 7.0f));
    color = Mix(color, rock, Smooth01((slope - 0.07f) / 0.32f));
    color = Mix(color, snowRock, Smooth01((height - 8.0f) / 5.0f));
    // Snow starts at 12 m. Very steep faces retain some exposed rock instead
    // of becoming an implausibly uniform white vertical wall.
    const float snowCoverage = Smooth01((height - Terrain::kSnowLevel) / 4.0f)
        * (1.0f - 0.62f * Smooth01((slope - 0.28f) / 0.30f));
    color = Mix(color, snow, snowCoverage);
    return Mix(sand, color, Smooth01((height - Terrain::kWaterLevel - 0.05f) / 0.85f));
}

glm::vec2 BiomeUV(float height, const glm::vec3& normal) {
    return glm::vec2(
        std::clamp((height - Terrain::kEncodeMin) / (kPaletteMaxHeight - Terrain::kEncodeMin), 0.0f, 1.0f),
        std::clamp((1.0f - normal.y) / kPaletteMaxSlope, 0.0f, 1.0f));
}

int ChunkIndex(float value) {
    return static_cast<int>(std::floor((value + Terrain::kChunkSize * 0.5f)
                                       / Terrain::kChunkSize));
}

} // namespace

void Terrain::Generate(std::uint32_t seed) {
    seed_ = seed;
    noise_ = gldx::Noise(seed);
    minHeight_ = 0.0f;
    maxHeight_ = 0.0f;
    vertexCount_ = 0;
}

float Terrain::HeightAt(float x, float z) const noexcept {
    if (!std::isfinite(x) || !std::isfinite(z)) return kWaterLevel;
    const double wx = static_cast<double>(x);
    const double wz = static_cast<double>(z);

    // Broad continental basins create real sea, medium hills keep nearby land
    // readable, and a ridged field lifts distant regions into high mountains.
    // Every term is world-space and seeded; no origin radius closes the world.
    const double continent = noise_.Fbm2(wx * 0.0042 + 17.3, wz * 0.0042 - 8.1,
                                         4, 2.03, 0.52);
    const double hills = noise_.Fbm2(wx * 0.018 - 31.7, wz * 0.018 + 22.9,
                                     4, 2.01, 0.50);
    const double ridgeNoise = noise_.Fbm2(wx * 0.0105 + 91.4, wz * 0.0105 - 47.2,
                                          3, 2.04, 0.52);
    const double ridge = std::clamp(1.0 - std::abs(ridgeNoise), 0.0, 1.0);
    const double mountainMask = Smooth01(static_cast<float>((continent + 0.20) / 0.72));
    const double detail = noise_.Fbm2(wx * 0.071 + 5.6, wz * 0.071 - 13.8,
                                      2, 2.0, 0.48);

    double height = -5.2 + continent * 8.5 + hills * 4.8 + detail * 1.05
        + mountainMask * (5.0 + 42.0 * ridge * ridge * ridge * ridge);

    // Preserve a reliable authored opening without making the whole world an
    // island. This local blend is smooth and vanishes into the infinite field.
    const double spawnBlend = std::exp(-(wx * wx + wz * wz) / 1800.0);
    const double spawnHeight = 4.4 + hills * 0.35;
    height = height * (1.0 - spawnBlend) + spawnHeight * spawnBlend;
    return std::clamp(static_cast<float>(height), -20.0f, 72.0f);
}

bool Terrain::Inside(float x, float z, float margin) const noexcept {
    (void)x;
    (void)z;
    (void)margin;
    return true;
}

glm::vec3 Terrain::NormalAt(float x, float z) const noexcept {
    // Rendering and collision both derive normals from HeightAt itself. A 1 m
    // central difference is independent of a chunk's visual LOD step.
    constexpr float e = 1.0f;
    const float dx = HeightAt(x + e, z) - HeightAt(x - e, z);
    const float dz = HeightAt(x, z + e) - HeightAt(x, z - e);
    return glm::normalize(glm::vec3(-dx, 2.0f * e, -dz));
}

gldx::MeshData Terrain::MakeMesh() const {
    return MakeMesh(glm::vec2(0.0f));
}

gldx::MeshData Terrain::MakeMesh(glm::vec2 focus) const {
    gldx::MeshData mesh;
    mesh.vertices.reserve(65536);
    mesh.indices.reserve(196608);
    minHeight_ = 1000.0f;
    maxHeight_ = -1000.0f;

    const int centerX = ChunkIndex(focus.x);
    const int centerZ = ChunkIndex(focus.y);
    const int reach = static_cast<int>(std::ceil(kViewRadius / kChunkSize)) + 1;

    auto appendVertex = [&](float x, float z) {
        const float h = HeightAt(x, z);
        const glm::vec3 normal = NormalAt(x, z);
        gldx::Vertex v;
        v.position = glm::vec3(x, h, z);
        v.normal = normal;
        v.uv = BiomeUV(h, normal);
        const glm::vec3 axis(1.0f, 0.0f, 0.0f);
        v.tangent = glm::normalize(axis - normal * normal.x);
        v.color = glm::vec4(BiomeColor(h, 1.0f - normal.y), 1.0f);
        minHeight_ = std::min(minHeight_, h);
        maxHeight_ = std::max(maxHeight_, h);
        mesh.vertices.push_back(v);
        return static_cast<std::uint32_t>(mesh.vertices.size() - 1);
    };

    for (int cz = centerZ - reach; cz <= centerZ + reach; ++cz) {
        for (int cx = centerX - reach; cx <= centerX + reach; ++cx) {
            const glm::vec2 chunkCenter(cx * kChunkSize, cz * kChunkSize);
            const glm::vec2 minimum = chunkCenter - glm::vec2(kChunkSize * 0.5f);
            const glm::vec2 maximum = chunkCenter + glm::vec2(kChunkSize * 0.5f);
            const glm::vec2 nearest(std::clamp(focus.x, minimum.x, maximum.x),
                                    std::clamp(focus.y, minimum.y, maximum.y));
            const float distance = glm::distance(focus, nearest);
            if (distance > kViewRadius) continue;
            const float step = distance <= kNearRadius ? 1.0f
                : (distance <= kMidRadius ? 2.0f : 4.0f);
            const int cells = static_cast<int>(kChunkSize / step);
            const int side = cells + 1;
            const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());

            for (int z = 0; z <= cells; ++z) {
                for (int x = 0; x <= cells; ++x) {
                    appendVertex(minimum.x + static_cast<float>(x) * step,
                                 minimum.y + static_cast<float>(z) * step);
                }
            }
            for (int z = 0; z < cells; ++z) {
                for (int x = 0; x < cells; ++x) {
                    const std::uint32_t i00 = base + static_cast<std::uint32_t>(z * side + x);
                    const std::uint32_t i10 = i00 + 1;
                    const std::uint32_t i01 = i00 + static_cast<std::uint32_t>(side);
                    const std::uint32_t i11 = i01 + 1;
                    mesh.indices.insert(mesh.indices.end(), {i00, i01, i10, i10, i01, i11});
                }
            }

            // Independent LODs need not share T-junction vertices: each tile has
            // a double-sided vertical skirt, so a coarse/fine shared boundary
            // cannot expose a pinhole or a through-mountain crack.
            const float skirtDepth = 12.0f + step * 4.0f;
            auto skirt = [&](std::uint32_t a, std::uint32_t b) {
                gldx::Vertex bottomA = mesh.vertices[a];
                gldx::Vertex bottomB = mesh.vertices[b];
                bottomA.position.y -= skirtDepth;
                bottomB.position.y -= skirtDepth;
                const auto ba = static_cast<std::uint32_t>(mesh.vertices.size());
                mesh.vertices.push_back(bottomA);
                const auto bb = static_cast<std::uint32_t>(mesh.vertices.size());
                mesh.vertices.push_back(bottomB);
                mesh.indices.insert(mesh.indices.end(), {a, ba, b, b, ba, bb,
                                                         b, ba, a, bb, ba, b});
            };
            for (int i = 0; i < cells; ++i) {
                skirt(base + static_cast<std::uint32_t>(i),
                      base + static_cast<std::uint32_t>(i + 1)); // south
                skirt(base + static_cast<std::uint32_t>(cells * side + i),
                      base + static_cast<std::uint32_t>(cells * side + i + 1)); // north
                skirt(base + static_cast<std::uint32_t>(i * side),
                      base + static_cast<std::uint32_t>((i + 1) * side)); // west
                skirt(base + static_cast<std::uint32_t>(i * side + cells),
                      base + static_cast<std::uint32_t>((i + 1) * side + cells)); // east
            }
        }
    }
    if (mesh.vertices.empty()) minHeight_ = maxHeight_ = 0.0f;
    vertexCount_ = mesh.vertices.size();
    return mesh;
}

gldx::Texture2DDesc Terrain::MakeAlbedoDesc() const {
    // A static height/slope palette keeps the existing PbrMaterial, shadows,
    // IBL and both scene/G-buffer shaders intact. Mesh UVs select this palette;
    // the same colours are also stored per vertex for alternate terrain paths.
    constexpr int side = 128;
    gldx::Texture2DDesc desc;
    desc.width = side;
    desc.height = side;
    desc.channels = 4;
    desc.srgb = true;
    desc.pixels.resize(static_cast<std::size_t>(side * side * 4));
    for (int y = 0; y < side; ++y) {
        const float slope = static_cast<float>(y) / (side - 1) * kPaletteMaxSlope;
        for (int x = 0; x < side; ++x) {
            const float height = kEncodeMin + static_cast<float>(x) / (side - 1)
                * (kPaletteMaxHeight - kEncodeMin);
            const glm::vec3 color = BiomeColor(height, slope);
            const std::size_t i = static_cast<std::size_t>(y * side + x) * 4;
            for (int c = 0; c < 3; ++c) {
                desc.pixels[i + c] = static_cast<std::uint8_t>(
                    std::clamp(color[c], 0.0f, 1.0f) * 255.0f + 0.5f);
            }
            desc.pixels[i + 3] = 255;
        }
    }
    return desc;
}

gldx::Texture2DDesc Terrain::MakeHeightDesc() const {
    // Water still owns a fixed local mesh and encoding uniforms. Keep that API
    // intact, but populate its texels from the same infinite function.
    constexpr int side = kCells + 1;
    gldx::Texture2DDesc desc;
    desc.width = side;
    desc.height = side;
    desc.channels = 1;
    desc.srgb = false;
    desc.pixels.resize(static_cast<std::size_t>(side * side));
    for (int z = 0; z < side; ++z) {
        for (int x = 0; x < side; ++x) {
            const float wx = -kHalfSize + static_cast<float>(x) * kCellSize;
            const float wz = -kHalfSize + static_cast<float>(z) * kCellSize;
            const float unit = std::clamp((HeightAt(wx, wz) - kEncodeMin)
                                          / (kEncodeMax - kEncodeMin), 0.0f, 1.0f);
            desc.pixels[static_cast<std::size_t>(z * side + x)] =
                static_cast<std::uint8_t>(unit * 255.0f + 0.5f);
        }
    }
    return desc;
}

} // namespace game
