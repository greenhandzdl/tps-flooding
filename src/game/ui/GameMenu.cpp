#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>

#include <glm/glm.hpp>

import gldx;
import gldxwin;

#include "game/ui/GameMenu.h"
#include "game/ui/GameText.h"

namespace game {
namespace {

constexpr float kReferenceWidth = 1280.0f;
constexpr float kReferenceHeight = 720.0f;
constexpr int kGlassSize = 128;
constexpr int kGlassCorner = 32;

gldx::Texture2DDesc MakeWhitePixel() {
    gldx::Texture2DDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.channels = 4;
    desc.srgb = false;
    desc.pixels = {255, 255, 255, 255};
    return desc;
}

float RoundedBoxDistance(float x, float y, float halfExtent, float radius) {
    const float qx = std::abs(x - halfExtent) - (halfExtent - radius);
    const float qy = std::abs(y - halfExtent) - (halfExtent - radius);
    const float outsideX = std::max(qx, 0.0f);
    const float outsideY = std::max(qy, 0.0f);
    return std::sqrt(outsideX * outsideX + outsideY * outsideY)
        + std::min(std::max(qx, qy), 0.0f) - radius;
}

// A white/blue, coverage-antialiased material rather than a baked opaque panel.
// SpriteBatch tints it per widget. The bright outer rim and upper sheen remain
// visible through the alpha blend, which gives the flat sprite a glass edge.
gldx::Texture2DDesc MakeGlassTexture() {
    gldx::Texture2DDesc desc;
    desc.width = kGlassSize;
    desc.height = kGlassSize;
    desc.channels = 4;
    desc.srgb = false;
    desc.pixels.resize(static_cast<std::size_t>(kGlassSize) * kGlassSize * 4);

    constexpr float halfExtent = static_cast<float>(kGlassSize) * 0.5f;
    constexpr float radius = 27.0f;
    for (int y = 0; y < kGlassSize; ++y) {
        const float top = 1.0f - static_cast<float>(y) / (kGlassSize - 1);
        for (int x = 0; x < kGlassSize; ++x) {
            const float distance = RoundedBoxDistance(
                static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f,
                halfExtent - 0.5f, radius);
            const float coverage = std::clamp(0.5f - distance, 0.0f, 1.0f);
            const float rim = std::clamp(1.0f - std::abs(distance + 1.0f) / 1.8f,
                                         0.0f, 1.0f);
            const float innerRim = std::clamp(
                1.0f - std::abs(distance + 4.0f) / 1.2f, 0.0f, 1.0f);
            const float sheenY = (static_cast<float>(y) / kGlassSize - 0.13f) / 0.12f;
            const float sheen = std::exp(-sheenY * sheenY) * (0.35f + 0.65f * top);

            const auto byte = [](float value) {
                return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 255.0f));
            };
            const std::size_t offset =
                (static_cast<std::size_t>(y) * kGlassSize + x) * 4;
            desc.pixels[offset] = byte(194.0f + 39.0f * top + 22.0f * rim);
            desc.pixels[offset + 1] = byte(211.0f + 29.0f * top + 15.0f * rim);
            desc.pixels[offset + 2] = byte(232.0f + 18.0f * top + 5.0f * rim);
            const float alpha = 43.0f + 22.0f * top + 145.0f * rim
                + 24.0f * innerRim + 20.0f * sheen;
            desc.pixels[offset + 3] = byte(alpha * coverage);
        }
    }
    return desc;
}

float Finite(float value, float fallback = 0.0f) {
    return std::isfinite(value) ? value : fallback;
}

std::string Percent(float value) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.0f%%", Finite(value, 1.0f) * 100.0f);
    return text;
}

std::string FormatInput(float value, bool integer) {
    if (integer) return std::to_string(static_cast<int>(std::lround(value)));
    char text[32];
    std::snprintf(text, sizeof(text), "%.2f", value);
    std::string result(text);
    while (!result.empty() && result.back() == '0') result.pop_back();
    if (!result.empty() && result.back() == '.') result.pop_back();
    return result;
}

std::string ResolutionLabel(float scale) {
    return std::to_string(static_cast<int>(scale * 100.0f + 0.5f)) + "%";
}

const char* SceneLabel(int scene) {
    switch (scene) {
        case 1: return "黄昏";
        case 2: return "夜晚";
        default: return "白天";
    }
}

const char* WeatherLabel(int weather) {
    switch (weather) {
        case 1: return "雨";
        case 2: return "雪";
        default: return "晴";
    }
}

const char* ShadingLabel(int mode) {
    switch (mode) {
        case 1: return "Gooch";
        case 2: return "Blinn-Phong";
        default: return "PBR";
    }
}

const char* ShadowQualityLabel(int quality) {
    switch (quality) {
        case 0: return "锐利";
        case 2: return "柔和";
        default: return "标准";
    }
}

std::string RegenRate(float value) {
    char text[40];
    std::snprintf(text, sizeof(text), "%.1f HP/s", Finite(value, 3.0f));
    return text;
}

std::string SpawnInterval(float value) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f 秒", value);
    return text;
}

std::string RegenCap(float value) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.0f HP", Finite(value, 100.0f));
    return text;
}

std::string Sensitivity(float value) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.2fx", Finite(value, 1.0f));
    return text;
}

std::string Clock(double elapsed) {
    const double finite = std::isfinite(elapsed) ? elapsed : 0.0;
    const int seconds = static_cast<int>(std::clamp(finite, 0.0, 359999.0));
    char text[32];
    std::snprintf(text, sizeof(text), "%02d:%02d:%02d",
                  seconds / 3600, (seconds / 60) % 60, seconds % 60);
    return text;
}

} // namespace

bool GameMenu::Init() {
    if (initialized_) return true;
    if (!sprites_.Init()) {
        std::fprintf(stderr, "[menu] SpriteBatch initialization failed\n");
        return false;
    }

    white_.Upload(MakeWhitePixel());
    glass_.Upload(MakeGlassTexture());
    liquidReady_ = liquid_.Init();
    if (!white_.valid() || !glass_.valid()) {
        std::fprintf(stderr, "[menu] procedural texture upload failed\n");
        return false;
    }
    if (auto loaded = font_.LoadSystem(64.0f, kGameTextManifest); !loaded) {
        std::fprintf(stderr, "[menu] font initialization failed: %s\n",
                     loaded.error().c_str());
        return false;
    }

    initialized_ = true;
    return true;
}

