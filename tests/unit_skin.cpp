// Юнит-тесты подсистемы скинов KSnake.
// Сборка и запуск: см. docs/TESTING.md (раздел 3).
#include <cstdio>
#include <set>
#include <string>

#include "../src/skin.h"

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

void test_list() {
    check(SKIN_COUNT == 6, "six built-in skins are available");
    check(std::string(SKIN_DEFAULT_ID) == "classic", "default skin id is classic");
    check(skin_at(0).id == std::string(SKIN_DEFAULT_ID),
          "first skin is Classic");
    check(skin_at(0).name == std::string("Classic"), "first skin is named Classic");
    std::set<std::string> ids;
    std::set<std::string> names;
    for (int i = 0; i < SKIN_COUNT; ++i) {
        const SkinDef& s = skin_at(i);
        check(s.id != nullptr && s.id[0] != '\0', "skin id is not empty");
        check(s.name != nullptr && s.name[0] != '\0', "skin name is not empty");
        ids.insert(s.id);
        names.insert(s.name);
    }
    check(static_cast<int>(ids.size()) == SKIN_COUNT, "skin ids are unique");
    check(static_cast<int>(names.size()) == SKIN_COUNT, "skin names are unique");
}

void test_lookup() {
    check(skin_find_index("classic") == 0, "classic found at index 0");
    check(skin_find_index("neon") >= 0, "neon found");
    check(skin_find_index("missing") == -1, "unknown skin id is not found");
    check(skin_normalize_id("neon") == "neon", "known skin id is preserved");
    check(skin_normalize_id("missing") == "classic", "unknown skin id becomes classic");
    check(skin_normalize_id("") == "classic", "empty skin id becomes classic");
    check(skin_by_id("missing").id == std::string("classic"),
          "unknown skin lookup falls back to classic");
    check(skin_at(-5).id == std::string("classic"), "negative index clamps to classic");
    check(skin_at(SKIN_COUNT + 5).id == skin_at(SKIN_COUNT - 1).id,
          "large index clamps to the last skin");
}

void test_classic_colors() {
    const SkinDef classic = skin_by_id("classic");
    check(classic.snake_head.r == 46 && classic.snake_head.g == 204 &&
              classic.snake_head.b == 113,
          "classic head color is unchanged");
    check(classic.snake_tail.r == 18 && classic.snake_tail.g == 96 &&
              classic.snake_tail.b == 84,
          "classic tail color is unchanged");
    check(classic.food.r == 231 && classic.food.g == 76 && classic.food.b == 60,
          "classic food color is unchanged");
}

void test_gradient() {
    const SkinDef neon = skin_by_id("neon");
    const SkinColor head = skin_snake_color(neon, 0.0f);
    const SkinColor tail = skin_snake_color(neon, 1.0f);
    check(head.r == neon.snake_head.r && head.g == neon.snake_head.g &&
              head.b == neon.snake_head.b,
          "gradient at 0 matches head");
    check(tail.r == neon.snake_tail.r && tail.g == neon.snake_tail.g &&
              tail.b == neon.snake_tail.b,
          "gradient at 1 matches tail");
    const SkinColor mid = skin_snake_color(neon, 0.5f);
    check(mid.r == 60 && mid.g == 148 && mid.b == 228,
          "gradient midpoint is the rounded average");
    const SkinColor below = skin_snake_color(neon, -2.0f);
    const SkinColor above = skin_snake_color(neon, 5.0f);
    check(below.r == head.r && below.g == head.g && below.b == head.b,
          "gradient clamps below 0");
    check(above.r == tail.r && above.g == tail.g && above.b == tail.b,
          "gradient clamps above 1");
}

}  // namespace

int main() {
    test_list();
    test_lookup();
    test_classic_colors();
    test_gradient();

    std::printf("\nunit_skin: pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
