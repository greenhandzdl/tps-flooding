#pragma once

namespace game {

enum class BindAction : std::size_t {
    Forward = 0, Back, Left, Right, Attack, Jump, Run, Crouch, Pause,
    Map, Hud, Vitals, Debug, Capture, SelectObject,
    ShadingPbr, ShadingGooch, ShadingBlinn, Count
};

struct KeyBindings {
    std::array<gldx::win::Key, static_cast<std::size_t>(BindAction::Count)> keys = {
        gldx::win::Key::W, gldx::win::Key::S, gldx::win::Key::A, gldx::win::Key::D,
        gldx::win::Key::J, gldx::win::Key::Space, gldx::win::Key::LeftShift,
        gldx::win::Key::LeftControl, gldx::win::Key::Escape,
        gldx::win::Key::M, gldx::win::Key::H, gldx::win::Key::V,
        gldx::win::Key::B, gldx::win::Key::F, gldx::win::Key::Tab,
        gldx::win::Key::Num1, gldx::win::Key::Num2, gldx::win::Key::Num3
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
        case BindAction::Map: return "地图";
        case BindAction::Hud: return "总HUD";
        case BindAction::Vitals: return "血量显示";
        case BindAction::Debug: return "调试信息";
        case BindAction::Capture: return "捕获鼠标";
        case BindAction::SelectObject: return "选择物体";
        case BindAction::ShadingPbr: return "全场PBR";
        case BindAction::ShadingGooch: return "全场Gooch";
        case BindAction::ShadingBlinn: return "全场Blinn";
        default: return "未知";
    }
}

inline const char* KeyName(gldx::win::Key key) {
    using K = gldx::win::Key;
    static constexpr const char* letters[] = {
        "A","B","C","D","E","F","G","H","I","J","K","L","M",
        "N","O","P","Q","R","S","T","U","V","W","X","Y","Z"
    };
    const int value = static_cast<int>(key);
    if (value >= static_cast<int>(K::A) && value <= static_cast<int>(K::Z))
        return letters[value - static_cast<int>(K::A)];
    if (value >= static_cast<int>(K::Num0) && value <= static_cast<int>(K::Num9)) {
        static constexpr const char* digits[] = {"0","1","2","3","4","5","6","7","8","9"};
        return digits[value - static_cast<int>(K::Num0)];
    }
    switch (key) {
        case K::Space: return "Space";
        case K::LeftShift: return "Left Shift";
        case K::LeftControl: return "Left Ctrl";
        case K::Escape: return "Esc";
        case K::Enter: return "Enter";
        case K::Tab: return "Tab";
        case K::Up: return "Up";
        case K::Down: return "Down";
        case K::Left: return "Left";
        case K::Right: return "Right";
        case K::LeftBracket: return "Left [";
        case K::RightBracket: return "Right ]";
        case K::Minus: return "Minus";
        case K::Equal: return "Equal";
        case K::Backspace: return "Backspace";
        default: return "Unknown";
    }
}

inline const std::vector<gldx::win::Key>& CandidateKeys() {
    using K = gldx::win::Key;
    static const std::vector<K> keys = [] {
        std::vector<K> result;
        for (int i = static_cast<int>(K::A); i <= static_cast<int>(K::Z); ++i)
            result.push_back(static_cast<K>(i));
        for (int i = static_cast<int>(K::Num0); i <= static_cast<int>(K::Num9); ++i)
            result.push_back(static_cast<K>(i));
        for (K key : {K::Space, K::LeftShift, K::LeftControl, K::Escape,
                      K::Enter, K::Tab, K::Up, K::Down, K::Left, K::Right,
                      K::LeftBracket, K::RightBracket, K::Minus, K::Equal,
                      K::Backspace})
            result.push_back(key);
        return result;
    }();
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
