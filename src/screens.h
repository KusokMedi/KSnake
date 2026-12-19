#pragma once

#include <SDL.h>

#include <string>

#include "game.h"
#include "skin.h"
#include "ui.h"
#include "update.h"

namespace ks {

struct Settings;

enum class Screen { Menu, Game, ExitPrompt, Credits, Update, Settings, Skins };

enum class HintAction { None, Restart, Continue, Menu, Confirm, Cancel };

struct HintPart {
    const char* text;
    HintAction action;
};

constexpr int MAX_HINTS = 4;
constexpr const char* HINT_SEPARATOR = "  |  ";

constexpr int MENU_PLAY = 0;
constexpr int MENU_SKINS = 1;
constexpr int MENU_ACHIEVEMENTS = 2;
constexpr int MENU_SETTINGS = 3;
constexpr int MENU_CREDITS = 4;
constexpr int MENU_UPDATES = 5;
constexpr int MENU_EXIT = 6;
constexpr int MENU_COUNT = 7;

// Элементы экрана Skins, не являющиеся карточками скинов.
constexpr int SKINS_ITEM_UP = 100;
constexpr int SKINS_ITEM_DOWN = 101;
constexpr int SKINS_ITEM_BACK = 102;

// Вкладки и элементы экрана Settings.
constexpr int SETTINGS_TAB_SOUND = 0;
constexpr int SETTINGS_TAB_VIDEO = 1;
constexpr int SETTINGS_TAB_DATA = 2;
constexpr int SETTINGS_TAB_COUNT = 3;

constexpr int SETTING_VOLUME = 0;
constexpr int SETTING_MUTE = 1;
constexpr int SETTING_PITCH_ENABLED = 2;
constexpr int SETTING_PITCH_RANGE = 3;
constexpr int SETTING_CLICK_SOUNDS = 4;
constexpr int SETTING_VSYNC = 5;
constexpr int SETTING_FPS_UNLOCK = 6;
constexpr int SETTING_FPS_LIMIT = 7;
constexpr int SETTING_SHOW_FPS = 8;
constexpr int SETTING_HIDE_CURSOR = 9;
constexpr int SETTING_FULLSCREEN = 10;
constexpr int SETTING_DATA_SHOW = 11;
constexpr int SETTING_DATA_EXPORT = 12;
constexpr int SETTING_DATA_IMPORT = 13;
constexpr int SETTING_DATA_DELETE_SCORES = 14;
constexpr int SETTING_DATA_DELETE_SETTINGS = 15;
constexpr int SETTING_DATA_DELETE_ALL = 16;
constexpr int SETTING_DATA_CONFIRM_YES = 17;
constexpr int SETTING_DATA_CONFIRM_NO = 18;
constexpr int SETTING_BACK = 19;
constexpr int SETTING_COUNT = 20;

struct MenuItem {
    const char* label;
};

extern const MenuItem MENU_ITEMS[MENU_COUNT];

struct CreditLink {
    const char* label;
    const char* url;
    int dy;  // offset from window centre
};

extern const CreditLink CREDIT_LINKS[];
constexpr int CREDIT_LINK_COUNT = 4;

// Кнопки оверлеев паузы и Game Over: те же действия, что и на клавиатуре.
struct OverlayButton {
    const char* label;
    HintAction action;
    SDL_Rect rect;
    bool danger;  // красная кнопка, как Exit в меню; иначе зелёная, как Play
};

// Всё, что считается при отрисовке и потом используется вводом: хит-тесты
// ховеров, прямоугольники подсказок и кнопок. Рендер их заполняет, обработчики
// событий — читают.
struct ScreenState {
    Screen screen = Screen::Menu;
    int menu_index = MENU_PLAY;
    int menu_hover = -1;
    bool menu_coming[MENU_COUNT] = {};
    Uint32 menu_coming_start[MENU_COUNT] = {};
    Uint32 menu_coming_until[MENU_COUNT] = {};
    int credit_hover = -1;
    int hint_hover = -1;
    int overlay_hover = -1;
    OverlayButton overlay_buttons[2] = {};
    int overlay_button_count = 0;
    int update_link_hover = -1;
    SDL_Rect update_link_hit = {0, 0, 0, 0};
    int settings_tab = SETTINGS_TAB_SOUND;
    int settings_hover = -1;
    int settings_drag = -1;
    int settings_scroll = 0;
    int settings_panel_scroll = 0;
    bool settings_bar_drag = false;
    int settings_bar_grab_dy = 0;
    int settings_bar_max_scroll = 0;
    SDL_Rect settings_bar_track = {0, 0, 0, 0};
    SDL_Rect settings_bar_thumb = {0, 0, 0, 0};
    bool settings_fps_input_active = false;
    std::string settings_fps_input;
    uint64_t settings_fps_inf_at_ms = 0;
    int settings_confirm_action = 0; // 0=none, 1=delete scores, 2=delete settings, 3=delete all, 4=import
    bool settings_data_popup = false;
    bool settings_export_popup = false;
    std::string settings_export_path;
    std::string settings_export_error;
    int settings_export_hover = -1; // 0=cancel, 1=export
    SDL_Rect settings_export_cancel_rect = {0, 0, 0, 0};
    SDL_Rect settings_export_export_rect = {0, 0, 0, 0};
    bool settings_import_popup = false;
    std::string settings_import_path;
    std::string settings_import_error;
    int settings_import_hover = -1; // 0=cancel, 1=import
    SDL_Rect settings_import_cancel_rect = {0, 0, 0, 0};
    SDL_Rect settings_import_import_rect = {0, 0, 0, 0};
    bool settings_import_confirm_popup = false;
    int settings_import_confirm_hover = -1; // 0=no, 1=yes
    SDL_Rect settings_import_confirm_yes = {0, 0, 0, 0};
    SDL_Rect settings_import_confirm_no = {0, 0, 0, 0};
    bool settings_action_confirm_popup = false;
    int settings_action_confirm_kind = 0; // 1=delete scores, 2=reset settings, 3=delete all
    int settings_action_confirm_hover = -1; // 0=no, 1=yes
    SDL_Rect settings_action_confirm_yes = {0, 0, 0, 0};
    SDL_Rect settings_action_confirm_no = {0, 0, 0, 0};
    bool settings_info_popup = false;
    std::string settings_info_title;
    std::string settings_info_message;
    bool settings_info_is_error = false;
    SDL_Rect settings_info_ok_rect = {0, 0, 0, 0};
    int settings_info_hover = -1;
    int settings_data_scroll = 0;
    int settings_data_scroll_max = 0;
    int settings_data_visible_lines = 1;
    int settings_data_total_lines = 0;
    bool settings_data_scroll_drag = false;
    int settings_data_drag_grab_dy = 0;
    SDL_Rect settings_data_scroll_track = {0, 0, 0, 0};
    SDL_Rect settings_data_scroll_thumb = {0, 0, 0, 0};
    SDL_Rect settings_data_copy_rect = {0, 0, 0, 0};
    SDL_Rect settings_data_back_rect = {0, 0, 0, 0};
    int settings_data_hover = -1; // 0=copy,1=back
    std::string settings_data_json;
    std::vector<std::string> settings_data_lines_cache;
    bool settings_data_lines_cache_valid = false;
    int settings_data_wrap_w = 0;
    bool settings_data_copied = false;
    Uint32 settings_data_copied_start = 0;
    Uint32 settings_data_copied_until = 0;
    std::string settings_data_status;
    Uint32 settings_data_status_until = 0;
    SDL_Rect settings_rects[SETTING_COUNT] = {};
    SDL_Rect settings_tracks[SETTING_COUNT] = {};
    SDL_Rect settings_tab_rects[SETTINGS_TAB_COUNT] = {};
    SDL_Rect settings_help_rects[SETTING_COUNT] = {};
    SDL_Rect hint_rects[MAX_HINTS] = {};
    HintAction hint_actions[MAX_HINTS] = {};
    int hint_count = 0;
    // Экран Skins: ховер, видимые (обрезанные областью списка) карточки,
    // кнопки-стрелки, Back и анимация фокуса списка.
    int skins_hover = -1;
    SDL_Rect skins_card_rects[SKIN_COUNT] = {};
    SDL_Rect skins_up_rect = {0, 0, 0, 0};
    SDL_Rect skins_down_rect = {0, 0, 0, 0};
    SDL_Rect skins_back_rect = {0, 0, 0, 0};
    bool skins_bar_drag = false;
    SDL_Rect skins_bar_track = {0, 0, 0, 0};
    SDL_Rect skins_bar_thumb = {0, 0, 0, 0};
    float skins_anim_index = 0.0f;
    bool skins_anim_valid = false;
    Uint32 skins_anim_last_ms = 0;
    int skins_wheel_accum = 0;
    bool skins_drag = false;
    bool skins_drag_moved = false;
    int skins_drag_start_y = 0;
    int skins_drag_start_index = 0;
    float skins_drag_start_focus = 0.0f;
    int skins_press_index = -1;
    bool ui_mouse_captured = false;
};

// Данные кадра для отрисовки: ссылки на изменяемое состояние не хранятся,
// main передаёт их по значению на один вызов.
struct ScreenFrame {
    const Game* game = nullptr;
    const UpdateChecker* updates = nullptr;
    const Settings* settings = nullptr;
    const std::string* app_version = nullptr;
    const std::string* pref_dir = nullptr;
    const std::string* scores_path = nullptr;
    const std::string* settings_path = nullptr;
    const std::string* export_path = nullptr;
    int score = 0;
    Uint32 igt_ms = 0;
    int best_score = 0;
    int fps = 0;  // сглаженный счётчик кадров, обновляется в главном цикле
    Uint32 now = 0;
    // Доля текущего тика (0..1) для интерполяции движения змейки между
    // логическими шагами. 1.0 — рисовать текущие клетки без сдвига.
    float move_t = 1.0f;
    bool paused = false;
    bool game_over = false;
    bool won = false;
};

struct MenuLayout {
    SDL_Rect buttons[MENU_COUNT];
    int title_cy;
};

// ширина всех кнопок меню — по самому длинному пункту, чтобы текст
// никогда не вылезал за кнопку и пункты выглядели одинаково
int menu_button_width(const Ui& ui, int win_w);
MenuLayout menu_layout(const Ui& ui, int win_w, int win_h);

int hint_at(const ScreenState& st, const SDL_Point* pt, Screen screen);
int overlay_at(const ScreenState& st, const SDL_Point* pt, Screen screen, bool paused,
               bool game_over, bool won);
void credit_link_rects(const Ui& ui, int win_w, int win_h, SDL_Rect rects[CREDIT_LINK_COUNT]);
int settings_at(const ScreenState& st, const SDL_Point* pt);
int skins_at(const ScreenState& st, const SDL_Point* pt);
bool settings_is_slider(int item);
int settings_slider_max(int item);
bool settings_item_dimmed(const Settings& s, int item);
int settings_slider_value_at(const ScreenState& st, int item, int x);

void render_screen(Ui& ui, ScreenState& st, const ScreenFrame& f);

}  // namespace ks