void GameMenu::SetScreen(Screen screen) {
    screen_ = screen;
    selected_ = 0;
    hovered_ = -1;
    capture_.reset();
    scrollbarDrag_ = false;
    settingsScroll_ = 0.0f;
    editingIndex_ = -1;
    editText_.clear();
    sliderDrag_ = -1;
    entries_.clear();
}

void GameMenu::UpdateScrollbarFromCursor(gldx::win::Vec2d logicalPos,
                            gldx::win::Vec2d logicalSize, int fbw, int fbh) {
    if (screen_ != Screen::Settings || logicalSize.y <= 0.0 || settingsMaxScroll_ <= 0.0f)
        return;
    const double y = logicalPos.y * static_cast<double>(fbh) / logicalSize.y;
    const float top = panel_.y + 24.0f * scale_;
    const float ratio = std::clamp(static_cast<float>((y - top) / settingsViewportHeight_),
                                   0.0f, 1.0f);
    settingsScroll_ = ratio * settingsMaxScroll_;
    if (std::getenv("GLDX_GAME_TRACE"))
        std::fprintf(stderr, "[trace] scrollbar ratio=%.2f scroll=%.1f\n", ratio, settingsScroll_);
}

void GameMenu::ScrollSettings(int direction) {
    if (screen_ != Screen::Settings) return;
    if (editingText()) CommitTextEdit();
    settingsScroll_ = std::clamp(settingsScroll_ + direction * 52.0f * scale_,
                                 0.0f, settingsMaxScroll_);
}

void GameMenu::EnsureSelectionVisible() {
    if (screen_ != Screen::Settings || selected_ >= entries_.size()
        || entries_[selected_].pinned) return;
    const Rect& r = entries_[selected_].rect;
    const float top = panel_.y + 24.0f * scale_;
    const float bottom = top + settingsViewportHeight_;
    if (r.y < top) settingsScroll_ -= top - r.y;
    else if (r.y + r.h > bottom) settingsScroll_ += r.y + r.h - bottom;
    settingsScroll_ = std::clamp(settingsScroll_, 0.0f, settingsMaxScroll_);
}

void GameMenu::DrawSettingsScrollbar(gldx::SpriteBatch& batch) const {
    if (screen_ != Screen::Settings || settingsMaxScroll_ <= 0.0f) return;
    const float s = scale_;
    const float x = panel_.x + panel_.w - 12.0f * s;
    const float y = panel_.y + 24.0f * s;
    const float h = settingsViewportHeight_;
    const float thumbHeight = std::max(36.0f * s,
        h * h / (h + settingsMaxScroll_));
    const float thumbY = y + (h - thumbHeight) * (settingsScroll_ / settingsMaxScroll_);
    batch.Draw(white_, x, y, 4.0f * s, h,
               glm::vec4(0.22f, 0.35f, 0.52f, 0.58f));
    batch.Draw(white_, x - 2.0f * s, thumbY, 8.0f * s, thumbHeight,
               glm::vec4(0.50f, 0.82f, 1.0f, 0.88f));
}

void GameMenu::CycleBindingKey(int direction) {
    if (!bindings_) return;
    Rebuild(layoutWidth_, layoutHeight_, visual_);
    if (selected_ >= entries_.size()) return;
    const BindAction action = entries_[selected_].binding;
    if (action == BindAction::Count) return;
    const auto& current = (*bindings_)[action];
    (*bindings_)[action] = NextCandidate(action, current, direction);
    entries_[selected_].value = KeyName((*bindings_)[action]);
    if (std::getenv("GLDX_GAME_TRACE")) {
        std::fprintf(stderr, "[trace] bind %s = %s\n",
                     ActionLabel(action), KeyName((*bindings_)[action]));
    }
}

void GameMenu::SetActionCallback(std::function<void(MenuAction)> callback) {
    callback_ = std::move(callback);
}

void GameMenu::SetValueActionCallback(std::function<void(MenuAction, float)> callback) {
    valueCallback_ = std::move(callback);
}

void GameMenu::AddCommand(const Rect& rect, std::string text, MenuAction action,
                          EntryTone tone) {
    Entry entry;
    entry.rect = rect;
    entry.action = action;
    entry.kind = EntryKind::Command;
    entry.tone = tone;
    entry.text = std::move(text);
    entries_.push_back(std::move(entry));
}

void GameMenu::AddSectionHeader(const Rect& rect, std::string text) {
    Entry entry;
    entry.rect = rect;
    entry.kind = EntryKind::Section;
    entry.text = std::move(text);
    entry.selectable = false;
    entries_.push_back(std::move(entry));
}

void GameMenu::AddToggle(const Rect& rect, std::string caption, bool enabled,
                         MenuAction action) {
    Entry entry;
    entry.rect = rect;
    entry.action = action;
    entry.kind = EntryKind::Toggle;
    entry.caption = std::move(caption);
    entry.value = enabled ? "开启" : "关闭";
    entry.captionX = rect.x + 20.0f * scale_;
    entry.valueX = rect.x + rect.w - 20.0f * scale_;
    entry.showMeta = true;
    entries_.push_back(std::move(entry));
}

void GameMenu::AddStepperRow(const Rect& row, float buttonWidth, float gap,
                             std::string caption, std::string value,
                             MenuAction down, MenuAction up) {
    Entry minus;
    minus.rect = {row.x + row.w - buttonWidth * 2.0f - gap, row.y,
                  buttonWidth, row.h};
    minus.action = down;
    minus.kind = EntryKind::Stepper;
    minus.text = "-";
    minus.caption = std::move(caption);
    minus.value = std::move(value);
    minus.captionX = row.x + 20.0f * scale_;
    minus.valueX = minus.rect.x - 18.0f * scale_;
    minus.showMeta = true;

    Entry plus;
    plus.rect = {row.x + row.w - buttonWidth, row.y, buttonWidth, row.h};
    plus.action = up;
    plus.kind = EntryKind::Stepper;
    plus.text = "+";

    entries_.push_back(std::move(minus));
    entries_.push_back(std::move(plus));
}

