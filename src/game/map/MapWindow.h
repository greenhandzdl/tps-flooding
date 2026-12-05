#pragma once

namespace game {

class Character;
class World;
class ZombieManager;

class MapWindow {
public:
    struct Callbacks {
        std::function<void(glm::vec2)> onTeleport;
        std::function<void()> onClose;
    };

    MapWindow(const World& world, const Character& player,
              const ZombieManager& zombies, Callbacks callbacks);
    ~MapWindow();

    bool ActivateAnchor(int index);
    bool ClickAt(glm::vec2 logicalPosition);
    void Focus();
    [[nodiscard]] bool CaptureScreenshot(const std::string& path) const;

    MapWindow(const MapWindow&) = delete;
    MapWindow& operator=(const MapWindow&) = delete;

private:
    struct Anchor {
        glm::vec2 position{0.0f};
        int index = 0;
    };

    void InitGL();
    void GenerateAnchors();
    void Render(gldx::win::FrameInfo& info);
    [[nodiscard]] glm::vec2 ToMap(glm::vec2 world) const;
    [[nodiscard]] int AnchorAtCursor() const;

    const World& world_;
    const Character& player_;
    const ZombieManager& zombies_;
    gldx::win::Window window_;
    Callbacks callbacks_;
    gldx::SpriteBatch sprites_;
    gldx::Font font_;
    gldx::Texture2D white_;
    std::vector<Anchor> anchors_;
    glm::vec2 cursor_{0.0f};
    int hoveredAnchor_ = -1;
    int fbWidth_ = 900;
    int fbHeight_ = 700;
    float radius_ = 96.0f;
};

} // namespace game
