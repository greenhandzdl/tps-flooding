#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <utility>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

import gldx;

#include "game/render/SceneShaders.h"
#include "game/world/World.h"

namespace game {
namespace {

void AppendGeometry(gldx::MeshData& out, const gldx::MeshData& source,
                    const glm::mat4& transform, const glm::vec4& color) {
    const std::uint32_t base = static_cast<std::uint32_t>(out.vertices.size());
    const glm::mat3 normalMatrix = glm::inverseTranspose(glm::mat3(transform));
    out.vertices.reserve(out.vertices.size() + source.vertices.size());
    for (const auto& input : source.vertices) {
        auto v = input;
        v.position = glm::vec3(transform * glm::vec4(input.position, 1.0f));
        v.normal = glm::normalize(normalMatrix * input.normal);
        v.tangent = glm::normalize(normalMatrix * input.tangent);
        v.color = color;
        out.vertices.push_back(v);
    }
    out.indices.reserve(out.indices.size() + source.indices.size());
    for (const std::uint32_t index : source.indices) out.indices.push_back(base + index);
}

glm::mat4 TRS(const glm::vec3& translation, float yaw, float scale) {
    return glm::translate(glm::mat4(1.0f), translation)
         * glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0.0f, 1.0f, 0.0f))
         * glm::scale(glm::mat4(1.0f), glm::vec3(scale));
}

gldx::MeshData MakeTreeGeometry() {
    gldx::MeshData result;
    AppendGeometry(result, gldx::GeometryFactory::Cube(1.0f),
                   glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.55f, 0.0f))
                   * glm::scale(glm::mat4(1.0f), glm::vec3(0.24f, 1.10f, 0.24f)),
                   glm::vec4(0.28f, 0.13f, 0.055f, 1.0f));
    AppendGeometry(result, gldx::GeometryFactory::Sphere(1.0f, 12, 8),
                   glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.72f, 0.0f))
                   * glm::scale(glm::mat4(1.0f), glm::vec3(0.78f, 1.00f, 0.78f)),
                   glm::vec4(0.10f, 0.31f, 0.12f, 1.0f));
    AppendGeometry(result, gldx::GeometryFactory::Sphere(1.0f, 12, 8),
                   glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 2.30f, 0.0f))
                   * glm::scale(glm::mat4(1.0f), glm::vec3(0.58f, 0.78f, 0.58f)),
                   glm::vec4(0.16f, 0.40f, 0.15f, 1.0f));
    return result;
}

gldx::MeshData MakeRockGeometry() {
    gldx::MeshData result;
    AppendGeometry(result, gldx::GeometryFactory::Sphere(1.0f, 12, 8),
                   glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 0.65f, 0.85f)),
                   glm::vec4(0.40f, 0.42f, 0.40f, 1.0f));
    return result;
}

gldx::MeshData MakeCylinder(float bottomRadius, float topRadius, float height, int segments) {
    gldx::MeshData data;
    const float half = height * 0.5f;
    for (int i = 0; i < segments; ++i) {
        const float angle = static_cast<float>(i) * 6.28318530718f / segments;
        const float c = std::cos(angle), s = std::sin(angle);
        for (int ring = 0; ring < 2; ++ring) {
            const float radius = ring == 0 ? bottomRadius : topRadius;
            gldx::Vertex v;
            v.position = glm::vec3(c * radius, ring == 0 ? -half : half, s * radius);
            v.normal = glm::normalize(glm::vec3(c, (bottomRadius - topRadius) / height, s));
            v.uv = glm::vec2(static_cast<float>(i) / segments, static_cast<float>(ring));
            data.vertices.push_back(v);
        }
    }
    for (int i = 0; i < segments; ++i) {
        const std::uint32_t next = (i + 1) % segments;
        data.indices.insert(data.indices.end(), {
            static_cast<std::uint32_t>(i * 2), static_cast<std::uint32_t>(i * 2 + 1),
            static_cast<std::uint32_t>(next * 2), static_cast<std::uint32_t>(next * 2),
            static_cast<std::uint32_t>(i * 2 + 1), static_cast<std::uint32_t>(next * 2 + 1)});
    }
    const std::uint32_t bottomCenter = static_cast<std::uint32_t>(data.vertices.size());
    gldx::Vertex bottom;
    bottom.position = glm::vec3(0.0f, -half, 0.0f);
    bottom.normal = glm::vec3(0.0f, -1.0f, 0.0f);
    data.vertices.push_back(bottom);
    const std::uint32_t topCenter = static_cast<std::uint32_t>(data.vertices.size());
    gldx::Vertex top;
    top.position = glm::vec3(0.0f, half, 0.0f);
    top.normal = glm::vec3(0.0f, 1.0f, 0.0f);
    data.vertices.push_back(top);
    for (int i = 0; i < segments; ++i) {
        const std::uint32_t next = (i + 1) % segments;
        data.indices.insert(data.indices.end(), {bottomCenter,
            static_cast<std::uint32_t>(i * 2), static_cast<std::uint32_t>(next * 2)});
        data.indices.insert(data.indices.end(), {topCenter,
            static_cast<std::uint32_t>(next * 2 + 1), static_cast<std::uint32_t>(i * 2 + 1)});
    }
    return data;
}

int ChunkIndex(float value) {
    return static_cast<int>(std::floor((value + Terrain::kChunkSize * 0.5f)
                                       / Terrain::kChunkSize));
}

