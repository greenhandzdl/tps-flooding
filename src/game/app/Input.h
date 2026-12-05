#pragma once

#include "game/character/Character.h"
#include "game/render/Shading.h"
#include "game/app/KeyBindings.h"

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
    [[nodiscard]] KeyBindings& bindings() noexcept { return bindings_; }
    [[nodiscard]] const KeyBindings& bindings() const noexcept { return bindings_; }

    bool showHud = true;
    bool showVitals = true;
    bool showDebug = false;
    std::function<void(ShadingMode)> onShadingMode;
    std::function<void(ShadingMode)> onShadingAll;
    std::function<void()> onNextObject;
    std::function<bool(gldx::win::Key, gldx::win::KeyAction)> onUiKey;
    std::function<bool()> onPrimaryAction;
    std::function<void()> onMouseRelease;
    std::function<void(gldx::win::Vec2d)> onUiCursor;
    std::function<void()> onEscape;
    std::function<void()> onMap;
    std::function<void(int)> onCommand;
    std::function<bool()> onBindingCapture;
    std::function<bool(float)> onUiScroll;
    std::function<bool()> onTextInput;
    std::function<bool(unsigned int)> onUiChar;
    float sensitivity = 1.0f;

private:
    KeyBindings bindings_;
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
    double pressAtSecond_ = -1.0;
    int pressKeySecond_ = -1;
    bool pressDoneSecond_ = false;
    double pressAtThird_ = -1.0;
    int pressKeyThird_ = -1;
    bool pressDoneThird_ = false;
};

} // namespace game