void GameMenu::AddSlider(const Rect& row, std::string caption, float value,
                            float minValue, float maxValue, MenuAction action) {
    Entry entry;
    entry.rect = row;
    entry.kind = EntryKind::Slider;
    entry.action = action;
    entry.caption = std::move(caption);
    entry.number = value;
    entry.minValue = minValue;
    entry.maxValue = maxValue;
    entry.stepValue = action == MenuAction::SetRenderScale ? 0.01f : 0.01f;
    entry.captionX = row.x + 20.0f * scale_;
    entry.valueX = row.x + row.w - 20.0f * scale_;
    entry.showMeta = true;
    entry.value = action == MenuAction::SetRenderScale
        ? ResolutionLabel(value) : Percent(value);
    entries_.push_back(std::move(entry));
}

void GameMenu::AddTextInput(const Rect& row, std::string caption, float value,
                            float minValue, float maxValue, bool integer,
                            MenuAction action) {
    Entry entry;
    entry.rect = row;
    entry.kind = EntryKind::TextInput;
    entry.action = action;
    entry.caption = std::move(caption);
    entry.number = value;
    entry.minValue = minValue;
    entry.maxValue = maxValue;
    entry.integerInput = integer;
    entry.value = FormatInput(value, integer);
    entry.captionX = row.x + 20.0f * scale_;
    entry.valueX = row.x + row.w - 20.0f * scale_;
    entry.showMeta = true;
    entries_.push_back(std::move(entry));
}

