// Юнит-тесты data_io: экспорт/импорт данных и JSON-представление вкладки Data.
// Сборка и запуск: см. docs/TESTING.md (раздел 3).
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../src/data_io.h"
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

bool contains(const std::vector<std::string>& lines, const std::string& needle) {
    for (const std::string& line : lines) {
        if (line.find(needle) != std::string::npos) return true;
    }
    return false;
}

std::string join_lines(const std::vector<std::string>& lines) {
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        out += lines[i];
        if (i + 1 < lines.size()) out += "\n";
    }
    return out;
}

void test_export_import() {
    const std::string dir = "/tmp/ks_unit_data_io";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const std::string path = dir + "/export.json";
    const std::string missing = dir + "/missing.json";

    Settings s = default_settings();
    s.volume = 42;
    s.muted = true;
    s.pitch_enabled = false;
    s.pitch_percent = 11;
    s.click_sounds = false;
    s.fullscreen_on_start = true;
    s.show_fps = true;
    s.hide_cursor = false;
    s.skin = "ocean";
    s.vsync = false;
    s.fps_unlock = true;
    s.fps_limit = 144;

    check(export_game_data(path, s, 77), "export writes file");
    std::string body;
    check(read_text_file(path, body), "exported file is readable");
    // Экспорт должен быть зашифрован (не plain JSON).
    check(body.find("\"type\": \"ksnake-export\"") == std::string::npos,
          "export is not plain JSON");
    std::string decoded;
    check(decode_blob(body, "export", decoded), "export is encrypted blob");
    check(decoded.find("\"type\": \"ksnake-export\"") != std::string::npos,
          "export contains type");
    check(decoded.find("\"show_fps\": true") != std::string::npos,
          "export contains show_fps");
    check(decoded.find("\"hide_cursor\": false") != std::string::npos,
          "export contains hide_cursor");
    check(decoded.find("\"skin\": \"ocean\"") != std::string::npos,
          "export contains skin");
    check(decoded.find("\"click_sounds\": false") != std::string::npos,
          "export contains click_sounds");

    Settings got;
    int score = 0;
    check(import_game_data(path, missing, got, score), "import reads export");
    check(got.volume == 42 && got.muted && !got.pitch_enabled && got.pitch_percent == 11 &&
              !got.click_sounds && got.fullscreen_on_start && got.show_fps && !got.hide_cursor &&
              got.skin == "ocean" && !got.vsync && got.fps_unlock && got.fps_limit == 144 &&
              score == 77,
          "import preserves settings and score");

    // Старый plain JSON экспорт тоже должен импортироваться.
    const std::string plain_path = dir + "/plain.json";
    check(write_text_file(plain_path, decoded), "write plain json export");
    Settings got2;
    int score2 = 0;
    check(import_game_data(plain_path, missing, got2, score2), "import reads plain json export");
    check(got2.skin == "ocean" && score2 == 77, "plain json import preserves data");

    const std::string legacy = dir + "/legacy.json";
    check(write_text_file(legacy, "not json"), "write invalid legacy file");
    check(!import_game_data(missing, legacy, got, score),
          "invalid import is rejected");
    check(!import_game_data(missing, dir + "/absent.json", got, score),
          "missing import is rejected");

    check(write_text_file(dir + "/fallback.json", body), "write fallback export");
    check(import_game_data(missing, dir + "/fallback.json", got, score),
          "legacy path is used as fallback");

    const std::string old_export = dir + "/old_export.json";
    check(write_text_file(old_export,
                          "{\"type\": \"ksnake-export\", \"v\": 1, "
                          "\"settings\": {\"volume\": 20, \"skin\": \"missing\"}, "
                          "\"best_score\": 3}"),
          "write export with missing/unknown skin");
    check(import_game_data(old_export, missing, got, score),
          "old export without a valid skin is accepted");
    check(got.skin == "classic", "old export without a valid skin defaults to classic");
    check(got.volume == 20 && score == 3, "old export keeps other fields");

    std::filesystem::remove_all(dir);
}

void test_data_view() {
    const std::string dir = "/tmp/ks_unit_data_io_view";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);

    const std::string settings_path = dir + "/settings.json";
    const std::string scores_path = dir + "/scores.json";
    const std::string export_path = dir + "/export.json";
    check(write_text_file(settings_path, "{\"volume\": 50}\n"), "write settings fixture");
    check(write_text_file(scores_path, "{\"best\": 7}\n"), "write scores fixture");

    std::vector<std::string> lines = build_data_view_lines(
        dir + "/", scores_path, settings_path, 123, export_path);
    const std::string full = join_lines(lines);
    check(full.find("\"pref_dir\"") != std::string::npos, "view has pref_dir");
    check(full.find("\"best_score_memory\": 123") != std::string::npos,
          "view has best score");
    check(contains(lines, "\"name\": \"scores.json\""), "view lists scores.json");
    check(contains(lines, "\"name\": \"settings.json\""), "view lists settings.json");
    check(full.find("\"volume\": 50") != std::string::npos,
          "view pretty-prints stored JSON");
    check(full.find("\"exists\": false") != std::string::npos,
          "view reports missing export file");

    check(export_game_data(export_path, default_settings(), 5), "write export fixture");
    lines = build_data_view_lines(dir + "/", scores_path, settings_path, 123, export_path);
    const std::string with_export = join_lines(lines);
    check(with_export.find("\"exists\": true") != std::string::npos,
          "view reports existing export file");
    check(with_export.find("\"ksnake-export\"") != std::string::npos,
          "view includes export content");

    lines = build_data_view_lines(dir + "/absent/", "", "", 0, "");
    const std::string empty = join_lines(lines);
    check(empty.find("\"status\": \"no files\"") != std::string::npos,
          "view handles missing directory");

    std::filesystem::remove_all(dir);
}

}  // namespace

int main() {
    test_export_import();
    test_data_view();
    std::printf("unit_data_io: pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