float DistanceToChunk(glm::vec2 focus, int cx, int cz) {
    const glm::vec2 center(cx * Terrain::kChunkSize, cz * Terrain::kChunkSize);
    const glm::vec2 minimum = center - glm::vec2(Terrain::kChunkSize * 0.5f);
    const glm::vec2 maximum = center + glm::vec2(Terrain::kChunkSize * 0.5f);
    const glm::vec2 nearest(std::clamp(focus.x, minimum.x, maximum.x),
                            std::clamp(focus.y, minimum.y, maximum.y));
    return glm::distance(focus, nearest);
}

std::uint32_t Mix32(std::uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

std::uint32_t ChunkSeed(std::uint32_t seed, int cx, int cz, std::uint32_t salt) {
    return Mix32(seed ^ salt ^ Mix32(static_cast<std::uint32_t>(cx) * 0x9e3779b9u)
                 ^ Mix32(static_cast<std::uint32_t>(cz) * 0x85ebca6bu));
}

} // namespace

bool World::Build(std::uint32_t seed, const gldx::Texture2D& placeholder) {
    seed_ = seed;
    streamingReady_ = false;
    terrain_.Generate(seed);
    terrainAlbedo_.Upload(terrain_.MakeAlbedoDesc());
    terrainMaterial_.baseColor = glm::vec4(1.0f);
    terrainMaterial_.roughness = 0.98f;
    terrainMaterial_.metallic = 0.0f;
    terrainMaterial_.albedo = &terrainAlbedo_;
    terrainMaterial_.placeholder = &placeholder;

    terrainNode_ = &scene_.CreateRoot();
    terrainNode_->SetRenderable(&terrainMesh_, &terrainMaterial_);
    terrainNode_->SetLocalBounds(glm::vec3(0.0f, 20.0f, 0.0f), 310.0f);
    terrainNode_->castsShadow = true;

    auto compile = [&](int index, const std::string& fragment, const char* label) {
        auto program = gldx::ShaderProgram::CreateFromSource(gldx::shaders::kInstancedVertex, fragment);
        if (!program) {
            std::fprintf(stderr, "[game] instanced %s shader: %s\n", label, program.error().c_str());
            return false;
        }
        instancePrograms_[static_cast<std::size_t>(index)].emplace(std::move(*program));
        instancePrograms_[static_cast<std::size_t>(index)]->Use();
        instancePrograms_[static_cast<std::size_t>(index)]->SetBlockBinding(
            "LightingBlock", gldx::LightBuffer::kBinding);
        instancePrograms_[static_cast<std::size_t>(index)]->SetBlockBinding(
            "ShadowBlock", gldx::CascadedShadowMap::kShadowBinding);
        return true;
    };
    if (!compile(0, shaders::kInstancePbrFragment, "PBR")
        || !compile(1, shaders::kInstanceGoochFragment, "Gooch")
        || !compile(2, shaders::kInstanceBlinnPhongFragment, "Blinn-Phong")) return false;

    // Build still creates the opening area synchronously on the render thread.
    SetFocus(glm::vec2(0.0f));
    BuildTargets();
    BuildLamps();
    ApplyShading();
    scene_.Update();
    std::fprintf(stderr,
                 "[game] infinite terrain: chunk=%.0fm LOD=1/2/4m ranges=%.0f/%.0f/%.0fm snow=%.0fm\n",
                 Terrain::kChunkSize, Terrain::kNearRadius, Terrain::kMidRadius,
                 Terrain::kViewRadius, Terrain::kSnowLevel);
    return true;
}

void World::SetFocus(glm::vec2 focus) {
    if (!std::isfinite(focus.x) || !std::isfinite(focus.y)) return;
    focus_ = focus;
    const glm::ivec2 nextChunk(ChunkIndex(focus.x), ChunkIndex(focus.y));
    if (streamingReady_ && glm::distance(focus, lastRebuildFocus_)
        < Terrain::kChunkSize * 0.65f) return;
    focusChunk_ = nextChunk;
    streamingReady_ = true;
    RebuildStreaming();
}

void World::RebuildStreaming() {
    gldx::RenderContext::AssertRenderThread("World::RebuildStreaming");
    lastRebuildFocus_ = focus_;
    gldx::MeshData mesh = terrain_.MakeMesh(focus_);
    if (terrainMesh_.valid()) terrainMesh_.Update(std::move(mesh));
    else terrainMesh_.Upload(std::move(mesh));
    if (terrainNode_) {
        terrainNode_->SetLocalBounds(glm::vec3(focus_.x, 20.0f, focus_.y), 310.0f);
    }
    BuildVegetation(focus_);
    BuildDistantLamps(focus_);
    scene_.Update();
    std::fprintf(stderr,
                 "[game] stream chunk=(%d,%d) focus=(%.1f,%.1f) vertices=%zu height=%.2f..%.2f trees=%zu rocks=%zu\n",
                 focusChunk_.x, focusChunk_.y, focus_.x, focus_.y, terrain_.VertexCount(),
                 terrain_.MinHeight(), terrain_.MaxHeight(), treeCount_, rockCount_);
}