void GameMenu::Rebuild(float width, float height, const MenuVisualState& state) {
    layoutWidth_ = width;
    layoutHeight_ = height;
    scale_ = std::max(0.01f, std::min(width / kReferenceWidth,
                                      height / kReferenceHeight));
    const float s = scale_;
    entries_.clear();
    panel_ = {};
    title_.clear();
    subtitle_.clear();

    if (screen_ == Screen::Playing) {
        selected_ = 0;
        hovered_ = -1;
        return;
    }

    if (screen_ == Screen::Bindings) {
        title_ = "键位绑定";
        subtitle_.clear();
        constexpr float pad = 20.0f;
        constexpr float rowHeight = 42.0f;
        constexpr float rowGap = 8.0f;
        constexpr float columnGap = 24.0f;
        constexpr int leftCount = (static_cast<int>(BindAction::Count) + 1) / 2;
        constexpr int rightCount = static_cast<int>(BindAction::Count) - leftCount;
        constexpr int rows = rightCount + 1;
        panel_.w = std::min(1120.0f * s, width - 24.0f * s);
        panel_.h = pad * 2.0f + rows * rowHeight + (rows - 1) * rowGap;
        panel_.x = (width - panel_.w) * 0.5f;
        panel_.y = (height - panel_.h) * 0.5f + 22.0f * s;
        const float columnWidth = (panel_.w - pad * 2.0f - columnGap) * 0.5f;
        const auto RowAt = [&](int column, int index) {
            return Rect{panel_.x + pad + column * (columnWidth + columnGap),
                        panel_.y + pad + index * (rowHeight + rowGap),
                        columnWidth, rowHeight};
        };
        if (bindings_) {
            for (int i = 0; i < static_cast<int>(BindAction::Count); ++i) {
                const auto action = static_cast<BindAction>(i);
                const int column = i < leftCount ? 0 : 1;
                const int index = i < leftCount ? i : i - leftCount;
                const Rect row = RowAt(column, index);
                Entry entry;
                entry.rect = row;
                entry.kind = EntryKind::Toggle;
                entry.binding = action;
                entry.caption = ActionLabel(action);
                entry.value = KeyName((*bindings_)[action]);
                entry.captionX = row.x + 20.0f * s;
                entry.valueX = row.x + row.w - 20.0f * s;
                entry.showMeta = true;
                entries_.push_back(std::move(entry));
            }
        }
        const Rect back{panel_.x + panel_.w * 0.5f - 100.0f * s,
                        panel_.y + panel_.h + 12.0f * s, 200.0f * s, 42.0f * s};
        AddCommand(back, "返回", MenuAction::Back, EntryTone::Primary);
        entries_.back().pinned = true;
        return;
    }
    if (screen_ == Screen::Settings) {
        title_ = "游戏设置";
        subtitle_.clear();
        // Two columns keep every label readable without shrinking 26px text
        // into a 28px row. Nine rows also leave room for the title at 720p.
        constexpr int visibleRows = 6;
        constexpr int contentRows = 17;
        const float pad = 24.0f * s;
        const float rowHeight = 44.0f * s;
        const float rowGap = 8.0f * s;
        const float columnGap = 24.0f * s;
        panel_.w = std::min(1120.0f * s, width - 24.0f * s);
        settingsViewportHeight_ = visibleRows * rowHeight + (visibleRows - 1) * rowGap;
        const float contentHeight = contentRows * rowHeight + (contentRows - 1) * rowGap;
        settingsMaxScroll_ = std::max(0.0f, contentHeight - settingsViewportHeight_);
        settingsScroll_ = std::clamp(settingsScroll_, 0.0f, settingsMaxScroll_);
        panel_.h = pad * 2.0f + settingsViewportHeight_;
        panel_.x = (width - panel_.w) * 0.5f;
        panel_.y = (height - panel_.h) * 0.5f + 22.0f * s;
        const float columnWidth = (panel_.w - pad * 2.0f - columnGap) * 0.5f;
        const auto RowAt = [&](int column, int index) {
            return Rect{panel_.x + pad + column * (columnWidth + columnGap),
                        panel_.y + pad + index * (rowHeight + rowGap) - settingsScroll_,
                        columnWidth, rowHeight};
        };
        int left = 0, right = 0;
        const auto Left = [&] { return RowAt(0, left++); };
        const auto Right = [&] { return RowAt(1, right++); };

        AddSectionHeader(Left(), "界面设置");
        AddToggle(Left(), "血量显示", state.showVitals, MenuAction::ToggleVitals);
        AddToggle(Left(), "调试信息", state.showDebug, MenuAction::ToggleDebug);
        ++left;
        AddSectionHeader(Left(), "渲染设置");
        AddToggle(Left(), "泛光 Bloom", state.bloom, MenuAction::ToggleBloom);
        AddToggle(Left(), "环境光遮蔽 SSAO", state.ssao, MenuAction::ToggleSSAO);
        AddToggle(Left(), "抗锯齿 FXAA", state.fxaa, MenuAction::ToggleFxaa);
        AddCommand(Left(), std::string("着色风格：") + ShadingLabel(state.shading),
                   MenuAction::CycleShading, EntryTone::Primary);
        AddCommand(Left(), std::string("阴影质量：") + ShadowQualityLabel(state.shadowQuality),
                   MenuAction::CycleShadowQuality, EntryTone::Primary);
        AddToggle(Left(), "梦幻色彩", state.anime, MenuAction::ToggleAnime);
        AddToggle(Left(), "轮廓线", state.outline, MenuAction::ToggleOutline);
        AddSlider(Left(), "场景分辨率", state.renderScale, 0.5f, 1.0f,
                  MenuAction::SetRenderScale);
        ++left;
        AddSectionHeader(Left(), "场景设置");
        AddCommand(Left(), std::string("场景：") + SceneLabel(state.scene),
                   MenuAction::CycleScene);
        AddCommand(Left(), std::string("天气：") + WeatherLabel(state.weather),
                   MenuAction::CycleWeather);

        AddSectionHeader(Right(), "音频设置");
        AddSlider(Right(), "总音量", state.master, 0.0f, 1.0f,
                  MenuAction::SetMasterVolume);
        AddSlider(Right(), "音乐音量", state.music, 0.0f, 1.0f,
                  MenuAction::SetMusicVolume);
        AddSlider(Right(), "音效音量", state.sfx, 0.0f, 1.0f,
                  MenuAction::SetSfxVolume);
        ++right;
        AddSectionHeader(Right(), "游戏设置");
        AddCommand(Right(), "键位绑定", MenuAction::OpenBindings, EntryTone::Primary);
        const float buttonWidth = 52.0f * s;
        const float buttonGap = 12.0f * s;
        AddStepperRow(Right(), buttonWidth, buttonGap, "鼠标灵敏度",
                      Sensitivity(state.sensitivity), MenuAction::SensitivityDown,
                      MenuAction::SensitivityUp);
        AddTextInput(Right(), "生命恢复速率", state.regenRate, 0.0f, 20.0f, false,
                     MenuAction::SetRegenRateText);
        AddTextInput(Right(), "恢复上限", state.regenCap, 0.0f, 100.0f, true,
                     MenuAction::SetRegenCapText);
        AddTextInput(Right(), "生成间隔", state.spawnInterval, 0.5f, 30.0f, false,
                     MenuAction::SetSpawnIntervalText);
        AddTextInput(Right(), "怪物上限", static_cast<float>(state.monsterCap), 1.0f, 64.0f, true,
                     MenuAction::SetMonsterCapText);
        const Rect back{panel_.x + panel_.w * 0.5f - 100.0f * s,
                        panel_.y + panel_.h + 12.0f * s, 200.0f * s, 42.0f * s};
        AddCommand(back, "返回", MenuAction::Back, EntryTone::Primary);
        entries_.back().pinned = true;
    } else {
        const bool result = screen_ == Screen::Victory || screen_ == Screen::Defeat;
        switch (screen_) {
            case Screen::MainMenu:
                title_ = "海岛求生";
                subtitle_.clear();
                break;
            case Screen::Paused:
                title_ = "游戏暂停";
                subtitle_ = "仿真已暂停";
                break;
            case Screen::Victory:
                title_ = "胜利";
                subtitle_ = "海岛已恢复安宁";
                break;
            case Screen::Defeat:
                title_ = "挑战失败";
                subtitle_ = "洪水吞没了这次旅程";
                break;
            default:
                break;
        }

        const int count = screen_ == Screen::Paused ? 4 : 3;
        const float pad = 24.0f * s;
        const float buttonHeight = 54.0f * s;
        const float buttonGap = 12.0f * s;
        const float statsHeight = result ? 62.0f * s
            : (screen_ == Screen::Paused ? 38.0f * s : 0.0f);
        panel_.w = std::min(500.0f * s, width - 24.0f * s);
        panel_.h = pad * 2.0f + statsHeight + count * buttonHeight
            + (count - 1) * buttonGap;
        panel_.x = (width - panel_.w) * 0.5f;
        panel_.y = (height - panel_.h) * 0.5f + 24.0f * s;

        Rect button{panel_.x + pad, panel_.y + pad + statsHeight,
                    panel_.w - 2.0f * pad, buttonHeight};
        auto advance = [&] { button.y += buttonHeight + buttonGap; };
        if (screen_ == Screen::MainMenu) {
            AddCommand(button, "开始游戏", MenuAction::Start, EntryTone::Primary);
            advance();
            AddCommand(button, "设置", MenuAction::OpenSettings);
            advance();
            AddCommand(button, "退出游戏", MenuAction::Quit, EntryTone::Danger);
        } else if (screen_ == Screen::Paused) {
            AddCommand(button, "继续游戏", MenuAction::Resume, EntryTone::Primary);
            advance();
            AddCommand(button, "设置", MenuAction::OpenSettings);
            advance();
            AddCommand(button, "重新开始", MenuAction::Restart);
            advance();
            AddCommand(button, "返回主菜单", MenuAction::MainMenu);
        } else if (result) {
            AddCommand(button, "重新开始", MenuAction::Restart, EntryTone::Primary);
            advance();
            AddCommand(button, "返回主菜单", MenuAction::MainMenu);
            advance();
            AddCommand(button, "退出游戏", MenuAction::Quit, EntryTone::Danger);
        }
    }

    const float settingsTop = panel_.y + 24.0f * scale_;
    const float settingsBottom = settingsTop + settingsViewportHeight_;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        entries_[i].editing = static_cast<int>(i) == editingIndex_;
        entries_[i].visible = entries_[i].pinned || screen_ != Screen::Settings
            || (entries_[i].rect.y >= settingsTop
                && entries_[i].rect.y + entries_[i].rect.h <= settingsBottom);
    }
    selected_ = entries_.empty() ? 0 : std::min(selected_, entries_.size() - 1);
    if (!entries_.empty() && !entries_[selected_].selectable) {
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].selectable) {
                selected_ = i;
                break;
            }
        }
    }
    selected_ = entries_.empty() ? 0 : std::min(selected_, entries_.size() - 1);
    if (hovered_ >= static_cast<int>(entries_.size())) hovered_ = -1;
}

