#pragma once

#include <expected>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

namespace game {

class World;
class BumpAction;

struct CharacterIntent {
    glm::vec3 move{0.0f};       // world-space, XZ only
    bool run = false;
    bool crouch = false;
    bool attackPressed = false;
    bool jumpPressed = false;
};

class Character {
public:
    Character();
    ~Character();

    void StartLoad(std::string path);
    bool WaitAndUpload();
    void Update(World& world, const CharacterIntent& intent, float dt, double time);
    void ForceAction(std::string_view action);

    void RequestAttack();
    void AimAt(const glm::vec3& direction);
    void RequestJump();
    void SetSpawn(glm::vec2 xz) noexcept { position_.x = xz.x; position_.z = xz.y; }
    void ResetForNewGame(glm::vec3 spawn);

    [[nodiscard]] bool ready() const noexcept { return ready_; }
    [[nodiscard]] const std::string& status() const noexcept { return status_; }
    [[nodiscard]] const std::string& modelPath() const noexcept { return modelPath_; }
    [[nodiscard]] const char* actionName() const noexcept;
    [[nodiscard]] const glm::vec3& position() const noexcept { return position_; }
    [[nodiscard]] const glm::vec3& forward() const noexcept { return forward_; }
    [[nodiscard]] glm::mat4 WorldMatrix() const noexcept;
    [[nodiscard]] bool swimming() const noexcept { return swimming_; }
    [[nodiscard]] bool grounded() const noexcept { return grounded_; }
    [[nodiscard]] int collisionCount() const noexcept { return collisionCount_; }
    [[nodiscard]] float groundHeight() const noexcept { return groundHeight_; }
    [[nodiscard]] float waterDepth() const noexcept { return waterDepth_; }
    [[nodiscard]] bool ConsumeAttackHit() noexcept;

    [[nodiscard]] gldx::RiggedModel& model() noexcept { return model_; }
    [[nodiscard]] const gldx::RiggedModel& model() const noexcept { return model_; }
    [[nodiscard]] const gldx::RigProfile& rig() const noexcept { return rig_; }

private:
    enum class DebugAction { None, Idle, Walk, Run, Crouch, CrouchWalk, Swim };

    void UpdateLocomotion(World& world, const CharacterIntent& intent, float dt, double time);
    void UpdateAnimation(const CharacterIntent& intent, float dt);
    void SelectAction(const CharacterIntent& intent);
    [[nodiscard]] float AnimationRate(const CharacterIntent& intent) const noexcept;
    [[nodiscard]] bool Busy() const noexcept;
    [[nodiscard]] bool IsOneShot() const noexcept;

    std::string modelPath_;
    std::string status_ = "not loaded";
    std::future<std::expected<gldx::LoadedSkinnedModelData, std::string>> loadFuture_;
    bool loadStarted_ = false;
    bool ready_ = false;

    gldx::RiggedModel model_;
    gldx::RigProfile rig_;
    gldx::GroundContact ground_;
    std::vector<glm::mat4> localPose_;
    std::vector<glm::mat4> swimWorld_; // FK positions used for the waterline solve
    float restLift_ = 0.0f;

    std::unique_ptr<gldx::ProceduralIdle> idle_;
    std::unique_ptr<gldx::ProceduralWalk> walk_;
    std::unique_ptr<gldx::ProceduralRun> run_;
    std::unique_ptr<gldx::ProceduralCrouch> crouch_;
    std::unique_ptr<gldx::ProceduralWalk> crouchWalk_;
    std::unique_ptr<gldx::ProceduralAttack> attack_;
    std::unique_ptr<gldx::ProceduralJump> jump_;
    std::unique_ptr<gldx::ProceduralSwim> swim_;
    std::unique_ptr<BumpAction> bump_;
    gldx::AnimStateMachine machine_;
    DebugAction debugAction_ = DebugAction::None;

    glm::vec3 position_{0.0f, 0.0f, 8.0f};
    glm::vec3 forward_{0.0f, 0.0f, -1.0f};
    float yaw_ = 3.14159265359f;
    float verticalVelocity_ = 0.0f;
    float groundHeight_ = 0.0f;
    float waterDepth_ = 0.0f;
    float collisionCooldown_ = 0.0f;
    bool grounded_ = true;
    bool swimming_ = false;
    bool jumpLaunched_ = false;
    bool attackHitFired_ = false;
    bool attackHitSignal_ = false;
    int collisionCount_ = 0;
};

} // namespace game
