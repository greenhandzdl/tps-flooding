#pragma once

#include <functional>

#include "game/character/Character.h"
#include "game/render/Shading.h"

namespace game {

class Input {
public:
    Input(gldx::win::Window& window, bool scripted);

    [[nodiscard]] CharacterIntent ReadIntent(gldx::win::Window& window);
    void PumpScripted(double time);
    void ClearActionEdges() noexcept { attackPressed_ = jumpPressed_ = false; }
    void SetCaptured(bool captured);

    [[nodiscard]] gldx::OrbitCamera& camera() noexcept { return camera_; }
    [[nodiscard]] const gldx::OrbitCamera& camera() const noexcept { return camera_; }
    [[nodiscard]] bool captured() const noexcept { return captured_; }
    [[nodiscard]] bool scripted() const noexcept { return scripted_; }

    bool showHud = true;
    std::function<void(ShadingMode)> onShadingMode;
    std::function<void(ShadingMode)> onShadingAll;
    std::function<void()> onNextObject;

private:
    gldx::OrbitCamera camera_;
    bool scripted_ = false;
    bool captured_ = false;
    bool rightDragging_ = false;
    bool haveCursor_ = false;
    double lastX_ = 0.0;
    double lastY_ = 0.0;
    bool attackPressed_ = false;
    bool jumpPressed_ = false;
    int scriptedMove_ = 0;
    bool scriptedRun_ = false;
    bool scriptedCrouch_ = false;
    double pressAt_ = -1.0;
    int pressKey_ = -1;
    bool pressDone_ = false;
};

} // namespace game
