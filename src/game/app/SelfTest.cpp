#include "gldx/gmf.hpp"

#include "gldx/core/Platform.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include <glm/glm.hpp>

import gldx;
import gldxwin;

#include "game/app/KeyBindings.h"
#include "game/app/SelfTest.h"
#include "game/world/Terrain.h"
#include "game/world/World.h"

namespace game {
namespace {

int Failures = 0;

void Check(bool condition, const char* name, const std::string& detail) {
    if (condition) {
        std::printf("[selftest] PASS %-28s %s\n", name, detail.c_str());
    } else {
        std::printf("[selftest] FAIL %-28s %s\n", name, detail.c_str());
        ++Failures;
    }
}

bool Exists(const std::filesystem::path& path) {
    return std::filesystem::exists(path);
}

} // namespace

int RunSelfTest(const char* modelPath) {
    std::printf("[selftest] begin platform-self-test\n");

    const std::filesystem::path model(modelPath ? modelPath : "");
    Check(Exists(model), "model-present", model.string());

    const std::filesystem::path skybox("src/assets/skybox");
    Check(Exists(skybox), "skybox-directory", skybox.string());
    Check(Exists(skybox / "卡通动漫天空盒三渲二HDRI贴图Skybox 03_爱给网_aigei_com.png"),
          "skybox-day", "Skybox 03");
    Check(Exists(skybox / "卡通动漫天空盒三渲二HDRI贴图Skybox 05b_爱给网_aigei_com.png"),
          "skybox-sunset", "Skybox 05b");
    Check(Exists(skybox / "卡通动漫天空盒三渲二HDRI贴图Skybox 09_爱给网_aigei_com.png"),
          "skybox-night", "Skybox 09");

    const std::filesystem::path fx("src/assets/fx");
    Check(Exists(fx / "rain.png"), "weather-rain-texture", "rain.png");
    Check(Exists(fx / "snow.png"), "weather-snow-texture", "snow.png");
    Check(Exists(fx / "bg.mp3"), "music-bg", "bg.mp3");

    const std::filesystem::path audio("assets/audio");
    int wavCount = 0;
    for (const auto& entry : std::filesystem::directory_iterator(audio)) {
        if (entry.is_regular_file() && entry.path().extension() == ".wav") ++wavCount;
    }
    Check(wavCount >= 1, "audio-directory", std::to_string(wavCount) + " wav files");

    // Continuous terrain must be finite and deterministic far from the origin.
    Terrain terrain;
    terrain.Generate(1337);
    bool finite = true;
    bool deterministic = true;
    for (int i = 0; i < 64; ++i) {
        const float x = static_cast<float>(i) * 97.0f - 2000.0f;
        const float z = static_cast<float>(i) * -53.0f + 1500.0f;
        const float h = terrain.HeightAt(x, z);
        const glm::vec3 n = terrain.NormalAt(x, z);
        finite = finite && std::isfinite(h) && std::isfinite(n.x)
              && std::isfinite(n.y) && std::isfinite(n.z);
        deterministic = deterministic && std::abs(h - terrain.HeightAt(x, z)) < 1.0e-6f;
    }
    Check(finite, "terrain-finite-far", "64 distant samples");
    Check(deterministic, "terrain-deterministic", "same coordinates match");
    Check(terrain.Inside(1.0e6f, -1.0e6f), "terrain-unbounded", "infinite world");

    // Spawn selection must always return dry land.
    World world;
    bool spawnOk = true;
    float spawnY = 0.0f;
    for (int i = 0; i < 32; ++i) {
        const glm::vec2 preferred(static_cast<float>(i) * 37.0f - 500.0f,
                                 static_cast<float>(i) * -29.0f + 400.0f);
        const glm::vec3 spawn = world.FindSafeSpawn(preferred, 0.34f);
        spawnOk = spawnOk && std::isfinite(spawn.y) && spawn.y > Terrain::kWaterLevel;
        spawnY = spawn.y;
    }
    Check(spawnOk, "safe-spawn", "32 candidate points");

    // Key bindings must remain complete and unique enough to drive gameplay.
    KeyBindings bindings;
    bool bindOk = true;
    for (int i = 0; i < static_cast<int>(BindAction::Count); ++i) {
        bindOk = bindOk && KeyName(bindings[static_cast<BindAction>(i)])[0] != 'U';
    }
    Check(bindOk, "key-bindings", std::to_string(static_cast<int>(BindAction::Count)) + " actions");
    Check(static_cast<int>(CandidateKeys().size()) >= 40, "key-candidates",
          std::to_string(CandidateKeys().size()) + " keys");

    if (Failures == 0) {
        std::printf("[selftest] result OK spawnY=%.2f\n", spawnY);
        return 0;
    }
    std::printf("[selftest] result FAILED failures=%d\n", Failures);
    return 1;
}

} // namespace game