void GameMenu::MoveSelection(int dx, int dy) {
    if (entries_.empty() || (dx == 0 && dy == 0)) return;
    selected_ = std::min(selected_, entries_.size() - 1);
    const auto center = [](const Rect& r) {
        return glm::vec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    };
    const glm::vec2 from = center(entries_[selected_].rect);
    std::size_t best = entries_.size();
    float bestScore = std::numeric_limits<float>::max();

    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (i == selected_ || !entries_[i].selectable) continue;
        const glm::vec2 to = center(entries_[i].rect);
        const glm::vec2 delta = to - from;
        bool eligible = false;
        float score = 0.0f;
        if (dy != 0) {
            eligible = delta.y * static_cast<float>(dy) > 0.01f;
            score = std::abs(delta.y) * 4.0f + std::abs(delta.x);
        } else {
            eligible = delta.x * static_cast<float>(dx) > 0.01f
                && std::abs(delta.y) <= std::max(entries_[i].rect.h,
                                                 entries_[selected_].rect.h) * 0.6f;
            score = std::abs(delta.x) + std::abs(delta.y) * 4.0f;
        }
        if (eligible && score < bestScore) {
            best = i;
            bestScore = score;
        }
    }

    // Vertical menus wrap at the ends while preserving the nearest column.
    if (best == entries_.size() && dy != 0) {
        float extreme = dy > 0 ? std::numeric_limits<float>::max()
                               : -std::numeric_limits<float>::max();
        for (const Entry& entry : entries_) {
            const float y = center(entry.rect).y;
            extreme = dy > 0 ? std::min(extreme, y) : std::max(extreme, y);
        }
        bestScore = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            const glm::vec2 to = center(entries_[i].rect);
            if (std::abs(to.y - extreme) > 0.01f) continue;
            const float score = std::abs(to.x - from.x);
            if (score < bestScore) {
                best = i;
                bestScore = score;
            }
        }
    }

    if (best != entries_.size()) {
        selected_ = best;
        hovered_ = -1;
        if (std::getenv("GLDX_GAME_TRACE")) {
            const auto& entry = entries_[selected_];
            std::fprintf(stderr, "[trace] menu select caption=%s text=%s kind=%d binding=%d\n",
                         entry.caption.c_str(), entry.text.c_str(),
                         static_cast<int>(entry.kind), static_cast<int>(entry.binding));
        }
    }
}

void GameMenu::CommitTextEdit() {
    if (editingIndex_ < 0 || editingIndex_ >= static_cast<int>(entries_.size())) {
        editingIndex_ = -1;
        editText_.clear();
        return;
    }
    auto& entry = entries_[static_cast<std::size_t>(editingIndex_)];
    const bool malformed = editText_.empty() || editText_ == "."
        || (entry.integerInput && editText_.find('.') != std::string::npos);
    char* end = nullptr;
    const float parsed = std::strtof(editText_.c_str(), &end);
    const bool validNumber = end != editText_.c_str() && end && *end == '\0'
        && std::isfinite(parsed);
    if (!malformed && validNumber) {
        float value = std::clamp(parsed, entry.minValue, entry.maxValue);
        if (entry.integerInput) value = static_cast<float>(std::lround(value));
        entry.number = value;
        entry.value = FormatInput(value, entry.integerInput);
        Emit(entry.action, value);
    }
    // Empty, partial or otherwise invalid input simply restores the old value.
    editingIndex_ = -1;
    editText_.clear();
}

bool GameMenu::HandleChar(unsigned int codepoint) {
    if (editingIndex_ < 0 || editingIndex_ >= static_cast<int>(entries_.size())) return false;
    const auto& entry = entries_[static_cast<std::size_t>(editingIndex_)];
    if (editText_.size() >= 12) return true;
    if (codepoint >= '0' && codepoint <= '9') {
        editText_.push_back(static_cast<char>(codepoint));
    } else if (codepoint == '.' && !entry.integerInput
               && editText_.find('.') == std::string::npos) {
        editText_.push_back('.');
    }
    // Every other codepoint is intentionally ignored.
    return true;
}

void GameMenu::Emit(MenuAction action, float value) {
    if (valueCallback_ && (action == MenuAction::SetMasterVolume
                           || action == MenuAction::SetMusicVolume
                           || action == MenuAction::SetSfxVolume
                           || action == MenuAction::SetRenderScale
                           || action == MenuAction::SetRegenRateText
                           || action == MenuAction::SetRegenCapText
                           || action == MenuAction::SetSpawnIntervalText
                           || action == MenuAction::SetMonsterCapText)) {
        valueCallback_(action, value);
    } else if (callback_) {
        callback_(action);
    }
}

bool GameMenu::HandleKey(gldx::win::Key key, gldx::win::KeyAction action) {
    using gldx::win::Key;
    using gldx::win::KeyAction;
    if (editingIndex_ >= 0) {
        if (action == KeyAction::Release) return true;
        if (key == Key::Escape) {
            editingIndex_ = -1;
            editText_.clear();
        } else if (key == Key::Enter) {
            CommitTextEdit();
        } else if (key == Key::Backspace && !editText_.empty()) {
            editText_.pop_back();
        }
        return true;
    }
    if (capture_ && action != KeyAction::Release) {
        if (key == Key::Escape) {
            capture_.reset();
        } else if (action == KeyAction::Press && bindings_) {
            (*bindings_)[*capture_] = key;
            if (std::getenv("GLDX_GAME_TRACE")) {
                std::fprintf(stderr, "[trace] captured %s = %s\n",
                             ActionLabel(*capture_), KeyName(key));
            }
            capture_.reset();
        }
        return true;
    }
    if (screen_ == Screen::Playing || key == Key::Escape
        || action == KeyAction::Release) {
        return false;
    }

    Rebuild(layoutWidth_, layoutHeight_, visual_);
    if (key == Key::Up || key == Key::Down || key == Key::Left || key == Key::Right) {
        if (key == Key::Up) MoveSelection(0, -1);
        if (key == Key::Down) MoveSelection(0, 1);
        if (key == Key::Left) MoveSelection(-1, 0);
        if (key == Key::Right) MoveSelection(1, 0);
        EnsureSelectionVisible();
        return true;
    }
    if (key == Key::Enter && action == KeyAction::Press && !entries_.empty()) {
        selected_ = std::min(selected_, entries_.size() - 1);
        if (entries_[selected_].kind == EntryKind::TextInput) {
            editingIndex_ = static_cast<int>(selected_);
            editText_ = entries_[selected_].value;
        } else if (screen_ == Screen::Bindings && entries_[selected_].binding != BindAction::Count) {
            capture_ = entries_[selected_].binding;
        } else {
            Emit(entries_[selected_].action);
        }
        return true;
    }
    return screen_ == Screen::Bindings;
}

