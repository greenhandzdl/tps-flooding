#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <utility>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

import gldx;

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

} // namespace

bool World::Build(std::uint32_t seed, const gldx::Texture2D& placeholder) {
    terrain_.Generate(seed);
    terrainMesh_.Upload(terrain_.MakeMesh());
    terrainAlbedo_.Upload(terrain_.MakeAlbedoDesc());
    terrainMaterial_.baseColor = glm::vec4(1.0f);
    terrainMaterial_.roughness = 0.92f;
    terrainMaterial_.metallic = 0.0f;
    terrainMaterial_.albedo = &terrainAlbedo_;
    terrainMaterial_.placeholder = &placeholder;

    terrainNode_ = &scene_.CreateRoot();
    terrainNode_->SetRenderable(&terrainMesh_, &terrainMaterial_);
    terrainNode_->SetLocalBounds(glm::vec3(0.0f, 1.0f, 0.0f), 105.0f);
    terrainNode_->castsShadow = false;

    auto instanceProgram = gldx::ShaderProgram::CreateFromSource(
        gldx::shaders::kInstancedVertex, gldx::shaders::kInstancedFragment);
    if (!instanceProgram) {
        std::fprintf(stderr, "[game] instanced shader: %s\n", instanceProgram.error().c_str());
        return false;
    }
    instanceProgram_.emplace(std::move(*instanceProgram));
    instanceProgram_->Use();
    instanceProgram_->SetBlockBinding("LightingBlock", gldx::LightBuffer::kBinding);

    BuildVegetation(seed);
    BuildTargets();
    scene_.Update();
    std::fprintf(stderr, "[game] terrain: %d x %d cells, height %.2f .. %.2f m; %zu trees, %zu rocks\n",
                 Terrain::kCells, Terrain::kCells, terrain_.MinHeight(), terrain_.MaxHeight(),
                 treeCount_, rockCount_);
    return true;
}

void World::BuildVegetation(std::uint32_t seed) {
    std::mt19937 rng(seed ^ 0x9e3779b9u);
    std::uniform_real_distribution<float> position(-Terrain::kHalfSize + 4.0f,
                                                    Terrain::kHalfSize - 4.0f);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    std::vector<gldx::Instance> treeInstances;
    for (int attempt = 0; attempt < 1800 && treeInstances.size() < 90; ++attempt) {
        const float x = position(rng);
        const float z = position(rng);
        const float h = terrain_.HeightAt(x, z);
        if (h < Terrain::kWaterLevel + 0.55f || terrain_.NormalAt(x, z).y < 0.82f) continue;
        if (x * x + z * z < 64.0f) continue;
        // Keep the spawn, camera and opening line of sight clear.
        if (std::abs(x) < 7.0f && z > -6.0f && z < 20.0f) continue;
        const float scale = 0.75f + unit(rng) * 0.70f;
        treeInstances.push_back({TRS(glm::vec3(x, h - 0.03f, z), unit(rng) * 6.2831853f, scale),
                                 glm::vec4(0.82f + unit(rng) * 0.22f, 0.88f + unit(rng) * 0.12f,
                                           0.82f + unit(rng) * 0.18f, 1.0f)});
        obstacles_.push_back({glm::vec2(x, z), 0.40f * scale});
    }
    treeCount_ = treeInstances.size();
    trees_.Create(MakeTreeGeometry(), std::move(treeInstances));

    std::vector<gldx::Instance> rockInstances;
    for (int attempt = 0; attempt < 900 && rockInstances.size() < 32; ++attempt) {
        const float x = position(rng);
        const float z = position(rng);
        const float h = terrain_.HeightAt(x, z);
        if (h < Terrain::kWaterLevel - 0.5f || x * x + z * z < 49.0f) continue;
        if (std::abs(x) < 7.0f && z > -6.0f && z < 20.0f) continue;
        const float scale = 0.45f + unit(rng) * 0.75f;
        rockInstances.push_back({TRS(glm::vec3(x, h + 0.12f * scale, z), unit(rng) * 6.2831853f, scale),
                                 glm::vec4(0.82f + unit(rng) * 0.25f, 0.84f + unit(rng) * 0.20f,
                                           0.86f + unit(rng) * 0.18f, 1.0f)});
        obstacles_.push_back({glm::vec2(x, z), 0.72f * scale});
    }
    rockCount_ = rockInstances.size();
    rocks_.Create(MakeRockGeometry(), std::move(rockInstances));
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
        obstacles_.push_back({place, 0.52f});
        targets_.push_back(std::move(target));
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

MoveResult World::ResolveMovement(glm::vec2 current, glm::vec2 delta, float radius) const {
    MoveResult result;
    glm::vec2 desired = current + delta;
    const float limit = Terrain::kHalfSize - 2.0f;
    const glm::vec2 unclamped = desired;
    desired.x = std::clamp(desired.x, -limit, limit);
    desired.y = std::clamp(desired.y, -limit, limit);
    if (desired != unclamped) {
        result.collided = true;
        result.normal = glm::normalize(unclamped - desired + glm::vec2(1e-5f));
    }

    for (int iteration = 0; iteration < 2; ++iteration) {
        for (const auto& obstacle : obstacles_) {
            const float minimum = radius + obstacle.radius;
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

void World::DrawInstances(gldx::RenderFrame& frame) const {
    gldx::RenderContext::AssertRenderThread("World::DrawInstances");
    if (!instanceProgram_) return;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    instanceProgram_->Use();
    instanceProgram_->Set("uViewProj", frame.viewProj);
    if (frame.lights) frame.lights->Bind();
    if (trees_.valid()) trees_.Draw();
    if (rocks_.valid()) rocks_.Draw();
}

} // namespace game
