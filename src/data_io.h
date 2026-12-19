#pragma once

#include <string>
#include <vector>

namespace ks {

struct Settings;

bool export_game_data(const std::string& export_path, const Settings& settings, int best_score);
bool import_game_data(const std::string& export_path, const std::string& legacy_export_path,
                      Settings& out_settings, int& out_best_score);

// Готовит строки JSON-представления вкладки Data: содержимое каталога данных,
// путь экспорта и его файл. JSON-библиотека остаётся в этом модуле, чтобы
// screens.cpp и main.cpp не пересобирались с тяжёлым заголовком на каждую правку.
std::vector<std::string> build_data_view_lines(const std::string& pref_dir,
                                               const std::string& scores_path,
                                               const std::string& settings_path,
                                               int best_score,
                                               const std::string& export_path);

}  // namespace ks