void World::BuildVegetation(glm::vec2 focus) {
    // Only stream-owned obstacles are cleared. Targets and other authored
    // objects are appended again below, so collision always mirrors visibility.
    obstacles_.clear();
    std::vector<gldx::Instance> treeInstances;
    std::vector<gldx::Instance> rockInstances;
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const int reach = static_cast<int>(std::ceil(Terrain::kViewRadius / Terrain::kChunkSize)) + 1;

    for (int cz = focusChunk_.y - reach; cz <= focusChunk_.y + reach; ++cz) {
        for (int cx = focusChunk_.x - reach; cx <= focusChunk_.x + reach; ++cx) {
            const float distance = DistanceToChunk(focus, cx, cz);
            if (distance > Terrain::kViewRadius) continue;
            const glm::vec2 minimum(cx * Terrain::kChunkSize - Terrain::kChunkSize * 0.5f + 1.0f,
                                    cz * Terrain::kChunkSize - Terrain::kChunkSize * 0.5f + 1.0f);

            // Trees are a near/mid detail. Each chunk has its own random stream,
            // so revisiting it reproduces exactly the same visible instances.
            if (distance <= 128.0f) {
                std::mt19937 rng(ChunkSeed(seed_, cx, cz, 0x74726565u));
                const int maxTrees = distance <= Terrain::kNearRadius ? 3
                    : (distance <= Terrain::kMidRadius ? 2 : 1);
                const int attempts = distance <= Terrain::kNearRadius ? 20 : 12;
                int made = 0;
                for (int attempt = 0; attempt < attempts && made < maxTrees; ++attempt) {
                    const float x = minimum.x + unit(rng) * (Terrain::kChunkSize - 2.0f);
                    const float z = minimum.y + unit(rng) * (Terrain::kChunkSize - 2.0f);
                    const float h = terrain_.HeightAt(x, z);
                    if (h < Terrain::kWaterLevel + 0.60f || h > Terrain::kSnowLevel - 0.5f
                        || terrain_.NormalAt(x, z).y < 0.80f) continue;
                    if (x * x + z * z < 64.0f) continue;
                    if (std::abs(x) < 7.0f && z > -6.0f && z < 20.0f) continue;
                    const float scale = 0.70f + unit(rng) * 0.70f;
                    treeInstances.push_back({TRS(glm::vec3(x, h - 0.03f, z),
                                                 unit(rng) * 6.2831853f, scale),
                        glm::vec4(0.82f + unit(rng) * 0.22f, 0.88f + unit(rng) * 0.12f,
                                  0.82f + unit(rng) * 0.18f, 1.0f)});
                    obstacles_.push_back({glm::vec2(x, z), 0.40f * scale});
                    ++made;
                }
            }

            // Rocks reach somewhat farther, but use the same visible list for
            // GroundHeightAt and ResolveMovement; no invisible collision field.
            if (distance <= 160.0f) {
                std::mt19937 rng(ChunkSeed(seed_, cx, cz, 0x726f636bu));
                const int attempts = distance <= Terrain::kMidRadius ? 8 : 4;
                for (int attempt = 0; attempt < attempts; ++attempt) {
                    const float x = minimum.x + unit(rng) * (Terrain::kChunkSize - 2.0f);
                    const float z = minimum.y + unit(rng) * (Terrain::kChunkSize - 2.0f);
                    const float h = terrain_.HeightAt(x, z);
                    if (h < Terrain::kWaterLevel - 0.5f || terrain_.NormalAt(x, z).y < 0.58f) continue;
                    if (x * x + z * z < 49.0f) continue;
                    if (std::abs(x) < 7.0f && z > -6.0f && z < 20.0f) continue;
                    const float scale = 0.45f + unit(rng) * 0.75f;
                    const float yaw = unit(rng) * 6.2831853f;
                    rockInstances.push_back({TRS(glm::vec3(x, h + 0.12f * scale, z), yaw, scale),
                        glm::vec4(0.82f + unit(rng) * 0.25f, 0.84f + unit(rng) * 0.20f,
                                  0.86f + unit(rng) * 0.18f, 1.0f)});
                    Obstacle rock;
                    rock.center = glm::vec2(x, z);
                    rock.radius = 0.52f * scale;
                    rock.kind = ObstacleKind::Rock;
                    rock.yaw = yaw;
                    rock.scale = scale;
                    rock.centerHeight = h + 0.12f * scale;
                    obstacles_.push_back(rock);
                    break; // at most one deterministic rock per chunk
                }
            }
        }
    }

    treeCount_ = treeInstances.size();
    rockCount_ = rockInstances.size();
    obstacles_.insert(obstacles_.end(), fixedObstacles_.begin(), fixedObstacles_.end());

    auto upload = [](gldx::InstancedMesh& mesh, gldx::MeshData geometry,
                     std::vector<gldx::Instance> instances) {
        // InstancedMesh intentionally ignores an empty SetInstances call. A
        // degenerate hidden instance clears an old chunk without leaving ghosts.
        if (instances.empty()) {
            instances.push_back({TRS(glm::vec3(0.0f, -10000.0f, 0.0f), 0.0f, 0.0f),
                                 glm::vec4(0.0f)});
        }
        if (mesh.valid()) mesh.SetInstances(std::move(instances));
        else mesh.Create(std::move(geometry), std::move(instances));
    };
    upload(trees_, MakeTreeGeometry(), std::move(treeInstances));
    upload(rocks_, MakeRockGeometry(), std::move(rockInstances));

    if (std::getenv("GLDX_ROCK_REPORT")) {
        int index = 0;
        for (const auto& rock : obstacles_) {
            if (rock.kind != ObstacleKind::Rock) continue;
            const float top = rock.centerHeight + 0.65f * rock.scale;
            std::fprintf(stderr,
                         "[game] rock%d x=%.4f z=%.4f terrain=%.4f top=%.4f scale=%.4f yaw=%.4f\n",
                         index++, rock.center.x, rock.center.y, top - 0.77f * rock.scale,
                         top, rock.scale, rock.yaw);
        }
    }
}

