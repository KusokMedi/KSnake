#pragma once

#include <string>

#include "skin.h"

namespace ks {

constexpr int SETTINGS_VOLUME_MIN = 0;
constexpr int SETTINGS_VOLUME_MAX = 100;
constexpr int SETTINGS_VOLUME_DEFAULT = 75;
constexpr int SETTINGS_PITCH_MIN = 0;
constexpr int SETTINGS_PITCH_MAX = 15;
constexpr int SETTINGS_PITCH_DEFAULT = 6;
constexpr int SETTINGS_FPS_LIMIT_MIN = 10;
constexpr int SETTINGS_FPS_LIMIT_MAX = 10000;
constexpr int SETTINGS_FPS_LIMIT_DEFAULT = 300;
constexpr int SETTINGS_FPS_LIMIT_UNLIMITED = 0; // без лимита (∞)

// Пользовательские настройки, сохраняются в settings.json в каталоге игры.
struct Settings {
    int volume = SETTINGS_VOLUME_DEFAULT;
    bool muted = false;
    bool pitch_enabled = true;
    int pitch_percent = SETTINGS_PITCH_DEFAULT;
    bool click_sounds = true;
    bool fullscreen_on_start = false;
    bool show_fps = false;
    bool hide_cursor = true;
    std::string skin = SKIN_DEFAULT_ID;
    bool vsync = true;
    bool fps_unlock = false;
    int fps_limit = SETTINGS_FPS_LIMIT_DEFAULT;
};

struct SettingsLoadResult {
    Settings settings;
    bool loaded = false;   // файл прочитан и разобран
    bool corrupt = false;  // файл есть, но JSON не разобран или это не объект
};

Settings default_settings();
// Приводит числовые поля к допустимым диапазонам.
Settings sanitize_settings(Settings s);

// Отсутствующий или нечитаемый файл даёт значения по умолчанию; битый JSON
// помечается corrupt, чтобы main записал это в лог.
SettingsLoadResult load_settings(const std::string& path);
bool save_settings(const std::string& path, const Settings& s);

}  // namespace ks
