#ifdef _WIN32
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#include <SDL_ttf.h>

#ifdef _WIN32
// ShellExecuteW — fallback для открытия ссылки (см. open_url).
// shellapi.h требует windows.h первым.
#include <windows.h>
#include <shellapi.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <random>
#include <string>

#include "audio.h"
#include "config.h"
#include "data_io.h"
#include "filedialog.h"
#include "game.h"
#include "screens.h"
#include "settings.h"
#include "skin.h"
#include "storage.h"
#include "ui.h"
#include "update.h"
#include "util.h"
#include "winlive.h"
#include "version.h"

// Точка сборки: здесь только инициализация, ввод и главный цикл. Логика игры в
// game.cpp, отрисовка в ui.cpp/screens.cpp, проверка обновлений в update.cpp.
namespace ks {
namespace {

bool append_path_text(std::string& dst, const char* text) {
    if (!text) return false;
    constexpr size_t kMaxPathBytes = 4096;
    bool changed = false;
    for (const char* p = text; *p;) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c < 0x20 || c == 0x7f) {
            ++p;
            continue;
        }
        size_t len = 1;
        if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        size_t avail = 0;
        while (avail < len && p[avail] != '\0') ++avail;
        if (avail < len) break;
        if (dst.size() + len <= kMaxPathBytes) {
            dst.append(p, len);
            changed = true;
        }
        p += len;
    }
    return changed;
}

void utf8_pop_back(std::string& s) {
    if (s.empty()) return;
    size_t i = s.size() - 1;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
    s.erase(i);
}

void open_url(const std::string& url, const std::function<void(const std::string&)>& log) {
    log("OPEN url=" + url);
    // SDL_OpenURL использует системный обработчик (xdg-open/ShellExecute) и
    // лучше интегрируется с фокусом окна, чем ручной detached-запуск.
    const int rc = SDL_OpenURL(url.c_str());
    if (rc == 0) {
        log("OPEN ok");
    } else {
        log(std::string("OPEN failed: ") + SDL_GetError());
#ifdef _WIN32
        int shell_rc = static_cast<int>(reinterpret_cast<intptr_t>(
            ShellExecuteW(nullptr, L"open", utf8_to_wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL)));
        log(shell_rc > 32 ? "OPEN fallback ok" : "OPEN fallback failed");
#else
        spawn_detached({"xdg-open", url});
        log("OPEN fallback xdg-open");
#endif
    }
}

// Иконка окна для панели задач и композитора. BMP — единственный формат,
// который SDL2 грузит без SDL_image. Файл ищем рядом с exe (SDL_GetBasePath), а
// затем относительно CWD; если не нашли — молча оставляем иконку по умолчанию.
void apply_window_icon(SDL_Window* window, const std::function<void(const std::string&)>& log) {
#ifdef _WIN32
    // На Windows иконку окна и процесса даёт ресурс ICON, вшитый в exe: отдельный
    // BMP не нужен. Под Wayland-композиторами (напр. Hyprland) SDL-иконка тоже не
    // видна — там иконку даёт .desktop по WM_CLASS/app_id.
    (void)window;
    (void)log;
#else
    const char* rel = "assets/ksnake-icon.bmp";
    std::string path;
    if (char* base = SDL_GetBasePath()) {
        std::string cand = std::string(base) + rel;
        if (FILE* f = std::fopen(cand.c_str(), "rb")) {
            std::fclose(f);
            path = cand;
        }
        SDL_free(base);
    }
    if (path.empty()) path = rel;
    SDL_Surface* icon = SDL_LoadBMP(path.c_str());
    if (!icon) {
        log("ICON not found: " + path);
        return;
    }
    SDL_SetWindowIcon(window, icon);
    SDL_FreeSurface(icon);
    log("ICON path=" + path);
#endif
}

}  // namespace

int run(int argc, char* argv[]) {
    FILE* log_fp = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--debug") == 0 && i + 1 < argc) {
            FILE* f = std::fopen(argv[++i], "w");
            if (!f) {
                fprintf(stderr, "Cannot open debug log: %s\n", argv[i]);
            } else {
                if (log_fp) std::fclose(log_fp);
                log_fp = f;
            }
        }
    }

    auto log_event = [&](const char* fmt, ...) {
        if (!log_fp) return;
        va_list args;
        va_start(args, fmt);
        vfprintf(log_fp, fmt, args);
        va_end(args);
        fprintf(log_fp, "\n");
        fflush(log_fp);
    };
    auto log_line = [log_event](const std::string& msg) {
        log_event("%s", msg.c_str());
    };

#ifndef _WIN32
    // На native Wayland SDL не сообщает позицию окна, поэтому фоновый узор нельзя
    // привязать к экрану. Если доступен XWayland (есть DISPLAY), идём через X11:
    // там SDL_GetWindowPosition работает. Форсируем только когда видео-драйвер не
    // задан снаружи (тесты и пользовательские запуски со SDL_VIDEODRIVER — свято).
    bool forced_x11 = false;
    if (SDL_getenv("SDL_VIDEODRIVER") == nullptr && SDL_getenv("WAYLAND_DISPLAY") != nullptr &&
        SDL_getenv("DISPLAY") != nullptr) {
        SDL_setenv("SDL_VIDEODRIVER", "x11", 0);
        forced_x11 = true;
    }
    if (forced_x11) log_event("VIDEO x11 (XWayland), screen-anchored background");
#endif

    // Идентичность приложения: имя процесса для системных мониторов и WM_CLASS
    // для панелей задач/композитора. WM_CLASS задаётся через переменную окружения
    // до SDL_Init — в SDL2 hint SDL_APP_NAME на него не влияет. Чужое значение не
    // перетираем (overwrite=0).
    set_process_name("KSnake");
    SDL_setenv("SDL_VIDEO_X11_WMCLASS", "KSnake", 0);
    SDL_SetHint(SDL_HINT_APP_NAME, "KSnake");

#ifdef _WIN32
    // Объявляем DPI-awareness до SDL_Init: SDL читает хинты только при
    // инициализации видео (WIN_InitDPIAwareness из WIN_VideoInit), поэтому хинт,
    // выставленный после SDL_Init, не делает ничего. Без awareness система
    // считает процесс не знающим о DPI и при масштабе ≠100% растягивает окно
    // битмапом — картинка мыльная. Берём именно awareness, а не
    // SDL_HINT_WINDOWS_DPI_SCALING: scaling переводит координаты окон в «точки»,
    // а рендерер SDL2 остаётся в пикселях бэкбуфера, и раскладка игры (её считает
    // ui по SDL_GetWindowSize) разъехалась бы на HiDPI-мониторе.
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
#endif

    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        if (log_fp) std::fclose(log_fp);
        return -1;
    }
    if (TTF_Init() < 0) {
        fprintf(stderr, "TTF_Init failed: %s\n", TTF_GetError());
        SDL_Quit();
        if (log_fp) std::fclose(log_fp);
        return -1;
    }

    const std::string pref_dir = user_pref_dir();
    const std::string scores_path = pref_dir + "scores.json";
    const std::string legacy_scores_path = pref_dir + "scores.dat";
    const std::string settings_path = pref_dir + "settings.json";
    const std::string legacy_settings_path = pref_dir + "settings.dat";
    auto home_dir = []() -> std::string {
#ifdef _WIN32
        const char* p = std::getenv("USERPROFILE");
        if (p && *p) return std::string(p);
        const char* d = std::getenv("HOMEDRIVE");
        const char* h = std::getenv("HOMEPATH");
        if (d && h) return std::string(d) + std::string(h);
        return std::string(".");
#else
        const char* p = std::getenv("HOME");
        return (p && *p) ? std::string(p) : std::string(".");
#endif
    };
    const char* path_sep =
#ifdef _WIN32
        "\\";
#else
        "/";
#endif
    const std::string export_path = home_dir() + path_sep + "KSnake-data-export.json";
    const std::string legacy_export_path = home_dir() + path_sep + "KSnake-data-export.ksd";
    std::string last_export_path = export_path;

    SettingsLoadResult settings_load = load_settings(settings_path);
    bool settings_migrated = false;
    if (!settings_load.loaded && !settings_load.corrupt) {
        // Совместимость с предыдущим зашифрованным dev-форматом.
        SettingsLoadResult legacy = load_settings(legacy_settings_path);
        if (legacy.loaded) {
            settings_load = legacy;
            settings_migrated = true;
        } else if (legacy.corrupt) {
            settings_load.corrupt = true;
        }
    }
    Settings settings = settings_load.settings;
    if (settings_load.corrupt) {
        log_event("SETTINGS corrupt, using defaults path=%s", settings_path.c_str());
    } else if (!settings_load.loaded) {
        log_event("SETTINGS missing or unreadable, using defaults path=%s",
                  settings_path.c_str());
    } else {
        log_event("SETTINGS loaded path=%s volume=%d muted=%d pitch=%d/%d fullscreen=%d%s",
                  settings_path.c_str(), settings.volume, settings.muted ? 1 : 0,
                  settings.pitch_enabled ? 1 : 0, settings.pitch_percent,
                  settings.fullscreen_on_start ? 1 : 0,
                  settings_migrated ? " (migrated from legacy)" : "");
    }
    if (settings_migrated) {
        if (save_settings(settings_path, settings)) {
            remove_file(legacy_settings_path);
        }
    }

    SDL_Window* window =
        SDL_CreateWindow("KSnake", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, WIN_W, WIN_H,
                         SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        TTF_Quit();
        SDL_Quit();
        if (log_fp) std::fclose(log_fp);
        return -1;
    }
    // SDL_SetWindowMinimumSize is applied on the first frame, not at creation:
    // on the Wayland backend applying it at creation shrank the window down to
    // the minimum (SDL behavior). The layout also clamps internally, so a
    // backend that ignores the minimum still cannot render a too-small board.

    int init_w = 0, init_h = 0;
    SDL_GetWindowSize(window, &init_w, &init_h);
    log_event("WIN w=%d h=%d", init_w, init_h);

    const char* version_source = "fallback";
    std::string app_version = load_app_version(&version_source);
    {
        Version parsed{};
        if (!parse_version(app_version, parsed)) {
            log_event("VERSION bad value, using fallback");
            app_version = "1.0";
            version_source = "fallback";
        } else {
            log_event("VERSION %s from %s", app_version.c_str(), version_source);
        }
    }

    SDL_Renderer* renderer =
        SDL_CreateRenderer(window, -1,
                           SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
        if (log_fp) std::fclose(log_fp);
        return -1;
    }

    bool vsync_active = false;
    SDL_RendererInfo rinfo;
    if (SDL_GetRendererInfo(renderer, &rinfo) == 0) {
        // SDL выставляет бит PRESENTVSYNC даже когда запрошенный ускоренный
        // рендерер откатился на software (напр. dummy-драйвер): такой «vsync»
        // ничего не синхронизирует. Реальная синхронизация бывает только у
        // ускоренного рендерера, поэтому требуем оба бита.
        vsync_active = (rinfo.flags & SDL_RENDERER_PRESENTVSYNC) != 0 &&
                       (rinfo.flags & SDL_RENDERER_ACCELERATED) != 0;
        log_event("RENDERER driver=%s vsync=%d", rinfo.name, vsync_active ? 1 : 0);
    }

    // Реальный VSync возможен только у ускоренного рендерера: software-рендерер
    // принимает флаг SDL_RenderSetVSync, но кадры по vblank не синхронизирует.
    auto refresh_vsync_active = [&]() {
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(renderer, &info) == 0) {
            vsync_active = (info.flags & SDL_RENDERER_PRESENTVSYNC) != 0 &&
                           (info.flags & SDL_RENDERER_ACCELERATED) != 0;
        } else {
            vsync_active = false;
        }
    };

    // Частота текущего монитора. С VSync темп кадров задаёт сам SDL_RenderPresent
    // (блокировка на vblank), а без VSync по этой частоте ограничиваем цикл, чтобы
    // он не крутился на 100% CPU. Если частота недоступна, берём FPS как запасную.
    auto display_refresh_hz = [&]() -> int {
        int disp = SDL_GetWindowDisplayIndex(window);
        SDL_DisplayMode mode{};
        if (disp >= 0 && SDL_GetCurrentDisplayMode(disp, &mode) == 0 && mode.refresh_rate > 0) {
            return mode.refresh_rate;
        }
        return FPS;
    };
    int target_hz = display_refresh_hz();
    // Применяем настройку VSync из settings.json (по умолчанию включён).