void World::BuildTargets() {
    targetMesh_.Upload(gldx::GeometryFactory::Sphere(1.0f, 20, 12));
    const glm::vec2 places[] = {{0.0f, 0.0f}, {3.0f, -2.5f}, {-3.2f, -1.8f}};
    for (const glm::vec2 place : places) {
        Target target;
        const float h = terrain_.HeightAt(place.x, place.y);
        target.position = glm::vec3(place.x, h + 0.72f, place.y);
        target.material = std::make_unique<gldx::PbrMaterial>();
        target.material->baseColor = glm::vec4(0.95f, 0.52f, 0.12f, 1.0f);
        target.material->metallic = 0.12f;
        target.material->roughness = 0.38f;
        target.material->placeholder = terrainMaterial_.placeholder;
        target.node = &scene_.CreateRoot();
        target.node->SetRenderable(&targetMesh_, target.material.get());
        target.node->SetLocalBounds(glm::vec3(0.0f), 0.48f);
        target.node->local().translation = target.position;
        target.node->local().scale = glm::vec3(0.46f);
        fixedObstacles_.push_back({place, 0.52f});
        obstacles_.push_back({place, 0.52f});
        targets_.push_back(std::move(target));
    }
}

void World::Reset() {
    hitCount_ = 0;
    for (auto& target : targets_) {
        target.flash = 0.0f;
        target.material->baseColor = glm::vec4(0.95f, 0.52f, 0.12f, 1.0f);
        target.node->local().scale = glm::vec3(0.46f);
        target.node->local().rotation = glm::quat{};
    }
    scene_.Update();
}

void World::BuildDistantLamps(glm::vec2 focus) {
    lampPoleInstances_ = gldx::InstancedMesh{};
    lampShadeInstances_ = gldx::InstancedMesh{};
    lampBulbInstances_ = gldx::InstancedMesh{};
    distantLampPositions_.clear();
    std::vector<gldx::Instance> poles, shades, bulbs;
    const auto hash = [](int x, int z) {
        std::uint32_t h = static_cast<std::uint32_t>(x) * 0x9e3779b1u
                        ^ static_cast<std::uint32_t>(z) * 0x85ebca6bu;
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        return (h & 0xffffu) / 65535.0f;
    };
    constexpr float spacing = 26.0f;
    const int centerX = static_cast<int>(std::lround(focus.x / spacing));
    const int centerZ = static_cast<int>(std::lround(focus.y / spacing));
    for (int cz = centerZ - 8; cz <= centerZ + 8; ++cz) {
        for (int cx = centerX - 8; cx <= centerX + 8; ++cx) {
            const float x = (cx + (hash(cx, cz) - 0.5f) * 0.32f) * spacing;
            const float z = (cz + (hash(cz, cx) - 0.5f) * 0.32f) * spacing;
            const float distance = glm::distance(glm::vec2(x, z), focus);
            if (distance > 204.0f) continue;
            const float ground = terrain_.HeightAt(x, z);
            if (ground < Terrain::kWaterLevel + 0.55f || terrain_.NormalAt(x, z).y < 0.55f)
                continue;
            const glm::vec3 bulbPosition(x, ground + 2.18f, z);
            distantLampPositions_.push_back(bulbPosition);
            const glm::vec3 polePosition(x, ground + 1.10f, z);
            if (distance <= 160.0f) {
                poles.push_back({glm::translate(glm::mat4(1.0f), polePosition),
                                 glm::vec4(0.08f, 0.10f, 0.14f, 1.0f)});
            }
            if (distance <= 112.0f) {
                shades.push_back({glm::translate(glm::mat4(1.0f),
                    glm::vec3(x, ground + 2.20f, z)),
                    glm::vec4(0.10f, 0.12f, 0.16f, 1.0f)});
            }
            const float scale = distance > 144.0f ? 0.65f : 1.0f;
            bulbs.push_back({glm::translate(glm::mat4(1.0f), bulbPosition)
                * glm::scale(glm::mat4(1.0f), glm::vec3(0.16f * scale)),
                glm::vec4(1.0f, 0.65f, 0.32f, 1.0f)});
        }
    }
    if (!poles.empty()) lampPoleInstances_.Create(MakeCylinder(0.065f, 0.045f, 2.20f, 12), std::move(poles));
    if (!shades.empty()) lampShadeInstances_.Create(MakeCylinder(0.36f, 0.20f, 0.18f, 16), std::move(shades));
    if (!bulbs.empty()) lampBulbInstances_.Create(gldx::GeometryFactory::Sphere(1.0f, 12, 8), std::move(bulbs));
    if (std::getenv("GLDX_GAME_TRACE"))
        std::fprintf(stderr, "[game] distant lamps=%zu\n", distantLampPositions_.size());
}

