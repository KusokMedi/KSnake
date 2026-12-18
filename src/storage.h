#pragma once

#include <string>

namespace ks {

// Каталог пользователя (Linux: ~/.local/share/KSnake/KSnake/); при отказе SDL —
// текущий каталог, чтобы игра оставалась работоспособной.
std::string user_pref_dir();

// Результат чтения scores.json. Отсутствие файла (первый запуск), временная
// ошибка доступа и повреждённые данные различаются: иначе ошибка чтения
// выглядела как рекорд 0 и затирала сохранённый результат.
enum class ScoreLoadStatus {
    Ok,
    Missing,
    IoError,
    Corrupt,
};

struct ScoreLoadResult {
    ScoreLoadStatus status = ScoreLoadStatus::Missing;
    int score = 0;
};

ScoreLoadResult load_best_score_ex(const std::string& path);

// Совместимая обёртка: 0 для любого неуспеха.
int load_best_score(const std::string& path);

// Название статуса для журнала.
const char* score_load_status_name(ScoreLoadStatus status);

struct SaveScoreResult {
    bool confirmed = false;  // на диске подтверждён рекорд >= переданного
    bool wrote = false;      // файл реально заменён
    int best = 0;            // подтверждённый рекорд (осмыслен при confirmed)
};

// Записывает максимум из переданного счёта и уже лежащего на диске под общей
// для процессов блокировкой (scores.json.lock). Меньший счёт не понижает
// рекорд. confirmed=false означает, что запись не подтверждена и её нужно
// повторить позже (ошибка доступа, файл только для чтения и т.п.).
SaveScoreResult save_best_score(const std::string& path, int score);

}  // namespace ks
