#include "gldx/gmf.hpp"

#include "game/audio/AudioManager.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#ifndef _WIN32
#include <csignal>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace game {
namespace {

std::atomic<bool> g_warned{false};

void WarnOnce(const char* message) {
    if (!g_warned.exchange(true)) std::fprintf(stderr, "[audio] %s\n", message);
}

int RunPlayer(const std::string& path, float volume,
              std::atomic<bool>& stop, std::atomic<int>& pidSlot) {
#ifndef _WIN32
    const pid_t pid = fork();
    if (pid == 0) {
#ifdef __APPLE__
        char level[16];
        std::snprintf(level, sizeof(level), "%.3f", volume);
        execlp("afplay", "afplay", "-v", level, path.c_str(),
               static_cast<char*>(nullptr));
#else
        execlp("aplay", "aplay", "-q", path.c_str(), static_cast<char*>(nullptr));
#endif
        _exit(127);
    }
    if (pid < 0) return -1;
    pidSlot.store(pid);
    int status = 0;
    for (;;) {
        const pid_t result = waitpid(pid, &status, WNOHANG);
        if (result == pid) break;
        if (result < 0) return -1;
        if (stop.load()) {
            kill(pid, SIGTERM);
            waitpid(pid, &status, 0);
            pidSlot.store(-1);
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
    pidSlot.store(-1);
    // StopMusic intentionally terminates the child; a signal in that path is a
    // clean state transition, not a playback failure.
    if (stop.load()) return 0;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
    std::string quoted = path;
    size_t pos = 0;
    while ((pos = quoted.find('\'', pos)) != std::string::npos) {
        quoted.insert(pos, 1, '\'');
        pos += 2;
    }
    const std::string command = "powershell -NoProfile -Command \"(New-Object Media.SoundPlayer '\"" + quoted + "\"').PlaySync()\"";
    const int result = std::system(command.c_str());
    pidSlot.store(-1);
    return result;
#endif
}

const char* SoundName(Sound sound) {
    switch (sound) {
        case Sound::UiClick: return "ui_click";
        case Sound::Hit: return "hit";
        case Sound::Hurt: return "hurt";
        case Sound::EnemyDown: return "enemy_down";
        case Sound::Victory: return "victory";
        case Sound::Defeat: return "defeat";
        case Sound::SplashEnter: return "splash_enter";
        case Sound::SplashExit: return "splash_exit";
        case Sound::SwimStroke: return "swim_stroke";
        case Sound::Attack: return "slash";
        default: return "ui_click";
    }
}

} // namespace

AudioManager::~AudioManager() { Shutdown(); }

bool AudioManager::Init(const std::string& root) {
    root_ = root;
    const char* required[] = {"menu_ambient.wav", "island_ambient.wav", "ui_click.wav",
                              "attack.wav", "hit.wav", "hurt.wav", "enemy_down.wav",
                              "victory.wav", "defeat.wav", "water_ambient.wav",
                              "splash_enter.wav", "splash_exit.wav", "swim_stroke.wav",
                              "slash.wav"};
    for (const char* file : required) {
        if (!std::filesystem::exists(std::filesystem::path(root_) / file)) {
            std::fprintf(stderr, "[audio] missing %s/%s; audio disabled\n", root_.c_str(), file);
            available_ = false;
            return false;
        }
    }
    available_ = true;
    return true;
}

void AudioManager::StartMusic(std::string_view track) {
    if (!available_ || (track != "menu" && track != "island" && track != "water"
        && track != "rain" && track != "snow" && track != "wind")) return;
    if (musicActive_ && musicTrack_ == track) return;
    StopMusic();
    musicTrack_ = std::string(track);
    if (std::getenv("GLDX_AUDIO_TRACE"))
        std::fprintf(stderr, "[audio] music %s\n", musicTrack_.c_str());
    stopMusic_ = false;
    musicActive_ = true;
    std::string path;
    if (musicTrack_ == "rain" || musicTrack_ == "snow" || musicTrack_ == "wind") {
        path = "src/assets/fx/" + musicTrack_ + ".mp3";
    } else if (musicTrack_ == "water") {
        path = root_ + "/water_ambient.wav";
    } else if (std::filesystem::exists("src/assets/fx/bg.mp3")) {
        path = "src/assets/fx/bg.mp3";
    } else {
        path = root_ + "/" + musicTrack_ + "_ambient.wav";
    }
    if (std::getenv("GLDX_AUDIO_TRACE"))
        std::fprintf(stderr, "[audio] music file %s\n", path.c_str());
    musicThread_ = std::thread([this, path] {
        while (!stopMusic_) {
            const int result = RunPlayer(path, master_.load() * music_.load(), stopMusic_, musicPid_);
            if (result != 0) {
                WarnOnce("system music player failed; music stopped");
                break;
            }
        }
        musicActive_ = false;
    });
}

void AudioManager::StopMusic() {
    stopMusic_ = true;
#ifndef _WIN32
    if (const int pid = musicPid_.load(); pid > 0) kill(pid, SIGTERM);
#endif
    if (musicThread_.joinable()) musicThread_.join();
    musicActive_ = false;
    musicTrack_.clear();
}

void AudioManager::Play(Sound sound) {
    if (!available_ || master_.load() * sfx_.load() <= 0.0f) return;
    std::lock_guard lock(mutex_);
    for (auto it = sfxTracks_.begin(); it != sfxTracks_.end();) {
        if ((*it)->done.load()) {
            if ((*it)->thread.joinable()) (*it)->thread.join();
            it = sfxTracks_.erase(it);
        } else {
            ++it;
        }
    }
    if (sfxTracks_.size() >= 8) return;
    auto track = std::make_shared<SfxTrack>();
    std::string path = root_ + "/" + SoundName(sound) + ".wav";
    if (sound == Sound::Attack && std::filesystem::exists("src/assets/fx/attack.mp3"))
        path = "src/assets/fx/attack.mp3";
    else if (sound == Sound::Hurt && std::filesystem::exists("src/assets/fx/hurt.mp3"))
        path = "src/assets/fx/hurt.mp3";
    if (std::getenv("GLDX_AUDIO_TRACE"))
        std::fprintf(stderr, "[audio] sfx %s\n", SoundName(sound));
    track->thread = std::thread([this, track, path] {
        auto stop = std::atomic<bool>{false};
        auto pid = std::atomic<int>{-1};
        RunPlayer(path, master_.load() * sfx_.load(), stop, pid);
        track->done = true;
    });
    sfxTracks_.push_back(std::move(track));
}

void AudioManager::SetMasterVolume(float value) {
    master_ = std::clamp(value, 0.0f, 1.0f);
    if (musicActive_) {
        const std::string track = musicTrack_;
        StopMusic();
        StartMusic(track);
    }
}
void AudioManager::SetMusicVolume(float value) {
    music_ = std::clamp(value, 0.0f, 1.0f);
    if (musicActive_) {
        const std::string track = musicTrack_;
        StopMusic();
        StartMusic(track);
    }
}
void AudioManager::SetSfxVolume(float value) { sfx_ = std::clamp(value, 0.0f, 1.0f); }

void AudioManager::Shutdown() {
    available_ = false;
    StopMusic();
    std::lock_guard lock(mutex_);
    for (auto& track : sfxTracks_)
        if (track->thread.joinable()) track->thread.join();
    sfxTracks_.clear();
}

} // namespace game
