#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "game/app/KeyBindings.h"

namespace game {

enum class Screen { MainMenu, Playing, Paused, Settings, Bindings, Victory, Defeat };

enum class MenuAction {
    Start,
    Resume,
    Restart,
    MainMenu,
    Quit,
    OpenSettings,
    OpenBindings,
    Back,
    ToggleBloom,
    ToggleSSAO,
    ToggleFxaa,
    CycleShading,
    CycleRenderScale,
    CycleScene,
    CycleWeather,
    SetMasterVolume,
    SetMusicVolume,
    SetSfxVolume,
    SetRenderScale,
    ToggleVitals,
    ToggleDebug,
    MasterDown,
    MasterUp,
    MusicDown,
    MusicUp,
    SfxDown,
    SfxUp,
    SensitivityDown,
    SensitivityUp,
    RegenRateDown,
    RegenRateUp,
    RegenCapDown,
    RegenCapUp,
};

struct MenuVisualState {
    bool bloom = true;
    bool ssao = true;
    bool fxaa = true;
    bool showVitals = true;
    bool showDebug = true;
    int shading = 0;
    float renderScale = 0.75f;
    int scene = 0;
    int weather = 0;
    float master = 1.0f;
    float music = 1.0f;
    float sfx = 1.0f;
    float sensitivity = 1.0f;
    float regenRate = 3.0f;
    float regenCap = 100.0f;
    float regenDelay = 4.0f;
    int kills = 0;
    int totalEnemies = 0;
    int health = 100;
    double elapsed = 0.0;
};

// A self-owned overlay: Init() creates its SpriteBatch, Font and procedural
// textures on the render thread. Include this header after import gldx/gldxwin.
class GameMenu {
public:
    bool Init();
    void SetScreen(Screen screen);
    [[nodiscard]] Screen screen() const noexcept { return screen_; }
    void SetActionCallback(std::function<void(MenuAction)> callback);
    void SetValueActionCallback(std::function<void(MenuAction, float)> callback);
    void EndSliderDrag() noexcept { sliderDrag_ = -1; }
    void SetBindings(KeyBindings& bindings) noexcept { bindings_ = &bindings; }
    void CycleBindingKey(int direction);
    [[nodiscard]] bool waitingForKey() const noexcept { return capture_.has_value(); }

    // Press/Repeat navigate; Enter activates on Press. Escape is deliberately
    // left to the application. A visible menu returns true for navigation it
    // consumes, and for every click (including clicks on the modal backdrop).
    bool HandleKey(gldx::win::Key key, gldx::win::KeyAction action);
    bool HandleClick(gldx::win::Vec2d logicalPos, gldx::win::Vec2d logicalSize,
                     int fbw, int fbh);
    void HandleCursor(gldx::win::Vec2d logicalPos, gldx::win::Vec2d logicalSize,
                      int fbw, int fbh);
    void Draw(gldx::RenderFrame& frame, const MenuVisualState& state);

private:
    struct Rect {
        float x = 0.0f;
        float y = 0.0f;
        float w = 0.0f;
        float h = 0.0f;
    };

    enum class EntryKind { Command, Toggle, Stepper, Slider };
    enum class EntryTone { Normal, Primary, Danger };

    struct Entry {
        Rect rect;
        MenuAction action = MenuAction::Back;
        EntryKind kind = EntryKind::Command;
        EntryTone tone = EntryTone::Normal;
        std::string text;
        std::string caption;
        std::string value;
        float captionX = 0.0f;
        float valueX = 0.0f;
        bool showMeta = false;
        float number = 0.0f;
        float minValue = 0.0f;
        float maxValue = 1.0f;
        float stepValue = 0.01f;
        BindAction binding = BindAction::Count;
    };

    void Rebuild(float width, float height, const MenuVisualState& state);
    void AddCommand(const Rect& rect, std::string text, MenuAction action,
                    EntryTone tone = EntryTone::Normal);
    void AddToggle(const Rect& rect, std::string caption, bool enabled,
                   MenuAction action);
    void AddStepperRow(const Rect& row, float buttonWidth, float gap,
                       std::string caption, std::string value,
                       MenuAction down, MenuAction up);
    void AddSlider(const Rect& row, std::string caption, float value,
                   float minValue, float maxValue, MenuAction action);
    void UpdateSliderFromCursor(gldx::win::Vec2d logicalPos,
                                gldx::win::Vec2d logicalSize, int fbw, int fbh);
    void MoveSelection(int dx, int dy);
    void Emit(MenuAction action, float value = 0.0f);

    void DrawGlass(gldx::SpriteBatch& batch, const Rect& rect,
                   const glm::vec4& tint, float corner) const;
    void DrawEntryChrome(gldx::SpriteBatch& batch, const Entry& entry,
                         bool hovered, bool selected) const;
    void DrawEntryText(gldx::SpriteBatch& batch, const Entry& entry,
                       bool hovered, bool selected) const;
    void DrawCentered(gldx::SpriteBatch& batch, std::string_view text,
                      float centerX, float topY, float pixelSize,
                      const glm::vec4& color, bool shadow = false) const;
    void DrawRight(gldx::SpriteBatch& batch, std::string_view text,
                   float rightX, float topY, float pixelSize,
                   const glm::vec4& color) const;

    Screen screen_ = Screen::MainMenu;
    std::function<void(MenuAction)> callback_;
    std::function<void(MenuAction, float)> valueCallback_;
    int sliderDrag_ = -1;
    std::vector<Entry> entries_;
    std::size_t selected_ = 0;
    int hovered_ = -1;
    bool initialized_ = false;
    KeyBindings* bindings_ = nullptr;
    std::optional<BindAction> capture_;

    MenuVisualState visual_;
    Rect panel_;
    std::string title_;
    std::string subtitle_;
    float scale_ = 1.0f;
    float layoutWidth_ = 1280.0f;
    float layoutHeight_ = 720.0f;

    gldx::SpriteBatch sprites_;
    gldx::Font font_;
    gldx::Texture2D glass_;
    gldx::Texture2D white_;
};

} // namespace game