void GameMenu::UpdateSliderFromCursor(gldx::win::Vec2d logicalPos,
                            gldx::win::Vec2d logicalSize, int fbw, int fbh) {
    if (sliderDrag_ < 0 || sliderDrag_ >= static_cast<int>(entries_.size())
        || logicalSize.x <= 0.0) return;
    auto& entry = entries_[static_cast<std::size_t>(sliderDrag_)];
    const double x = logicalPos.x * static_cast<double>(fbw) / logicalSize.x;
    const double start = entry.rect.x + entry.rect.w * 0.46;
    const double width = std::max(1.0f, entry.rect.w * 0.32f);
    const float ratio = std::clamp(static_cast<float>((x - start) / width), 0.0f, 1.0f);
    const float raw = entry.minValue + ratio * (entry.maxValue - entry.minValue);
    entry.number = std::clamp(std::round(raw / entry.stepValue) * entry.stepValue,
                              entry.minValue, entry.maxValue);
    entry.value = entry.action == MenuAction::SetRenderScale
        ? ResolutionLabel(entry.number) : Percent(entry.number);
    Emit(entry.action, entry.number);
}

void GameMenu::HandleCursor(gldx::win::Vec2d logicalPos,
                            gldx::win::Vec2d logicalSize, int fbw, int fbh) {
    if (scrollbarDrag_) {
        UpdateScrollbarFromCursor(logicalPos, logicalSize, fbw, fbh);
        return;
    }
    if (sliderDrag_ >= 0) {
        UpdateSliderFromCursor(logicalPos, logicalSize, fbw, fbh);
        return;
    }
    hovered_ = -1;
    if (screen_ == Screen::Playing || fbw <= 0 || fbh <= 0
        || logicalSize.x <= 0.0 || logicalSize.y <= 0.0) {
        return;
    }

    Rebuild(static_cast<float>(fbw), static_cast<float>(fbh), visual_);
    // GLFW reports logical window coordinates, while SpriteBatch and layout use
    // framebuffer pixels. On Retina these scales are normally 2.0; keeping X/Y
    // independent also handles platforms with non-uniform DPI reporting.
    const double x = logicalPos.x * static_cast<double>(fbw) / logicalSize.x;
    const double y = logicalPos.y * static_cast<double>(fbh) / logicalSize.y;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (!entries_[i].visible || !entries_[i].selectable) continue;
        const Rect& r = entries_[i].rect;
        if (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) {
            hovered_ = static_cast<int>(i);
            break;
        }
    }
}

bool GameMenu::HandleClick(gldx::win::Vec2d logicalPos,
                           gldx::win::Vec2d logicalSize, int fbw, int fbh) {
    HandleCursor(logicalPos, logicalSize, fbw, fbh);
    if (screen_ == Screen::Playing) return false;
    if (screen_ == Screen::Settings) {
        const double x = logicalPos.x * static_cast<double>(fbw) / logicalSize.x;
        const double y = logicalPos.y * static_cast<double>(fbh) / logicalSize.y;
        const float trackX = panel_.x + panel_.w - 20.0f * scale_;
        const float trackTop = panel_.y + 24.0f * scale_;
        if (x >= trackX && x <= panel_.x + panel_.w + 8.0f * scale_
            && y >= trackTop && y <= trackTop + settingsViewportHeight_) {
            scrollbarDrag_ = true;
            UpdateScrollbarFromCursor(logicalPos, logicalSize, fbw, fbh);
            return true;
        }
    }
    if (editingIndex_ >= 0 && hovered_ != editingIndex_) CommitTextEdit();
    if (hovered_ >= 0 && hovered_ < static_cast<int>(entries_.size())) {
        selected_ = static_cast<std::size_t>(hovered_);
        if (std::getenv("GLDX_GAME_TRACE")) {
            const auto& entry = entries_[selected_];
            std::fprintf(stderr, "[trace] click caption=%s kind=%d rect=(%.1f,%.1f,%.1f,%.1f)\n",
                         entry.caption.c_str(), static_cast<int>(entry.kind),
                         entry.rect.x, entry.rect.y, entry.rect.w, entry.rect.h);
        }
        if (entries_[selected_].kind == EntryKind::TextInput) {
            editingIndex_ = static_cast<int>(selected_);
            editText_ = entries_[selected_].value;
            sliderDrag_ = -1;
        } else if (entries_[selected_].kind == EntryKind::Slider) {
            sliderDrag_ = static_cast<int>(selected_);
            UpdateSliderFromCursor(logicalPos, logicalSize, fbw, fbh);
        } else if (screen_ == Screen::Bindings && entries_[selected_].binding != BindAction::Count) {
            capture_ = entries_[selected_].binding;
        } else {
            Emit(entries_[selected_].action);
        }
    }
    // Modal screens own the mouse even when the backdrop was clicked, so the
    // same press cannot fall through to attack / pointer capture in GameApp.
    return true;
}

