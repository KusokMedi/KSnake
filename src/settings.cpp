#include "settings.h"

#include <nlohmann/json.hpp>

#include <algorithm>

#include "skin.h"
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

bool read_string_field(const json& j, const char* key, std::string& out) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return false;
    try {
        out = it->get<std::string>();
    } catch (...) {
        return false;
    }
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
    s.skin = skin_normalize_id(s.skin);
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
        b = s.click_sounds;
        if (read_bool_field(j, "click_sounds", b)) s.click_sounds = b;
        b = s.fullscreen_on_start;
        if (read_bool_field(j, "fullscreen_on_start", b)) s.fullscreen_on_start = b;
        b = s.show_fps;
        if (read_bool_field(j, "show_fps", b)) s.show_fps = b;
        b = s.hide_cursor;
        if (read_bool_field(j, "hide_cursor", b)) s.hide_cursor = b;
        std::string skin = s.skin;
        if (read_string_field(j, "skin", skin)) s.skin = skin;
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

    // Обычный читаемый JSON.
    bool corrupt = false;
    Settings s;
    if (parse_settings_json(body, s, corrupt)) {
        res.settings = s;
        res.loaded = true;
        return res;
    }

    // Совместимость с предыдущим зашифрованным форматом (.dat).
    std::string plain;
    if (decode_blob(body, "settings", plain)) {
        bool corrupt2 = false;
        Settings s2;
        if (parse_settings_json(plain, s2, corrupt2)) {
            res.settings = s2;
            res.loaded = true;
            res.corrupt = false;
            return res;
        }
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
    j["click_sounds"] = s.click_sounds;
    j["fullscreen_on_start"] = s.fullscreen_on_start;
    j["show_fps"] = s.show_fps;
    j["hide_cursor"] = s.hide_cursor;
    j["skin"] = s.skin;
    j["vsync"] = s.vsync;
    j["fps_unlock"] = s.fps_unlock;
    j["fps_limit"] = s.fps_limit;
    return write_text_file(path, j.dump(2) + "\n");
}

}  // namespace ks
