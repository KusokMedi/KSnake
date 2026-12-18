// Юнит-тесты звуковой подсистемы KSnake.
// Требует SDL2 и собранные WAV в assets/sounds; запускать из корня репозитория.
// Сборка и запуск: см. docs/TESTING.md (раздел 3).
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <SDL.h>

#include "../src/audio.h"

using namespace ks;

namespace {

int g_pass = 0;
int g_fail = 0;
std::vector<std::string> g_failed;

void check(bool ok, const std::string& what) {
    if (ok) {
        ++g_pass;
    } else {
        ++g_fail;
        g_failed.push_back(what);
        std::printf("FAIL: %s\n", what.c_str());
    }
}

}  // namespace

int main() {
    if (!std::getenv("SDL_AUDIODRIVER")) SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");

    std::vector<std::string> logs;
    auto log = [&](const std::string& msg) { logs.push_back(msg); };

    Audio audio;
    check(audio.init(log), "audio init opens dummy device and loads sounds");
    check(audio.available(), "audio available after init");
    check(audio.loaded_count() == static_cast<int>(SoundId::Count),
          "all sound effects loaded");

    bool durations_ok = true;
    for (int i = 0; i < static_cast<int>(SoundId::Count); ++i) {
        const SoundId id = static_cast<SoundId>(i);
        if (audio.duration_ms(id) == 0) durations_ok = false;
    }
    check(durations_ok, "every sound has a positive duration");

    // Все эффекты сразу и переполнение пула голосов: микшер не должен падать.
    for (int i = 0; i < static_cast<int>(SoundId::Count); ++i) {
        audio.play(static_cast<SoundId>(i));
    }
    for (int i = 0; i < 120; ++i) audio.play(SoundId::Hover);
    audio.play(SoundId::Click);
    SDL_Delay(120);
    check(audio.available(), "audio still available after mixing playback");

    audio.shutdown();
    check(!audio.available(), "shutdown closes the device");
    check(audio.loaded_count() == 0, "shutdown clears loaded sounds");
    check(audio.duration_ms(SoundId::Hover) == 0, "duration is zero when shut down");

    check(audio.init(log), "audio can be reinitialized");
    audio.shutdown();

    // Без файлов эффектов подсистема должна корректно отключиться, не роняя игру.
    char original[4096];
    const bool have_cwd = getcwd(original, sizeof(original)) != nullptr;
    char tmp[] = "/tmp/ks_audio_XXXXXX";
    char* dir = mkdtemp(tmp);
    if (have_cwd && dir && chdir(dir) == 0) {
        Audio missing;
        check(!missing.init(log), "missing sound files report failure");
        check(!missing.available(), "failed init leaves audio unavailable");
        missing.play(SoundId::Hover);
        check(missing.duration_ms(SoundId::Hover) == 0,
              "play and duration are safe after failed init");
        if (chdir(original) != 0) {
            check(false, "restore working directory");
        }
        rmdir(dir);
    } else {
        check(false, "prepare empty directory for missing-assets test");
    }

    std::printf("\nunit_audio: pass=%d fail=%d\n", g_pass, g_fail);
    for (const std::string& s : g_failed) std::printf("  failed: %s\n", s.c_str());
    return g_fail == 0 ? 0 : 1;
}