void GameMenu::DrawGlass(gldx::SpriteBatch& batch, const Rect& rect,
                         const glm::vec4& tint, float corner) const {
    if (rect.w <= 0.0f || rect.h <= 0.0f) return;
    if (liquidReady_ && backdropId_ != 0) {
        batch.End();
        liquid_.Draw(backdropId_, rect.x, rect.y, rect.w, rect.h, corner,
                     tint, backdropW_, backdropH_, gldx::win::App::Now());
        batch.Begin(white_, backdropW_, backdropH_);
        return;
    }
    const float c = std::min({corner, rect.w * 0.5f, rect.h * 0.5f});
    const float xs[4] = {rect.x, rect.x + c, rect.x + rect.w - c, rect.x + rect.w};
    const float ys[4] = {rect.y, rect.y + c, rect.y + rect.h - c, rect.y + rect.h};
    constexpr float source[4] = {
        0.0f,
        static_cast<float>(kGlassCorner) / kGlassSize,
        static_cast<float>(kGlassSize - kGlassCorner) / kGlassSize,
        1.0f,
    };
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            const float w = xs[column + 1] - xs[column];
            const float h = ys[row + 1] - ys[row];
            if (w <= 0.0f || h <= 0.0f) continue;
            batch.Draw(glass_, xs[column], ys[row], w, h,
                       source[column], source[row], source[column + 1],
                       source[row + 1], tint);
        }
    }
}

void GameMenu::DrawEntryChrome(gldx::SpriteBatch& batch, const Entry& entry,
                               bool hovered, bool selected) const {
    if (entry.kind == EntryKind::Section) return;
    glm::vec4 tint{0.64f, 0.76f, 0.94f, 0.72f};
    if (entry.tone == EntryTone::Primary) tint = {0.40f, 0.78f, 0.94f, 0.88f};
    if (entry.tone == EntryTone::Danger) tint = {0.94f, 0.52f, 0.61f, 0.80f};
    if (selected) {
        tint.r = std::min(1.0f, tint.r + 0.13f);
        tint.g = std::min(1.0f, tint.g + 0.13f);
        tint.b = std::min(1.0f, tint.b + 0.06f);
        tint.a = std::min(1.0f, tint.a + 0.10f);
    }
    if (hovered) {
        tint.r = std::min(1.0f, tint.r + 0.18f);
        tint.g = std::min(1.0f, tint.g + 0.18f);
        tint.b = 1.0f;
        tint.a = 1.0f;
    }
    DrawGlass(batch, entry.rect, tint, 28.0f * scale_);
    if (entry.kind == EntryKind::TextInput && entry.editing) {
        batch.Draw(white_, entry.rect.x + 8.0f * scale_,
                   entry.rect.y + entry.rect.h - 3.0f * scale_,
                   entry.rect.w - 16.0f * scale_, 2.0f * scale_,
                   glm::vec4(0.42f, 0.88f, 1.0f, 0.96f));
    }
    if (entry.kind == EntryKind::Slider) {
        const float start = entry.rect.x + entry.rect.w * 0.46f;
        const float width = entry.rect.w * 0.32f;
        const float ratio = std::clamp((entry.number - entry.minValue)
                                       / std::max(0.0001f, entry.maxValue - entry.minValue), 0.0f, 1.0f);
        const float y = entry.rect.y + entry.rect.h * 0.5f - 2.0f * scale_;
        batch.Draw(white_, start, y, width, 4.0f * scale_,
                   glm::vec4(0.26f, 0.43f, 0.62f, 0.70f));
        batch.Draw(white_, start, y, width * ratio, 4.0f * scale_,
                   glm::vec4(0.43f, 0.82f, 1.0f, 0.90f));
        const float thumbX = start + width * ratio - 5.0f * scale_;
        batch.Draw(white_, thumbX, y - 5.0f * scale_, 10.0f * scale_, 14.0f * scale_,
                   glm::vec4(0.82f, 0.96f, 1.0f, 0.96f));
    }
}

void GameMenu::DrawCentered(gldx::SpriteBatch& batch, std::string_view text,
                            float centerX, float topY, float pixelSize,
                            const glm::vec4& color, bool shadow) const {
    const float x = centerX - gldx::TextRenderer::Measure(font_, text, pixelSize) * 0.5f;
    if (shadow) {
        gldx::TextRenderer::Draw(batch, font_, text, x + scale_, topY + 2.0f * scale_,
                                 pixelSize, glm::vec4(0.0f, 0.0f, 0.0f, 0.55f));
    }
    gldx::TextRenderer::Draw(batch, font_, text, x, topY, pixelSize, color);
}

void GameMenu::DrawRight(gldx::SpriteBatch& batch, std::string_view text,
                         float rightX, float topY, float pixelSize,
                         const glm::vec4& color) const {
    const float x = rightX - gldx::TextRenderer::Measure(font_, text, pixelSize);
    gldx::TextRenderer::Draw(batch, font_, text, x, topY, pixelSize, color);
}