void World::BuildLamps() {
    const glm::vec2 positions[] = {
        {-5.0f, 2.0f}, {5.0f, 0.0f}, {-9.0f, -5.0f},
        {9.0f, -6.0f}, {-12.0f, 10.0f}, {12.0f, 11.0f}
    };
    lampPoleMesh_.Upload(MakeCylinder(0.065f, 0.045f, 2.20f, 12));
    lampArmMesh_.Upload(MakeCylinder(0.045f, 0.045f, 0.65f, 10));
    lampShadeMesh_.Upload(MakeCylinder(0.36f, 0.20f, 0.18f, 16));
    lampInteriorMesh_.Upload(MakeCylinder(0.30f, 0.16f, 0.045f, 16));
    lampBulbMesh_.Upload(gldx::GeometryFactory::Sphere(1.0f, 16, 10));
    lampPoleMaterial_.baseColor = glm::vec4(0.045f, 0.060f, 0.080f, 1.0f);
    lampPoleMaterial_.metallic = 0.65f;
    lampPoleMaterial_.roughness = 0.38f;
    lampPoleMaterial_.placeholder = terrainMaterial_.placeholder;
    lampBulbMaterial_.baseColor = glm::vec4(0.06f, 0.08f, 0.12f, 1.0f);
    lampBulbMaterial_.roughness = 0.25f;
    lampBulbMaterial_.emission = glm::vec3(8.0f, 4.0f, 1.5f);
    lampBulbMaterial_.placeholder = terrainMaterial_.placeholder;
    lampInteriorMaterial_.baseColor = glm::vec4(1.0f, 0.65f, 0.32f, 1.0f);
    lampInteriorMaterial_.roughness = 0.28f;
    lampInteriorMaterial_.emission = glm::vec3(5.0f, 2.5f, 1.0f);
    lampInteriorMaterial_.placeholder = terrainMaterial_.placeholder;
    for (const auto& xz : positions) {
        const float ground = terrain_.HeightAt(xz.x, xz.y);
        const float direction = (lamps_.size() % 2 == 0) ? 1.0f : -1.0f;
        Lamp lamp;
        lamp.position = glm::vec3(xz.x + direction * 0.55f, ground + 2.18f, xz.y);
        lamp.pole = &scene_.CreateRoot();
        lamp.pole->SetRenderable(&lampPoleMesh_, &lampPoleMaterial_);
        lamp.pole->local().translation = glm::vec3(xz.x, ground + 1.10f, xz.y);
        lamp.pole->castsShadow = true;
        lamp.arm = &scene_.CreateRoot();
        lamp.arm->SetRenderable(&lampArmMesh_, &lampPoleMaterial_);
        lamp.arm->local().translation = glm::vec3(xz.x + direction * 0.28f, ground + 2.20f, xz.y);
        lamp.arm->local().rotation = glm::angleAxis(direction * 1.5707963f, glm::vec3(0.0f, 0.0f, 1.0f));
        lamp.arm->castsShadow = true;
        lamp.shade = &scene_.CreateRoot();
        lamp.shade->SetRenderable(&lampShadeMesh_, &lampPoleMaterial_);
        lamp.shade->local().translation = glm::vec3(xz.x + direction * 0.55f, ground + 2.20f, xz.y);
        // The shade is the light's own housing, not scenery: the bulb sits at
        // ground + 2.18 and the shade is a CLOSED cylinder spanning
        // [2.11, 2.29] around it, so putting the shade in a lamp's depth cube
        // puts it around the depth camera itself - the bottom cap is 7 cm below
        // the bulb, i.e. every downward ray hits it 0.07 m after leaving the
        // light, and the entire pool is classified as shadow. The lamp then
        // glows while lighting nothing. Keep it out of the cube (it still casts
        // the directional shadow, where it is ordinary geometry).
        lamp.shade->castsShadow = false;
        lamp.interior = &scene_.CreateRoot();
        lamp.interior->SetRenderable(&lampInteriorMesh_, &lampInteriorMaterial_);
        lamp.interior->local().translation = glm::vec3(xz.x + direction * 0.55f, ground + 2.10f, xz.y);
        lamp.interior->local().scale = glm::vec3(0.80f, 0.50f, 0.80f);
        lamp.interior->castsShadow = false;
        lamp.interior->visible = false;
        lamp.bulb = &scene_.CreateRoot();
        lamp.bulb->SetRenderable(&lampBulbMesh_, &lampBulbMaterial_);
        lamp.bulb->local().translation = lamp.position;
        lamp.bulb->local().scale = glm::vec3(0.16f, 0.12f, 0.16f);
        lamp.bulb->castsShadow = false;
        lamp.bulb->visible = false;
        lamps_.push_back(lamp);
    }
}

