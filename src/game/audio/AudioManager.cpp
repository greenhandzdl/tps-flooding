#include "gldx/gmf.hpp"

#include "game/audio/AudioManager.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <csignal>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace game {
namespace {

enum class PlayerResult { Success, Failure };

std::atomic<unsigned long long> g_stopMarkerCounter{0};

bool TraceEnabled() {
    return std::getenv("GLDX_AUDIO_TRACE") != nullptr;
}

bool FileExists(const std::filesystem::path& path) {
    std::error_code error;
    return std::filesystem::exists(path, error) && !error;
}

bool IsMp3(const std::string& path) {
    std::string extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char character) {
                       return static_cast<char>(std::tolower(character));
                   });
    return extension == ".mp3";
}

const char* PlayerName(const std::string& path) {
#ifdef _WIN32
    return IsMp3(path) ? "wmplayer" : "soundplayer";
#elif defined(__APPLE__)
    (void)path;
    return "afplay";
#else
    return IsMp3(path) ? "mpg123" : "aplay";
#endif
}

std::string MakeStopMarkerPath() {
    std::error_code error;
    std::filesystem::path directory = std::filesystem::temp_directory_path(error);
    if (error) {
        directory = std::filesystem::current_path(error);
        if (error) directory = std::filesystem::path(".");
    }
#ifdef _WIN32
    const auto processId = static_cast<unsigned long long>(GetCurrentProcessId());
#else
    const auto processId = static_cast<unsigned long long>(getpid());
#endif
    const auto serial = g_stopMarkerCounter.fetch_add(1, std::memory_order_relaxed);
    const std::string name = "gldx-audio-" + std::to_string(processId) + "-" +
                             std::to_string(serial) + ".stop";
    return (directory / name).string();
}

void RemoveStopMarker(const std::string& path) {
    if (path.empty()) return;
    std::error_code error;
    std::filesystem::remove(path, error);
}

void SignalStop(const std::string& path) {
    if (path.empty()) return;
    std::ofstream marker(path, std::ios::trunc);
    if (!marker) {
        std::fprintf(stderr,
                     "[audio] event=error role=stop file=%s reason=marker_create_failed\n",
                     path.c_str());
        return;
    }
    marker << "stop\n";
}

void LogPlayback(const char* role, const std::string& name, const std::string& path) {
    std::fprintf(stderr, "[audio] event=play role=%s name=%s file=%s player=%s\n",
                 role, name.c_str(), path.c_str(), PlayerName(path));
}

void LogPlaybackDetail(const char* role, const std::string& name, const std::string& path,
                       float volume, const std::string& stopMarker) {
    if (!TraceEnabled()) return;
    std::fprintf(stderr,
                 "[audio] event=detail role=%s name=%s file=%s volume=%.3f stop_marker=%s\n",
                 role, name.c_str(), path.c_str(), volume, stopMarker.c_str());
}

void LogPlaybackFailure(const char* role, const std::string& path) {
    std::fprintf(stderr,
                 "[audio] event=error role=%s file=%s player=%s reason=player_failed\n",
                 role, path.c_str(), PlayerName(path));
}

#ifdef _WIN32

