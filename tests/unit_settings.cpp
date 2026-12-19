// Юнит-тесты settings.json KSnake.
// Сборка и запуск: см. docs/TESTING.md (раздел 3).
#include <cstdio>
#include <string>

#include "../src/settings.h"
#include "../src/util.h"

using namespace ks;

namespace {

int g_pass = 0;
int g_fail = 0;

void check(bool ok, const std::string& what) {
    if (ok) {
        ++g_pass;
    } else {
        ++g_fail;
        std::printf("FAIL: %s\n", what.c_str());
    }
}

std::string tmp_path(const char* name) {
    return std::string("/tmp/ks_unit_settings_") + name;
}

void test_defaults() {
    const Settings s = default_settings();
    check(s.volume == SETTINGS_VOLUME_DEFAULT && s.volume == 75, "default volume is 75");
    check(!s.muted, "default mute is off");
    check(s.pitch_enabled, "default pitch variation is enabled");
    check(s.pitch_percent == SETTINGS_PITCH_DEFAULT && s.pitch_percent == 6,
          "default pitch range is 6%");
    check(s.click_sounds, "default click sounds is on");
    check(!s.fullscreen_on_start, "default fullscreen-on-start is off");
    check(!s.show_fps, "default show_fps is off");
    check(s.hide_cursor, "default hide_cursor is on");
    check(s.skin == "classic", "default skin is classic");
    check(s.vsync, "default vsync is on");
    check(!s.fps_unlock, "default fps unlock is off");
    check(s.fps_limit == SETTINGS_FPS_LIMIT_DEFAULT && s.fps_limit == 300,
          "default fps limit is 300");
}

void test_sanitize() {
    Settings s;
    s.volume = -10;
    s.pitch_percent = -3;
    s.fps_limit = 1;
    s = sanitize_settings(s);
    check(s.volume == 0 && s.pitch_percent == 0, "negative values clamp to zero");
    check(s.fps_limit == SETTINGS_FPS_LIMIT_MIN, "fps limit clamps to min");

    s.volume = 150;
    s.pitch_percent = 99;
    s.fps_limit = 50000;
    s = sanitize_settings(s);
    check(s.volume == 100 && s.pitch_percent == 15, "large values clamp to maximum");
    check(s.fps_limit == SETTINGS_FPS_LIMIT_UNLIMITED, "fps limit above max becomes unlimited");

    s.fps_limit = SETTINGS_FPS_LIMIT_UNLIMITED;
    s = sanitize_settings(s);
    check(s.fps_limit == SETTINGS_FPS_LIMIT_UNLIMITED, "unlimited fps limit is preserved");

    s = default_settings();
    s.vsync = true;
    s.fps_unlock = true;
    s = sanitize_settings(s);
    check(!s.fps_unlock, "vsync on forces fps unlock off");

    s = default_settings();
    s.vsync = false;
    s.fps_unlock = false;
    s = sanitize_settings(s);
    check(s.vsync && !s.fps_unlock, "one of vsync/scfl must stay enabled");

    s = default_settings();
    s.skin = "unknown-skin";
    s = sanitize_settings(s);
    check(s.skin == "classic", "unknown skin id is normalized to classic");
}

void test_missing() {
    const std::string path = tmp_path("missing.json");
    remove_file(path);
    const SettingsLoadResult r = load_settings(path);
    check(!r.loaded && !r.corrupt, "missing file is not loaded and not corrupt");
    check(r.settings.volume == 75 && !r.settings.muted &&
              r.settings.pitch_enabled && r.settings.pitch_percent == 6 &&
              r.settings.click_sounds &&
              !r.settings.fullscreen_on_start && !r.settings.show_fps &&
              r.settings.hide_cursor && r.settings.skin == "classic",
          "missing file falls back to defaults");
}

void test_roundtrip() {
    const std::string path = tmp_path("roundtrip.json");
    Settings s;
    s.volume = 33;
    s.muted = true;
    s.pitch_enabled = false;
    s.pitch_percent = 12;
    s.click_sounds = false;
    s.fullscreen_on_start = true;
    s.show_fps = true;
    s.hide_cursor = false;
    s.skin = "neon";
    s.vsync = false;
    s.fps_unlock = true;
    s.fps_limit = 144;
    check(save_settings(path, s), "save_settings writes custom values");
    const SettingsLoadResult r = load_settings(path);
    check(r.loaded && !r.corrupt, "saved settings load cleanly");
    const Settings& got = r.settings;
    check(got.volume == 33 && got.muted && !got.pitch_enabled &&
              got.pitch_percent == 12 && got.click_sounds == false && got.fullscreen_on_start && got.show_fps &&
              !got.hide_cursor && got.skin == "neon" && !got.vsync && got.fps_unlock &&
              got.fps_limit == 144,
          "roundtrip preserves every field");
    remove_file(path);
}

void test_partial_and_invalid_fields() {
    const std::string path = tmp_path("partial.json");
    check(write_text_file(path, "{\"volume\": 300, \"muted\": true, "
                                "\"pitch_percent\": -5, \"pitch_enabled\": \"yes\", "
                                "\"show_fps\": \"yes\", \"hide_cursor\": \"no\", "
                                "\"skin\": \"unknown-skin\"}"),
          "write partial settings fixture");
    const SettingsLoadResult r = load_settings(path);
    check(r.loaded && !r.corrupt, "partial settings file is valid");
    check(r.settings.volume == 100, "out-of-range volume clamps on load");
    check(r.settings.muted, "valid field is loaded");
    check(r.settings.pitch_percent == 0, "out-of-range pitch clamps on load");
    check(r.settings.pitch_enabled, "wrong-type field keeps default");
    check(!r.settings.fullscreen_on_start, "missing field keeps default");
    check(!r.settings.show_fps, "wrong-type show_fps keeps default");
    check(r.settings.hide_cursor, "wrong-type hide_cursor keeps default on");
    check(r.settings.skin == "classic", "unknown skin id is normalized to classic");
    check(r.settings.vsync, "missing vsync keeps default");
    check(!r.settings.fps_unlock, "missing fps_unlock keeps default");
    check(r.settings.fps_limit == 300, "missing fps_limit keeps default");
    remove_file(path);
}

void test_corrupt() {
    const std::string path = tmp_path("corrupt.json");
    check(write_text_file(path, "{not json"), "write corrupt settings fixture");
    SettingsLoadResult r = load_settings(path);
    check(!r.loaded && r.corrupt, "corrupt JSON is reported");
    check(r.settings.volume == 75 && !r.settings.muted, "corrupt file uses defaults");

    check(write_text_file(path, "[1, 2, 3]"), "write non-object settings fixture");
    r = load_settings(path);
    check(!r.loaded && r.corrupt, "non-object JSON is reported as corrupt");
    check(r.settings.volume == 75 && !r.settings.muted,
          "non-object file uses defaults");
    remove_file(path);
}

void test_save_failure() {
    const std::string path = "/nonexistent_dir_ksnake/settings.json";
    check(!save_settings(path, default_settings()), "save to missing directory fails");
}

void test_encrypted_and_legacy() {
    const std::string path = tmp_path("plain.json");
    Settings s = default_settings();
    s.volume = 42;
    s.muted = true;
    check(save_settings(path, s), "save_settings writes settings");
    std::string raw;
    check(read_text_file(path, raw), "settings file readable");
    check(raw.find("\"volume\"") != std::string::npos, "saved settings are plain JSON text");
    const SettingsLoadResult loaded = load_settings(path);
    check(loaded.loaded && loaded.settings.volume == 42 && loaded.settings.muted,
          "plain settings roundtrip works");

    // Совместимость с предыдущим зашифрованным форматом (.dat).
    const std::string enc_path = tmp_path("legacy.dat");
    const std::string blob = encode_blob("{\"volume\":55,\"muted\":false,\"pitch_percent\":9}", "settings");
    check(write_text_file(enc_path, blob), "write encrypted legacy settings");
    const SettingsLoadResult er = load_settings(enc_path);
    check(er.loaded && !er.corrupt && er.settings.volume == 55 && er.settings.pitch_percent == 9,
          "legacy encrypted settings.dat is accepted for migration");

    // Совместимость со старыми версиями (plain JSON).
    const std::string legacy = tmp_path("legacy.json");
    check(write_text_file(legacy, "{\"volume\": 77, \"muted\": false, \"pitch_percent\": 9}"),
          "write legacy plain settings");
    const SettingsLoadResult lr = load_settings(legacy);
    check(lr.loaded && !lr.corrupt && lr.settings.volume == 77 && lr.settings.pitch_percent == 9,
          "legacy plain settings.json is accepted");
    check(lr.settings.skin == "classic", "legacy settings without skin use classic");
    remove_file(path);
    remove_file(enc_path);
    remove_file(legacy);
}

}  // namespace

int main() {
    test_defaults();
    test_sanitize();
    test_missing();
    test_roundtrip();
    test_partial_and_invalid_fields();
    test_corrupt();
    test_save_failure();
    test_encrypted_and_legacy();

    std::printf("\nunit_settings: pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
