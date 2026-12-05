#pragma once

namespace game {

enum class Sound { UiClick, Attack, Hit, Hurt, EnemyDown, Victory, Defeat,
    SplashEnter, SplashExit, SwimStroke };

class AudioManager {
public:
    AudioManager() = default;
    ~AudioManager();
    AudioManager(const AudioManager&) = delete;
    AudioManager& operator=(const AudioManager&) = delete;

    bool Init(const std::string& root = "assets/audio");
    void StartMusic(std::string_view track);
    void StopMusic();
    void Play(Sound sound);
    void SetMasterVolume(float value);
    void SetMusicVolume(float value);
    void SetSfxVolume(float value);
    [[nodiscard]] float masterVolume() const noexcept { return master_.load(); }
    [[nodiscard]] float musicVolume() const noexcept { return music_.load(); }
    [[nodiscard]] float sfxVolume() const noexcept { return sfx_.load(); }
    void Shutdown();

private:
    struct SfxTrack {
        std::thread thread;
        std::atomic_bool done{false};
        std::string stopFile;
    };

    std::string root_;
    std::string musicTrack_;
    std::string musicStopFile_;
    std::atomic<bool> available_{false};
    std::atomic<bool> musicEnabled_{false};
    std::atomic<bool> musicActive_{false};
    std::atomic<bool> musicFailed_{false};
    std::string musicFailedTrack_;
    std::atomic<bool> stopMusic_{false};
    std::atomic<int> musicPid_{-1};
    std::thread musicThread_;
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<SfxTrack>> sfxTracks_;
    std::atomic<float> master_{0.85f};
    std::atomic<float> music_{0.38f};
    std::atomic<float> sfx_{0.72f};
};

} // namespace game
