#pragma once

#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

namespace game {

enum class BindAction : std::size_t {
    Forward = 0, Back, Left, Right, Attack, Jump, Run, Crouch, Pause, Count
};

struct KeyBindings {
    std::array<gldx::win::Key, static_cast<std::size_t>(BindAction::Count)> keys = {
        gldx::win::Key::W, gldx::win::Key::S, gldx::win::Key::A, gldx::win::Key::D,
        gldx::win::Key::J, gldx::win::Key::Space, gldx::win::Key::LeftShift,
        gldx::win::Key::LeftControl, gldx::win::Key::Escape
    };

    gldx::win::Key& operator[](BindAction action) {
        return keys[static_cast<std::size_t>(action)];
    }
    const gldx::win::Key& operator[](BindAction action) const {
        return keys[static_cast<std::size_t>(action)];
    }
};

inline const char* ActionLabel(BindAction action) {
    switch (action) {
        case BindAction::Forward: return "前进";
        case BindAction::Back: return "后退";
        case BindAction::Left: return "左移";
        case BindAction::Right: return "右移";
        case BindAction::Attack: return "攻击";
        case BindAction::Jump: return "跳跃";
        case BindAction::Run: return "跑步";
        case BindAction::Crouch: return "蹲伏";
        case BindAction::Pause: return "暂停";
        default: return "未知";
    }
}

inline const char* KeyName(gldx::win::Key key) {
    using K = gldx::win::Key;
    switch (key) {
        case K::W: return "W"; case K::A: return "A"; case K::S: return "S";
        case K::D: return "D"; case K::J: return "J"; case K::K: return "K";
        case K::L: return "L"; case K::Space: return "Space";
        case K::LeftShift: return "Left Shift"; case K::LeftControl: return "Left Ctrl";
        case K::Escape: return "Esc"; case K::Enter: return "Enter";
        case K::Tab: return "Tab"; case K::F: return "F"; case K::H: return "H";
        case K::V: return "V"; case K::B: return "B"; case K::X: return "X";
        case K::Up: return "Up"; case K::Down: return "Down";
        case K::Left: return "Left"; case K::Right: return "Right";
        case K::Num0: return "0"; case K::Num1: return "1"; case K::Num2: return "2";
        case K::Num3: return "3"; case K::Num4: return "4"; case K::Num5: return "5";
        case K::Num6: return "6"; case K::Num7: return "7"; case K::Num8: return "8";
        case K::Num9: return "9";
        default: return "Unknown";
    }
}

inline const std::vector<gldx::win::Key>& CandidateKeys() {
    using K = gldx::win::Key;
    static const std::vector<K> keys = {
        K::W, K::A, K::S, K::D, K::J, K::K, K::L, K::Space,
        K::LeftShift, K::LeftControl, K::Escape, K::Enter, K::Tab,
        K::F, K::H, K::V, K::B, K::X, K::Up, K::Down, K::Left, K::Right,
        K::Num0, K::Num1, K::Num2, K::Num3, K::Num4, K::Num5,
        K::Num6, K::Num7, K::Num8, K::Num9
    };
    return keys;
}

inline gldx::win::Key NextCandidate(BindAction, gldx::win::Key current, int direction) {
    const auto& candidates = CandidateKeys();
    const auto it = std::find(candidates.begin(), candidates.end(), current);
    const int index = it == candidates.end() ? 0
        : static_cast<int>(std::distance(candidates.begin(), it));
    const int count = static_cast<int>(candidates.size());
    const int next = (index + (direction >= 0 ? 1 : -1) + count) % count;
    return candidates[static_cast<std::size_t>(next)];
}

} // namespace game