std::vector<gldx::PointLight> World::UpdateLamps(LampMode mode) {
    std::vector<gldx::PointLight> lights;
    const bool visible = mode != LampMode::Off;
    distantLampsVisible_ = visible;
    lampBulbMaterial_.baseColor = mode == LampMode::Night
        ? glm::vec4(5.0f, 2.6f, 1.1f, 1.0f)
        : (mode == LampMode::Dusk ? glm::vec4(2.0f, 1.0f, 0.4f, 1.0f)
                                 : glm::vec4(0.06f, 0.08f, 0.12f, 1.0f));
    // Every lamp that can light the player, ordered by distance to the player and
    // then truncated to the shader budget. The important part is that the budget
    // is applied AFTER sorting, across the hand-placed lamps and the streamed
    // distant ones together: the old code appended the hand lamps first, asked
    // for only four distant lamps within 22 m, and then silently resized the
    // whole list to 8. Whenever six hand lamps were in range the distant lamps
    // got dropped, so the lamp the player was standing next to could be a purely
    // emissive bulb with no light attached - it glowed and lit nothing.
    struct Candidate { float distance; glm::vec3 position; float range; float intensity; };
    std::vector<Candidate> candidates;
    for (const auto& lamp : lamps_) {
        lamp.bulb->visible = visible;
        lamp.interior->visible = visible;
        if (!visible) continue;
        const float distance = glm::distance(glm::vec2(lamp.position.x, lamp.position.z), focus_);
        // Beyond the lamp range there is nothing to light near the player, and the
        // pool itself is out of reach, so uploading it only costs shader time.
        if (distance > 24.0f) continue;
        candidates.push_back({distance, lamp.position, 24.0f,
                              mode == LampMode::Night ? 24.0f : 4.0f});
    }
    if (visible) {
        for (const auto& position : distantLampPositions_) {
            const float distance = glm::distance(glm::vec2(position.x, position.z), focus_);
            if (distance > 22.0f) continue;
            candidates.push_back({distance, position, 22.0f,
                                  mode == LampMode::Night ? 8.0f : 2.0f});
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        return a.distance < b.distance;
    });
    // Keep headroom under kMaxPointLights (32) because the fragment stage loops
    // over every uploaded light for every lit pixel.
    constexpr std::size_t kLampBudget = 12;
    if (candidates.size() > kLampBudget) candidates.resize(kLampBudget);
    for (const auto& candidate : candidates) {
        lights.push_back({candidate.position, candidate.range,
                          glm::vec3(1.0f, 0.55f, 0.22f), candidate.intensity});
    }
    return lights;
}

void World::ApplyShading() {
    if (!shading_) return;
    if (terrainNode_) terrainNode_->shading = ModeFor(*shading_, ShadingObject::Terrain);
    // The CLI exposes exactly three independently selectable training targets.
    for (std::size_t i = 0; i < targets_.size() && i < 3; ++i) {
        const auto object = static_cast<ShadingObject>(
            static_cast<int>(ShadingObject::Target0) + static_cast<int>(i));
        targets_[i].node->shading = ModeFor(*shading_, object);
    }
}

void World::Update(float dt, double time) {
    for (auto& target : targets_) {
        target.flash = std::max(0.0f, target.flash - dt);
        const float pulse = target.flash > 0.0f ? 0.18f * std::sin(static_cast<float>(time) * 32.0f) : 0.0f;
        target.node->local().scale = glm::vec3(0.46f + pulse);
        target.node->local().rotation = glm::angleAxis(static_cast<float>(time) * 0.8f,
                                                        glm::vec3(0.0f, 1.0f, 0.0f));
        target.material->baseColor = target.flash > 0.0f
            ? glm::vec4(0.15f, 0.95f, 0.82f, 1.0f)
            : glm::vec4(0.95f, 0.52f, 0.12f, 1.0f);
    }
    scene_.Update();
}

namespace {

// World-space point -> the ellipsoid's upper surface. The rendered rock uses
// radii (scale, 0.65*scale, 0.85*scale) and a Y rotation, mirrored exactly here.
bool RockTopAt(const Obstacle& rock, float x, float z, float& outHeight) noexcept {
    const float dx = x - rock.center.x;
    const float dz = z - rock.center.y;
    const float c = std::cos(rock.yaw);
    const float s = std::sin(rock.yaw);
    const float localX = c * dx - s * dz;
    const float localZ = s * dx + c * dz;
    const float nx = localX / rock.scale;
    const float nz = localZ / (0.85f * rock.scale);
    const float horizontal = nx * nx + nz * nz;
    if (horizontal > 1.0f) return false;
    outHeight = rock.centerHeight + 0.65f * rock.scale * std::sqrt(std::max(0.0f, 1.0f - horizontal));
    return true;
}

float RockSlopeAt(const Obstacle& rock, float x, float z) noexcept {
    const float dx = x - rock.center.x;
    const float dz = z - rock.center.y;
    const float c = std::cos(rock.yaw);
    const float s = std::sin(rock.yaw);
    const float localX = c * dx - s * dz;
    const float localZ = s * dx + c * dz;
    const float horizontal = (localX * localX) / (rock.scale * rock.scale)
                           + (localZ * localZ) / (0.85f * 0.85f * rock.scale * rock.scale);
    const float root = std::sqrt(std::max(1.0f - horizontal, 1.0e-6f));
    const float verticalRadius = 0.65f * rock.scale;
    const float dydx = -verticalRadius * localX / (rock.scale * rock.scale * root);
    const float dydz = -verticalRadius * localZ / (0.85f * 0.85f * rock.scale * rock.scale * root);
    return std::sqrt(dydx * dydx + dydz * dydz);
}

} // namespace

float World::GroundHeightAt(float x, float z, float feetY) const noexcept {
    float result = terrain_.HeightAt(x, z);
    for (const auto& obstacle : obstacles_) {
        if (obstacle.kind != ObstacleKind::Rock) continue;
        float top = 0.0f;
        if (!RockTopAt(obstacle, x, z, top)) continue;
        // A low rock can be stepped onto. A taller one only becomes support
        // after the character has jumped close enough to its actual surface.
        if (top - feetY <= 0.42f) result = std::max(result, top);
    }
    return result;
}

