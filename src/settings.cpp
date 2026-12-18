#include "settings.h"

#include <nlohmann/json.hpp>

#include <algorithm>

#include "util.h"

namespace ks {

using json = nlohmann::json;

namespace {

bool read_int_field(const json& j, const char* key, int& out) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_number()) return false;
    try {
        out = it->get<int>();
    } catch (...) {
        return false;
    }
    return true;
}

bool read_bool_field(const json& j, const char* key, bool& out) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_boolean()) return false;
    out = it->get<bool>();
    return true;
}

}  // namespace

Settings default_settings() { return Settings{}; }

Settings sanitize_settings(Settings s) {
    s.volume = std::clamp(s.volume, SETTINGS_VOLUME_MIN, SETTINGS_VOLUME_MAX);
    s.pitch_percent = std::clamp(s.pitch_percent, SETTINGS_PITCH_MIN, SETTINGS_PITCH_MAX);
    if (s.fps_limit != SETTINGS_FPS_LIMIT_UNLIMITED) {
        if (s.fps_limit < SETTINGS_FPS_LIMIT_MIN) s.fps_limit = SETTINGS_FPS_LIMIT_MIN;
        if (s.fps_limit > SETTINGS_FPS_LIMIT_MAX) s.fps_limit = SETTINGS_FPS_LIMIT_UNLIMITED;
    }
    // VSync и SCFL взаимоисключающие, и один режим должен быть включён.
    if (s.vsync) {
        s.fps_unlock = false;
    } else if (!s.fps_unlock) {
        s.vsync = true;
    }
    return s;
}

static bool parse_settings_json(const std::string& body, Settings& out, bool& corrupt) {
    corrupt = false;
    try {
        const json j = json::parse(body);
        if (!j.is_object()) {
            corrupt = true;
            return false;
        }
        Settings s = default_settings();
        int v = s.volume;
        if (read_int_field(j, "volume", v)) s.volume = v;
        bool b = s.muted;
        if (read_bool_field(j, "muted", b)) s.muted = b;
        b = s.pitch_enabled;
        if (read_bool_field(j, "pitch_enabled", b)) s.pitch_enabled = b;
        v = s.pitch_percent;
        if (read_int_field(j, "pitch_percent", v)) s.pitch_percent = v;
        b = s.fullscreen_on_start;
        if (read_bool_field(j, "fullscreen_on_start", b)) s.fullscreen_on_start = b;
        b = s.vsync;
        if (read_bool_field(j, "vsync", b)) s.vsync = b;
        b = s.fps_unlock;
        if (read_bool_field(j, "fps_unlock", b)) s.fps_unlock = b;
        int fps = s.fps_limit;
        if (read_int_field(j, "fps_limit", fps)) s.fps_limit = fps;
        out = sanitize_settings(s);
        return true;
    } catch (...) {
        corrupt = true;
        return false;
    }
}

SettingsLoadResult load_settings(const std::string& path) {
    SettingsLoadResult res;
    std::string body;
    if (!read_text_file(path, body)) return res;

    // Новый формат: обфусцированный контейнер (нечитаемый в блокноте).
    std::string plain;
    if (decode_blob(body, "settings", plain)) {
        bool corrupt = false;
        Settings s;
        if (parse_settings_json(plain, s, corrupt)) {
            res.settings = s;
            res.loaded = true;
            return res;
        }
        res.corrupt = corrupt;
        return res;
    }

    // Совместимость со старыми версиями (1.0-1.1.3): plain JSON settings.json.
    bool corrupt = false;
    Settings s;
    if (parse_settings_json(body, s, corrupt)) {
        res.settings = s;
        res.loaded = true;
        // Миграция: сохраняем в новом формате рядом/по новому пути делает вызывающий код.
        res.corrupt = false;
        return res;
    }
    res.corrupt = corrupt;
    return res;
}

bool save_settings(const std::string& path, const Settings& input) {
    const Settings s = sanitize_settings(input);
    json j;
    j["volume"] = s.volume;
    j["muted"] = s.muted;
    j["pitch_enabled"] = s.pitch_enabled;
    j["pitch_percent"] = s.pitch_percent;
    j["fullscreen_on_start"] = s.fullscreen_on_start;
    j["vsync"] = s.vsync;
    j["fps_unlock"] = s.fps_unlock;
    j["fps_limit"] = s.fps_limit;
    const std::string blob = encode_blob(j.dump(), "settings");
    return write_text_file(path, blob);
}

}  // namespace ks
