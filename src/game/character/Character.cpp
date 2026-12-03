#include "gldx/core/Platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <future>
#include <limits>
#include <utility>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

import gldx;

#include "game/character/Character.h"
#include "game/character/MmdNaming.h"
#include "game/world/Water.h"
#include "game/world/World.h"

namespace game {

// A short collision reaction. It deliberately reuses idle as the base pose, so
// it stays compatible with every rig the normal locomotion sources accept.
class BumpAction final : public gldx::AnimPoseSource {
public:
    BumpAction(const gldx::Skeleton& skeleton, const gldx::RigProfile& rig,
               const std::vector<glm::mat4>& restWorld)
        : rig_(rig), restWorld_(restWorld),
          idle_(skeleton, rig, restWorld, gldx::IdleTuning{}) {}

    [[nodiscard]] const char* name() const noexcept override { return "bump"; }
    [[nodiscard]] float Duration() const noexcept override { return 0.32f; }
    [[nodiscard]] bool Looping() const noexcept override { return false; }

    void Sample(float t, std::vector<glm::mat4>& outPose) const override {
        idle_.Sample(t, outPose);
        const float envelope = std::sin(std::clamp(t / Duration(), 0.0f, 1.0f) * 3.14159265f);
        gldx::RotateBone(outPose, restWorld_, rig_.spine, rig_.forward, 0.18f * envelope);
        gldx::RotateBone(outPose, restWorld_, rig_.chest, rig_.forward, -0.12f * envelope);
        gldx::RotateBone(outPose, restWorld_, rig_.head, rig_.side, 0.07f * envelope);
    }

private:
    const gldx::RigProfile& rig_;
    const std::vector<glm::mat4>& restWorld_;
    gldx::ProceduralIdle idle_;
};

Character::Character() = default;
Character::~Character() = default;

namespace {

bool EndsWith(const std::string& value, const std::string& suffix) {
    return value.size() >= suffix.size()
        && value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

float AngleDelta(float from, float to) {
    return std::atan2(std::sin(to - from), std::cos(to - from));
}

} // namespace

void Character::StartLoad(std::string path) {
    modelPath_ = std::move(path);
    status_ = "loading " + modelPath_;
    loadStarted_ = true;
    const std::string pathCopy = modelPath_;
    loadFuture_ = std::async(std::launch::async, [pathCopy]() {
        return gldx::ModelLoader::LoadSkinned(pathCopy);
    });
}

bool Character::WaitAndUpload() {
    if (!loadStarted_) return ready_;
    auto loaded = loadFuture_.get();
    loadStarted_ = false;
    if (!loaded) {
        status_ = "model load failed: " + loaded.error();
        std::fprintf(stderr, "[game] %s\n", status_.c_str());
        return false;
    }

    auto data = std::move(loaded.value());
    const gldx::RigNaming* naming = nullptr;
    if (EndsWith(modelPath_, ".pmx") || MmdNaming::Instance().Detect(data.skeleton) >= 8)
        naming = &MmdNaming::Instance();
    rig_ = gldx::RigProfile::Classify(data.skeleton, naming);
    std::fprintf(stderr, "[game] rig '%s': %s; walkable=%d\n",
                 rig_.namingFamily(), rig_.BindingReport().c_str(), rig_.walkable ? 1 : 0);

    float bindLowest = std::numeric_limits<float>::max();
    for (const auto& mesh : data.meshes) {
        for (const auto& vertex : mesh.vertices) {
            bool onFoot = false;
            for (int influence = 0; influence < 4 && !onFoot; ++influence) {
                if (vertex.boneWeight[influence] <= 0.0f) continue;
                const int bone = static_cast<int>(vertex.boneIndex[influence]);
                onFoot = bone == rig_.foot[gldx::kRigLeft] || bone == rig_.foot[gldx::kRigRight]
                      || bone == rig_.toe[gldx::kRigLeft] || bone == rig_.toe[gldx::kRigRight];
            }
            if (onFoot) bindLowest = std::min(bindLowest, glm::dot(vertex.position, rig_.up));
        }
    }
    if (bindLowest == std::numeric_limits<float>::max()) bindLowest = 0.0f;

    model_.Upload(std::move(data), &rig_);
    model_.SetOrientation(rig_.side, rig_.up, rig_.forward);
    if (!model_.ready()) {
        status_ = "model contained no drawable skinned meshes";
        std::fprintf(stderr, "[game] %s\n", status_.c_str());
        return false;
    }

    const auto& skeleton = model_.skeleton();
    if (skeleton.size() > 253) {
        status_ = "rig exceeds this project's 253-bone shader budget";
        std::fprintf(stderr, "[game] %s (%zu bones)\n", status_.c_str(), skeleton.size());
        return false;
    }
    ground_ = gldx::GroundContact(
        skeleton, rig_.up,
        {rig_.foot[gldx::kRigLeft], rig_.foot[gldx::kRigRight]},
        {rig_.toe[gldx::kRigLeft], rig_.toe[gldx::kRigRight]},
        bindLowest);

    std::vector<glm::mat4> restPose;
    gldx::ResetToRest(skeleton, restPose);
    model_.ComputePalette(restPose);
    const auto restSolution = ground_.Solve(model_.palette());
    restLift_ = restSolution.valid() ? restSolution.lift : 0.0f;

    int bodyRoot = rig_.hips;
    if (rig_.hips >= 0 && rig_.spine >= 0) {
        auto lineage = [&](int bone) {
            std::vector<int> result;
            while (bone >= 0) {
                result.push_back(bone);
                bone = skeleton.bones()[static_cast<std::size_t>(bone)].parent;
            }
            return result;
        };
        const auto a = lineage(rig_.hips);
        const auto b = lineage(rig_.spine);
        for (const int bone : a)
            if (std::find(b.begin(), b.end(), bone) != b.end()) { bodyRoot = bone; break; }
    }

    const gldx::WalkTuning walkTune;
    const float cycleMetres = std::max(
        4.0f * model_.legLengthMetres() * std::sin(walkTune.hipSwing), 0.1f);
    idle_ = std::make_unique<gldx::ProceduralIdle>(
        skeleton, rig_, model_.restWorld(), gldx::IdleTuning{});
    walk_ = std::make_unique<gldx::ProceduralWalk>(
        skeleton, rig_, model_.restWorld(), walkTune, cycleMetres / 2.2f);
    run_ = std::make_unique<gldx::ProceduralRun>(
        skeleton, rig_, model_.restWorld(), gldx::RunTuning{}, 0.72f);
    attack_ = std::make_unique<gldx::ProceduralAttack>(
        skeleton, rig_, model_.restWorld(), gldx::AttackTuning{});
    jump_ = std::make_unique<gldx::ProceduralJump>(
        skeleton, rig_, model_.restWorld(), gldx::JumpTuning{});
    swim_ = std::make_unique<gldx::ProceduralSwim>(
        skeleton, rig_, model_.restWorld(), gldx::SwimTuning{});
    swim_->SetProneAngle(1.55f);
    swim_->SetProneBone(bodyRoot);
    bump_ = std::make_unique<BumpAction>(skeleton, rig_, model_.restWorld());
    machine_.Set(idle_.get());

    ready_ = true;
    char summary[512];
    std::snprintf(summary, sizeof(summary),
                  "%zu bones / %zu meshes / %zu vertices; %s; bind %.2e; height %.2f m",
                  skeleton.size(), model_.meshes().size(), model_.vertexCount(),
                  rig_.BindingReport().c_str(), model_.bindDeviation(), model_.heightMetres());
    status_ = summary;
    std::fprintf(stderr, "[game] character: %s\n", status_.c_str());
    return true;
}

const char* Character::actionName() const noexcept {
    if (!ready_) return "loading";
    const auto* current = machine_.Current();
    return current ? current->name() : "idle";
}

glm::mat4 Character::WorldMatrix() const noexcept {
    return glm::translate(glm::mat4(1.0f), position_)
         * glm::rotate(glm::mat4(1.0f), yaw_, glm::vec3(0.0f, 1.0f, 0.0f));
}

bool Character::ConsumeAttackHit() noexcept {
    const bool value = attackHitSignal_;
    attackHitSignal_ = false;
    return value;
}

void Character::RequestAttack() {
    if (!ready_ || swimming_ || !grounded_) return;
    if (machine_.Current() == attack_.get() && !machine_.Finished()) return;
    if (machine_.Current() == jump_.get() || machine_.Current() == bump_.get()) return;
    debugAction_ = DebugAction::None;
    attackHitFired_ = false;
    machine_.Restart(attack_.get(), gldx::AnimTransition{0.06f, false});
}

void Character::RequestJump() {
    if (!ready_ || swimming_ || !grounded_) return;
    if (IsOneShot() && !machine_.Finished()) return;
    debugAction_ = DebugAction::None;
    jumpLaunched_ = false;
    verticalVelocity_ = 0.0f;
    machine_.Restart(jump_.get(), gldx::AnimTransition{0.0f, false});
}

void Character::ForceAction(std::string_view action) {
    if (!ready_) return;
    if (action == "attack") { RequestAttack(); return; }
    if (action == "jump") { RequestJump(); return; }
    if (action == "walk") { debugAction_ = DebugAction::Walk; swimming_ = false; }
    else if (action == "run") { debugAction_ = DebugAction::Run; swimming_ = false; }
    else if (action == "swim") debugAction_ = DebugAction::Swim;
    else { debugAction_ = DebugAction::Idle; swimming_ = false; }
    SelectAction({});
}

bool Character::IsOneShot() const noexcept {
    const auto* current = machine_.Current();
    return current == attack_.get() || current == jump_.get() || current == bump_.get();
}

bool Character::Busy() const noexcept {
    return IsOneShot() && !machine_.Finished();
}

void Character::SelectAction(const CharacterIntent& intent) {
    if (!ready_) return;
    const gldx::AnimPoseSource* desired = idle_.get();
    if (debugAction_ == DebugAction::Swim || swimming_) desired = swim_.get();
    else if (IsOneShot() && !machine_.Finished()) return;
    else if (machine_.Current() == jump_.get() && !grounded_) return;
    else if (debugAction_ == DebugAction::Walk) desired = walk_.get();
    else if (debugAction_ == DebugAction::Run) desired = run_.get();
    else if (debugAction_ == DebugAction::Idle) desired = idle_.get();
    else if (glm::length(intent.move) > 0.05f) {
        if (intent.run) desired = run_.get();
        else desired = walk_.get();
    }

    const bool hard = desired == run_.get() || desired == swim_.get();
    machine_.Request(desired, gldx::AnimTransition{hard ? 0.0f : 0.12f, false});
}

void Character::UpdateLocomotion(World& world, const CharacterIntent& intent,
                                 float dt, double time) {
    const auto& terrain = world.terrain();
    groundHeight_ = terrain.HeightAt(position_.x, position_.z);
    waterDepth_ = Terrain::kWaterLevel - groundHeight_;

    if (debugAction_ == DebugAction::Swim) swimming_ = true;
    if (!swimming_ && waterDepth_ > 0.55f && position_.y <= Terrain::kWaterLevel + 0.25f) {
        swimming_ = true;
        grounded_ = false;
        verticalVelocity_ = 0.0f;
    }
    if (swimming_ && waterDepth_ < 0.38f && debugAction_ != DebugAction::Swim) {
        swimming_ = false;
        grounded_ = true;
        position_.y = groundHeight_;
        verticalVelocity_ = 0.0f;
    }

    glm::vec3 move = debugAction_ == DebugAction::None ? intent.move : glm::vec3(0.0f);
    move.y = 0.0f;
    if (glm::length(move) > 1.0f) move = glm::normalize(move);
    float speed = swimming_ ? 1.55f : (intent.run ? 4.8f : 2.2f);
    if (machine_.Current() == attack_.get() && !machine_.Finished()) speed *= 0.38f;
    if (machine_.Current() == bump_.get() && !machine_.Finished()) speed = 0.0f;

    const glm::vec2 current(position_.x, position_.z);
    const glm::vec2 delta(move.x * speed * dt, move.z * speed * dt);
    const MoveResult moved = world.ResolveMovement(current, delta, 0.34f);
    position_.x = moved.position.x;
    position_.z = moved.position.y;

    if (moved.collided && collisionCooldown_ <= 0.0f && glm::length(delta) > 0.005f) {
        ++collisionCount_;
        collisionCooldown_ = 0.85f;
        if (grounded_ && !swimming_ && !IsOneShot())
            machine_.Restart(bump_.get(), gldx::AnimTransition{0.08f, false});
    }

    if (glm::length(move) > 0.05f && machine_.Current() != attack_.get()) {
        const float desiredYaw = std::atan2(move.x, move.z);
        yaw_ += AngleDelta(yaw_, desiredYaw) * std::min(1.0f, dt * 12.0f);
    }
    forward_ = glm::vec3(std::sin(yaw_), 0.0f, std::cos(yaw_));

    groundHeight_ = terrain.HeightAt(position_.x, position_.z);
    waterDepth_ = Terrain::kWaterLevel - groundHeight_;
    if (swimming_) {
        position_.y = Water::SurfaceHeight(position_.x, position_.z, time);
        grounded_ = false;
        verticalVelocity_ = 0.0f;
    } else if (grounded_) {
        position_.y = groundHeight_;
        verticalVelocity_ = 0.0f;
    } else {
        const float airSeconds = jump_->tuning().airSeconds;
        const float gravity = 8.0f * jump_->tuning().apexHeight / (airSeconds * airSeconds);
        verticalVelocity_ -= gravity * dt;
        position_.y += verticalVelocity_ * dt;
        if (position_.y <= groundHeight_ && verticalVelocity_ <= 0.0f) {
            position_.y = groundHeight_;
            grounded_ = true;
            verticalVelocity_ = 0.0f;
        }
    }
}

void Character::UpdateAnimation(const CharacterIntent&, float dt) {
    machine_.Update(dt);

    if (machine_.Current() == jump_.get() && !jumpLaunched_
        && !jump_->GroundedAt(machine_.CurrentTime())) {
        jumpLaunched_ = true;
        grounded_ = false;
        verticalVelocity_ = 4.0f * jump_->tuning().apexHeight / jump_->tuning().airSeconds;
    }
    if (machine_.Current() == attack_.get() && !attackHitFired_
        && attack_->HitReachedAt(machine_.CurrentTime())) {
        attackHitFired_ = true;
        attackHitSignal_ = true;
    }

    machine_.Evaluate(localPose_);
    model_.ComputePalette(localPose_);
    const auto solved = ground_.Solve(model_.palette());
    float lift = solved.valid() ? solved.lift : restLift_;
    const auto* current = machine_.Current();
    const float t = machine_.CurrentTime();
    if (current == jump_.get()) {
        lift = jump_->GroundedAt(t) && grounded_ ? lift : restLift_;
        // World-space jump physics owns the arc; adding AirborneRiseAt here too
        // would apply the same displacement twice.
    } else if (current == run_.get()) {
        const float airborne = run_->AirborneWeightAt(t);
        lift = (1.0f - airborne) * lift
             + airborne * (restLift_ + run_->airborneRiseAt(t));
    } else if (current == swim_.get()) {
        lift = restLift_ + swim_->waterRise();
    }
    gldx::GroundContact::ApplyLift(model_.palette(), lift);
}

void Character::Update(World& world, const CharacterIntent& intent, float dt, double time) {
    if (!ready_) {
        groundHeight_ = world.terrain().HeightAt(position_.x, position_.z);
        waterDepth_ = Terrain::kWaterLevel - groundHeight_;
        position_.y = groundHeight_;
        return;
    }
    collisionCooldown_ = std::max(0.0f, collisionCooldown_ - dt);
    if (intent.attackPressed) RequestAttack();
    if (intent.jumpPressed) RequestJump();
    UpdateLocomotion(world, intent, dt, time);
    SelectAction(intent);
    UpdateAnimation(intent, dt);
}

} // namespace game