const char* kPowerShellScript = R"PS(
$ErrorActionPreference = 'Stop'
$file = [string]$env:GLDX_AUDIO_FILE
$volumeText = [string]$env:GLDX_AUDIO_VOLUME
$stopFile = [string]$env:GLDX_AUDIO_STOP_FILE
$errorFile = [string]$env:GLDX_AUDIO_ERROR_FILE
$extension = [System.IO.Path]::GetExtension($file).ToLowerInvariant()
$playerName = if ($extension -eq '.mp3') { 'wmplayer' } else { 'soundplayer' }
$volume = 0.0
try {
    [void][double]::TryParse($volumeText,
        [Globalization.NumberStyles]::Float,
        [Globalization.CultureInfo]::InvariantCulture,
        [ref]$volume)
    if ($volume -lt 0.0) { $volume = 0.0 }
    if ($volume -gt 1.0) { $volume = 1.0 }
    if ([string]::IsNullOrWhiteSpace($file)) {
        throw 'empty audio file path'
    }
    if ([string]::IsNullOrWhiteSpace($stopFile)) {
        throw 'empty stop marker path'
    }
    if (Test-Path -LiteralPath $stopFile) { exit 0 }

    if ($extension -eq '.mp3') {
        $player = New-Object -ComObject WMPlayer.OCX
        $player.settings.volume = [int][Math]::Round($volume * 100.0)
        $player.URL = $file
        $player.controls.play()

        $startDeadline = [DateTime]::UtcNow.AddSeconds(10.0)
        while ([int]$player.playState -ne 3) {
            if (Test-Path -LiteralPath $stopFile) { break }
            if ([DateTime]::UtcNow -ge $startDeadline) {
                throw 'wmplayer did not enter the playing state'
            }
            Start-Sleep -Milliseconds 100
        }

        if ((-not (Test-Path -LiteralPath $stopFile)) -and ([int]$player.playState -eq 3)) {
            while ([int]$player.playState -eq 3) {
                if (Test-Path -LiteralPath $stopFile) { break }
                Start-Sleep -Milliseconds 100
            }
        }
        if ([int]$player.playState -eq 3) { $player.controls.stop() }
    } else {
        $player = New-Object -TypeName System.Media.SoundPlayer -ArgumentList $file
        $player.Load()
        $player.Play()

        $startDeadline = [DateTime]::UtcNow.AddSeconds(10.0)
        while (-not $player.IsPlayCompleted) {
            if (Test-Path -LiteralPath $stopFile) { break }
            if ([DateTime]::UtcNow -ge $startDeadline) {
                throw 'soundplayer did not enter the playing state'
            }
            Start-Sleep -Milliseconds 100
        }

        if (-not (Test-Path -LiteralPath $stopFile)) {
            while (-not $player.IsPlayCompleted) {
                if (Test-Path -LiteralPath $stopFile) { break }
                Start-Sleep -Milliseconds 100
            }
        }
        $player.Stop()
    }
    exit 0
} catch {
    if (Test-Path -LiteralPath $stopFile) { exit 0 }
    $message = [string]$_.Exception.Message
    $message = $message -replace '[\r\n]+', ' '
    $line = "[audio-win] player=$playerName file=$file reason=$message"
    try {
        if (-not [string]::IsNullOrWhiteSpace($errorFile)) {
            [IO.File]::WriteAllText($errorFile, $message, [Text.Encoding]::UTF8)
        }
    } catch {
    }
    try {
        [Console]::Error.WriteLine($line)
    } catch {
    }
    exit 1
}
)PS";

std::string Base64Encode(const std::string& bytes) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string encoded;
    encoded.reserve(((bytes.size() + 2) / 3) * 4);
    unsigned int buffer = 0;
    int bits = 0;
    for (const unsigned char byte : bytes) {
        buffer = (buffer << 8U) | byte;
        bits += 8;
        while (bits >= 6) {
            bits -= 6;
            encoded.push_back(kAlphabet[(buffer >> bits) & 0x3FU]);
        }
    }
    if (bits > 0) {
        encoded.push_back(kAlphabet[(buffer << (6 - bits)) & 0x3FU]);
    }
    while (encoded.size() % 4 != 0) encoded.push_back('=');
    return encoded;
}

std::string EncodePowerShellCommand(const char* script) {
    std::string utf16;
    utf16.reserve(std::strlen(script) * 2);
    for (const char* cursor = script; *cursor != '\0'; ++cursor) {
        utf16.push_back(*cursor);
        utf16.push_back('\0');
    }
    return Base64Encode(utf16);
}

std::wstring AsciiWide(const std::string& text) {
    std::wstring wide;
    wide.reserve(text.size());
    for (const unsigned char character : text) {
        wide.push_back(static_cast<wchar_t>(character));
    }
    return wide;
}