glm::vec3 World::FindSafeSpawn(glm::vec2 preferred, float radius) const {
    const glm::vec2 clamped = preferred;
    constexpr float kTau = 6.28318530718f;
    for (int ring = 0; ring <= 24; ++ring) {
        const int steps = ring == 0 ? 1 : 32;
        for (int step = 0; step < steps; ++step) {
            const float angle = static_cast<float>(step) * kTau / static_cast<float>(steps);
            const glm::vec2 candidate = clamped + glm::vec2(std::cos(angle), std::sin(angle))
                * static_cast<float>(ring);
            const float terrain = terrain_.HeightAt(candidate.x, candidate.y);
            if (terrain <= Terrain::kWaterLevel + 0.55f) continue;
            const auto resolved = ResolveMovement(candidate, glm::vec2(0.0f), radius, terrain, true);
            if (glm::distance(resolved.position, candidate) > 1.0e-4f) continue;
            const float ground = GroundHeightAt(candidate.x, candidate.y, terrain);
            if (ground > Terrain::kWaterLevel + 0.20f)
                return glm::vec3(candidate.x, ground, candidate.y);
        }
    }
    // The authored opening point is the final deterministic fallback.
    return glm::vec3(0.0f, GroundHeightAt(0.0f, 8.0f, 0.0f), 8.0f);
}

MoveResult World::ResolveMovement(glm::vec2 current, glm::vec2 delta, float radius,
                                  float feetY, bool grounded) const {
    MoveResult result;
    glm::vec2 desired = current + delta;

    for (int iteration = 0; iteration < 2; ++iteration) {
        for (const auto& obstacle : obstacles_) {
            float sideRadius = obstacle.radius;
            if (obstacle.kind == ObstacleKind::Rock) {
                if (grounded) {
                    const float maxTop = obstacle.centerHeight + 0.65f * obstacle.scale;
                    const float terrain = terrain_.HeightAt(desired.x, desired.y);
                    // A rock whose whole cap is step-height must remain
                    // reachable even just outside its ellipsoid footprint;
                    // otherwise the circular side shell blocks the first step.
                    if (maxTop - terrain <= 0.42f) continue;
                }
                float top = 0.0f;
                if (RockTopAt(obstacle, desired.x, desired.y, top)) {
                    const float rise = top - feetY;
                    if (!grounded && rise <= 0.08f) continue;
                    if (grounded) {
                        const float terrain = terrain_.HeightAt(desired.x, desired.y);
                        if (top - terrain <= 0.42f && rise <= 0.42f) continue; // low step
                        if (rise <= 0.0f) continue; // downhill or already above the surface
                        if (rise <= 0.08f && RockSlopeAt(obstacle, desired.x, desired.y) <= 0.45f)
                            continue; // walk on the cap, but do not walk up a steep side
                    }
                }
                const float vertical = (feetY - obstacle.centerHeight) / (0.65f * obstacle.scale);
                const float crossSection = 1.0f - vertical * vertical;
                if (crossSection <= 0.0f) continue; // above the cap or below the buried base
                sideRadius *= std::sqrt(crossSection);
            }
            const float minimum = radius + sideRadius;
            glm::vec2 offset = desired - obstacle.center;
            float distance = glm::length(offset);
            if (distance >= minimum) continue;
            if (distance < 1e-4f) {
                offset = glm::vec2(1.0f, 0.0f);
                distance = 1.0f;
            }
            const glm::vec2 normal = offset / distance;
            desired = obstacle.center + normal * minimum;
            result.collided = true;
            result.normal = normal;
        }
    }

    const float oldHeight = terrain_.HeightAt(current.x, current.y);
    const float newHeight = terrain_.HeightAt(desired.x, desired.y);
    if (newHeight - oldHeight > 0.58f) {
        result.collided = true;
        result.normal = glm::normalize(current - desired + glm::vec2(1e-5f));
        desired = current;
    }
    result.position = desired;
    return result;
}

bool World::AttackProjectile(const glm::vec3& center, float radius) {
    for (auto& target : targets_) {
        if (target.flash > 0.0f) continue;
        const glm::vec2 offset(center.x - target.position.x, center.z - target.position.z);
        if (glm::length(offset) > radius + 0.48f
            || std::abs(center.y - target.position.y) > 1.20f) continue;
        target.flash = 0.65f;
        ++hitCount_;
        return true;
    }
    return false;
}

bool World::Attack(const glm::vec3& origin, const glm::vec3& forward) {
    bool hit = false;
    for (auto& target : targets_) {
        if (target.flash > 0.0f) continue;
        glm::vec3 delta = target.position - (origin + glm::vec3(0.0f, 0.9f, 0.0f));
        const float distance = glm::length(delta);
        if (distance > 2.25f || distance < 1e-4f) continue;
        if (glm::dot(delta / distance, glm::normalize(forward)) < 0.20f) continue;
        target.flash = 0.65f;
        ++hitCount_;
        hit = true;
    }
    return hit;
}

