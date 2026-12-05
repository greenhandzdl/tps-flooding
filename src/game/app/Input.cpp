#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <cmath>
#include <cstdlib>

#include <glm/glm.hpp>

import gldx;
import gldxwin;

#include "game/app/Input.h"

namespace game {

Input::Input(gldx::win::Window& window, bool scripted) : scripted_(scripted) {
    camera_.settings().yaw = 0.45f;
    camera_.settings().pitch = 0.32f;
    camera_.settings().distance = 6.0f;
    camera_.settings().minDistance = 2.0f;
    camera_.settings().maxDistance = 14.0f;
    camera_.settings().pitchLimit = 1.30f;
    window.SetCloseOnEsc(false);
    SetCaptured(!scripted_);
    if (const char* move = std::getenv("GLDX_MOVE")) scriptedMove_ = std::atoi(move);
    if (const char* run = std::getenv("GLDX_RUN")) scriptedRun_ = std::atoi(run) != 0;
    if (const char* crouch = std::getenv("GLDX_CROUCH")) scriptedCrouch_ = std::atoi(crouch) != 0;
    if (const char* at = std::getenv("GLDX_PRESS_AT")) pressAt_ = std::atof(at);
    if (const char* key = std::getenv("GLDX_PRESS_KEY")) pressKey_ = std::atoi(key);
    if (const char* at = std::getenv("GLDX_PRESS_AT_2")) pressAtSecond_ = std::atof(at);
    if (const char* key = std::getenv("GLDX_PRESS_KEY_2")) pressKeySecond_ = std::atoi(key);
    if (const char* at = std::getenv("GLDX_PRESS_AT_3")) pressAtThird_ = std::atof(at);
    if (const char* key = std::getenv("GLDX_PRESS_KEY_3")) pressKeyThird_ = std::atoi(key);

    window.OnKey([this](gldx::win::Window& win, gldx::win::Key key,
                        gldx::win::KeyAction action, int) {
        if (onTextInput && onTextInput()) {
            if (onUiKey) onUiKey(key, action);
            return;
        }
        if (onBindingCapture && onBindingCapture()) {
            if (onUiKey) onUiKey(key, action);
            return;
        }
        if (scripted_ || action != gldx::win::KeyAction::Press) return;
        // Global shading shortcuts are bindable too. Per-object 4/5/6 stays
        // available as a secondary editing path.
        if (key == bindings_[BindAction::ShadingPbr]) {
            if (onShadingAll) onShadingAll(ShadingMode::Pbr);
            return;
        }
        if (key == bindings_[BindAction::ShadingGooch]) {
            if (onShadingAll) onShadingAll(ShadingMode::Gooch);
            return;
        }
        if (key == bindings_[BindAction::ShadingBlinn]) {
            if (onShadingAll) onShadingAll(ShadingMode::BlinnPhong);
            return;
        }
        switch (key) {
            case gldx::win::Key::Num4: if (onShadingMode) onShadingMode(ShadingMode::Pbr); return;
            case gldx::win::Key::Num5: if (onShadingMode) onShadingMode(ShadingMode::Gooch); return;
            case gldx::win::Key::Num6: if (onShadingMode) onShadingMode(ShadingMode::BlinnPhong); return;
            default: break;
        }
        if (onUiKey && onUiKey(key, action)) return;
        if (key == bindings_[BindAction::Attack]) attackPressed_ = true;
        if (key == bindings_[BindAction::Jump]) jumpPressed_ = true;
        if (key == bindings_[BindAction::SelectObject]) {
            if (onNextObject) onNextObject();
            return;
        }
        if (key == bindings_[BindAction::Capture]) {
            SetCaptured(!captured_);
            return;
        }
        if (key == bindings_[BindAction::Hud]) { showHud = !showHud; return; }
        if (key == bindings_[BindAction::Vitals]) { showVitals = !showVitals; return; }
        if (key == bindings_[BindAction::Debug]) { showDebug = !showDebug; return; }
        if (key == bindings_[BindAction::Map]) {
            if (onMap) onMap();
            return;
        }
        switch (key) {
            case gldx::win::Key::X: win.Close(); break;
            default: break;
        }
        if (key == bindings_[BindAction::Pause] && onEscape) onEscape();
    });
    window.OnChar([this](gldx::win::Window&, unsigned int codepoint) {
        if (onUiChar) onUiChar(codepoint);
    });
    window.OnMouseButton([this](gldx::win::Window& win, gldx::win::MouseButton button,
                                gldx::win::KeyAction action, int) {
        if (scripted_) return;
        if (button == gldx::win::MouseButton::Left && action == gldx::win::KeyAction::Press) {
            if (onPrimaryAction && onPrimaryAction()) return;
            attackPressed_ = true;
            if (!captured_) SetCaptured(true);
        }
        if (button == gldx::win::MouseButton::Left && action == gldx::win::KeyAction::Release
            && onMouseRelease) {
            onMouseRelease();
        }
        if (button == gldx::win::MouseButton::Right) {
            rightDragging_ = action != gldx::win::KeyAction::Release;
            haveCursor_ = false;
        }
    });
    window.OnCursor([this](gldx::win::Window&, gldx::win::Vec2d position) {
        if (scripted_) return;
        if (onUiCursor) onUiCursor(position);
        if (!haveCursor_) {
            lastX_ = position.x;
            lastY_ = position.y;
            haveCursor_ = true;
            return;
        }
        const float dx = static_cast<float>(position.x - lastX_);
        const float dy = static_cast<float>(position.y - lastY_);
        lastX_ = position.x;
        lastY_ = position.y;
        if (captured_ || rightDragging_) camera_.Drag(glm::vec2(dx, dy) * sensitivity);
    });
    window.OnScroll([this](gldx::win::Window&, double, double dy) {
        if (onUiScroll && onUiScroll(static_cast<float>(dy))) return;
        if (!scripted_) camera_.Scroll(static_cast<float>(dy));
    });
}

void Input::SetCaptured(bool captured) {
    captured_ = captured;
    haveCursor_ = false;
    // SetCursorCaptured needs the native window; OnFrame and all callbacks run
    // with that context current. The one-time constructor call is also current.
    // The window reference is supplied by the caller through this static-free
    // helper in ReadIntent's owner; initial capture is completed in GameApp.
}

void Input::PumpScripted(double time) {
    auto dispatch = [&](int pressKey) {
    switch (pressKey) {
        case 0: scriptedMove_ = 0; scriptedRun_ = false; break;
        case 1: scriptedMove_ = 1; scriptedRun_ = false; break;
        case 2: scriptedMove_ = 1; scriptedRun_ = true; break;
        case 5: attackPressed_ = true; break;
        case 6: jumpPressed_ = true; break;
        case 7: if (onShadingMode) onShadingMode(ShadingMode::Pbr); break;
        case 8: if (onShadingMode) onShadingMode(ShadingMode::Gooch); break;
        case 9: if (onShadingMode) onShadingMode(ShadingMode::BlinnPhong); break;
        case 10: if (onNextObject) onNextObject(); break;
        case 11: scriptedCrouch_ = !scriptedCrouch_; break;
        case 12: if (onShadingAll) onShadingAll(ShadingMode::Pbr); break;
        case 13: if (onShadingAll) onShadingAll(ShadingMode::Gooch); break;
        case 14: if (onShadingAll) onShadingAll(ShadingMode::BlinnPhong); break;
        default: if (onCommand) onCommand(pressKey); break;
    }
    };
    if (!pressDone_ && pressAt_ >= 0.0 && time >= pressAt_) {
        pressDone_ = true;
        dispatch(pressKey_);
    }
    if (!pressDoneSecond_ && pressAtSecond_ >= 0.0 && time >= pressAtSecond_) {
        pressDoneSecond_ = true;
        dispatch(pressKeySecond_);
    }
    if (!pressDoneThird_ && pressAtThird_ >= 0.0 && time >= pressAtThird_) {
        pressDoneThird_ = true;
        dispatch(pressKeyThird_);
    }
}

CharacterIntent Input::ReadIntent(gldx::win::Window& window) {
    window.SetCursorCaptured(captured_);
    CharacterIntent intent;
    float forward = scriptedMove_ != 0 ? 1.0f : 0.0f;
    float right = 0.0f;
    if (!scripted_) {
        forward += (window.KeyIsDown(bindings_[BindAction::Forward]) ? 1.0f : 0.0f)
                 - (window.KeyIsDown(bindings_[BindAction::Back]) ? 1.0f : 0.0f);
        right += (window.KeyIsDown(bindings_[BindAction::Right]) ? 1.0f : 0.0f)
               - (window.KeyIsDown(bindings_[BindAction::Left]) ? 1.0f : 0.0f);
    }
    const float yaw = camera_.yaw();
    const glm::vec3 cameraForward(-std::sin(yaw), 0.0f, -std::cos(yaw));
    const glm::vec3 cameraRight(std::cos(yaw), 0.0f, -std::sin(yaw));
    intent.move = cameraForward * forward + cameraRight * right;
    if (glm::length(intent.move) > 1.0f) intent.move = glm::normalize(intent.move);
    intent.run = scriptedRun_ || (!scripted_ && window.KeyIsDown(bindings_[BindAction::Run]));
    intent.crouch = scriptedCrouch_ || (!scripted_ && window.KeyIsDown(bindings_[BindAction::Crouch]));
    intent.attackPressed = attackPressed_;
    intent.jumpPressed = jumpPressed_;
    return intent;
}

} // namespace game
