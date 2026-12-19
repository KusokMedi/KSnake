#include "skin.h"

#include <cmath>

namespace ks {
namespace {

// Classic повторяет исходные цвета игры; остальные скины — такие же градиенты
// змейки и цвет еды, но в других палитрах.
const SkinDef kSkins[SKIN_COUNT] = {
    {"classic", "Classic", {46, 204, 113}, {18, 96, 84}, {231, 76, 60}},
    {"neon", "Neon", {0, 255, 200}, {120, 40, 255}, {255, 235, 59}},
    {"sunset", "Sunset", {255, 196, 64}, {214, 52, 108}, {64, 206, 255}},
    {"ocean", "Ocean", {64, 224, 255}, {22, 72, 170}, {255, 120, 90}},
    {"berry", "Berry", {255, 110, 190}, {100, 30, 140}, {180, 255, 90}},
    {"gold", "Gold", {255, 224, 102}, {176, 96, 24}, {70, 220, 180}},
};

}  // namespace

const SkinDef& skin_at(int index) {
    if (index < 0) index = 0;
    if (index >= SKIN_COUNT) index = SKIN_COUNT - 1;
    return kSkins[index];
}

int skin_find_index(const std::string& id) {
    for (int i = 0; i < SKIN_COUNT; ++i) {
        if (id == kSkins[i].id) return i;
    }
    return -1;
}

std::string skin_normalize_id(const std::string& id) {
    return skin_find_index(id) >= 0 ? id : std::string(SKIN_DEFAULT_ID);
}

SkinDef skin_by_id(const std::string& id) {
    const int index = skin_find_index(id);
    return skin_at(index >= 0 ? index : 0);
}

SkinColor skin_snake_color(const SkinDef& skin, float t) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    auto mix = [t](uint8_t a, uint8_t b) {
        return static_cast<uint8_t>(std::lround(a + (b - a) * t));
    };
    return SkinColor{
        mix(skin.snake_head.r, skin.snake_tail.r),
        mix(skin.snake_head.g, skin.snake_tail.g),
        mix(skin.snake_head.b, skin.snake_tail.b),
    };
}

}  // namespace ks