#if SDL_VERSION_ATLEAST(2, 0, 18)
    if (settings.vsync != vsync_active) {
        if (SDL_RenderSetVSync(renderer, settings.vsync ? 1 : 0) != 0) {
            log_event("VSYNC set failed: %s", SDL_GetError());
        }
        refresh_vsync_active();
    }
#else
    (void)settings;
#endif
    log_event("TIMING vsync=%d refresh=%d fps_unlock=%d", vsync_active ? 1 : 0, target_hz,
              settings.fps_unlock ? 1 : 0);

    apply_window_icon(window, log_line);

    const uint32_t seed = static_cast<uint32_t>(std::time(nullptr)) ^
                          static_cast<uint32_t>(SDL_GetTicks()) ^ std::random_device{}();

    Ui ui(renderer);
    ui.set_logger(log_line);
    if (!ui.load_fonts()) {
        fprintf(stderr, "No usable font found. Tried:\n");
        for (const char* path : FONT_CANDIDATES) {
            fprintf(stderr, "  %s\n", path);
        }
        log_event("FATAL no usable font found");
        ui.destroy();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
        if (log_fp) std::fclose(log_fp);
        return -1;
    }

    // Звук необязателен: при отсутствии аудиоустройства или файлов эффектов
    // игра продолжает работать без звука.
    Audio audio;
    audio.set_volume(settings.volume);
    audio.set_muted(settings.muted);
    audio.set_pitch_enabled(settings.pitch_enabled);
    audio.set_pitch_percent(settings.pitch_percent);
    audio.init(log_line);

    Game game(seed);
    ScreenState screen_state;

    ScoreLoadResult initial_score = load_best_score_ex(scores_path);
    bool scores_migrated = false;
    if (initial_score.status == ScoreLoadStatus::Missing) {
        ScoreLoadResult legacy = load_best_score_ex(legacy_scores_path);
        if (legacy.status == ScoreLoadStatus::Ok) {
            initial_score = legacy;
            scores_migrated = true;
        }
    }
    int best_score = initial_score.status == ScoreLoadStatus::Ok ? initial_score.score : 0;
    // Максимум, который ещё не подтверждён на диске. Хранится отдельно от
    // best_score, чтобы повторять запись даже после партии с меньшим счётом.
    int pending_best = 0;
    log_event("BEST score=%d path=%s%s", best_score, scores_path.c_str(),
              scores_migrated ? " (migrated from legacy)" : "");
    if (initial_score.status != ScoreLoadStatus::Ok &&
        initial_score.status != ScoreLoadStatus::Missing) {
        log_event("BEST load status=%s path=%s", score_load_status_name(initial_score.status),
                  scores_path.c_str());
    }
    if (scores_migrated && best_score > 0) {
        SaveScoreResult mig = save_best_score(scores_path, best_score);
        if (mig.confirmed) {
            remove_file(legacy_scores_path);
            remove_file(legacy_scores_path + ".lock");
        }
    }

    UpdateChecker updates(pref_dir, app_version);
    updates.set_logger(log_line);
    updates.restore_cached();
    updates.start_background_cycle(SDL_GetTicks64());

    bool running = true;
    bool min_size_set = false;
    bool fullscreen = false;
    // Высокоточный монотонный таймер: миллисекунды с дробной частью. SDL_GetTicks
    // даёт только целые мс, из-за чего на 240 Гц (кадр ~4 мс) интерполяция движения
    // квантуется и поддёргивается. Аккумулятор шагов и move_t считаются как double.
    const double perf_freq = static_cast<double>(SDL_GetPerformanceFrequency());
    auto now_ms = [&]() {
        return perf_freq > 0.0
                   ? static_cast<double>(SDL_GetPerformanceCounter()) * 1000.0 / perf_freq
                   : static_cast<double>(SDL_GetTicks());
    };
    double last_frame_ms = now_ms();
    bool paused = false;
    bool game_over_active = false;
    bool game_won_active = false;
    double igt_ms = 0.0;  // in-game time, excludes paused/game-over time
    double move_acc = 0.0;
    // Доля текущего тика для интерполяции отрисовки. Хранится между кадрами,
    // чтобы пауза замораживала голову в её текущем под-клеточном положении, а не
    // прищёлкивала её к центру клетки.
    float move_t = 1.0f;

    auto apply_window_layout = [&]() {
        int w = WIN_W, h = WIN_H;
        SDL_GetWindowSize(window, &w, &h);
        ui.apply_layout(w, h);
        int wx = 0, wy = 0;
        SDL_GetWindowPosition(window, &wx, &wy);
        ui.set_screen_origin(wx, wy);
        int disp = SDL_GetWindowDisplayIndex(window);
        SDL_Rect db{0, 0, 0, 0};
        if (disp >= 0 && SDL_GetDisplayBounds(disp, &db) == 0) {
            ui.ensure_background(db.w, db.h);
        }
    };

    auto toggle_fullscreen = [&]() {
        if (SDL_SetWindowFullscreen(window, fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) == 0) {
            fullscreen = !fullscreen;
            // В фуллскрине/SDL_WINDOW_FULLSCREEN_DESKTOP монитор и его частота могут
            // смениться; для пути без VSync держим целевой FPS актуальным.
            target_hz = display_refresh_hz();
        }
    };

    if (settings.fullscreen_on_start) {
        if (SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP) == 0) {
            fullscreen = true;
            target_hz = display_refresh_hz();
            log_event("FULLSCREEN startup");
        } else {
            log_event("FULLSCREEN startup failed: %s", SDL_GetError());
        }
    }

    apply_window_layout();

    auto key_blocked = [&](SDL_Scancode sc) {
        return (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) ||
               (sc >= SDL_SCANCODE_F13 && sc <= SDL_SCANCODE_F24) ||
               sc == SDL_SCANCODE_LGUI || sc == SDL_SCANCODE_RGUI ||
               sc == SDL_SCANCODE_LCTRL || sc == SDL_SCANCODE_RCTRL ||
               sc == SDL_SCANCODE_LALT || sc == SDL_SCANCODE_RALT ||
               sc == SDL_SCANCODE_LSHIFT || sc == SDL_SCANCODE_RSHIFT ||
               sc == SDL_SCANCODE_TAB;
    };

    // Рекорд сохраняется с межпроцессной блокировкой и только как максимум:
    // второй экземпляр игры или временная ошибка чтения не могут понизить
    // уже записанный результат. При ошибке записи pending_best остаётся и
    // повторяется по таймеру, при следующей партии и перед выходом.
    const uint64_t kScoreRetryMs = 2000;
    uint64_t next_score_sync_ms = SDL_GetTicks64() + kScoreRetryMs;
    uint64_t last_save_fail_log_ms = 0;
    int last_save_fail_score = -1;

    auto flush_pending_score = [&]() -> bool {
        if (pending_best <= 0) return true;
        const int target = pending_best;
        SaveScoreResult r = save_best_score(scores_path, target);
        if (!r.confirmed) {
            const uint64_t ticks = SDL_GetTicks64();
            if (last_save_fail_score != target || last_save_fail_log_ms == 0 ||
                ticks - last_save_fail_log_ms >= 10000) {
                log_event("BEST save failed score=%d", target);
                last_save_fail_score = target;
                last_save_fail_log_ms = ticks;
            }
            return false;
        }
        if (r.best > best_score) best_score = r.best;
        if (best_score < target) best_score = target;
        pending_best = 0;
        last_save_fail_score = -1;
        if (r.wrote) {
            log_event("BEST new score=%d", best_score);
        } else if (r.best > target) {
            log_event("BEST synced score=%d", best_score);
        }
        return true;
    };

    auto sync_best_from_disk = [&]() {
        ScoreLoadResult r = load_best_score_ex(scores_path);
        if (r.status != ScoreLoadStatus::Ok) return;
        if (r.score > best_score) {
            best_score = r.score;
            log_event("BEST disk score=%d", r.score);
        }
        if (pending_best > 0 && r.score >= pending_best) pending_best = 0;
    };

    auto record_score = [&](int score) {
        if (score > best_score) {
            best_score = score;
            if (score > pending_best) pending_best = score;
        }
        flush_pending_score();
    };

    uint64_t last_settings_save_fail_ms = 0;
    uint64_t last_settings_preview_ms = 0;
    auto apply_vsync_setting = [&]() {
#if SDL_VERSION_ATLEAST(2, 0, 18)
        const int want = settings.vsync ? 1 : 0;
        if (SDL_RenderSetVSync(renderer, want) != 0) {
            log_event("VSYNC set failed: %s", SDL_GetError());
        }
        refresh_vsync_active();
#else
        // SDL_RenderSetVSync недоступен в старом SDL2: оставляем режим запуска.
        (void)renderer;
#endif
    };
    auto apply_settings_to_audio = [&]() {
        audio.set_volume(settings.volume);
        audio.set_muted(settings.muted);
        audio.set_pitch_enabled(settings.pitch_enabled);
        audio.set_pitch_percent(settings.pitch_percent);
        audio.set_ui_sounds_enabled(settings.click_sounds);
    };
    auto persist_settings = [&]() {
        if (save_settings(settings_path, settings)) return;
        const uint64_t ticks = SDL_GetTicks64();
        if (last_settings_save_fail_ms == 0 ||
            ticks - last_settings_save_fail_ms >= 10000) {
            log_event("SETTINGS save failed path=%s", settings_path.c_str());
            last_settings_save_fail_ms = ticks;
        }
    };
    bool ui_press_click_played = false;
    auto play_ui_click = [&]() -> bool {
        const bool played = audio.play(SoundId::Click);
        if (played) ui_press_click_played = true;
        return played;
    };
    auto settings_changed = [&](bool preview) {
        apply_settings_to_audio();
        persist_settings();
        if (preview) {
            const uint64_t ticks = SDL_GetTicks64();
            if (last_settings_preview_ms == 0 ||
                ticks - last_settings_preview_ms >= 25) {
                // Preview должен звучать даже при выключенных click sounds.
                audio.play(SoundId::Click, true, 1.0f, 1.0f, true);
                last_settings_preview_ms = ticks;
            }
        }
    };
    auto current_skin_index = [&]() {
        const int idx = skin_find_index(settings.skin);
        return idx >= 0 ? idx : 0;
    };
    auto apply_skin_index = [&](int index) -> bool {
        if (index < 0) index = 0;
        if (index >= SKIN_COUNT) index = SKIN_COUNT - 1;
        const std::string next = skin_at(index).id;
        if (settings.skin == next) return false;
        settings.skin = next;
        // Скин меняет только цвета поля, поэтому звук/аудио-настройки не трогаем,
        // но сохраняем через общий путь настроек.
        settings_changed(false);
        log_event("SKIN set %s", settings.skin.c_str());
        return true;
    };
    auto stop_fps_input = [&](bool commit) {
        if (!screen_state.settings_fps_input_active) return;
        if (commit && !screen_state.settings_fps_input.empty()) {
            if (screen_state.settings_fps_input == u8"∞") {
                if (settings.fps_limit != SETTINGS_FPS_LIMIT_UNLIMITED) {
                    settings.fps_limit = SETTINGS_FPS_LIMIT_UNLIMITED;
                    settings_changed(false);
                }
            } else {
                try {
                    const int val = std::stoi(screen_state.settings_fps_input);
                    int next = val;
                    if (next > SETTINGS_FPS_LIMIT_MAX) next = SETTINGS_FPS_LIMIT_UNLIMITED;
                    else if (next < SETTINGS_FPS_LIMIT_MIN) next = SETTINGS_FPS_LIMIT_MIN;
                    if (next != settings.fps_limit) {
                        settings.fps_limit = next;
                        settings_changed(false);
                    }
                } catch (...) {
                    // Неполный/битый ввод — оставляем прежнее значение.
                }
            }
        }
        screen_state.settings_fps_input_active = false;
        screen_state.settings_fps_input.clear();
        screen_state.settings_fps_inf_at_ms = 0;
        SDL_StopTextInput();
    };
    auto start_fps_input = [&]() {
        if (settings_item_dimmed(settings, SETTING_FPS_LIMIT)) return;
        screen_state.settings_fps_input_active = true;
        screen_state.settings_fps_inf_at_ms = 0;
        screen_state.settings_fps_input =
            (settings.fps_limit == SETTINGS_FPS_LIMIT_UNLIMITED)
                ? u8"∞"
                : std::to_string(settings.fps_limit);
        SDL_StartTextInput();
    };
    auto close_export_popup = [&]() {
        screen_state.settings_export_popup = false;
        screen_state.settings_export_hover = -1;
        screen_state.settings_export_error.clear();
        screen_state.settings_export_cancel_rect = {0, 0, 0, 0};
        screen_state.settings_export_export_rect = {0, 0, 0, 0};
        SDL_StopTextInput();
    };
    auto close_import_popup = [&]() {
        screen_state.settings_import_popup = false;
        screen_state.settings_import_hover = -1;
        screen_state.settings_import_error.clear();
        screen_state.settings_import_cancel_rect = {0, 0, 0, 0};
        screen_state.settings_import_import_rect = {0, 0, 0, 0};
        SDL_StopTextInput();
    };
    auto close_import_confirm_popup = [&]() {
        screen_state.settings_import_confirm_popup = false;
        screen_state.settings_import_confirm_hover = -1;
        screen_state.settings_import_confirm_yes = {0, 0, 0, 0};
        screen_state.settings_import_confirm_no = {0, 0, 0, 0};
    };
    auto close_action_confirm_popup = [&]() {
        screen_state.settings_action_confirm_popup = false;
        screen_state.settings_action_confirm_kind = 0;
        screen_state.settings_action_confirm_hover = -1;
        screen_state.settings_action_confirm_yes = {0, 0, 0, 0};
        screen_state.settings_action_confirm_no = {0, 0, 0, 0};
    };
    auto close_info_popup = [&]() {
        screen_state.settings_info_popup = false;
        screen_state.settings_info_title.clear();
        screen_state.settings_info_message.clear();
        screen_state.settings_info_is_error = false;
        screen_state.settings_info_ok_rect = {0, 0, 0, 0};
        screen_state.settings_info_hover = -1;
    };
    auto show_info_popup = [&](const std::string& title, const std::string& message, bool is_error) {
        close_export_popup();
        close_import_popup();
        close_import_confirm_popup();
        close_action_confirm_popup();
        screen_state.settings_info_popup = true;
        screen_state.settings_info_title = title;
        screen_state.settings_info_message = message;
        screen_state.settings_info_is_error = is_error;
        screen_state.settings_info_hover = -1;
        screen_state.settings_info_ok_rect = {0, 0, 0, 0};
    };
    auto open_import_confirm_popup = [&]() {
        stop_fps_input(true);
        screen_state.settings_confirm_action = 0;
        close_export_popup();
        close_import_popup();
        close_info_popup();
        close_action_confirm_popup();
        screen_state.settings_import_confirm_popup = true;
        screen_state.settings_import_confirm_hover = -1;
    };
    auto open_action_confirm_popup = [&](int kind) {
        stop_fps_input(true);
        screen_state.settings_confirm_action = 0;
        close_export_popup();
        close_import_popup();
        close_info_popup();
        close_import_confirm_popup();
        screen_state.settings_action_confirm_popup = true;
        screen_state.settings_action_confirm_kind = kind;
        screen_state.settings_action_confirm_hover = -1;
    };
    auto do_import_from_selected_path = [&]() {
        const std::string import_path = screen_state.settings_import_path.empty()
                                            ? export_path
                                            : screen_state.settings_import_path;
        Settings imported_settings = default_settings();
        int imported_score = 0;
        if (import_game_data(import_path, legacy_export_path, imported_settings, imported_score)) {
            settings = imported_settings;
            save_settings(settings_path, settings);
            remove_file(legacy_settings_path);
            apply_settings_to_audio();
            apply_vsync_setting();
            if (imported_score > 0) {
                save_best_score(scores_path, imported_score);
                remove_file(legacy_scores_path);
                remove_file(legacy_scores_path + ".lock");
            } else {
                remove_file(scores_path);
                remove_file(scores_path + ".lock");
                remove_file(legacy_scores_path);
                remove_file(legacy_scores_path + ".lock");
            }
            best_score = imported_score > 0 ? imported_score : 0;
            pending_best = 0;
            last_export_path = import_path;
            log_event("DATA imported from %s", import_path.c_str());
            show_info_popup("Import successful", "Imported from:\n" + import_path, false);
        } else {
            log_event("DATA import failed path=%s", import_path.c_str());
            show_info_popup("Import failed", "Could not read or parse file:\n" + import_path, true);
        }
    };
    auto open_import_popup = [&](const std::string& initial_path) {
        stop_fps_input(true);
        screen_state.settings_confirm_action = 0;
        close_export_popup();
        close_info_popup();
        screen_state.settings_import_popup = true;
        screen_state.settings_import_path = initial_path;
        screen_state.settings_import_error.clear();
        screen_state.settings_import_hover = -1;
        SDL_StartTextInput();
    };
    auto make_default_export_path = [&]() -> std::string {
        std::string dir = pref_dir;
        if (!last_export_path.empty()) {
            const size_t slash = last_export_path.find_last_of("/\\");
            if (slash != std::string::npos) dir = last_export_path.substr(0, slash + 1);
        }
        std::time_t t = std::time(nullptr);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        char buf[64];
        std::strftime(buf, sizeof(buf), "KSnake-data-%Y-%m-%d_%H-%M-%S.json", &tm);
        if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
        return dir + buf;
    };
    auto export_to_path = [&](const std::string& path) -> bool {
        if (path.empty()) {
            screen_state.settings_export_error = "Path cannot be empty";
            return false;
        }
        if (export_game_data(path, settings, best_score)) {
            last_export_path = path;
            screen_state.settings_export_error.clear();
            log_event("DATA exported to %s", path.c_str());
            show_info_popup("Export successful", "Saved to:\n" + path, false);
            return true;
        }
        screen_state.settings_export_error = "Could not write file";
        log_event("DATA export failed path=%s", path.c_str());
        return false;
    };
    auto open_export_popup = [&]() {
        stop_fps_input(true);
        screen_state.settings_confirm_action = 0;
        close_import_popup();
        close_info_popup();
        screen_state.settings_export_popup = true;
        screen_state.settings_export_path = make_default_export_path();
        screen_state.settings_export_error.clear();
        screen_state.settings_export_hover = -1;
        SDL_StartTextInput();
    };
    auto set_setting_from_x = [&](int item, int x) -> bool {
        if (settings_item_dimmed(settings, item)) return false;
        const int val = settings_slider_value_at(screen_state, item, x);
        if (val < 0) return false;
        if (item == SETTING_VOLUME) {
            if (settings.volume == val) return false;
            settings.volume = val;
        } else if (item == SETTING_PITCH_RANGE) {
            if (settings.pitch_percent == val) return false;
            settings.pitch_percent = val;
        } else {
            return false;
        }
        settings_changed(true);
        return true;
    };
    auto toggle_setting = [&](int item) {
        if (item == SETTING_MUTE) {
            settings.muted = !settings.muted;
        } else if (item == SETTING_PITCH_ENABLED) {
            settings.pitch_enabled = !settings.pitch_enabled;
        } else if (item == SETTING_CLICK_SOUNDS) {
            settings.click_sounds = !settings.click_sounds;
        } else if (item == SETTING_FULLSCREEN) {
            settings.fullscreen_on_start = !settings.fullscreen_on_start;
        } else if (item == SETTING_SHOW_FPS) {
            settings.show_fps = !settings.show_fps;
        } else if (item == SETTING_HIDE_CURSOR) {
            settings.hide_cursor = !settings.hide_cursor;
        } else if (item == SETTING_VSYNC) {
            settings.vsync = !settings.vsync;
            if (settings.vsync) {
                settings.fps_unlock = false;
                stop_fps_input(false);
            } else {
                // Один режим должен быть включён всегда.
                settings.fps_unlock = true;
            }
            apply_vsync_setting();
        } else if (item == SETTING_FPS_UNLOCK) {
            settings.fps_unlock = !settings.fps_unlock;
            if (settings.fps_unlock) {
                settings.vsync = false;
            } else {
                // Один режим должен быть включён всегда.
                settings.vsync = true;
                stop_fps_input(false);
            }
            apply_vsync_setting();
        } else {
            return;
        }
        settings_changed(true);
    };

    auto finish_game = [&](bool won) {
        paused = false;
        game_over_active = !won;
        game_won_active = won;
        record_score(game.score());
    };

    auto step_game = [&]() -> bool {
        StepOutcome out = game.step();
        switch (out.kind) {
            case StepKind::Moved:
            case StepKind::AteFood:
                log_event("STEP x=%d y=%d len=%zu", out.head.x, out.head.y,
                          game.snake().size());
                if (out.kind == StepKind::AteFood) {
                    log_event("FOOD x=%d y=%d score=%d interval=%u", game.food().x,
                              game.food().y, out.score, out.move_interval);
                }
                return true;
            case StepKind::Won:
                log_event("GAMEWON score=%d", out.score);
                finish_game(true);
                return false;
            case StepKind::WallCollision:
                log_event("GAMEOVER head=%d,%d cause=wall score=%d", out.head.x, out.head.y,
                          out.score);
                finish_game(false);
                return false;
            case StepKind::SelfCollision:
                log_event("GAMEOVER head=%d,%d cause=self score=%d", out.head.x, out.head.y,
                          out.score);
                finish_game(false);
                return false;
        }
        return true;
    };

    auto game_to_menu = [&]() {
        if (screen_state.screen == Screen::Game) record_score(game.score());
        paused = false;
        game_over_active = false;
        game_won_active = false;
        screen_state.screen = Screen::Menu;
        screen_state.menu_index = MENU_PLAY;
        screen_state.menu_hover = -1;
        screen_state.hint_hover = -1;
        screen_state.overlay_hover = -1;
        screen_state.overlay_button_count = 0;
        screen_state.credit_hover = -1;
        screen_state.update_link_hover = -1;
        screen_state.settings_hover = -1;
        screen_state.settings_drag = -1;
        screen_state.settings_bar_drag = false;
        screen_state.settings_confirm_action = 0;
        screen_state.settings_data_popup = false;
        screen_state.settings_export_popup = false;
        screen_state.settings_export_hover = -1;
        screen_state.settings_export_error.clear();
        screen_state.settings_export_cancel_rect = {0, 0, 0, 0};
        screen_state.settings_export_export_rect = {0, 0, 0, 0};
        screen_state.settings_import_popup = false;
        screen_state.settings_import_hover = -1;
        screen_state.settings_import_error.clear();
        screen_state.settings_import_path.clear();
        screen_state.settings_import_cancel_rect = {0, 0, 0, 0};
        screen_state.settings_import_import_rect = {0, 0, 0, 0};
        screen_state.settings_import_confirm_popup = false;
        screen_state.settings_import_confirm_hover = -1;
        screen_state.settings_import_confirm_yes = {0, 0, 0, 0};
        screen_state.settings_import_confirm_no = {0, 0, 0, 0};
        screen_state.settings_action_confirm_popup = false;
        screen_state.settings_action_confirm_kind = 0;
        screen_state.settings_action_confirm_hover = -1;
        screen_state.settings_action_confirm_yes = {0, 0, 0, 0};
        screen_state.settings_action_confirm_no = {0, 0, 0, 0};
        screen_state.settings_info_popup = false;
        screen_state.settings_info_title.clear();
        screen_state.settings_info_message.clear();
        screen_state.settings_info_is_error = false;
        screen_state.settings_info_ok_rect = {0, 0, 0, 0};
        screen_state.settings_info_hover = -1;
        screen_state.settings_data_scroll_drag = false;
        screen_state.settings_data_copied = false;
        screen_state.settings_fps_input_active = false;
        screen_state.settings_fps_input.clear();
        SDL_StopTextInput();
        screen_state.skins_hover = -1;
        screen_state.skins_bar_drag = false;
        screen_state.skins_wheel_accum = 0;
        screen_state.skins_drag = false;
        screen_state.skins_drag_moved = false;
        screen_state.skins_press_index = -1;
    };

    auto screen_to_menu = [&]() {
        screen_state.hint_hover = -1;
        screen_state.overlay_hover = -1;
        screen_state.credit_hover = -1;
        screen_state.update_link_hover = -1;
        screen_state.settings_hover = -1;
        screen_state.settings_drag = -1;
        screen_state.settings_bar_drag = false;
        screen_state.settings_confirm_action = 0;
        screen_state.settings_data_popup = false;
        screen_state.settings_export_popup = false;
        screen_state.settings_export_hover = -1;
        screen_state.settings_export_error.clear();
        screen_state.settings_export_cancel_rect = {0, 0, 0, 0};
        screen_state.settings_export_export_rect = {0, 0, 0, 0};
        screen_state.settings_import_popup = false;
        screen_state.settings_import_hover = -1;
        screen_state.settings_import_error.clear();
        screen_state.settings_import_path.clear();
        screen_state.settings_import_cancel_rect = {0, 0, 0, 0};
        screen_state.settings_import_import_rect = {0, 0, 0, 0};
        screen_state.settings_import_confirm_popup = false;
        screen_state.settings_import_confirm_hover = -1;
        screen_state.settings_import_confirm_yes = {0, 0, 0, 0};
        screen_state.settings_import_confirm_no = {0, 0, 0, 0};
        screen_state.settings_action_confirm_popup = false;
        screen_state.settings_action_confirm_kind = 0;
        screen_state.settings_action_confirm_hover = -1;
        screen_state.settings_action_confirm_yes = {0, 0, 0, 0};
        screen_state.settings_action_confirm_no = {0, 0, 0, 0};
        screen_state.settings_info_popup = false;
        screen_state.settings_info_title.clear();
        screen_state.settings_info_message.clear();
        screen_state.settings_info_is_error = false;
        screen_state.settings_info_ok_rect = {0, 0, 0, 0};
        screen_state.settings_info_hover = -1;
        screen_state.settings_data_scroll_drag = false;
        screen_state.settings_data_copied = false;
        screen_state.settings_fps_input_active = false;
        screen_state.settings_fps_input.clear();
        SDL_StopTextInput();
        screen_state.skins_hover = -1;
        screen_state.skins_bar_drag = false;
        screen_state.skins_wheel_accum = 0;
        screen_state.skins_drag = false;
        screen_state.skins_drag_moved = false;
        screen_state.skins_press_index = -1;
        screen_state.menu_hover = -1;
        screen_state.screen = Screen::Menu;
    };
    auto do_delete_all_data = [&]() {
        remove_file(scores_path);
        remove_file(scores_path + ".lock");
        remove_file(legacy_scores_path);
        remove_file(legacy_scores_path + ".lock");
        remove_file(settings_path);
        remove_file(legacy_settings_path);
        remove_file(pref_dir + "update.dat");
        remove_file(pref_dir + "update_check.txt");
        remove_file(pref_dir + "update_check.json");
        remove_file(pref_dir + "update.json");
        remove_file(export_path);
        remove_file(legacy_export_path);
        best_score = 0;
        pending_best = 0;
        last_export_path.clear();
        settings = default_settings();
        apply_settings_to_audio();
        apply_vsync_setting();
        log_event("DATA deleted all -> defaults");
        screen_to_menu();
    };

    auto run_hint = [&](HintAction action) {
        screen_state.hint_hover = -1;
        play_ui_click();
        switch (action) {
            case HintAction::Restart:
                // с Game Over "Restart" обязан снимать и оверлей, иначе поле
                // остаётся застывшим: шаги не идут, пока активен game_over_active
                game.reset();
                paused = false;
                game_over_active = false;
                game_won_active = false;
                igt_ms = 0;
                move_acc = 0;
                screen_state.screen = Screen::Game;
                screen_state.overlay_hover = -1;
                screen_state.overlay_button_count = 0;
                log_event("RESTART score=%d", game.score());
                break;
            case HintAction::Continue:
                if (game_over_active || game_won_active) {
                    game_to_menu();
                } else {
                    paused = false;
                }
                break;
            case HintAction::Menu:
                game_to_menu();
                break;
            case HintAction::Confirm:
                running = false;
                break;
            case HintAction::Cancel:
                screen_state.screen = Screen::Menu;
                break;
            default:
                break;
        }
    };

    auto activate = [&](int index) {
        if (index < 0 || index >= MENU_COUNT) return;
        play_ui_click();
        if (index == MENU_PLAY) {
            game.reset();
            paused = false;
            game_over_active = false;
            game_won_active = false;
            igt_ms = 0;
            move_acc = 0;
            screen_state.screen = Screen::Game;
        } else if (index == MENU_SKINS) {
            screen_state.screen = Screen::Skins;
            screen_state.skins_hover = -1;
            screen_state.skins_bar_drag = false;
            screen_state.skins_wheel_accum = 0;
            log_event("SKINS open");
        } else if (index == MENU_SETTINGS) {
            screen_state.screen = Screen::Settings;
            screen_state.settings_hover = -1;
            screen_state.settings_drag = -1;
            screen_state.settings_bar_drag = false;
            screen_state.settings_scroll = 0;
            screen_state.settings_panel_scroll = 0;
            screen_state.settings_confirm_action = 0;
            screen_state.settings_export_popup = false;
            screen_state.settings_export_hover = -1;
            screen_state.settings_export_error.clear();
        } else if (index == MENU_CREDITS) {
            screen_state.screen = Screen::Credits;
        } else if (index == MENU_UPDATES) {
            screen_state.screen = Screen::Update;
            if (updates.result_is_fresh(SDL_GetTicks64())) {
                log_event("UPDATE show cached state=%d", static_cast<int>(updates.state()));
            } else {
                updates.start(false);
            }
        } else if (index == MENU_EXIT) {
            screen_state.screen = Screen::ExitPrompt;
        } else {
            screen_state.menu_coming[index] = true;
            screen_state.menu_coming_start[index] = SDL_GetTicks();
            screen_state.menu_coming_until[index] =
                screen_state.menu_coming_start[index] + 1500;
        }
    };

    // Кадр рисуется и из главного цикла, и из хука окна (winlive): во время
    // модального перемещения и ресайза окна Windows главный цикл игры стоит, и
    // кадр должен обновляться сам — иначе фон и узор замирают до отпускания
    // мыши. Состояние для кадра лежит рядом с лямбдой, чтобы хук видел последнее
    // отрисованное состояние, а не пустую структуру.
    ScreenFrame frame{};
    Uint32 now = SDL_GetTicks();
    int fps_display = 0;
    double fps_accum_ms = 0.0;
    int fps_accum_frames = 0;
    double limiter_deadline_ms = 0.0;
    bool limiter_active_prev = false;
    int limiter_cap_hz_prev = 0;
    bool cursor_hidden = false;
    // Курсор скрыт только в активной игре: на паузе, в Game Over и вне поля
    // он нужен для кликабельных кнопок и меню.
    auto update_cursor_visibility = [&]() {
        const bool hide = settings.hide_cursor &&
                          screen_state.screen == Screen::Game &&
                          !paused && !game_over_active && !game_won_active;
        if (hide != cursor_hidden) {
            SDL_ShowCursor(hide ? SDL_DISABLE : SDL_ENABLE);
            cursor_hidden = hide;
            log_event("CURSOR hidden=%d", hide ? 1 : 0);
        }
    };
    auto draw_frame = [&]() {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);

        // Экранную привязку фона держим свежей каждый кадр: композитор двигает
        // окно при ресайзе, а события MOVED/SIZE_CHANGED могут отставать или
        // схлопываться, из-за чего узор на кадр «дёргался» бы.
        {
            int ox = 0, oy = 0;
            SDL_GetWindowPosition(window, &ox, &oy);
            ui.set_screen_origin(ox, oy);
        }

        frame.game = &game;
        frame.updates = &updates;
        frame.settings = &settings;
        frame.app_version = &app_version;
        frame.pref_dir = &pref_dir;
        frame.scores_path = &scores_path;
        frame.settings_path = &settings_path;
        frame.export_path = &last_export_path;
        frame.score = game.score();
        frame.igt_ms = static_cast<Uint32>(igt_ms);
        frame.move_t = move_t;
        frame.best_score = best_score;
        frame.fps = fps_display;
        frame.now = now;
        frame.paused = paused;
        frame.game_over = game_over_active;
        frame.won = game_won_active;
        render_screen(ui, screen_state, frame);
    };
    live_redraw_install(window, [&]() {
        // Модальный цикл мог изменить размер окна, а SDL_WINDOWEVENT_RESIZED
        // игра получит только после отпускания мыши: вёрстку и фон пересобираем
        // здесь же, иначе новый кадр нарисовался бы в старом масштабе.
        apply_window_layout();
        draw_frame();
        SDL_RenderPresent(renderer);
    });

    while (running) {
        const double frame_begin = now_ms();
        const double raw_frame_delta = frame_begin - last_frame_ms;
        double frame_delta = raw_frame_delta;
        last_frame_ms = frame_begin;
        if (frame_delta < 0.0) frame_delta = 0.0;

        // Счётчик FPS: копим реальное время кадров окнами по 500 мс. Долгие
        // паузы (диалог, сворачивание) пропускаем, чтобы не показывать мусор.
        if (raw_frame_delta > 0.0 && raw_frame_delta <= 250.0) {
            fps_accum_ms += raw_frame_delta;
            ++fps_accum_frames;
            if (fps_accum_ms >= 500.0) {
                fps_display = static_cast<int>(
                    std::lround(fps_accum_frames * 1000.0 / fps_accum_ms));
                fps_accum_ms = 0.0;
                fps_accum_frames = 0;
            }
        }

        // Prevent "spiral of death" (extreme speedups) after freezes
        if (frame_delta > 250.0) {
            frame_delta = 250.0;
        }
        now = SDL_GetTicks();

        if (!min_size_set) {
            // Минимум ставим на первом кадре, а не при создании окна: на Wayland
            // применение минимума в момент создания схлопывало окно до него
            // самого. На первом кадре этого не происходит, зато минимум работает
            // на всех бэкендах. Ниже 400x360 вёрстка не помещается: Credits и
            // экраны Updates требуют этого размера, поэтому меньше не даём.
            SDL_SetWindowMinimumSize(window, MIN_WIN_W, MIN_WIN_H);
            int mw = 0, mh = 0;
            SDL_GetWindowMinimumSize(window, &mw, &mh);
            log_event("WIN minimum=%dx%d", mw, mh);
            min_size_set = true;
        }

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_RENDER_DEVICE_RESET) {
                // SDL освободил все текстуры (D3D-устройство удалено: смена
                // драйвера, переход в фуллскрин и т.п.). Без пересоздания фон и
                // кэш текста останутся пустыми до конца работы.
                log_event("RENDERER device reset");
                ui.invalidate_gpu_resources();
                apply_window_layout();
            } else if (event.type == SDL_WINDOWEVENT) {
                if (event.window.event == SDL_WINDOWEVENT_RESIZED ||
                    event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    apply_window_layout();
                } else if (event.window.event == SDL_WINDOWEVENT_MOVED) {
                    // окно переехало (в т.ч. композитор подвинул его при ресайзе
                    // от левого верхнего угла) — пересчитываем экранную привязку
                    ui.set_screen_origin(event.window.data1, event.window.data2);
#if SDL_VERSION_ATLEAST(2, 0, 18)
                } else if (event.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) {
                    // Переезд на монитор с другой частотой: VSync SDL учитывает сам
                    // (preset идёт по vblank нового дисплея), а для пути без VSync
                    // обновляем целевой FPS. Логируем только реальное изменение.
                    int hz = display_refresh_hz();
                    if (hz != target_hz) {
                        target_hz = hz;
                        log_event("TIMING refresh=%d", target_hz);
                    }
#endif
                } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
                           event.window.event == SDL_WINDOWEVENT_MINIMIZED) {
                    screen_state.settings_drag = -1;
                    screen_state.settings_bar_drag = false;
                    screen_state.skins_bar_drag = false;
                    if (screen_state.screen == Screen::Game && !game_over_active &&
                        !game_won_active) {
                        paused = true;
                        log_event("PAUSE focus lost");
                    }
                }
            } else if (event.type == SDL_MOUSEMOTION) {
                SDL_Point pt{event.motion.x, event.motion.y};
                const int new_hint = hint_at(screen_state, &pt, screen_state.screen);
                if (new_hint >= 0 && new_hint != screen_state.hint_hover) {
                    audio.play(SoundId::Hover);
                }
                screen_state.hint_hover = new_hint;
                const int new_overlay =
                    overlay_at(screen_state, &pt, screen_state.screen, paused, game_over_active,
                               game_won_active);
                if (new_overlay >= 0 && new_overlay != screen_state.overlay_hover) {
                    audio.play(SoundId::Hover);
                }
                screen_state.overlay_hover = new_overlay;
                if (screen_state.screen == Screen::Settings) {
                    if (screen_state.settings_info_popup) {
                        screen_state.settings_hover = -1;
                        screen_state.settings_data_hover = -1;
                        screen_state.settings_export_hover = -1;
                        screen_state.settings_import_hover = -1;
                        SDL_Point spt{event.motion.x, event.motion.y};
                        const int new_hover = SDL_PointInRect(&spt, &screen_state.settings_info_ok_rect) ? 0 : -1;
                        if (new_hover >= 0 && new_hover != screen_state.settings_info_hover) audio.play(SoundId::Hover);
                        screen_state.settings_info_hover = new_hover;
                    } else if (screen_state.settings_import_confirm_popup) {
                        screen_state.settings_hover = -1;
                        screen_state.settings_data_hover = -1;
                        screen_state.settings_export_hover = -1;
                        screen_state.settings_import_hover = -1;
                        SDL_Point spt{event.motion.x, event.motion.y};
                        int new_hover = -1;
                        if (SDL_PointInRect(&spt, &screen_state.settings_import_confirm_no)) new_hover = 0;
                        else if (SDL_PointInRect(&spt, &screen_state.settings_import_confirm_yes)) new_hover = 1;
                        if (new_hover >= 0 && new_hover != screen_state.settings_import_confirm_hover) audio.play(SoundId::Hover);
                        screen_state.settings_import_confirm_hover = new_hover;
                    } else if (screen_state.settings_action_confirm_popup) {
                        screen_state.settings_hover = -1;
                        screen_state.settings_data_hover = -1;
                        screen_state.settings_export_hover = -1;
                        screen_state.settings_import_hover = -1;
                        SDL_Point spt{event.motion.x, event.motion.y};
                        int new_hover = -1;
                        if (SDL_PointInRect(&spt, &screen_state.settings_action_confirm_no)) new_hover = 0;
                        else if (SDL_PointInRect(&spt, &screen_state.settings_action_confirm_yes)) new_hover = 1;
                        if (new_hover >= 0 && new_hover != screen_state.settings_action_confirm_hover) audio.play(SoundId::Hover);
                        screen_state.settings_action_confirm_hover = new_hover;
                    } else if (screen_state.settings_import_popup) {
                        screen_state.settings_hover = -1;
                        screen_state.settings_data_hover = -1;
                        screen_state.settings_export_hover = -1;
                        SDL_Point spt{event.motion.x, event.motion.y};
                        int new_hover = -1;
                        if (SDL_PointInRect(&spt, &screen_state.settings_import_cancel_rect)) new_hover = 0;
                        else if (SDL_PointInRect(&spt, &screen_state.settings_import_import_rect)) new_hover = 1;
                        if (new_hover >= 0 && new_hover != screen_state.settings_import_hover) audio.play(SoundId::Hover);
                        screen_state.settings_import_hover = new_hover;
                    } else if (screen_state.settings_export_popup) {
                        screen_state.settings_hover = -1;
                        screen_state.settings_data_hover = -1;
                        screen_state.settings_import_hover = -1;
                        SDL_Point spt{event.motion.x, event.motion.y};
                        int new_export_hover = -1;
                        if (SDL_PointInRect(&spt, &screen_state.settings_export_cancel_rect)) {
                            new_export_hover = 0;
                        } else if (SDL_PointInRect(&spt, &screen_state.settings_export_export_rect)) {
                            new_export_hover = 1;
                        }
                        if (new_export_hover >= 0 &&
                            new_export_hover != screen_state.settings_export_hover) {
                            audio.play(SoundId::Hover);
                        }
                        screen_state.settings_export_hover = new_export_hover;
                    } else if (screen_state.settings_data_popup) {
                        screen_state.settings_hover = -1;
                        SDL_Point spt{event.motion.x, event.motion.y};
                        screen_state.settings_data_hover = -1;
                        if (SDL_PointInRect(&spt, &screen_state.settings_data_copy_rect)) screen_state.settings_data_hover = 0;
                        else if (SDL_PointInRect(&spt, &screen_state.settings_data_back_rect)) screen_state.settings_data_hover = 1;

                        if (screen_state.settings_data_scroll_drag) {
                            if (event.motion.state & SDL_BUTTON_LMASK) {
                                const SDL_Rect& track = screen_state.settings_data_scroll_track;
                                const int max_scroll = screen_state.settings_data_scroll_max;
                                const int thumb_h = screen_state.settings_data_scroll_thumb.h;
                                const int travel = std::max(1, track.h - thumb_h);
                                int thumb_y = event.motion.y - screen_state.settings_data_drag_grab_dy;
                                const int min_y = track.y;
                                const int max_y = track.y + travel;
                                if (thumb_y < min_y) thumb_y = min_y;
                                if (thumb_y > max_y) thumb_y = max_y;
                                screen_state.settings_data_scroll =
                                    (max_scroll <= 0) ? 0 : ((thumb_y - track.y) * max_scroll / travel);
                            } else {
                                screen_state.settings_data_scroll_drag = false;
                            }
                        }
                    } else {
                        if (screen_state.settings_bar_drag) {
                            if (event.motion.state & SDL_BUTTON_LMASK) {
                                const SDL_Rect& track = screen_state.settings_bar_track;
                                const SDL_Rect& thumb = screen_state.settings_bar_thumb;
                                const int max_scroll = screen_state.settings_bar_max_scroll;
                                const int travel = std::max(1, track.h - thumb.h);
                                int thumb_y = event.motion.y - screen_state.settings_bar_grab_dy;
                                if (thumb_y < track.y) thumb_y = track.y;
                                if (thumb_y > track.y + travel) thumb_y = track.y + travel;
                                auto& scroll_ref = (screen_state.settings_tab == SETTINGS_TAB_DATA)
                                                       ? screen_state.settings_scroll
                                                       : screen_state.settings_panel_scroll;
                                scroll_ref =
                                    (max_scroll <= 0)
                                        ? 0
                                        : ((thumb_y - track.y) * max_scroll / travel);
                            } else {
                                screen_state.settings_bar_drag = false;
                            }
                        }
                        if (screen_state.settings_drag >= 0) {
                            if (event.motion.state & SDL_BUTTON_LMASK) {
                                set_setting_from_x(screen_state.settings_drag, event.motion.x);
                            } else {
                                screen_state.settings_drag = -1;
                            }
                        }
                        const int new_setting_hover = settings_at(screen_state, &pt);
                        const bool tab_selected =
                            new_setting_hover >= 100 &&
                            (new_setting_hover - 100) == screen_state.settings_tab;
                        const bool dimmed_hover =
                            (new_setting_hover >= 0 && new_setting_hover < SETTING_COUNT &&
                             settings_item_dimmed(settings, new_setting_hover)) ||
                            (new_setting_hover >= 200 &&
                             settings_item_dimmed(settings, new_setting_hover - 200));
                        if (new_setting_hover >= 0 &&
                            new_setting_hover != screen_state.settings_hover &&
                            !tab_selected && !dimmed_hover) {
                            audio.play(SoundId::Hover);
                        }
                        screen_state.settings_hover = new_setting_hover;
                    }
                } else if (screen_state.screen == Screen::Skins) {
                    screen_state.skins_bar_drag = false;
                    screen_state.skins_drag = false;
                    screen_state.skins_drag_moved = false;
                    const int new_skin_hover = skins_at(screen_state, &pt);
                    const bool on_selected =
                        new_skin_hover >= 0 && new_skin_hover < SKIN_COUNT &&
                        new_skin_hover == current_skin_index();
                    if (new_skin_hover >= 0 && new_skin_hover != screen_state.skins_hover &&
                        !on_selected) {
                        audio.play(SoundId::Hover);
                    }
                    screen_state.skins_hover = new_skin_hover;
                } else if (screen_state.screen == Screen::Menu) {
                    MenuLayout ml = menu_layout(ui, ui.lay_w(), ui.lay_h());
                    int new_menu_hover = -1;
                    for (int i = 0; i < MENU_COUNT; ++i) {
                        if (SDL_PointInRect(&pt, &ml.buttons[i])) {
                            new_menu_hover = i;
                            break;
                        }
                    }
                    if (new_menu_hover >= 0 &&
                        new_menu_hover != screen_state.menu_hover &&
                        new_menu_hover != screen_state.menu_index) {
                        audio.play(SoundId::Hover);
                    }
                    screen_state.menu_hover = new_menu_hover;
                    if (new_menu_hover >= 0) screen_state.menu_index = new_menu_hover;
                } else if (screen_state.screen == Screen::Update) {
                    const int new_link_hover =
                        screen_state.update_link_hit.w > 0 &&
                                SDL_PointInRect(&pt, &screen_state.update_link_hit)
                            ? 0
                            : -1;
                    if (new_link_hover >= 0 &&
                        new_link_hover != screen_state.update_link_hover) {
                        audio.play(SoundId::Hover);
                    }
                    screen_state.update_link_hover = new_link_hover;
                } else if (screen_state.screen == Screen::Credits) {
                    SDL_Rect link_rects[CREDIT_LINK_COUNT];
                    credit_link_rects(ui, ui.lay_w(), ui.lay_h(), link_rects);
                    int new_credit_hover = -1;
                    for (int i = 0; i < CREDIT_LINK_COUNT; ++i) {
                        if (SDL_PointInRect(&pt, &link_rects[i])) {
                            new_credit_hover = i;
                            break;
                        }
                    }
                    if (new_credit_hover >= 0 &&
                        new_credit_hover != screen_state.credit_hover) {
                        audio.play(SoundId::Hover);
                    }
                    screen_state.credit_hover = new_credit_hover;
                }
            } else if (event.type == SDL_MOUSEBUTTONDOWN) {
                // только ЛКМ: правый клик не должен жать оверлеи и подсказки
                if (event.button.button != SDL_BUTTON_LEFT) continue;
                SDL_Point pt{event.button.x, event.button.y};
                screen_state.ui_mouse_captured = false;
                ui_press_click_played = false;
                // Помечаем реальное нажатие по интерактивному элементу (для звука отжатия).
                if (screen_state.screen == Screen::Menu) {
                    MenuLayout ml = menu_layout(ui, ui.lay_w(), ui.lay_h());
                    for (int i = 0; i < MENU_COUNT; ++i) {
                        if (SDL_PointInRect(&pt, &ml.buttons[i])) { screen_state.ui_mouse_captured = true; break; }
                    }
                } else if (screen_state.screen == Screen::Skins) {
                    screen_state.ui_mouse_captured = skins_at(screen_state, &pt) >= 0 ||
                                                     (screen_state.skins_bar_track.w > 0 &&
                                                      SDL_PointInRect(&pt, &screen_state.skins_bar_track));
                } else if (screen_state.screen == Screen::Settings) {
                    if (screen_state.settings_info_popup) {
                        screen_state.ui_mouse_captured =
                            SDL_PointInRect(&pt, &screen_state.settings_info_ok_rect);
                    } else if (screen_state.settings_import_confirm_popup) {
                        screen_state.ui_mouse_captured =
                            SDL_PointInRect(&pt, &screen_state.settings_import_confirm_yes) ||
                            SDL_PointInRect(&pt, &screen_state.settings_import_confirm_no);
                    } else if (screen_state.settings_action_confirm_popup) {
                        screen_state.ui_mouse_captured =
                            SDL_PointInRect(&pt, &screen_state.settings_action_confirm_yes) ||
                            SDL_PointInRect(&pt, &screen_state.settings_action_confirm_no);
                    } else if (screen_state.settings_import_popup) {
                        screen_state.ui_mouse_captured =
                            SDL_PointInRect(&pt, &screen_state.settings_import_cancel_rect) ||
                            SDL_PointInRect(&pt, &screen_state.settings_import_import_rect);
                    } else if (screen_state.settings_export_popup) {
                        screen_state.ui_mouse_captured =
                            SDL_PointInRect(&pt, &screen_state.settings_export_cancel_rect) ||
                            SDL_PointInRect(&pt, &screen_state.settings_export_export_rect);
                    } else if (screen_state.settings_data_popup) {
                        screen_state.ui_mouse_captured =
                            SDL_PointInRect(&pt, &screen_state.settings_data_copy_rect) ||
                            SDL_PointInRect(&pt, &screen_state.settings_data_back_rect) ||
                            SDL_PointInRect(&pt, &screen_state.settings_data_scroll_track);
                    } else {
                        screen_state.ui_mouse_captured = settings_at(screen_state, &pt) >= 0;
                    }
                } else if (screen_state.screen == Screen::Credits) {
                    screen_state.ui_mouse_captured = true; // любой клик обрабатывается (ссылка или возврат)
                } else if (screen_state.screen == Screen::Update) {
                    screen_state.ui_mouse_captured = true; // любой клик обрабатывается (ссылка или возврат)
                } else if (screen_state.screen == Screen::Game) {
                    screen_state.ui_mouse_captured =
                        overlay_at(screen_state, &pt, screen_state.screen, paused, game_over_active, game_won_active) >= 0 ||
                        hint_at(screen_state, &pt, screen_state.screen) >= 0;
                } else if (screen_state.screen == Screen::ExitPrompt) {
                    screen_state.ui_mouse_captured = hint_at(screen_state, &pt, screen_state.screen) >= 0;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_info_popup) {
                    if (SDL_PointInRect(&pt, &screen_state.settings_info_ok_rect)) {
                        close_info_popup();
                        play_ui_click();
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_import_confirm_popup) {
                    if (SDL_PointInRect(&pt, &screen_state.settings_import_confirm_no)) {
                        close_import_confirm_popup();
                        play_ui_click();
                    } else if (SDL_PointInRect(&pt, &screen_state.settings_import_confirm_yes)) {
                        close_import_confirm_popup();
                        play_ui_click();
                        do_import_from_selected_path();
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_action_confirm_popup) {
                    if (SDL_PointInRect(&pt, &screen_state.settings_action_confirm_no)) {
                        close_action_confirm_popup();
                        play_ui_click();
                    } else if (SDL_PointInRect(&pt, &screen_state.settings_action_confirm_yes)) {
                        const int kind = screen_state.settings_action_confirm_kind;
                        close_action_confirm_popup();
                        play_ui_click();
                        if (kind == 1) {
                            remove_file(scores_path);
                            remove_file(scores_path + ".lock");
                            remove_file(legacy_scores_path);
                            remove_file(legacy_scores_path + ".lock");
                            best_score = 0;
                            pending_best = 0;
                            log_event("DATA deleted scores");
                        } else if (kind == 2) {
                            remove_file(settings_path);
                            remove_file(legacy_settings_path);
                            settings = default_settings();
                            apply_settings_to_audio();
                            apply_vsync_setting();
                            log_event("DATA deleted settings -> defaults");
                            screen_to_menu();
                        } else if (kind == 3) {
                            do_delete_all_data();
                        }
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_import_popup) {
                    if (SDL_PointInRect(&pt, &screen_state.settings_import_cancel_rect)) {
                        close_import_popup();
                        play_ui_click();
                    } else if (SDL_PointInRect(&pt, &screen_state.settings_import_import_rect)) {
                        play_ui_click();
                        if (screen_state.settings_import_path.empty()) {
                            screen_state.settings_import_error = "Path cannot be empty";
                        } else {
                            const std::string p = screen_state.settings_import_path;
                            close_import_popup();
                            screen_state.settings_import_path = p;
                            open_import_confirm_popup();
                        }
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_export_popup) {
                    if (SDL_PointInRect(&pt, &screen_state.settings_export_cancel_rect)) {
                        close_export_popup();
                        play_ui_click();
                    } else if (SDL_PointInRect(&pt, &screen_state.settings_export_export_rect)) {
                        play_ui_click();
                        if (export_to_path(screen_state.settings_export_path)) {
                            close_export_popup();
                        }
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_data_popup) {
                    SDL_Point spt{event.button.x, event.button.y};
                    if (SDL_PointInRect(&spt, &screen_state.settings_data_copy_rect)) {
                        SDL_SetClipboardText(screen_state.settings_data_json.c_str());
                        screen_state.settings_data_copied = true;
                        screen_state.settings_data_copied_start = SDL_GetTicks();
                        screen_state.settings_data_copied_until = screen_state.settings_data_copied_start + 1500;
                        play_ui_click();
                    } else if (SDL_PointInRect(&spt, &screen_state.settings_data_back_rect)) {
                        screen_state.settings_data_popup = false;
                        screen_state.settings_data_scroll_drag = false;
                        screen_state.settings_data_copied = false;
                        play_ui_click();
                    } else if (screen_state.settings_data_scroll_max > 0) {
                        const SDL_Rect& track = screen_state.settings_data_scroll_track;
                        const SDL_Rect& thumb = screen_state.settings_data_scroll_thumb;
                        if (SDL_PointInRect(&spt, &thumb)) {
                            screen_state.settings_data_scroll_drag = true;
                            screen_state.settings_data_drag_grab_dy = spt.y - thumb.y;
                        } else if (SDL_PointInRect(&spt, &track)) {
                            // Клик по треку: прыгаем так, чтобы центр thumb оказался под мышью.
                            const int travel = std::max(1, track.h - thumb.h);
                            int thumb_y = spt.y - thumb.h / 2;
                            const int min_y = track.y;
                            const int max_y = track.y + travel;
                            if (thumb_y < min_y) thumb_y = min_y;
                            if (thumb_y > max_y) thumb_y = max_y;
                            screen_state.settings_data_scroll =
                                (thumb_y - track.y) * screen_state.settings_data_scroll_max / travel;
                            screen_state.settings_data_scroll_drag = true;
                            screen_state.settings_data_drag_grab_dy = spt.y - thumb_y;
                        }
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Game) {
                    int oidx = overlay_at(screen_state, &pt, screen_state.screen, paused,
                                          game_over_active, game_won_active);
                    if (oidx >= 0) {
                        run_hint(screen_state.overlay_buttons[oidx].action);
                        screen_state.overlay_hover = -1;
                    } else {
                        int idx = hint_at(screen_state, &pt, screen_state.screen);
                        if (idx >= 0) run_hint(screen_state.hint_actions[idx]);
                    }
                } else if (screen_state.screen == Screen::Skins) {
                    const int item = skins_at(screen_state, &pt);
                    if (item == SKINS_ITEM_UP) {
                        apply_skin_index(current_skin_index() - 1);
                        play_ui_click();
                    } else if (item == SKINS_ITEM_DOWN) {
                        apply_skin_index(current_skin_index() + 1);
                        play_ui_click();
                    } else if (item == SKINS_ITEM_BACK) {
                        play_ui_click();
                        screen_to_menu();
                    }
                } else if (screen_state.screen == Screen::Menu) {
                    MenuLayout ml = menu_layout(ui, ui.lay_w(), ui.lay_h());
                    for (int i = 0; i < MENU_COUNT; ++i) {
                        if (SDL_PointInRect(&pt, &ml.buttons[i])) {
                            screen_state.menu_index = i;
                            activate(i);
                            break;
                        }
                    }
                } else if (screen_state.screen == Screen::Credits) {
                    SDL_Rect link_rects[CREDIT_LINK_COUNT];
                    credit_link_rects(ui, ui.lay_w(), ui.lay_h(), link_rects);
                    bool opened = false;
                    for (int i = 0; i < CREDIT_LINK_COUNT; ++i) {
                        if (SDL_PointInRect(&pt, &link_rects[i])) {
                            play_ui_click();
                            open_url(CREDIT_LINKS[i].url, log_line);
                            opened = true;
                            break;
                        }
                    }
                    if (!opened) {
                        if (hint_at(screen_state, &pt, screen_state.screen) >= 0) {
                            play_ui_click();
                        }
                        screen_to_menu();
                    }
                } else if (screen_state.screen == Screen::Update) {
                    if (screen_state.update_link_hit.w > 0 &&
                        SDL_PointInRect(&pt, &screen_state.update_link_hit) &&
                        !updates.url().empty()) {
                        play_ui_click();
                        open_url(updates.url(), log_line);
                    } else {
                        if (hint_at(screen_state, &pt, screen_state.screen) >= 0) {
                            play_ui_click();
                        }
                        screen_to_menu();
                    }
                } else if (screen_state.screen == Screen::Settings) {
                    if (screen_state.settings_bar_max_scroll > 0) {
                        const SDL_Rect& track = screen_state.settings_bar_track;
                        const SDL_Rect& thumb = screen_state.settings_bar_thumb;
                        auto& scroll_ref = (screen_state.settings_tab == SETTINGS_TAB_DATA)
                                               ? screen_state.settings_scroll
                                               : screen_state.settings_panel_scroll;
                        if (SDL_PointInRect(&pt, &thumb)) {
                            screen_state.settings_bar_drag = true;
                            screen_state.settings_bar_grab_dy = pt.y - thumb.y;
                            play_ui_click();
                            continue;
                        }
                        if (SDL_PointInRect(&pt, &track)) {
                            const int travel = std::max(1, track.h - thumb.h);
                            int thumb_y = pt.y - thumb.h / 2;
                            const int min_y = track.y;
                            const int max_y = track.y + travel;
                            if (thumb_y < min_y) thumb_y = min_y;
                            if (thumb_y > max_y) thumb_y = max_y;
                            scroll_ref =
                                (thumb_y - track.y) * screen_state.settings_bar_max_scroll / travel;
                            screen_state.settings_bar_drag = true;
                            screen_state.settings_bar_grab_dy = pt.y - thumb_y;
                            play_ui_click();
                            continue;
                        }
                    }
                    const int item = settings_at(screen_state, &pt);
                    if (item >= 200) {
                        // Иконка подсказки: звук не нужен, tooltip показывается по hover.
                    } else if (item >= 100 && item < 100 + SETTINGS_TAB_COUNT) {
                        stop_fps_input(true);
                        const int tab = item - 100;
                        if (tab != screen_state.settings_tab) {
                            screen_state.settings_tab = tab;
                            screen_state.settings_drag = -1;
                            screen_state.settings_bar_drag = false;
                            screen_state.settings_scroll = 0;
                            screen_state.settings_panel_scroll = 0;
                            screen_state.settings_confirm_action = 0;
                            screen_state.settings_data_popup = false;
                            screen_state.settings_export_popup = false;
                            screen_state.settings_export_hover = -1;
                            screen_state.settings_export_error.clear();
                            play_ui_click();
                        }
                    } else if (item == SETTING_BACK) {
                        stop_fps_input(true);
                        play_ui_click();
                        screen_to_menu();
                    } else if (item == SETTING_FPS_LIMIT) {
                        if (!settings_item_dimmed(settings, item)) {
                            if (!screen_state.settings_fps_input_active) start_fps_input();
                        } else {
                            stop_fps_input(true);
                        }
                    } else if (item == SETTING_DATA_SHOW) {
                        stop_fps_input(true);
                        screen_state.settings_confirm_action = 0;
                        screen_state.settings_data_popup = true;
                        screen_state.settings_export_popup = false;
                        screen_state.settings_data_scroll = 0;
                        screen_state.settings_data_scroll_drag = false;
                        screen_state.settings_bar_drag = false;
                        screen_state.settings_data_lines_cache_valid = false;
                        play_ui_click();
                    } else if (item == SETTING_DATA_EXPORT) {
                        stop_fps_input(true);
                        screen_state.settings_confirm_action = 0;
                        play_ui_click();
                        const SaveDialogResult dlg = show_save_file_dialog(
                            "Export KSnake data",
                            make_default_export_path(),
                            "JSON files", "*.json");
                        if (dlg.status == SaveDialogStatus::Chosen) {
                            log_event("DATA export dialog path=%s", dlg.path.c_str());
                            export_to_path(dlg.path);
                        } else if (dlg.status == SaveDialogStatus::Unavailable) {
                            log_event("DATA export dialog unavailable, using path input");
                            open_export_popup();
                        } else {
                            log_event("DATA export dialog cancelled");
                        }
                    } else if (item == SETTING_DATA_IMPORT) {
                        stop_fps_input(true);
                        screen_state.settings_confirm_action = 0;
                        play_ui_click();
                        const SaveDialogResult dlg = show_open_file_dialog(
                            "Import KSnake data",
                            last_export_path.empty() ? export_path : last_export_path,
                            "JSON files", "*.json");
                        if (dlg.status == SaveDialogStatus::Chosen) {
                            screen_state.settings_import_path = dlg.path;
                            open_import_confirm_popup();
                            log_event("DATA import dialog path=%s", dlg.path.c_str());
                        } else if (dlg.status == SaveDialogStatus::Unavailable) {
                            log_event("DATA import dialog unavailable, using path input");
                            open_import_popup(last_export_path.empty() ? export_path : last_export_path);
                        } else {
                            log_event("DATA import dialog cancelled");
                        }
                    } else if (item == SETTING_DATA_DELETE_SCORES) {
                        open_action_confirm_popup(1);
                        play_ui_click();
                    } else if (item == SETTING_DATA_DELETE_SETTINGS) {
                        open_action_confirm_popup(2);
                        play_ui_click();
                    } else if (item == SETTING_DATA_DELETE_ALL) {
                        open_action_confirm_popup(3);
                        play_ui_click();
                    } else if (item >= 0 && item < SETTING_COUNT) {
                        stop_fps_input(true);
                        if (settings_is_slider(item)) {
                            if (!settings_item_dimmed(settings, item) &&
                                SDL_PointInRect(&pt, &screen_state.settings_tracks[item])) {
                                screen_state.settings_drag = item;
                                if (!set_setting_from_x(item, pt.x)) {
                                    play_ui_click();
                                }
                            }
                        } else if (item == SETTING_MUTE || item == SETTING_PITCH_ENABLED ||
                                   item == SETTING_CLICK_SOUNDS ||
                                   item == SETTING_FULLSCREEN || item == SETTING_SHOW_FPS ||
                                   item == SETTING_HIDE_CURSOR || item == SETTING_VSYNC ||
                                   item == SETTING_FPS_UNLOCK) {
                            if (!settings_item_dimmed(settings, item) || item == SETTING_VSYNC ||
                                item == SETTING_FPS_UNLOCK) {
                                toggle_setting(item);
                            }
                        }
                    } else {
                        stop_fps_input(true);
                    }
                } else {
                    int idx = hint_at(screen_state, &pt, screen_state.screen);
                    if (idx >= 0) run_hint(screen_state.hint_actions[idx]);
                }
            } else if (event.type == SDL_MOUSEBUTTONUP) {
                if (event.button.button == SDL_BUTTON_LEFT) {
                    const bool was_drag = screen_state.settings_drag >= 0 ||
                                          screen_state.settings_bar_drag ||
                                          screen_state.settings_data_scroll_drag ||
                                          screen_state.skins_bar_drag;
                    const bool had_press = screen_state.ui_mouse_captured || was_drag;
                    screen_state.settings_drag = -1;
                    screen_state.settings_bar_drag = false;
                    screen_state.settings_data_scroll_drag = false;
                    screen_state.skins_bar_drag = false;
                    screen_state.skins_drag = false;
                    screen_state.skins_drag_moved = false;
                    screen_state.skins_press_index = -1;
                    screen_state.ui_mouse_captured = false;
                    // Звук отжатия только если для этого нажатия реально играл звук нажатия.
                    if (had_press && ui_press_click_played) {
                        audio.play(SoundId::Release, false, 0.82f, 0.65f);
                    }
                    ui_press_click_played = false;
                }
            } else if (event.type == SDL_TEXTINPUT) {
                if (screen_state.screen == Screen::Settings &&
                    screen_state.settings_export_popup) {
                    if (append_path_text(screen_state.settings_export_path, event.text.text)) {
                        screen_state.settings_export_error.clear();
                    }
                } else if (screen_state.screen == Screen::Settings &&
                    screen_state.settings_import_popup) {
                    if (append_path_text(screen_state.settings_import_path, event.text.text)) {
                        screen_state.settings_import_error.clear();
                    }
                } else if (screen_state.screen == Screen::Settings &&
                    screen_state.settings_fps_input_active) {
                    for (const char* p = event.text.text; *p; ++p) {
                        if (*p < '0' || *p > '9') continue;
                        const uint64_t now_ticks = SDL_GetTicks64();
                        if (screen_state.settings_fps_input == u8"∞") {
                            if (screen_state.settings_fps_inf_at_ms != 0 &&
                                now_ticks - screen_state.settings_fps_inf_at_ms < 150) {
                                continue; // кд после установки бесконечности
                            }
                            screen_state.settings_fps_input.clear();
                            screen_state.settings_fps_inf_at_ms = 0;
                        }
                        if (screen_state.settings_fps_input.empty() && *p == '0') {
                            continue; // первая цифра не может быть нулём
                        }
                        if (screen_state.settings_fps_input.size() >= 5) {
                            // Уже 5 цифр (например 10000): ещё одна цифра означает > max.
                            screen_state.settings_fps_input = u8"∞";
                            screen_state.settings_fps_inf_at_ms = SDL_GetTicks64();
                            continue;
                        }
                        std::string next = screen_state.settings_fps_input;
                        next.push_back(*p);
                        int val = 0;
                        try { val = std::stoi(next); } catch (...) { val = 0; }
                        if (val > SETTINGS_FPS_LIMIT_MAX) {
                            screen_state.settings_fps_input = u8"∞";
                            screen_state.settings_fps_inf_at_ms = SDL_GetTicks64();
                        } else {
                            screen_state.settings_fps_input = next;
                        }
                    }
                }
            } else if (event.type == SDL_MOUSEWHEEL) {
                if (screen_state.screen == Screen::Settings && (screen_state.settings_export_popup || screen_state.settings_import_popup || screen_state.settings_import_confirm_popup || screen_state.settings_action_confirm_popup || screen_state.settings_info_popup)) {
                    // Модальное окно не прокручивает содержимое под ним.
                } else if (screen_state.screen == Screen::Settings && screen_state.settings_data_popup && event.wheel.y != 0) {
                    const int dir = event.wheel.y > 0 ? -1 : 1;
                    screen_state.settings_data_scroll =
                        std::max(0, std::min(screen_state.settings_data_scroll_max,
                                             screen_state.settings_data_scroll + dir * ui.px(40)));
                } else if (screen_state.screen == Screen::Settings && event.wheel.y != 0) {
                    int mx = 0, my = 0;
                    SDL_GetMouseState(&mx, &my);
                    SDL_Point pt{mx, my};
                    const int item = settings_at(screen_state, &pt);
                    const int dir = event.wheel.y > 0 ? 1 : -1;
                    if (screen_state.settings_tab == SETTINGS_TAB_DATA) {
                        screen_state.settings_scroll =
                            std::max(0, screen_state.settings_scroll - dir * ui.px(32));
                    } else if (item == SETTING_VOLUME && !settings_item_dimmed(settings, item)) {
                        const int next = std::clamp(settings.volume + dir, SETTINGS_VOLUME_MIN,
                                                    SETTINGS_VOLUME_MAX);
                        if (next != settings.volume) {
                            settings.volume = next;
                            settings_changed(true);
                        }
                    } else if (item == SETTING_PITCH_RANGE &&
                               !settings_item_dimmed(settings, item)) {
                        const int next = std::clamp(settings.pitch_percent + dir,
                                                    SETTINGS_PITCH_MIN, SETTINGS_PITCH_MAX);
                        if (next != settings.pitch_percent) {
                            settings.pitch_percent = next;
                            settings_changed(true);
                        }
                    } else {
                        // Колесо не переключает обычные toggle-ползунки, только скроллит вкладку.
                        screen_state.settings_panel_scroll =
                            std::max(0, screen_state.settings_panel_scroll - dir * ui.px(32));
                    }
                } else if (screen_state.screen == Screen::Skins && event.wheel.y != 0) {
                    // Скролл мышкой в меню скинов отключён.
                }
            } else if (event.type == SDL_KEYDOWN) {
                if (event.key.repeat) continue;
                SDL_Scancode sc = event.key.keysym.scancode;
                if (screen_state.screen == Screen::Settings && screen_state.settings_data_popup) {
                    if (sc == SDL_SCANCODE_UP) {
                        screen_state.settings_data_scroll =
                            std::max(0, screen_state.settings_data_scroll - ui.px(24));
                        continue;
                    } else if (sc == SDL_SCANCODE_DOWN) {
                        screen_state.settings_data_scroll =
                            std::min(screen_state.settings_data_scroll_max,
                                     screen_state.settings_data_scroll + ui.px(24));
                        continue;
                    } else if (sc == SDL_SCANCODE_PAGEUP) {
                        screen_state.settings_data_scroll =
                            std::max(0, screen_state.settings_data_scroll - ui.px(240));
                        continue;
                    } else if (sc == SDL_SCANCODE_PAGEDOWN) {
                        screen_state.settings_data_scroll =
                            std::min(screen_state.settings_data_scroll_max,
                                     screen_state.settings_data_scroll + ui.px(240));
                        continue;
                    } else if (sc == SDL_SCANCODE_ESCAPE) {
                        screen_state.settings_data_popup = false;
                        screen_state.settings_data_scroll_drag = false;
                        screen_state.settings_data_copied = false;
                        play_ui_click();
                        continue;
                    } else if (sc == SDL_SCANCODE_F11) {
                        // Разрешаем fullscreen в просмотре данных.
                    } else {
                        continue;
                    }
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_info_popup) {
                    if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == SDL_SCANCODE_SPACE) {
                        close_info_popup();
                        play_ui_click();
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_import_confirm_popup) {
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        close_import_confirm_popup();
                        play_ui_click();
                    } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
                        close_import_confirm_popup();
                        play_ui_click();
                        do_import_from_selected_path();
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_action_confirm_popup) {
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        close_action_confirm_popup();
                        play_ui_click();
                    } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
                        // Опасные действия подтверждаем только кликом по кнопке.
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_import_popup) {
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        close_import_popup();
                        play_ui_click();
                    } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
                        if (screen_state.settings_import_path.empty()) {
                            screen_state.settings_import_error = "Path cannot be empty";
                        } else {
                            close_import_popup();
                            open_import_confirm_popup();
                            play_ui_click();
                        }
                    } else if (sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE) {
                        utf8_pop_back(screen_state.settings_import_path);
                        screen_state.settings_import_error.clear();
                    } else if ((event.key.keysym.mod & KMOD_CTRL) && sc == SDL_SCANCODE_V) {
                        char* clip = SDL_GetClipboardText();
                        bool changed = false;
                        if (clip) {
                            changed = append_path_text(screen_state.settings_import_path, clip);
                            SDL_free(clip);
                        }
                        if (changed) screen_state.settings_import_error.clear();
                    }
                    continue;
                }
                if (screen_state.screen == Screen::Settings && screen_state.settings_export_popup) {
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        close_export_popup();
                        play_ui_click();
                    } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
                        if (export_to_path(screen_state.settings_export_path)) {
                            close_export_popup();
                            play_ui_click();
                        }
                    } else if (sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE) {
                        utf8_pop_back(screen_state.settings_export_path);
                        screen_state.settings_export_error.clear();
                    } else if ((event.key.keysym.mod & KMOD_CTRL) && sc == SDL_SCANCODE_V) {
                        char* clip = SDL_GetClipboardText();
                        bool changed = false;
                        if (clip) {
                            changed = append_path_text(screen_state.settings_export_path, clip);
                            SDL_free(clip);
                        }
                        if (changed) screen_state.settings_export_error.clear();
                    }
                    continue;
                }

                if (sc == SDL_SCANCODE_F11) {
                    toggle_fullscreen();
                    continue;
                }

                if (screen_state.screen == Screen::Menu) {
                    switch (sc) {
                        case SDL_SCANCODE_UP:
                            screen_state.menu_index =
                                (screen_state.menu_index + MENU_COUNT - 1) % MENU_COUNT;
                            audio.play(SoundId::Hover);
                            break;
                        case SDL_SCANCODE_DOWN:
                            screen_state.menu_index = (screen_state.menu_index + 1) % MENU_COUNT;
                            audio.play(SoundId::Hover);
                            break;
                        case SDL_SCANCODE_RETURN:
                        case SDL_SCANCODE_SPACE:
                            activate(screen_state.menu_index);
                            break;
                        case SDL_SCANCODE_P:
                            activate(MENU_PLAY);
                            break;
                        case SDL_SCANCODE_1:
                        case SDL_SCANCODE_2:
                        case SDL_SCANCODE_3:
                        case SDL_SCANCODE_4:
                        case SDL_SCANCODE_5:
                        case SDL_SCANCODE_6:
                        case SDL_SCANCODE_7:
                            activate(sc - SDL_SCANCODE_1);
                            break;
                        case SDL_SCANCODE_ESCAPE:
                            play_ui_click();
                            screen_state.screen = Screen::ExitPrompt;
                            break;
                        default:
                            break;
                    }
                } else if (screen_state.screen == Screen::ExitPrompt) {
                    if (sc == SDL_SCANCODE_RETURN) {
                        run_hint(HintAction::Confirm);
                    } else if (!key_blocked(sc)) {
                        run_hint(HintAction::Cancel);
                    }
                } else if (screen_state.screen == Screen::Credits) {
                    if (!key_blocked(sc)) {
                        play_ui_click();
                        screen_state.credit_hover = -1;
                        log_event("CREDITS key sc=%d to menu", static_cast<int>(sc));
                        screen_to_menu();
                    }
                } else if (screen_state.screen == Screen::Update) {
                    if (!key_blocked(sc)) {
                        play_ui_click();
                        screen_state.update_link_hover = -1;
                        screen_to_menu();
                    }
                } else if (screen_state.screen == Screen::Skins) {
                    if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_LEFT) {
                        if (apply_skin_index(current_skin_index() - 1)) {
                            play_ui_click();
                        }
                    } else if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_RIGHT) {
                        if (apply_skin_index(current_skin_index() + 1)) {
                            play_ui_click();
                        }
                    } else if (sc == SDL_SCANCODE_ESCAPE) {
                        play_ui_click();
                        screen_to_menu();
                    }
                } else if (screen_state.screen == Screen::Settings) {
                    if (screen_state.settings_fps_input_active) {
                        if (sc == SDL_SCANCODE_ESCAPE) {
                            play_ui_click();
                            stop_fps_input(false);
                        } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
                            play_ui_click();
                            stop_fps_input(true);
                        } else if (sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE) {
                            if (screen_state.settings_fps_input == u8"∞") {
                                screen_state.settings_fps_input.clear();
                                screen_state.settings_fps_inf_at_ms = 0;
                            } else if (!screen_state.settings_fps_input.empty()) {
                                screen_state.settings_fps_input.pop_back();
                            }
                        }
                    } else if (sc == SDL_SCANCODE_ESCAPE) {
                        play_ui_click();
                        stop_fps_input(true);
                        screen_to_menu();
                    }
                } else {
                    if (game_over_active || game_won_active) {
                        if (sc == SDL_SCANCODE_SPACE || sc == SDL_SCANCODE_R) {
                            run_hint(HintAction::Restart);
                        } else if (sc == SDL_SCANCODE_ESCAPE) {
                            run_hint(HintAction::Menu);
                        }
                    } else if (paused) {
                        if (sc == SDL_SCANCODE_SPACE) {
                            run_hint(HintAction::Continue);
                            log_event("PAUSE off");
                        } else if (sc == SDL_SCANCODE_ESCAPE) {
                            run_hint(HintAction::Menu);
                            log_event("PAUSE to menu");
                        }
                    } else {
                        switch (sc) {
                            // WASD живёт рядом со стрелками: скан-коды не зависят
                            // от раскладки, поэтому набор работает и на кириллице.
                            case SDL_SCANCODE_UP:
                            case SDL_SCANCODE_W: game.queue_turn(0, -1); break;
                            case SDL_SCANCODE_DOWN:
                            case SDL_SCANCODE_S: game.queue_turn(0, 1); break;
                            case SDL_SCANCODE_LEFT:
                            case SDL_SCANCODE_A: game.queue_turn(-1, 0); break;
                            case SDL_SCANCODE_RIGHT:
                            case SDL_SCANCODE_D: game.queue_turn(1, 0); break;
                            case SDL_SCANCODE_ESCAPE:
                                paused = true;
                                log_event("PAUSE on");
                                break;
                            default:
                                break;
                        }
                    }
                }
            }
        }

        updates.poll();
        updates.animate_glow(static_cast<uint32_t>(frame_delta + 0.5));
        if (screen_state.screen != Screen::Update && updates.state() != UpdateState::Checking &&
            updates.background_due(SDL_GetTicks64())) {
            updates.start(true);
            updates.mark_checked();
            updates.schedule_next_background(SDL_GetTicks64());
            log_event("UPDATE background check again");
        }

        // Раз в kScoreRetryMs: либо повторяем несохранённый рекорд, либо
        // подтягиваем максимум, записанный другим экземпляром игры.
        const uint64_t score_tick = SDL_GetTicks64();
        if (score_tick >= next_score_sync_ms) {
            next_score_sync_ms = score_tick + kScoreRetryMs;
            if (pending_best > 0) {
                flush_pending_score();
            } else {
                sync_best_from_disk();
            }
        }

        // Доля текущего тика для плавной интерполяции отрисовки змейки. Вне
        // активной игры (Game Over, Won, меню) — 1.0: рисуем ровно текущие клетки.
        // На паузе значение НЕ пересчитывается и сохраняется с прошлого кадра, чтобы
        // голова замерла в своём под-клеточном положении, а не прищёлкнулась к центру
        // клетки.
        if (screen_state.screen != Screen::Game || game_over_active || game_won_active) {
            move_t = 1.0f;
        } else if (!paused) {
            igt_ms += frame_delta;
            move_acc += frame_delta;
            while (move_acc >= game.move_interval() && !game_over_active && !game_won_active) {
                move_acc -= game.move_interval();
                if (!step_game()) break;
            }
            uint32_t interval = game.move_interval();
            if (interval > 0) {
                move_t = static_cast<float>(move_acc / static_cast<double>(interval));
                if (move_t < 0.0f) move_t = 0.0f;
                if (move_t > 1.0f) move_t = 1.0f;
            }
        }

        update_cursor_visibility();
        draw_frame();

        SDL_RenderPresent(renderer);

        // С VSync SDL_RenderPresent сам блокируется на vblank, задавая темп по
        // частоте монитора (любой: 60/120/144/165/240+). Дополнительный SDL_Delay
        // поверх этого — двойная синхронизация: на 60 Гц он добавлял рывки и
        // задержку ввода, а на высокой частоте жёстко упирал цикл в 60 FPS.
        // Поэтому лимитируем кадры только когда VSync недоступен (software/dummy
        // renderer). При включённом SCFL используем пользовательский лимит FPS.
        const bool unlimited = settings.fps_unlock &&
                               settings.fps_limit == SETTINGS_FPS_LIMIT_UNLIMITED;
        const bool use_limiter = !vsync_active && !unlimited;
        if (use_limiter) {
            const int cap_hz = settings.fps_unlock
                                   ? std::clamp(settings.fps_limit, SETTINGS_FPS_LIMIT_MIN,
                                                SETTINGS_FPS_LIMIT_MAX)
                                   : target_hz;
            const int safe_hz = std::max(1, cap_hz);
            const double period_ms = 1000.0 / static_cast<double>(safe_hz);
            // Абсолютная сетка дедлайнов: пересыпание отдельного SDL_Delay не
            // копится, а следующий кадр дожидается на ту же сетку (или чуть
            // короче, если предыдущий проснулся поздно). При смене лимита или
            // переходе VSync/SCFL сетка начинается заново от текущего кадра.
            if (!limiter_active_prev || limiter_cap_hz_prev != safe_hz) {
                limiter_deadline_ms = frame_begin + period_ms;
                limiter_cap_hz_prev = safe_hz;
            } else {
                limiter_deadline_ms += period_ms;
            }
            limiter_active_prev = true;

            const double now_after = now_ms();
            // Кадр не успел за период (тяжёлый кадр/пауза): не копим долг и не
            // догоняем его серией мгновенных кадров.
            if (now_after - limiter_deadline_ms > period_ms) {
                limiter_deadline_ms = now_after;
            }

            // Последний ~1 мс добираем без сна: SDL_Delay на разрешении 1 мс
            // пересыпал и на 120 FPS стабильно давал только 110-117 кадров.
#ifdef _WIN32
            constexpr double kSpinMarginMs = 2.0;
#else
            constexpr double kSpinMarginMs = 1.0;
#endif
            for (;;) {
                const double remaining = limiter_deadline_ms - now_ms();
                if (remaining <= 0.0) break;
                if (remaining > kSpinMarginMs) {
                    // Округляем вниз: остаток доберём точным ожиданием.
                    SDL_Delay(static_cast<Uint32>(remaining - kSpinMarginMs));
                } else {
                    while (now_ms() < limiter_deadline_ms) {
                    }
                    break;
                }
            }
        } else {
            limiter_active_prev = false;
            limiter_cap_hz_prev = 0;
        }
    }

    // Выход из незавершённой партии (закрытие окна) тоже засчитывается:
    // любой достигнутый максимум сохраняется, а не только Game Over/Won.
    if (screen_state.screen == Screen::Game) {
        record_score(game.score());
    } else {
        flush_pending_score();
    }

    if (cursor_hidden) {
        SDL_ShowCursor(SDL_ENABLE);
        cursor_hidden = false;
    }
    live_redraw_uninstall();
    audio.shutdown();
    ui.destroy();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    log_event("END score=%d screen=%d", game.score(), static_cast<int>(screen_state.screen));
    if (log_fp) std::fclose(log_fp);
    return 0;
}

}  // namespace ks

int main(int argc, char* argv[]) {
    return ks::run(argc, argv);
}