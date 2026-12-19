#pragma once

#include <cstdint>
#include <string>

namespace ks {

constexpr int SKIN_COUNT = 6;
constexpr const char* SKIN_DEFAULT_ID = "classic";

// Цвет в формате RGB; отдельный от Rgb из ui.h, чтобы подсистема скинов
// не зависела от SDL и могла тестироваться без него.
struct SkinColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

// Встроенный скин меняет только цвета змейки (градиент голова -> хвост) и еды.
struct SkinDef {
    const char* id;
    const char* name;
    SkinColor snake_head;
    SkinColor snake_tail;
    SkinColor food;
};

const SkinDef& skin_at(int index);
// Возвращает -1, если скин с таким id не найден.
int skin_find_index(const std::string& id);
// Неизвестный id заменяется на Classic.
std::string skin_normalize_id(const std::string& id);
// Неизвестный id даёт Classic. Возвращается значение: таблица скинов маленькая,
// а ссылка на неё из временной строки вызывала бы ложное предупреждение.
SkinDef skin_by_id(const std::string& id);
// Линейная интерполяция цвета вдоль тела: t=0 — голова, t=1 — хвост.
SkinColor skin_snake_color(const SkinDef& skin, float t);

}  // namespace ks