void GameMenu::DrawEntryText(gldx::SpriteBatch& batch, const Entry& entry,
                             bool hovered, bool selected) const {
    const float s = scale_;
    glm::vec4 color = selected || hovered
        ? glm::vec4(0.96f, 0.99f, 1.0f, 1.0f)
        : glm::vec4(0.82f, 0.88f, 0.96f, 0.92f);
    const float pixelSize = (entry.kind == EntryKind::Stepper ? 26.0f : 26.0f) * s;
    const float lineHeight = font_.lineGap() * pixelSize / font_.bakeSize();
    const float top = entry.rect.y + (entry.rect.h - lineHeight) * 0.5f - s;

    if (entry.kind == EntryKind::Section) {
        gldx::TextRenderer::Draw(batch, font_, entry.text, entry.rect.x + 8.0f * s,
                                 entry.rect.y + 8.0f * s, 22.0f * s,
                                 glm::vec4(0.48f, 0.82f, 1.0f, 0.96f));
        return;
    }
    if (entry.kind == EntryKind::TextInput) {
        const float metaSize = 20.0f * s;
        const float metaHeight = font_.lineGap() * metaSize / font_.bakeSize();
        const float metaTop = entry.rect.y + (entry.rect.h - metaHeight) * 0.5f - s;
        gldx::TextRenderer::Draw(batch, font_, entry.caption, entry.captionX,
                                 metaTop, metaSize, color);
        const std::string value = entry.editing ? editText_ + "_" : entry.value;
        DrawRight(batch, value, entry.valueX, metaTop, metaSize, color);
        return;
    }
    if (entry.kind == EntryKind::Slider) {
        const float metaSize = 20.0f * s;
        const float metaHeight = font_.lineGap() * metaSize / font_.bakeSize();
        const float metaTop = entry.rect.y + (entry.rect.h - metaHeight) * 0.5f - s;
        gldx::TextRenderer::Draw(batch, font_, entry.caption, entry.captionX,
                                 metaTop, metaSize, color);
        DrawRight(batch, entry.value, entry.valueX, metaTop, metaSize, color);
        return;
    }
    if (entry.kind == EntryKind::Command) {
        DrawCentered(batch, entry.text, entry.rect.x + entry.rect.w * 0.5f,
                     top, pixelSize, color);
        return;
    }
    if (entry.kind == EntryKind::Toggle) {
        const float metaSize = 20.0f * s;
        const float metaHeight = font_.lineGap() * metaSize / font_.bakeSize();
        const float metaTop = entry.rect.y + (entry.rect.h - metaHeight) * 0.5f - s;
        gldx::TextRenderer::Draw(batch, font_, entry.caption, entry.captionX,
                                 metaTop, metaSize, color);
        if (entry.value == "关闭") color = {0.60f, 0.66f, 0.75f, 0.82f};
        DrawRight(batch, entry.value, entry.valueX, metaTop, metaSize, color);
        return;
    }

    DrawCentered(batch, entry.text, entry.rect.x + entry.rect.w * 0.5f,
                 top, pixelSize, color);
    if (entry.showMeta) {
        const float metaSize = 20.0f * s;
        const float metaHeight = font_.lineGap() * metaSize / font_.bakeSize();
        const float metaTop = entry.rect.y + (entry.rect.h - metaHeight) * 0.5f - s;
        gldx::TextRenderer::Draw(batch, font_, entry.caption, entry.captionX,
                                 metaTop, metaSize, color);
        DrawRight(batch, entry.value, entry.valueX, metaTop, metaSize,
                  glm::vec4(0.77f, 0.91f, 1.0f, 0.96f));
    }
}

void GameMenu::Draw(gldx::RenderFrame& frame, const MenuVisualState& state) {
    visual_ = state;
    if (screen_ == Screen::Playing) return;
    if (frame.fbWidth <= 0 || frame.fbHeight <= 0) return;
    Rebuild(static_cast<float>(frame.fbWidth), static_cast<float>(frame.fbHeight), state);
    if (!initialized_) return;

    const float s = scale_;
    backdropW_ = frame.fbWidth;
    backdropH_ = frame.fbHeight;
    backdropId_ = frame.post ? frame.post->ldrColor().id() : white_.id();
    gldx::SpriteBatch& batch = sprites_;
    batch.Begin(white_, frame.fbWidth, frame.fbHeight);
    batch.Draw(white_, 0.0f, 0.0f, static_cast<float>(frame.fbWidth),
               static_cast<float>(frame.fbHeight),
               glm::vec4(0.012f, 0.022f, 0.048f, 0.72f));

    Rect shadow = panel_;
    shadow.y += 8.0f * s;
    DrawGlass(batch, shadow, glm::vec4(0.05f, 0.09f, 0.16f, 0.58f), 34.0f * s);
    DrawGlass(batch, panel_, glm::vec4(0.54f, 0.70f, 0.91f, 0.82f), 34.0f * s);
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (!entries_[i].visible) continue;
        DrawEntryChrome(batch, entries_[i], hovered_ == static_cast<int>(i),
                        selected_ == i);
    }

    // A restrained focus rail remains visible independently of hover, including
    // after the cursor leaves the window and keyboard navigation takes over.
    if (selected_ < entries_.size() && entries_[selected_].visible) {
        const Rect& r = entries_[selected_].rect;
        batch.Draw(white_, r.x + 9.0f * s, r.y + r.h * 0.5f - 10.0f * s,
                   2.0f * s, 20.0f * s, glm::vec4(0.52f, 0.91f, 1.0f, 0.92f));
    }

    glm::vec4 titleColor{0.94f, 0.98f, 1.0f, 0.98f};
    if (screen_ == Screen::Victory) titleColor = {0.61f, 1.0f, 0.82f, 1.0f};
    if (screen_ == Screen::Defeat) titleColor = {1.0f, 0.61f, 0.65f, 1.0f};
    DrawSettingsScrollbar(batch);
    DrawCentered(batch, title_, panel_.x + panel_.w * 0.5f,
                 panel_.y - 92.0f * s, 52.0f * s, titleColor, true);
    DrawCentered(batch, subtitle_, panel_.x + panel_.w * 0.5f,
                 panel_.y - 49.0f * s, 18.0f * s,
                 glm::vec4(0.65f, 0.78f, 0.91f, 0.88f));

    if (screen_ == Screen::Paused) {
        const std::string stats = "生命 " + std::to_string(state.health)
            + "   /   用时 " + Clock(state.elapsed) + "   /   击杀 "
            + std::to_string(state.kills);
        DrawCentered(batch, stats, panel_.x + panel_.w * 0.5f,
                     panel_.y + 28.0f * s, 18.0f * s,
                     glm::vec4(0.76f, 0.86f, 0.96f, 0.90f));
    } else if (screen_ == Screen::Victory || screen_ == Screen::Defeat) {
        const std::string first = "击杀 " + std::to_string(state.kills)
            + "     经验 " + std::to_string(state.experience)
            + "     生命 " + std::to_string(state.health);
        DrawCentered(batch, first, panel_.x + panel_.w * 0.5f,
                     panel_.y + 24.0f * s, 20.0f * s,
                     glm::vec4(0.85f, 0.93f, 1.0f, 0.96f));
        DrawCentered(batch, "用时 " + Clock(state.elapsed),
                     panel_.x + panel_.w * 0.5f, panel_.y + 46.0f * s,
                     18.0f * s, glm::vec4(0.65f, 0.78f, 0.91f, 0.88f));
    }

    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (!entries_[i].visible) continue;
        DrawEntryText(batch, entries_[i], hovered_ == static_cast<int>(i),
                      selected_ == i);
    }
    batch.End();
}

} // namespace game