void World::DrawInstancesGBuffer(const gldx::ShaderProgram& program,
                                  const gldx::RenderFrame& frame) const {
    gldx::RenderContext::AssertRenderThread("World::DrawInstancesGBuffer");
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    program.Use();
    program.Set("uViewProj", frame.viewProj);
    program.SetBlockBinding("PointShadowBlock", gldx::kPointShadowBinding);
    program.Set("uPointShadow", static_cast<int>(gldx::texunit::pointShadow));
    if (frame.shadow.point && frame.shadow.point->active()) {
        frame.shadow.point->BindUniform();
        frame.shadow.point->Bind(gldx::texunit::pointShadow);
    }
    auto draw = [&](const gldx::InstancedMesh& mesh, ShadingObject object,
                    const glm::vec3& emission = glm::vec3(0.0f)) {
        if (!mesh.valid()) return;
        const int mode = shading_ ? ShadingIndex(ModeFor(*shading_, object)) : 0;
        program.Set("uKind", 4 + mode); // Instanced PBR/Gooch/Blinn = 4/5/6
        program.Set("uEmission", emission);
        mesh.Draw();
    };
    draw(trees_, ShadingObject::Trees);
    draw(rocks_, ShadingObject::Rocks);
    if (distantLampsVisible_) {
        draw(lampPoleInstances_, ShadingObject::Rocks);
        draw(lampShadeInstances_, ShadingObject::Rocks);
        draw(lampBulbInstances_, ShadingObject::Rocks, glm::vec3(4.0f, 2.0f, 0.75f));
    }
}

void World::DrawInstancesPointDepth(const gldx::ShaderProgram& program) const {
    gldx::RenderContext::AssertRenderThread("World::DrawInstancesPointDepth");
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    program.Use();
    auto draw = [&](const gldx::InstancedMesh& mesh) {
        if (!mesh.valid()) return;
        mesh.Draw();
    };
    draw(trees_);
    draw(rocks_);
    if (distantLampsVisible_) {
        // Poles cast; shades and bulbs do not. Their bulbs sit at exactly the
        // light position of whichever lamp this cube belongs to, so drawing them
        // would either drop a closed cylinder around the depth camera (the shade)
        // or a sphere at its origin (the bulb) and shadow the whole pool.
        draw(lampPoleInstances_);
    }
}

void World::DrawPointShadowCasters(const gldx::ShaderProgram& program,
                                   const glm::vec3& lightPos) const {
    gldx::RenderContext::AssertRenderThread("World::DrawPointShadowCasters");
    program.Use();
    for (gldx::SceneNode* node : scene_.ShadowCasters()) {
        if (node == terrainNode_) continue;
        if (!node->hasRenderable()) continue;
        // The lamp's own fixtures are part of the light, not scenery. The bulb
        // sits at ground + 2.18 while the pole top reaches ground + 2.20, so a
        // pole in its own cube is an occluder at (or above) the light height: its
        // shadow runs to infinity and paints a hard band across the pool. Keep
        // anything within arm's reach of this lamp out of its own cube; the same
        // fixtures still cast under every other lamp and under the sun.
        const glm::vec3 origin = glm::vec3(node->world()[3]);
        if (glm::distance(origin, lightPos) < 1.5f) continue;
        program.Set("uModel", node->world());
        node->mesh()->Draw();
    }
}

void World::DrawInstancesDepth(const gldx::ShaderProgram& program) const {
    gldx::RenderContext::AssertRenderThread("World::DrawInstancesDepth");
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    program.Use();
    if (trees_.valid()) trees_.Draw();
    if (rocks_.valid()) rocks_.Draw();
    if (distantLampsVisible_) {
        if (lampPoleInstances_.valid()) lampPoleInstances_.Draw();
        if (lampShadeInstances_.valid()) lampShadeInstances_.Draw();
    }
}

void World::DrawInstances(gldx::RenderFrame& frame) const {
    gldx::RenderContext::AssertRenderThread("World::DrawInstances");
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    if (frame.lights) frame.lights->Bind();
    // Point-shadow block + depth cube: every lamp in this frame's point list
    // shares the block, and only the lamp whose position matches is darkened.
    if (frame.shadow.point && frame.shadow.point->active()) {
        frame.shadow.point->BindUniform();
        frame.shadow.point->Bind(gldx::texunit::pointShadow);
    }
    // The shadow map must be bound and the block enabled, otherwise the
    // fragment shader samples an unbound sampler and the sun term is never
    // attenuated by the cascaded depth.
    const bool useShadow = frame.shadow.enabled && frame.shadow.map &&
                           frame.shadow.map->valid();
    if (useShadow) {
        frame.shadow.map->BindUniform();
        frame.shadow.map->Bind(gldx::texunit::shadowArray);
    }

    auto draw = [&](const gldx::InstancedMesh& mesh, ShadingObject object,
                    const glm::vec3& emission = glm::vec3(0.0f)) {
        if (!mesh.valid()) return;
        const int index = shading_ ? ShadingIndex(ModeFor(*shading_, object)) : 0;
        auto& slot = instancePrograms_[static_cast<std::size_t>(index)];
        if (!slot) return;
        slot->Use();
        slot->Set("uViewProj", frame.viewProj);
        slot->Set("uEmission", emission);
        slot->Set("uUseShadow", useShadow ? 1 : 0);
        slot->SetBlockBinding("PointShadowBlock", gldx::kPointShadowBinding);
        slot->Set("uPointShadow", static_cast<int>(gldx::texunit::pointShadow));
        // The sampler uniform must name the unit the depth array is bound to,
        // otherwise it defaults to unit 0 and samples an unrelated texture.
        slot->Set("uShadowMap", static_cast<int>(gldx::texunit::shadowArray));
        mesh.Draw();
    };
    draw(trees_, ShadingObject::Trees);
    draw(rocks_, ShadingObject::Rocks);
    if (distantLampsVisible_) {
        draw(lampPoleInstances_, ShadingObject::Rocks);
        draw(lampShadeInstances_, ShadingObject::Rocks);
        draw(lampBulbInstances_, ShadingObject::Rocks, glm::vec3(4.0f, 2.0f, 0.75f));
    }
}

} // namespace game
