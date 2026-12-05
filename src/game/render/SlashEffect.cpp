#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include <glm/glm.hpp>

import gldx;

#include "game/render/SlashEffect.h"
#include "game/enemies/ZombieManager.h"
#include "game/world/World.h"

namespace game {
namespace {

constexpr float kSpeed = 9.0f;
constexpr float kRange = 12.0f;
constexpr float kCollisionRadius = 0.65f;
constexpr int kDamage = 25;

constexpr const char* kVertex = R"GLSL(#version 410 core
layout(location=0) in vec3 aPos;
layout(location=4) in vec4 aColor;
uniform mat4 uViewProj;
out vec4 vColor;
void main() {
    vColor = aColor;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)GLSL";

constexpr const char* kFragment = R"GLSL(#version 410 core
in vec4 vColor;
out vec4 FragColor;
void main() { FragColor = vColor; }
)GLSL";

} // namespace

SlashEffect::SlashEffect() : RenderPass("Slash") {}

bool SlashEffect::Init() {
    auto program = gldx::ShaderProgram::CreateFromSource(kVertex, kFragment);
    if (!program) {
        std::fprintf(stderr, "[game] slash shader: %s\n", program.error().c_str());
        return false;
    }
    program_ = std::move(*program);
    return true;
}

void SlashEffect::Trigger(const glm::vec3& origin, const glm::vec3& forward) {
    direction_ = forward;
    if (glm::dot(direction_, direction_) < 1.0e-6f) direction_ = glm::vec3(0.0f, 0.0f, -1.0f);
    direction_ = glm::normalize(direction_);
    yaw_ = std::atan2(direction_.x, direction_.z);
    position_ = origin + direction_ * 0.65f + glm::vec3(0.0f, 1.55f, 0.0f);
    traveled_ = 0.0f;
    age_ = 0.0f;
    if (std::getenv("GLDX_GAME_TRACE")) {
        std::fprintf(stderr, "[trace] projectile launch=(%.3f,%.3f,%.3f) direction=(%.3f,%.3f,%.3f)\n",
                     position_.x, position_.y, position_.z,
                     direction_.x, direction_.y, direction_.z);
    }
    Rebuild();
}

SlashHit SlashEffect::Update(float dt, ZombieManager& zombies, World& world) {
    SlashHit hit;
    if (age_ < 0.0f) return hit;

    const float step = kSpeed * dt;
    position_ += direction_ * step;
    traveled_ += step;
    age_ += dt;

    hit.enemy = zombies.AttackProjectile(position_, kCollisionRadius, kDamage);
    hit.target = world.AttackProjectile(position_, kCollisionRadius);
    if (hit.enemy || hit.target) {
        if (std::getenv("GLDX_GAME_TRACE")) {
            std::fprintf(stderr, "[trace] projectile hit at %.2f m (%.3f,%.3f,%.3f)\n",
                         traveled_, position_.x, position_.y, position_.z);
        }
        age_ = -1.0f;
        return hit;
    }

    const float ground = world.GroundHeightAt(position_.x, position_.z, position_.y);
    if (traveled_ >= kRange || ground > position_.y - 0.08f) age_ = -1.0f;
    return hit;
}

void SlashEffect::Rebuild() {
    if (age_ < 0.0f) return;
    const float progress = std::clamp(traveled_ / kRange, 0.0f, 1.0f);
    const float fade = std::min(1.0f, age_ * 12.0f) * (1.0f - progress * 0.65f);
    constexpr int kSegments = 20;
    constexpr float kArc = 1.15f;
    gldx::MeshData data;
    data.vertices.reserve((kSegments + 1) * 2);
    data.indices.reserve(kSegments * 6);
    for (int i = 0; i <= kSegments; ++i) {
        const float u = static_cast<float>(i) / kSegments;
        const float angle = (u - 0.5f) * kArc;
        for (int side = 0; side < 2; ++side) {
            const float radius = side == 0 ? 0.12f : 0.72f;
            const float x = std::sin(angle) * radius;
            const float z = std::cos(angle) * radius;
            const glm::vec3 forward = glm::normalize(direction_);
            glm::vec3 right = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), forward);
            if (glm::dot(right, right) < 1.0e-6f) right = glm::vec3(1.0f, 0.0f, 0.0f);
            else right = glm::normalize(right);
            const glm::vec3 up = glm::normalize(glm::cross(forward, right));
            gldx::Vertex vertex;
            vertex.position = position_ + right * x + forward * z
                + up * (0.04f * std::sin(age_ * 12.0f));
            vertex.normal = up;
            vertex.uv = glm::vec2(u, static_cast<float>(side));
            const float alpha = fade * (side == 0 ? 0.18f : 0.90f) * (0.65f + 0.35f * u);
            vertex.color = side == 0
                ? glm::vec4(0.25f, 0.65f, 1.10f, alpha)
                : glm::vec4(0.80f, 1.15f, 1.55f, alpha);
            data.vertices.push_back(vertex);
        }
        if (i < kSegments) {
            const std::uint32_t a = static_cast<std::uint32_t>(i * 2);
            data.indices.insert(data.indices.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
        }
    }
    if (mesh_.valid()) mesh_.Update(std::move(data));
    else mesh_.Upload(std::move(data));
}

void SlashEffect::Execute(gldx::RenderFrame& frame) {
    gldx::RenderContext::AssertRenderThread("SlashEffect::Execute");
    if (age_ < 0.0f || !frame.camera) return;
    Rebuild();
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    program_.Use();
    program_.Set("uViewProj", frame.viewProj);
    mesh_.Draw();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
}

} // namespace game