std::wstring WindowsEnvironmentBlock(const std::string& file, const std::string& volume,
                                     const std::string& stopMarker,
                                     const std::string& errorFile) {
    std::vector<std::wstring> entries;
    LPWCH inherited = GetEnvironmentStringsW();
    if (inherited != nullptr) {
        const wchar_t* cursor = inherited;
        while (*cursor != L'\0') {
            const wchar_t* end = cursor;
            while (*end != L'\0') ++end;
            entries.emplace_back(cursor, end);
            cursor = end + 1;
        }
        FreeEnvironmentStringsW(inherited);
    }

    const auto hasName = [](const std::wstring& entry, const wchar_t* name) {
        const std::size_t separator = entry.find(L'=');
        if (separator == std::wstring::npos || separator == 0) return false;
        const std::wstring entryName = entry.substr(0, separator);
        return CompareStringOrdinal(entryName.c_str(), -1, name, -1, TRUE) == CSTR_EQUAL;
    };
    const auto removeName = [&](const wchar_t* name) {
        entries.erase(std::remove_if(entries.begin(), entries.end(),
                                     [&](const std::wstring& entry) {
                                         return hasName(entry, name);
                                     }),
                      entries.end());
    };

    removeName(L"GLDX_AUDIO_FILE");
    removeName(L"GLDX_AUDIO_VOLUME");
    removeName(L"GLDX_AUDIO_STOP_FILE");
    removeName(L"GLDX_AUDIO_ERROR_FILE");

    entries.emplace_back(L"GLDX_AUDIO_FILE=" + std::filesystem::path(file).wstring());
    entries.emplace_back(L"GLDX_AUDIO_VOLUME=" + AsciiWide(volume));
    entries.emplace_back(L"GLDX_AUDIO_STOP_FILE=" + std::filesystem::path(stopMarker).wstring());
    entries.emplace_back(L"GLDX_AUDIO_ERROR_FILE=" + std::filesystem::path(errorFile).wstring());

    const auto environmentName = [](const std::wstring& entry) {
        std::size_t separator = entry.find(L'=');
        if (separator != std::wstring::npos && separator > 0 &&
            entry.compare(0, separator, L"=", 1) == 0) {
            separator = entry.find(L'=', 1);
        }
        return entry.substr(0, separator);
    };
    std::sort(entries.begin(), entries.end(),
              [&](const std::wstring& left, const std::wstring& right) {
                  return CompareStringOrdinal(environmentName(left).c_str(), -1,
                                              environmentName(right).c_str(), -1,
                                              TRUE) == CSTR_LESS_THAN;
              });

    std::wstring block;
    for (const std::wstring& entry : entries) {
        block.append(entry);
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

std::string ReadErrorMessage(const std::string& path) {
    const HANDLE file = CreateFileW(std::filesystem::path(path).c_str(), GENERIC_READ,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                   OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    std::string message;
    if (file != INVALID_HANDLE_VALUE) {
        char buffer[4096]{};
        DWORD bytesRead = 0;
        if (ReadFile(file, buffer, static_cast<DWORD>(sizeof(buffer) - 1), &bytesRead,
                     nullptr)) {
            message.assign(buffer, bytesRead);
        }
        CloseHandle(file);
    }
    if (message.size() >= 3 &&
        static_cast<unsigned char>(message[0]) == 0xEFU &&
        static_cast<unsigned char>(message[1]) == 0xBBU &&
        static_cast<unsigned char>(message[2]) == 0xBFU) {
        message.erase(0, 3);
    }
    std::replace(message.begin(), message.end(), '\r', ' ');
    std::replace(message.begin(), message.end(), '\n', ' ');
    return message;
}

void LogWindowsPlayerError(const std::string& path, const std::string& error) {
    std::fprintf(stderr, "[audio-win] player=%s file=%s reason=%s\n",
                 PlayerName(path), path.c_str(), error.c_str());
}

PlayerResult RunWindowsPlayer(const std::string& path, float volume,
                              const std::string& stopMarker) {
    const std::string errorFile = stopMarker + ".error";
    RemoveStopMarker(errorFile);

    std::ostringstream volumeStream;
    volumeStream.imbue(std::locale::classic());
    volumeStream << std::fixed << std::setprecision(6) << volume;
    const std::string volumeText = volumeStream.str();

    const std::string encodedScript = EncodePowerShellCommand(kPowerShellScript);
    std::wstring command = L"powershell.exe -NoProfile -NonInteractive "
                           L"-ExecutionPolicy Bypass -EncodedCommand ";
    command += AsciiWide(encodedScript);

    std::wstring environment = WindowsEnvironmentBlock(path, volumeText, stopMarker,
                                                        errorFile);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const BOOL created = CreateProcessW(
        nullptr, command.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, environment.data(), nullptr,
        &startup, &process);
    if (!created) {
        LogWindowsPlayerError(path, "create_process_failed");
        return PlayerResult::Failure;
    }

    (void)WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exitCode = 1;
    (void)GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    if (exitCode == 0) {
        RemoveStopMarker(errorFile);
        return PlayerResult::Success;
    }

    std::string error = ReadErrorMessage(errorFile);
    if (error.empty()) error = "exit_code_" + std::to_string(exitCode);
    LogWindowsPlayerError(path, error);
    RemoveStopMarker(errorFile);
    return PlayerResult::Failure;
}

#endif

PlayerResult RunPlayer(const std::string& path, float volume,
                       std::atomic<bool>& stop, std::atomic<int>& pidSlot,
                       const std::string& stopMarker) {
#ifdef _WIN32
    (void)stop;
    (void)pidSlot;
    return RunWindowsPlayer(path, volume, stopMarker);
#else
    (void)stopMarker;
    const pid_t pid = fork();
    if (pid == 0) {
        // The system players print a long ALSA/JACK probe report when no
        // sound device exists. Our own structured line reports the failure,
        // so keep the child quiet to avoid flooding the logs.
        if (std::FILE* sink = std::freopen("/dev/null", "w", stderr)) {
            (void)sink;
        }
        // The child must not keep the parent's stdout pipe open either: a
        // player that retries forever would otherwise stall a CI step that
        // waits for EOF on that pipe.
        if (std::FILE* sink = std::freopen("/dev/null", "w", stdout)) {
            (void)sink;
        }
#ifdef __APPLE__
        char level[16];
        std::snprintf(level, sizeof(level), "%.3f", volume);
        execlp("afplay", "afplay", "-v", level, path.c_str(),
               static_cast<char*>(nullptr));
#else
        // aplay only understands PCM/WAV; MP3 needs mpg123. Pick by
        // extension so the user-supplied MP3 tracks really play on Linux.
        if (IsMp3(path)) {
            execlp("mpg123", "mpg123", "-q", path.c_str(), static_cast<char*>(nullptr));
        } else {
            execlp("aplay", "aplay", "-q", path.c_str(), static_cast<char*>(nullptr));
        }
#endif
        _exit(127);
    }
    if (pid < 0) return PlayerResult::Failure;
    pidSlot.store(pid);
    int status = 0;
    for (;;) {
        const pid_t result = waitpid(pid, &status, WNOHANG);
        if (result == pid) break;
        if (result < 0) return PlayerResult::Failure;
        if (stop.load()) {
            kill(pid, SIGTERM);
            waitpid(pid, &status, 0);
            pidSlot.store(-1);
            return PlayerResult::Success;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
    pidSlot.store(-1);
    // StopMusic intentionally terminates the child; a signal in that path is a
    // clean state transition, not a playback failure.
    if (stop.load()) return PlayerResult::Success;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? PlayerResult::Success
                                                         : PlayerResult::Failure;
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

    const char* requiredWav[] = {"menu_ambient.wav", "island_ambient.wav", "ui_click.wav",
                                 "attack.wav", "hit.wav", "hurt.wav", "enemy_down.wav",
                                 "victory.wav", "defeat.wav", "water_ambient.wav",
                                 "splash_enter.wav", "splash_exit.wav", "swim_stroke.wav",
                                 "slash.wav"};
    for (const char* file : requiredWav) {
        if (!FileExists(std::filesystem::path(root_) / file)) {
            std::fprintf(stderr,
                         "[audio] event=warning role=asset file=%s/%s reason=missing\n",
                         root_.c_str(), file);
        }
    }

    const char* musicMp3[] = {"bg.mp3", "rain.mp3", "snow.mp3", "wind.mp3"};
    const char* musicWav[] = {"menu_ambient.wav", "island_ambient.wav", "water_ambient.wav"};
    const char* sfxWav[] = {"ui_click.wav", "attack.wav", "hit.wav", "hurt.wav",
                            "enemy_down.wav", "victory.wav", "defeat.wav",
                            "splash_enter.wav", "splash_exit.wav", "swim_stroke.wav",
                            "slash.wav"};
    const char* sfxMp3[] = {"attack.mp3", "hurt.mp3"};

    bool hasMusic = false;
    for (const char* file : musicWav) {
        hasMusic = hasMusic || FileExists(std::filesystem::path(root_) / file);
    }
    for (const char* file : musicMp3) {
        const std::filesystem::path path = std::filesystem::path("src/assets/fx") / file;
        hasMusic = hasMusic || FileExists(path);
        if (!FileExists(path)) {
            std::fprintf(stderr,
                         "[audio] event=warning role=music file=%s reason=missing\n",
                         path.string().c_str());
        }
    }

    bool hasSfx = false;
    for (const char* file : sfxWav) {
        hasSfx = hasSfx || FileExists(std::filesystem::path(root_) / file);
    }
    for (const char* file : sfxMp3) {
        hasSfx = hasSfx || FileExists(std::filesystem::path("src/assets/fx") / file);
    }

    const bool enabled = hasMusic || hasSfx;
    available_.store(enabled);
    musicEnabled_.store(hasMusic);
    if (!enabled) {
        std::fprintf(stderr,
                     "[audio] event=error role=init reason=no_playable_assets\n");
    } else if (TraceEnabled()) {
        std::fprintf(stderr,
                     "[audio] event=init status=enabled music=%s sfx=%s\n",
                     hasMusic ? "yes" : "no", hasSfx ? "yes" : "no");
    }
    return enabled;
}

void AudioManager::StartMusic(std::string_view track) {
    if (!available_.load() || !musicEnabled_.load() ||
        (track != "menu" && track != "island" && track != "water" && track != "rain" &&
         track != "snow" && track != "wind")) {
        return;
    }
    if (musicActive_.load() && musicTrack_ == track) return;
    StopMusic();

    std::string path;
    if (track == "rain" || track == "snow" || track == "wind") {
        path = "src/assets/fx/" + std::string(track) + ".mp3";
    } else if (track == "water") {
        path = root_ + "/water_ambient.wav";
    } else if (FileExists("src/assets/fx/bg.mp3")) {
        path = "src/assets/fx/bg.mp3";
    } else {
        path = root_ + "/" + std::string(track) + "_ambient.wav";
    }

    if (!FileExists(path)) {
        std::fprintf(stderr,
                     "[audio] event=error role=music file=%s reason=missing_file\n",
                     path.c_str());
        return;
    }

    musicTrack_ = std::string(track);
    {
        std::lock_guard lock(mutex_);
        if (musicFailedTrack_ != musicTrack_) musicFailed_.store(false);
    }
    if (musicFailed_.load()) return;
    stopMusic_.store(false);
    musicActive_.store(true);
    musicStopFile_ = MakeStopMarkerPath();
    RemoveStopMarker(musicStopFile_);
    LogPlayback("music", musicTrack_, path);
    LogPlaybackDetail("music", musicTrack_, path, master_.load() * music_.load(),
                      musicStopFile_);

    musicThread_ = std::thread([this, path, stopFile = musicStopFile_] {
        while (!stopMusic_.load()) {
            const PlayerResult result =
                RunPlayer(path, master_.load() * music_.load(), stopMusic_, musicPid_,
                          stopFile);
            if (result != PlayerResult::Success) {
#ifdef _WIN32
                if (IsMp3(path)) {
                    musicEnabled_.store(false);
                    std::fprintf(stderr,
                                 "[audio-win] fallback role=music player=wmplayer "
                                 "file=%s reason=playback_failed\n",
                                 path.c_str());
                } else {
                    LogPlaybackFailure("music", path);
                }
#else
                LogPlaybackFailure("music", path);
#endif
                // One failed attempt is terminal for this track. The frame loop
                // calls StartMusic every frame, and a runner or machine without
                // a sound device would otherwise spawn a player per frame.
                musicFailed_.store(true);
                musicEnabled_.store(false);
                std::lock_guard lock(mutex_);
                musicFailedTrack_ = musicTrack_;
                break;
            }
        }
        musicActive_.store(false);
    });
}

void AudioManager::StopMusic() {
    stopMusic_.store(true);
    SignalStop(musicStopFile_);
#ifndef _WIN32
    if (const int pid = musicPid_.load(); pid > 0) kill(pid, SIGTERM);
#endif
    if (musicThread_.joinable()) musicThread_.join();
    musicActive_.store(false);
    musicTrack_.clear();
    RemoveStopMarker(musicStopFile_);
    musicStopFile_.clear();
}

void AudioManager::Play(Sound sound) {
    if (!available_.load() || master_.load() * sfx_.load() <= 0.0f) return;

    std::string path = root_ + "/" + SoundName(sound) + ".wav";
    if (sound == Sound::Attack && FileExists("src/assets/fx/attack.mp3")) {
        path = "src/assets/fx/attack.mp3";
    } else if (sound == Sound::Hurt && FileExists("src/assets/fx/hurt.mp3")) {
        path = "src/assets/fx/hurt.mp3";
    }
    if (!FileExists(path)) {
        std::fprintf(stderr,
                     "[audio] event=error role=sfx sound=%s file=%s reason=missing_file\n",
                     SoundName(sound), path.c_str());
        return;
    }

    std::lock_guard lock(mutex_);
    for (auto it = sfxTracks_.begin(); it != sfxTracks_.end();) {
        if ((*it)->done.load()) {
            if ((*it)->thread.joinable()) (*it)->thread.join();
            RemoveStopMarker((*it)->stopFile);
            it = sfxTracks_.erase(it);
        } else {
            ++it;
        }
    }
    if (sfxTracks_.size() >= 8) {
        std::fprintf(stderr,
                     "[audio] event=warning role=sfx sound=%s reason=track_limit\n",
                     SoundName(sound));
        return;
    }

    auto track = std::make_shared<SfxTrack>();
    track->stopFile = MakeStopMarkerPath();
    RemoveStopMarker(track->stopFile);
    LogPlayback("sfx", SoundName(sound), path);
    LogPlaybackDetail("sfx", SoundName(sound), path, master_.load() * sfx_.load(),
                      track->stopFile);
    track->thread = std::thread([this, track, path] {
        auto stop = std::atomic<bool>{false};
        auto pid = std::atomic<int>{-1};
        const PlayerResult result =
            RunPlayer(path, master_.load() * sfx_.load(), stop, pid, track->stopFile);
        if (result != PlayerResult::Success) {
#ifdef _WIN32
            if (IsMp3(path)) {
                musicEnabled_.store(false);
                std::fprintf(stderr,
                             "[audio-win] fallback role=sfx player=wmplayer "
                             "file=%s reason=playback_failed\n",
                             path.c_str());
            } else {
                LogPlaybackFailure("sfx", path);
            }
#else
            LogPlaybackFailure("sfx", path);
#endif
        }
        RemoveStopMarker(track->stopFile);
        track->done.store(true);
    });
    sfxTracks_.push_back(std::move(track));
}

void AudioManager::SetMasterVolume(float value) {
    master_ = std::clamp(value, 0.0f, 1.0f);
    if (musicActive_.load()) {
        const std::string track = musicTrack_;
        StopMusic();
        StartMusic(track);
    }
}

void AudioManager::SetMusicVolume(float value) {
    music_ = std::clamp(value, 0.0f, 1.0f);
    if (musicActive_.load()) {
        const std::string track = musicTrack_;
        StopMusic();
        StartMusic(track);
    }
}

void AudioManager::SetSfxVolume(float value) { sfx_ = std::clamp(value, 0.0f, 1.0f); }

void AudioManager::Shutdown() {
    available_.store(false);
    musicEnabled_.store(false);
    StopMusic();
    std::lock_guard lock(mutex_);
    for (auto& track : sfxTracks_) SignalStop(track->stopFile);
    for (auto& track : sfxTracks_) {
        if (track->thread.joinable()) track->thread.join();
        RemoveStopMarker(track->stopFile);
    }
    sfxTracks_.clear();
}

} // namespace game
