#include "screens.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "data_io.h"
#include "settings.h"
#include "util.h"

namespace ks {
namespace {

const uint8_t kBright[3] = {255, 255, 255};
const uint8_t kBody[3] = {225, 225, 225};
const uint8_t kDim[3] = {155, 155, 155};
const uint8_t kGood[3] = {46, 204, 113};
const uint8_t kBad[3] = {231, 76, 60};

void render_hints(Ui& ui, ScreenState& st, TTF_Font* font, int center_x, int center_y,
                  const HintPart* parts, int count, uint8_t alpha = 255) {
    st.hint_count = 0;
    int sep_w = 0, sep_h = 0;
    text_size(font, HINT_SEPARATOR, sep_w, sep_h);
    int total_w = 0;
    for (int i = 0; i < count; ++i) {
        int w = 0, h = 0;
        text_size(font, parts[i].text, w, h);
        total_w += w + (i + 1 < count ? sep_w : 0);
    }
    int x = center_x - total_w / 2;
    for (int i = 0; i < count && st.hint_count < MAX_HINTS; ++i) {
        int w = 0, h = 0;
        text_size(font, parts[i].text, w, h);
        bool hover = (st.hint_hover == st.hint_count);
        uint8_t r = hover ? 255 : 180;
        uint8_t g = hover ? 255 : 180;
        uint8_t b = hover ? 255 : 180;
        ui.render_text(font, parts[i].text, x + w / 2, center_y, r, g, b, alpha);
        if (hover) {
            ui.fill_rect(x, center_y + h / 2 + ui.px(3), w, ui.px(2), mix_bg(r, alpha),
                         mix_bg(g, alpha), mix_bg(b, alpha));
        }
        st.hint_rects[st.hint_count] = {x, center_y - h / 2, w, h};
        st.hint_actions[st.hint_count] = parts[i].action;
        ++st.hint_count;
        x += w;
        if (i + 1 < count) {
            ui.render_text(font, HINT_SEPARATOR, x + sep_w / 2, center_y, 120, 120, 120, alpha);
            x += sep_w;
        }
    }
}

void overlay_buttons_layout(Ui& ui, ScreenState& st, int panel_cx, int top, int count, int btn_h) {
    int bh = btn_h;
    int gap_x = ui.px(18);
    int bw = 0;
    for (int i = 0; i < count; ++i) {
        int tw = 0, th = 0;
        text_size(ui.button(), st.overlay_buttons[i].label, tw, th);
        bw = std::max(bw, tw + ui.px(52));
    }
    bw = std::max(1, std::min(bw, (ui.lay_w() - ui.px(40) - (count - 1) * gap_x) / count));
    int total_w = count * bw + (count - 1) * gap_x;
    int x = panel_cx - total_w / 2;
    for (int i = 0; i < count; ++i) {
        st.overlay_buttons[i].rect = {x, top, bw, bh};
        x += bw + gap_x;
    }
    st.overlay_button_count = count;
}

void render_overlay_buttons(Ui& ui, const ScreenState& st) {
    for (int i = 0; i < st.overlay_button_count; ++i) {
        const OverlayButton& b = st.overlay_buttons[i];
        bool hover = (i == st.overlay_hover);
        const SDL_Rect& r = b.rect;
        // та же палитра, что у Play/Exit в главном меню
        if (b.danger) {
            ui.fill_rect(r.x, r.y, r.w, r.h, hover ? 130 : 46, hover ? 40 : 22,
                         hover ? 40 : 22);
            if (hover) ui.stroke_rect(r.x, r.y, r.w, r.h, 255, 120, 120);
            ui.render_text(ui.button(), b.label, r.x + r.w / 2, r.y + r.h / 2,
                           hover ? 255 : 231, hover ? 120 : 76, hover ? 120 : 60);
        } else {
            ui.fill_rect(r.x, r.y, r.w, r.h, hover ? 56 : 20, hover ? 110 : 40,
                         hover ? 62 : 24);
            if (hover) ui.stroke_rect(r.x, r.y, r.w, r.h, 150, 255, 175);
            ui.render_text(ui.button(), b.label, r.x + r.w / 2, r.y + r.h / 2,
                           hover ? 150 : 46, hover ? 255 : 204, hover ? 175 : 113);
        }
    }
}

void draw_field(Ui& ui, const Game& game, float move_t, const SkinDef& skin) {
    const int cell = ui.cell();
    const int offset_x = ui.offset_x();
    const int offset_y = ui.offset_y();

    // Draw border around playing field
    ui.stroke_rect(offset_x - ui.px(1), offset_y - ui.px(1), WIDTH * cell + 2 * ui.px(1),
                   HEIGHT * cell + 2 * ui.px(1), 70, 70, 70);

    for (int gy = 0; gy < HEIGHT; ++gy) {
        for (int gx = 0; gx < WIDTH; ++gx) {
            ui.draw_cell(gx, gy, (gx + gy) % 2 == 0 ? 0 : 24, (gx + gy) % 2 == 0 ? 0 : 24,
                         (gx + gy) % 2 == 0 ? 0 : 24);
        }
    }

    ui.draw_cell(game.food().x, game.food().y, skin.food.r, skin.food.g, skin.food.b);
    const std::deque<Point>& snake = game.snake();
    const std::deque<Point>& prev = game.prev_snake();
    if (snake.empty()) return;
    // Тело стоит по клеткам: соседние сегменты — одинаковые квадраты, поэтому
    // перенос тела незаметен. Гладко анимируются только голова (въезжает из
    // прошлой клетки) и хвост (втягивается в предыдущую). Так клетка поворота всё
    // время остаётся целым квадратом — без клина фона на изгибе.
    const size_t n = snake.size();
    std::vector<float> px(n);
    std::vector<float> py(n);
    for (size_t i = 0; i < n; ++i) {
        px[i] = static_cast<float>(snake[i].x);
        py[i] = static_cast<float>(snake[i].y);
    }
    if (!prev.empty()) {
        px[0] = prev[0].x + (snake[0].x - prev[0].x) * move_t;
        py[0] = prev[0].y + (snake[0].y - prev[0].y) * move_t;
    }

    // Цвет вдоль тела: t=0 у головы, t=1 у хвоста. Клетки заливаются квадами,
    // цвета углов берутся от их положения вдоль тела, поэтому у соседних клеток
    // цвет на общей границе совпадает и переход получается плавным. Направление
    // градиента внутри клетки — вдоль тела (по соседям), а не по проекции на всю
    // осевую линию: у прижатых параллельных участков цвет не «берётся сбоку».
    auto sample = [&](float t) {
        const SkinColor c = skin_snake_color(skin, t);
        return Rgb{c.r, c.g, c.b};
    };
    const float denom = n > 1 ? static_cast<float>(n - 1) : 1.0f;
    const int eye_sz = std::max(2, cell / 7);
    for (size_t i = 0; i < n; ++i) {
        // Направление вдоль тела в этой клетке — по клеткам-соседям (стабильно,
        // не зависит от под-клеточной анимации головы).
        float dx = 0.0f;
        float dy = 0.0f;
        if (n > 1) {
            size_t a = i > 0 ? i - 1 : i;
            size_t b = i + 1 < n ? i + 1 : i;
            dx = static_cast<float>(snake[b].x - snake[a].x);
            dy = static_cast<float>(snake[b].y - snake[a].y);
        }
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.0001f) {
            dx = static_cast<float>(game.dir_x());
            dy = static_cast<float>(game.dir_y());
            len = std::sqrt(dx * dx + dy * dy);
        }
        if (len < 0.0001f) {
            dx = 1.0f;
            dy = 0.0f;
            len = 1.0f;
        }
        dx /= len;
        dy /= len;
        // Параметр цвета плавно смещается на долю шага (move_t): к моменту
        // следующего шага (перенос индексов на 1) смещение доходит до 1 и
        // «замыкается» без рывка — градиент течёт вдоль тела, а не дёргается.
        const float base = static_cast<float>(i) + move_t;
        // Смещение угла вдоль тела (в клетках) -> параметр градиента.
        auto cor = [&](float ox, float oy) {
            return sample((base + ox * dx + oy * dy) / denom);
        };
        int x0 = offset_x + static_cast<int>(std::lround(px[i] * cell));
        int y0 = offset_y + static_cast<int>(std::lround(py[i] * cell));
        QuadVertex quad[4] = {
            {static_cast<float>(x0), static_cast<float>(y0), cor(-0.5f, -0.5f)},
            {static_cast<float>(x0 + cell), static_cast<float>(y0), cor(0.5f, -0.5f)},
            {static_cast<float>(x0 + cell), static_cast<float>(y0 + cell), cor(0.5f, 0.5f)},
            {static_cast<float>(x0), static_cast<float>(y0 + cell), cor(-0.5f, 0.5f)},
        };
        ui.fill_quad(quad);
    }

    // Хвост на обычном шаге не уезжает, а втягивается в предыдущую клетку: его
    // дальний край едет к соседу, ближний остаётся на месте, поэтому между телом и
    // хвостом нет зазора. При росте (съела еду) хвост остаётся на месте.
    if (n >= 2 && prev.size() == n &&
        (prev.back().x != snake.back().x || prev.back().y != snake.back().y)) {
        const Point tp = prev.back();
        const float ax = static_cast<float>(snake[n - 1].x - tp.x);
        const float ay = static_cast<float>(snake[n - 1].y - tp.y);
        float x0 = tp.x;
        float y0 = tp.y;
        float x1 = tp.x + 1.0f;
        float y1 = tp.y + 1.0f;
        if (ax > 0.0f) {
            x0 = tp.x + move_t;
        } else if (ax < 0.0f) {
            x1 = tp.x + 1.0f - move_t;
        } else if (ay > 0.0f) {
            y0 = tp.y + move_t;
        } else if (ay < 0.0f) {
            y1 = tp.y + 1.0f - move_t;
        }
        auto xs = [&](float cx) { return static_cast<float>(offset_x) + cx * cell; };
        auto ys = [&](float cy) { return static_cast<float>(offset_y) + cy * cell; };
        const Rgb c = sample(1.0f);
        const int rx = static_cast<int>(std::lround(xs(x0)));
        const int ry = static_cast<int>(std::lround(ys(y0)));
        const int rw = static_cast<int>(std::lround((x1 - x0) * cell));
        const int rh = static_cast<int>(std::lround((y1 - y0) * cell));
        if (rw > 0 && rh > 0) {
            ui.fill_rect(rx, ry, rw, rh, c.r, c.g, c.b);
        }
    }

    // Глаза головы: позиция берётся из интерполированной позиции головы.
    int hx = offset_x + static_cast<int>(std::lround(px[0] * cell));
    int hy = offset_y + static_cast<int>(std::lround(py[0] * cell));
    if (game.dir_x() == 1) {
        ui.fill_rect(hx + cell - eye_sz * 2, hy + eye_sz * 2, eye_sz, eye_sz, 20, 20, 20);
        ui.fill_rect(hx + cell - eye_sz * 2, hy + cell - eye_sz * 3, eye_sz, eye_sz, 20, 20, 20);
    } else if (game.dir_x() == -1) {
        ui.fill_rect(hx + eye_sz, hy + eye_sz * 2, eye_sz, eye_sz, 20, 20, 20);
        ui.fill_rect(hx + eye_sz, hy + cell - eye_sz * 3, eye_sz, eye_sz, 20, 20, 20);
    } else if (game.dir_y() == 1) {
        ui.fill_rect(hx + eye_sz * 2, hy + cell - eye_sz * 2, eye_sz, eye_sz, 20, 20, 20);
        ui.fill_rect(hx + cell - eye_sz * 3, hy + cell - eye_sz * 2, eye_sz, eye_sz, 20, 20, 20);
    } else if (game.dir_y() == -1) {
        ui.fill_rect(hx + eye_sz * 2, hy + eye_sz, eye_sz, eye_sz, 20, 20, 20);
        ui.fill_rect(hx + cell - eye_sz * 3, hy + eye_sz, eye_sz, eye_sz, 20, 20, 20);
    }
}

void draw_paused(Ui& ui, ScreenState& st, const ScreenFrame& f) {
    const int cx = ui.lay_w() / 2;
    const int cy = ui.lay_h() / 2;
    ui.draw_dim(170);

    const int pad = ui.px(22);
    st.overlay_buttons[0] = {"Continue", HintAction::Continue, {}, false};
    st.overlay_buttons[1] = {"Menu", HintAction::Menu, {}, true};

    int tw = 0, th = 0;
    text_size(ui.gameover(), "Paused", tw, th);
    int sw = 0, sh = 0;
    text_size(ui.small(), "Score: 0", sw, sh);

    int btn_h = ui.px(46);
    int gap = ui.px(18);
    int line_step = sh + ui.px(6);
    int stats_h = 2 * line_step;
    int content_h = th + gap + stats_h + gap + btn_h;
    int pw = std::max(1, std::min(ui.px(440), ui.lay_w() - ui.px(16)));
    int ph = std::max(1, std::min(2 * pad + content_h, ui.lay_h() - ui.px(16)));
    ui.fill_rect(cx - pw / 2, cy - ph / 2, pw, ph, 26, 26, 26);
    ui.stroke_rect(cx - pw / 2, cy - ph / 2, pw, ph, 70, 70, 70);

    int panel_top = cy - ph / 2;
    int title_cy = panel_top + pad + th / 2;
    int group_top = title_cy + th / 2 + gap;
    int score_cy = group_top + sh / 2;
    int best_cy = score_cy + line_step;
    int buttons_top = group_top + stats_h + gap;

    overlay_buttons_layout(ui, st, cx, buttons_top, 2, btn_h);

    ui.render_text(ui.gameover(), "Paused", cx, title_cy, 255, 255, 255);
    ui.render_text(ui.small(), ("Score: " + std::to_string(f.score)).c_str(), cx, score_cy, 255,
                   255, 255);
    ui.render_text(ui.small(), ("Best: " + std::to_string(f.best_score)).c_str(), cx, best_cy,
                   155, 155, 155);
    render_overlay_buttons(ui, st);
}

void draw_game_over(Ui& ui, ScreenState& st, const ScreenFrame& f) {
    const int cx = ui.lay_w() / 2;
    const int cy = ui.lay_h() / 2;
    ui.draw_dim(160);

    int pad = ui.px(22);
    st.overlay_buttons[0] = {"Restart", HintAction::Restart, {}, false};
    st.overlay_buttons[1] = {"Menu", HintAction::Menu, {}, true};

    const char* title_text = f.won ? "You Won!" : "Game Over!";
    int tw = 0, th = 0, sh = 0, dd = 0;
    text_size(ui.gameover(), title_text, tw, th);
    text_size(ui.small(), "New Score: 0", dd, sh);

    int btn_h = ui.px(46);
    int gap = ui.px(20);
    int stats_h = 3 * (sh + ui.px(10));
    int content_h = th + gap + stats_h + gap + btn_h;
    int pw = std::max(1, std::min(ui.px(460), ui.lay_w() - ui.px(16)));
    int ph = std::max(1, std::min(2 * pad + content_h, ui.lay_h() - ui.px(16)));
    ui.fill_rect(cx - pw / 2, cy - ph / 2, pw, ph, 26, 26, 26);
    ui.stroke_rect(cx - pw / 2, cy - ph / 2, pw, ph, 70, 70, 70);

    int panel_top = cy - ph / 2;
    int title_cy = panel_top + pad + th / 2;
    int group_top = title_cy + th / 2 + gap;
    int line_step = sh + ui.px(10);

    int score_cy = group_top + sh / 2;
    int time_cy = score_cy + line_step;
    int best_cy = time_cy + line_step;

    overlay_buttons_layout(ui, st, cx, group_top + stats_h + gap, 2, btn_h);

    if (f.won) {
        ui.render_text(ui.gameover(), title_text, cx, title_cy, 46, 204, 113);
    } else {
        ui.render_text(ui.gameover(), title_text, cx, title_cy, 231, 76, 60);
    }
    ui.render_text(ui.small(), ("New Score: " + std::to_string(f.score)).c_str(), cx, score_cy,
                   255, 255, 255);
    int tm = static_cast<int>(f.igt_ms / 1000);
    ui.render_text(ui.small(),
                   ("Time: " + std::to_string(tm / 60) + ":" + (tm % 60 < 10 ? "0" : "") +
                    std::to_string(tm % 60))
                       .c_str(),
                   cx, time_cy, 255, 255, 255);
    ui.render_text(ui.small(), ("Best: " + std::to_string(f.best_score)).c_str(), cx, best_cy,
                   255, 255, 255);
    render_overlay_buttons(ui, st);
}

void draw_exit_prompt(Ui& ui, ScreenState& st) {
    ui.draw_dim(150);

    const int cx = ui.lay_w() / 2;
    const int cy = ui.lay_h() / 2;
    int ew = std::max(1, std::min(ui.px(480), ui.lay_w() - ui.px(16)));
    int eh = std::max(1, std::min(ui.px(160), ui.lay_h() - ui.px(16)));
    ui.fill_rect(cx - ew / 2, cy - eh / 2, ew, eh, 26, 26, 26);
    ui.stroke_rect(cx - ew / 2, cy - eh / 2, ew, eh, 70, 70, 70);
    int w1 = 0, w2 = 0, h1 = 0, h2 = 0;
    text_size(ui.button(), "Do you want to ", w1, h1);
    text_size(ui.button(), "exit?", w2, h2);
    int start = cx - (w1 + w2) / 2;
    int line_cy = cy - ui.px(30);
    ui.render_text(ui.button(), "Do you want to ", start + w1 / 2, line_cy, 255, 255, 255);
    ui.render_text(ui.button(), "exit?", start + w1 + w2 / 2, line_cy, 231, 76, 60);

    static const HintPart exit_hints[] = {
        {"Enter to exit", HintAction::Confirm},
        {"Esc to cancel", HintAction::Cancel},
    };
    render_hints(ui, st, ui.small(), cx, cy + ui.px(38), exit_hints, 2);
}

void draw_credits(Ui& ui, ScreenState& st) {
    ui.draw_dim(150);

    const int cx = ui.lay_w() / 2;
    const int cy = ui.lay_h() / 2;
    int cw = std::max(1, std::min(ui.px(520), ui.lay_w() - ui.px(16)));
    int ch = std::max(1, std::min(ui.px(280), ui.lay_h() - ui.px(16)));
    ui.fill_rect(cx - cw / 2, cy - ch / 2, cw, ch, 26, 26, 26);
    ui.stroke_rect(cx - cw / 2, cy - ch / 2, cw, ch, 70, 70, 70);

    ui.render_text(ui.title(), "Credits", cx, cy - ui.px(95), 255, 255, 255);
    SDL_Rect link_rects[CREDIT_LINK_COUNT];
    credit_link_rects(ui, ui.lay_w(), ui.lay_h(), link_rects);
    for (int i = 0; i < CREDIT_LINK_COUNT; ++i) {
        int wl = 0, hl = 0, wu = 0, hu = 0;
        text_size(ui.small(), CREDIT_LINKS[i].label, wl, hl);
        text_size(ui.small(), CREDIT_LINKS[i].url, wu, hu);
        int x0 = link_rects[i].x - wl;
        int ly = link_rects[i].y + link_rects[i].h / 2;
        int yu = link_rects[i].y;
        bool hover = (i == st.credit_hover);
        ui.render_text(ui.small(), CREDIT_LINKS[i].label, x0 + wl / 2, ly, 140, 140, 140);
        if (hover) {
            ui.render_text(ui.small(), CREDIT_LINKS[i].url, link_rects[i].x + wu / 2, ly, 232,
                           232, 232);
            ui.fill_rect(link_rects[i].x, yu + hu + ui.px(2), wu, ui.px(2), 232, 232, 232);
        } else {
            ui.render_text(ui.small(), CREDIT_LINKS[i].url, link_rects[i].x + wu / 2, ly, 180,
                           180, 180);
        }
    }
    ui.render_text(ui.small(), "Powered by SDL2 & SDL2_ttf (C++)", cx, cy + ui.px(75), 150, 150,
                   150);
    static const HintPart credits_hints[] = {
        {"Any key to return", HintAction::Menu},
    };
    render_hints(ui, st, ui.small(), cx, cy + ui.px(105), credits_hints, 1);
}

void draw_updates(Ui& ui, ScreenState& st, const UpdateChecker& updates,
                  const std::string& app_version) {
    ui.draw_dim(150);

    const int cx = ui.lay_w() / 2;
    const int cy = ui.lay_h() / 2;
    const int win_w = ui.lay_w();
    const int win_h = ui.lay_h();

    static const HintPart back_hints[] = {
        {"Any key to go back", HintAction::Menu},
    };

    Version local{};
    parse_version(app_version, local);
    std::string local_str = format_version(local);

    std::string status_text;
    std::string version_line;
    uint8_t status_r = kBright[0], status_g = kBright[1], status_b = kBright[2];
    std::string note;
    bool have_link = false;

    st.update_link_hit = {0, 0, 0, 0};
    switch (updates.state()) {
        case UpdateState::Checking: {
            int dots = static_cast<int>((SDL_GetTicks() / 400) % 4);
            status_text = "Checking for updates" + std::string(dots, '.');
            version_line = "Your version is " + local_str;
            break;
        }
        case UpdateState::UpToDate:
            status_text = "You are up to date";
            status_r = kGood[0];
            status_g = kGood[1];
            status_b = kGood[2];
            version_line = "Your version is " + local_str;
            break;
        case UpdateState::Ahead:
            // локальная сборка новее последнего релиза — обновляться не нужно
            status_text = "Unstable build";
            status_r = 255;
            status_g = 200;
            status_b = 80;
            version_line = "Your version is " + local_str;
            if (!updates.version().empty()) {
                version_line += ", but latest is " + updates.version();
            }
            break;
        case UpdateState::Available:
            status_text = "You need to update";
            status_r = kGood[0];
            status_g = kGood[1];
            status_b = kGood[2];
            version_line = "Your version is " + local_str;
            if (!updates.version().empty()) {
                version_line += ", but latest is " + updates.version();
            }
            have_link = !updates.url().empty();
            break;
        case UpdateState::Unknown:
            // не то же самое, что Available: версию разобрать не удалось,
            // поэтому не утверждаем, что обновиться нужно
            status_text = "Could not determine latest version";
            status_r = kDim[0];
            status_g = kDim[1];
            status_b = kDim[2];
            version_line = "Your version is " + local_str;
            have_link = !updates.url().empty();
            break;
        default:
            status_text = "Update check failed";
            status_r = kBad[0];
            status_g = kBad[1];
            status_b = kBad[2];
            note = updates.note().empty()
                       ? "Check your internet connection and try again"
                       : updates.note();
            break;
    }

    // ---- геометрия: панель по контенту, равные интервалы ----
    const int pad = ui.px(28);
    const int btn_h = ui.px(46);
    const int btn_pad = ui.px(28);
    int title_gap = ui.px(14);
    int block_gap = ui.px(22);
    int hint_gap = ui.px(24);

    int title_w = 0, title_h = 0;
    text_size(ui.gameover(), "Updates", title_w, title_h);
    int status_w = 0, status_h = 0;
    if (!status_text.empty()) text_size(ui.button(), status_text.c_str(), status_w, status_h);

    int ver_w = 0, ver_h = 0;
    if (!version_line.empty()) text_size(ui.small(), version_line.c_str(), ver_w, ver_h);
    int note_w = 0, note_h = 0;
    if (!note.empty()) text_size(ui.small(), note.c_str(), note_w, note_h);

    int btn_w = 0, link_w = 0, link_h = 0;
    if (have_link) {
        text_size(ui.button(), "Open release page", link_w, link_h);
        btn_w = link_w + 2 * btn_pad;
    }

    int hint_w = 0, hint_h = 0;
    text_size(ui.small(), back_hints[0].text, hint_w, hint_h);

    auto total_height = [&]() {
        int h_total = title_h;
        if (!status_text.empty()) h_total += title_gap + status_h;
        if (!version_line.empty()) h_total += block_gap + ver_h;
        if (!note.empty()) h_total += block_gap + note_h;
        if (have_link) h_total += block_gap + btn_h;
        return h_total + hint_gap + hint_h;
    };

    int content_h = total_height();

    // в низком окне равномерно поджимаем интервалы, чтобы панель не обрезалась
    int avail_h = win_h - ui.px(16) - 2 * pad;
    if (content_h > avail_h) {
        double k = static_cast<double>(avail_h) / static_cast<double>(content_h);
        title_gap = std::max(ui.px(5), static_cast<int>(title_gap * k));
        block_gap = std::max(ui.px(8), static_cast<int>(block_gap * k));
        hint_gap = std::max(ui.px(10), static_cast<int>(hint_gap * k));
        content_h = total_height();
    }

    // ширина панели фиксированная: текст не должен «прыгать» при смене состояния
    int pw = std::max(1, std::min(ui.px(520), win_w - ui.px(16)));
    int text_limit = pw - 2 * pad - ui.px(12);
    status_text = ui.ellipsize(ui.button(), status_text, text_limit);
    version_line = ui.ellipsize(ui.small(), version_line, text_limit);
    note = ui.ellipsize(ui.small(), note, text_limit);

    int ph = std::max(1, std::min(content_h + 2 * pad, win_h - ui.px(16)));
    ui.fill_rect(cx - pw / 2, cy - ph / 2, pw, ph, 26, 26, 26);
    ui.stroke_rect(cx - pw / 2, cy - ph / 2, pw, ph, 70, 70, 70);

    int panel_top = cy - ph / 2;
    int y = panel_top + pad;

    ui.render_text(ui.gameover(), "Updates", cx, y + title_h / 2, kBright[0], kBright[1],
                   kBright[2]);
    y += title_h;

    if (!status_text.empty()) {
        y += title_gap;
        ui.render_text(ui.button(), status_text.c_str(), cx, y + status_h / 2, status_r,
                       status_g, status_b);
        y += status_h;
    }

    if (!version_line.empty()) {
        y += block_gap;
        ui.render_text(ui.small(), version_line.c_str(), cx, y + ver_h / 2, kDim[0], kDim[1],
                       kDim[2]);
        y += ver_h;
    }

    if (!note.empty()) {
        y += block_gap;
        ui.render_text(ui.small(), note.c_str(), cx, y + note_h / 2, kBody[0], kBody[1],
                       kBody[2]);
        y += note_h;
    }

    if (have_link) {
        y += block_gap;
        int bx = cx - btn_w / 2;
        bool hover = st.update_link_hover == 0;
        ui.fill_rect(bx, y, btn_w, btn_h, hover ? 56 : 20, hover ? 110 : 40, hover ? 62 : 24);
        if (hover) ui.stroke_rect(bx, y, btn_w, btn_h, 150, 255, 175);
        ui.render_text(ui.button(), "Open release page", cx, y + btn_h / 2, hover ? 150 : 46,
                       hover ? 255 : 204, hover ? 175 : 113);
        st.update_link_hit = {bx, y, btn_w, btn_h};
        y += btn_h;
    }

    y += hint_gap;
    render_hints(ui, st, ui.small(), cx, y + hint_h / 2, back_hints, 1);
}

void draw_settings(Ui& ui, ScreenState& st, const ScreenFrame& f) {
    const Settings& s = f.settings ? *f.settings : default_settings();
    if (st.settings_import_confirm_popup) {
        ui.draw_dim(160);
        const int cx = ui.lay_w() / 2;
        const int cy = ui.lay_h() / 2;
        const int win_w = ui.lay_w();
        const int win_h = ui.lay_h();
        const char* title = "Import data";
        int title_w = 0, title_h = 0;
        text_size(ui.gameover(), title, title_w, title_h);
        int line_h = 0, line_w = 0;
        text_size(ui.small(), "Ag", line_w, line_h);
        const int pad = ui.px(22);
        const int gap = ui.px(14);
        const int btn_h = ui.px(46);
        const int pw = std::max(1, std::min(ui.px(680), win_w - ui.px(16)));
        const int row_w = pw - 2 * pad;
        const std::string path = st.settings_import_path.empty() ? "(no file selected)" : st.settings_import_path;
        const std::string msg1 = "Are you sure you want to import data from this file?";
        const std::string msg2 = "Current data will be replaced.";
        const std::string msg3 = ui.ellipsize(ui.small(), path, row_w);
        const int msg_h = (line_h + ui.px(4)) * 3;
        const int ph = std::max(1, std::min(pad + title_h + gap + msg_h + gap + btn_h + pad,
                                            win_h - ui.px(16)));
        const int panel_x = cx - pw / 2;
        const int panel_y = cy - ph / 2;
        ui.fill_rect(panel_x, panel_y, pw, ph, 26, 26, 26);
        ui.stroke_rect(panel_x, panel_y, pw, ph, 70, 70, 70);
        int y = panel_y + pad;
        ui.render_text(ui.gameover(), title, cx, y + title_h / 2, 240, 240, 240);
        y += title_h + gap;
        ui.render_text(ui.small(), msg1.c_str(), cx, y + line_h / 2, 220, 220, 220);
        y += line_h + ui.px(4);
        ui.render_text(ui.small(), msg2.c_str(), cx, y + line_h / 2, 200, 200, 200);
        y += line_h + ui.px(4);
        ui.render_text(ui.small(), msg3.c_str(), cx, y + line_h / 2, 185, 185, 185);
        const int by = panel_y + ph - pad - btn_h;
        const int btn_w = (row_w - ui.px(10)) / 2;
        st.settings_import_confirm_yes = {panel_x + pad, by, btn_w, btn_h};
        st.settings_import_confirm_no = {panel_x + pad + btn_w + ui.px(10), by, row_w - btn_w - ui.px(10), btn_h};
        const bool hno = st.settings_import_confirm_hover == 0;
        const bool hyes = st.settings_import_confirm_hover == 1;
        ui.fill_rect(st.settings_import_confirm_yes.x, st.settings_import_confirm_yes.y,
                     st.settings_import_confirm_yes.w, st.settings_import_confirm_yes.h,
                     hyes ? 56 : 20, hyes ? 110 : 40, hyes ? 62 : 24);
        if (hyes) ui.stroke_rect(st.settings_import_confirm_yes.x, st.settings_import_confirm_yes.y,
                                 st.settings_import_confirm_yes.w, st.settings_import_confirm_yes.h, 150, 255, 175);
        ui.render_text(ui.button(), "Yes, import!", st.settings_import_confirm_yes.x + st.settings_import_confirm_yes.w / 2,
                       st.settings_import_confirm_yes.y + st.settings_import_confirm_yes.h / 2,
                       hyes ? 150 : 46, hyes ? 255 : 204, hyes ? 175 : 113);
        ui.fill_rect(st.settings_import_confirm_no.x, st.settings_import_confirm_no.y,
                     st.settings_import_confirm_no.w, st.settings_import_confirm_no.h,
                     hno ? 130 : 60, hno ? 40 : 24, hno ? 40 : 24);
        if (hno) ui.stroke_rect(st.settings_import_confirm_no.x, st.settings_import_confirm_no.y,
                                st.settings_import_confirm_no.w, st.settings_import_confirm_no.h, 255, 120, 120);
        ui.render_text(ui.button(), "No, thank you.", st.settings_import_confirm_no.x + st.settings_import_confirm_no.w / 2,
                       st.settings_import_confirm_no.y + st.settings_import_confirm_no.h / 2,
                       hno ? 255 : 231, hno ? 120 : 90, hno ? 120 : 90);
        (void)title_w;
        return;
    }
    if (st.settings_delete_all_confirm_popup) {
        ui.draw_dim(160);
        const int cx = ui.lay_w() / 2;
        const int cy = ui.lay_h() / 2;
        const int win_w = ui.lay_w();
        const int win_h = ui.lay_h();
        const char* title = "Delete all data";
        int title_w = 0, title_h = 0;
        text_size(ui.gameover(), title, title_w, title_h);
        int line_h = 0, line_w = 0;
        text_size(ui.small(), "Ag", line_w, line_h);
        const int pad = ui.px(22);
        const int gap = ui.px(14);
        const int btn_h = ui.px(46);
        const int pw = std::max(1, std::min(ui.px(680), win_w - ui.px(16)));
        const int row_w = pw - 2 * pad;
        const std::string msg1 = "Are you sure you want to delete all game data?";
        const std::string msg2 = "Scores, settings and cached data will be removed.";
        const std::string msg3 = "This cannot be undone.";
        const int msg_h = (line_h + ui.px(4)) * 3;
        const int ph = std::max(1, std::min(pad + title_h + gap + msg_h + gap + btn_h + pad,
                                            win_h - ui.px(16)));
        const int panel_x = cx - pw / 2;
        const int panel_y = cy - ph / 2;
        ui.fill_rect(panel_x, panel_y, pw, ph, 26, 26, 26);
        ui.stroke_rect(panel_x, panel_y, pw, ph, 70, 70, 70);
        int y = panel_y + pad;
        ui.render_text(ui.gameover(), title, cx, y + title_h / 2, 240, 240, 240);
        y += title_h + gap;
        ui.render_text(ui.small(), msg1.c_str(), cx, y + line_h / 2, 220, 220, 220);
        y += line_h + ui.px(4);
        ui.render_text(ui.small(), msg2.c_str(), cx, y + line_h / 2, 200, 200, 200);
        y += line_h + ui.px(4);
        ui.render_text(ui.small(), msg3.c_str(), cx, y + line_h / 2, 185, 185, 185);
        const int by = panel_y + ph - pad - btn_h;
        const int btn_w = (row_w - ui.px(10)) / 2;
        st.settings_delete_all_confirm_yes = {panel_x + pad, by, btn_w, btn_h};
        st.settings_delete_all_confirm_no = {panel_x + pad + btn_w + ui.px(10), by, row_w - btn_w - ui.px(10), btn_h};
        const bool hno = st.settings_delete_all_confirm_hover == 0;
        const bool hyes = st.settings_delete_all_confirm_hover == 1;
        ui.fill_rect(st.settings_delete_all_confirm_yes.x, st.settings_delete_all_confirm_yes.y,
                     st.settings_delete_all_confirm_yes.w, st.settings_delete_all_confirm_yes.h,
                     hyes ? 56 : 20, hyes ? 110 : 40, hyes ? 62 : 24);
        if (hyes) ui.stroke_rect(st.settings_delete_all_confirm_yes.x, st.settings_delete_all_confirm_yes.y,
                                 st.settings_delete_all_confirm_yes.w, st.settings_delete_all_confirm_yes.h, 150, 255, 175);
        ui.render_text(ui.button(), "Yes, delete!", st.settings_delete_all_confirm_yes.x + st.settings_delete_all_confirm_yes.w / 2,
                       st.settings_delete_all_confirm_yes.y + st.settings_delete_all_confirm_yes.h / 2,
                       hyes ? 150 : 46, hyes ? 255 : 204, hyes ? 175 : 113);
        ui.fill_rect(st.settings_delete_all_confirm_no.x, st.settings_delete_all_confirm_no.y,
                     st.settings_delete_all_confirm_no.w, st.settings_delete_all_confirm_no.h,
                     hno ? 130 : 60, hno ? 40 : 24, hno ? 40 : 24);
        if (hno) ui.stroke_rect(st.settings_delete_all_confirm_no.x, st.settings_delete_all_confirm_no.y,
                                st.settings_delete_all_confirm_no.w, st.settings_delete_all_confirm_no.h, 255, 120, 120);
        ui.render_text(ui.button(), "No, thank you.", st.settings_delete_all_confirm_no.x + st.settings_delete_all_confirm_no.w / 2,
                       st.settings_delete_all_confirm_no.y + st.settings_delete_all_confirm_no.h / 2,
                       hno ? 255 : 231, hno ? 120 : 90, hno ? 120 : 90);
        (void)title_w;
        return;
    }
    if (st.settings_info_popup) {
        ui.draw_dim(160);
        const int cx = ui.lay_w() / 2;
        const int cy = ui.lay_h() / 2;
        const int win_w = ui.lay_w();
        const int win_h = ui.lay_h();
        const char* title = st.settings_info_title.empty() ? "Info" : st.settings_info_title.c_str();
        int title_w = 0, title_h = 0;
        text_size(ui.gameover(), title, title_w, title_h);
        int line_h = 0, line_w = 0;
        text_size(ui.small(), "Ag", line_w, line_h);
        const int pad = ui.px(22);
        const int gap = ui.px(14);
        const int btn_h = ui.px(46);
        const int pw = std::max(1, std::min(ui.px(620), win_w - ui.px(16)));
        const int row_w = pw - 2 * pad;
        // Разбиваем сообщение на строки по \n.
        std::vector<std::string> lines;
        {
            std::string msg = st.settings_info_message;
            size_t start = 0;
            while (start <= msg.size()) {
                size_t nl = msg.find('\n', start);
                if (nl == std::string::npos) {
                    lines.push_back(msg.substr(start));
                    break;
                }
                lines.push_back(msg.substr(start, nl - start));
                start = nl + 1;
            }
            if (lines.empty()) lines.push_back("");
        }
        const int msg_h = static_cast<int>(lines.size()) * (line_h + ui.px(4));
        const int ph = std::max(1, std::min(pad + title_h + gap + msg_h + gap + btn_h + pad,
                                            win_h - ui.px(16)));
        const int panel_x = cx - pw / 2;
        const int panel_y = cy - ph / 2;
        ui.fill_rect(panel_x, panel_y, pw, ph, 26, 26, 26);
        ui.stroke_rect(panel_x, panel_y, pw, ph, 70, 70, 70);
        int y = panel_y + pad;
        const uint8_t tr = st.settings_info_is_error ? 255 : 170;
        const uint8_t tg = st.settings_info_is_error ? 120 : 235;
        const uint8_t tb = st.settings_info_is_error ? 120 : 170;
        ui.render_text(ui.gameover(), title, cx, y + title_h / 2, tr, tg, tb);
        y += title_h + gap;
        for (const std::string& line : lines) {
            const std::string shown = ui.ellipsize(ui.small(), line, row_w);
            ui.render_text(ui.small(), shown.c_str(), cx, y + line_h / 2, 220, 220, 220);
            y += line_h + ui.px(4);
        }
        const int by = panel_y + ph - pad - btn_h;
        st.settings_info_ok_rect = {cx - ui.px(90), by, ui.px(180), btn_h};
        const bool hover = st.settings_info_hover == 0;
        ui.fill_rect(st.settings_info_ok_rect.x, st.settings_info_ok_rect.y,
                     st.settings_info_ok_rect.w, st.settings_info_ok_rect.h,
                     hover ? 56 : 20, hover ? 110 : 40, hover ? 62 : 24);
        if (hover) ui.stroke_rect(st.settings_info_ok_rect.x, st.settings_info_ok_rect.y,
                                  st.settings_info_ok_rect.w, st.settings_info_ok_rect.h,
                                  150, 255, 175);
        ui.render_text(ui.button(), "OK", st.settings_info_ok_rect.x + st.settings_info_ok_rect.w / 2,
                       st.settings_info_ok_rect.y + st.settings_info_ok_rect.h / 2,
                       hover ? 150 : 46, hover ? 255 : 204, hover ? 175 : 113);
        (void)title_w; (void)row_w;
        return;
    }
    if (st.settings_import_popup) {
        ui.draw_dim(160);
        const int cx = ui.lay_w() / 2;
        const int cy = ui.lay_h() / 2;
        const int win_w = ui.lay_w();
        const int win_h = ui.lay_h();

        int title_w = 0, title_h = 0;
        text_size(ui.gameover(), "Import data", title_w, title_h);
        int label_w = 0, label_h = 0;
        text_size(ui.small(), "File path", label_w, label_h);
        int hint_h = 0, hint_w = 0;
        text_size(ui.small(), "Ag", hint_w, hint_h);
        const int pad = ui.px(22);
        const int gap = ui.px(14);
        const int input_h = ui.px(44);
        const int btn_h = ui.px(46);
        const int pw = std::max(1, std::min(ui.px(620), win_w - ui.px(16)));
        const int ph = std::max(
            1, std::min(pad + title_h + gap + label_h + ui.px(6) + input_h + gap + hint_h +
                            gap + btn_h + pad,
                        win_h - ui.px(16)));
        const int panel_x = cx - pw / 2;
        const int panel_y = cy - ph / 2;
        ui.fill_rect(panel_x, panel_y, pw, ph, 26, 26, 26);
        ui.stroke_rect(panel_x, panel_y, pw, ph, 70, 70, 70);

        const int row_x = panel_x + pad;
        const int row_w = pw - 2 * pad;
        int y = panel_y + pad;
        ui.render_text(ui.gameover(), "Import data", cx, y + title_h / 2, 255, 255, 255);
        y += title_h + gap;
        ui.render_text(ui.small(), "File path", row_x + label_w / 2, y + label_h / 2, 210, 210, 210);
        y += label_h + ui.px(6);

        const SDL_Rect input{row_x, y, row_w, input_h};
        ui.fill_rect(input.x, input.y, input.w, input.h, 18, 18, 18);
        ui.stroke_rect(input.x, input.y, input.w, input.h, 80, 125, 95);
        const std::string shown = st.settings_import_path + "_";
        auto fit_tail = [&](const std::string& text, int max_w) -> std::string {
            int w = 0, h = 0;
            text_size(ui.small(), text.c_str(), w, h);
            if (w <= max_w) return text;
            const std::string dots = "...";
            int dw = 0;
            text_size(ui.small(), dots.c_str(), dw, h);
            if (dw >= max_w) return dots;
            std::vector<size_t> bounds;
            bounds.reserve(text.size() + 1);
            bounds.push_back(0);
            for (size_t i = 0; i < text.size();) {
                const unsigned char c = static_cast<unsigned char>(text[i]);
                size_t len = 1;
                if ((c & 0xE0) == 0xC0) len = 2;
                else if ((c & 0xF0) == 0xE0) len = 3;
                else if ((c & 0xF8) == 0xF0) len = 4;
                i = std::min(text.size(), i + len);
                bounds.push_back(i);
            }
            const size_t n = bounds.size() - 1;
            size_t lo = 0, hi = n, best = 0;
            while (lo <= hi) {
                const size_t mid = lo + (hi - lo) / 2;
                const std::string trial = dots + text.substr(bounds[n - mid]);
                text_size(ui.small(), trial.c_str(), w, h);
                if (w <= max_w) {
                    best = mid;
                    lo = mid + 1;
                } else {
                    if (mid == 0) break;
                    hi = mid - 1;
                }
            }
            return dots + text.substr(bounds[n - best]);
        };
        const int text_pad = ui.px(10);
        const std::string display = fit_tail(shown, std::max(1, row_w - text_pad * 2));
        int dw = 0, dh = 0;
        text_size(ui.small(), display.c_str(), dw, dh);
        ui.set_clip_rect(input.x + 1, input.y + 1, std::max(0, input.w - 2),
                         std::max(0, input.h - 2));
        ui.render_text(ui.small(), display.c_str(), input.x + text_pad + dw / 2,
                       input.y + input.h / 2, 235, 235, 235);
        ui.clear_clip_rect();
        y += input_h + gap;

        const bool has_error = !st.settings_import_error.empty();
        const char* hint = has_error ? st.settings_import_error.c_str()
                                     : "Enter to import, Esc to cancel";
        ui.render_text(ui.small(), hint, cx, y + hint_h / 2, has_error ? 255 : 140,
                       has_error ? 120 : 140, has_error ? 120 : 140);
        y += hint_h + gap;

        const int btn_w = (row_w - ui.px(10)) / 2;
        st.settings_import_cancel_rect = {row_x, y, btn_w, btn_h};
        st.settings_import_import_rect = {row_x + btn_w + ui.px(10), y,
                                          row_w - btn_w - ui.px(10), btn_h};
        auto draw_cancel = [&](bool hover) {
            const SDL_Rect& r = st.settings_import_cancel_rect;
            ui.fill_rect(r.x, r.y, r.w, r.h, hover ? 130 : 46, hover ? 40 : 22,
                         hover ? 40 : 22);
            if (hover) ui.stroke_rect(r.x, r.y, r.w, r.h, 255, 120, 120);
            ui.render_text(ui.button(), "Cancel", r.x + r.w / 2, r.y + r.h / 2,
                           hover ? 255 : 231, hover ? 120 : 76, hover ? 120 : 60);
        };
        auto draw_import = [&](bool hover) {
            const SDL_Rect& r = st.settings_import_import_rect;
            ui.fill_rect(r.x, r.y, r.w, r.h, hover ? 56 : 20, hover ? 110 : 40,
                         hover ? 62 : 24);
            if (hover) ui.stroke_rect(r.x, r.y, r.w, r.h, 150, 255, 175);
            ui.render_text(ui.button(), "Import", r.x + r.w / 2, r.y + r.h / 2,
                           hover ? 150 : 46, hover ? 255 : 204, hover ? 175 : 113);
        };
        draw_cancel(st.settings_import_hover == 0);
        draw_import(st.settings_import_hover == 1);
        (void)title_w;
        return;
    }
    if (st.settings_export_popup) {
        ui.draw_dim(160);
        const int cx = ui.lay_w() / 2;
        const int cy = ui.lay_h() / 2;
        const int win_w = ui.lay_w();
        const int win_h = ui.lay_h();

        int title_w = 0, title_h = 0;
        text_size(ui.gameover(), "Export data", title_w, title_h);
        int label_w = 0, label_h = 0;
        text_size(ui.small(), "File path", label_w, label_h);
        int hint_h = 0, hint_w = 0;
        text_size(ui.small(), "Ag", hint_w, hint_h);
        const int pad = ui.px(22);
        const int gap = ui.px(14);
        const int input_h = ui.px(44);
        const int btn_h = ui.px(46);
        const int pw = std::max(1, std::min(ui.px(620), win_w - ui.px(16)));
        const int ph = std::max(
            1, std::min(pad + title_h + gap + label_h + ui.px(6) + input_h + gap + hint_h +
                            gap + btn_h + pad,
                        win_h - ui.px(16)));
        const int panel_x = cx - pw / 2;
        const int panel_y = cy - ph / 2;
        ui.fill_rect(panel_x, panel_y, pw, ph, 26, 26, 26);
        ui.stroke_rect(panel_x, panel_y, pw, ph, 70, 70, 70);

        const int row_x = panel_x + pad;
        const int row_w = pw - 2 * pad;
        int y = panel_y + pad;
        ui.render_text(ui.gameover(), "Export data", cx, y + title_h / 2, 255, 255, 255);
        y += title_h + gap;
        ui.render_text(ui.small(), "File path", row_x + label_w / 2, y + label_h / 2, 210,
                       210, 210);
        y += label_h + ui.px(6);

        const SDL_Rect input{row_x, y, row_w, input_h};
        ui.fill_rect(input.x, input.y, input.w, input.h, 18, 18, 18);
        ui.stroke_rect(input.x, input.y, input.w, input.h, 80, 125, 95);
        const std::string shown = st.settings_export_path + "_";
        auto fit_tail = [&](const std::string& text, int max_w) -> std::string {
            int w = 0, h = 0;
            text_size(ui.small(), text.c_str(), w, h);
            if (w <= max_w) return text;
            const std::string dots = "...";
            int dw = 0;
            text_size(ui.small(), dots.c_str(), dw, h);
            if (dw >= max_w) return dots;
            std::vector<size_t> bounds;
            bounds.reserve(text.size() + 1);
            bounds.push_back(0);
            for (size_t i = 0; i < text.size();) {
                const unsigned char c = static_cast<unsigned char>(text[i]);
                size_t len = 1;
                if ((c & 0xE0) == 0xC0) len = 2;
                else if ((c & 0xF0) == 0xE0) len = 3;
                else if ((c & 0xF8) == 0xF0) len = 4;
                i = std::min(text.size(), i + len);
                bounds.push_back(i);
            }
            const size_t n = bounds.size() - 1;
            size_t lo = 0, hi = n, best = 0;
            while (lo <= hi) {
                const size_t mid = lo + (hi - lo) / 2;
                const std::string trial = dots + text.substr(bounds[n - mid]);
                text_size(ui.small(), trial.c_str(), w, h);
                if (w <= max_w) {
                    best = mid;
                    lo = mid + 1;
                } else {
                    if (mid == 0) break;
                    hi = mid - 1;
                }
            }
            return dots + text.substr(bounds[n - best]);
        };
        const int text_pad = ui.px(10);
        const std::string display = fit_tail(shown, std::max(1, row_w - text_pad * 2));
        int dw = 0, dh = 0;
        text_size(ui.small(), display.c_str(), dw, dh);
        ui.set_clip_rect(input.x + 1, input.y + 1, std::max(0, input.w - 2),
                         std::max(0, input.h - 2));
        ui.render_text(ui.small(), display.c_str(), input.x + text_pad + dw / 2,
                       input.y + input.h / 2, 235, 235, 235);
        ui.clear_clip_rect();
        y += input_h + gap;

        const bool has_error = !st.settings_export_error.empty();
        const char* hint = has_error ? st.settings_export_error.c_str()
                                     : "Enter to save, Esc to cancel";
        ui.render_text(ui.small(), hint, cx, y + hint_h / 2, has_error ? 255 : 140,
                       has_error ? 120 : 140, has_error ? 120 : 140);
        y += hint_h + gap;

        const int btn_w = (row_w - ui.px(10)) / 2;
        st.settings_export_cancel_rect = {row_x, y, btn_w, btn_h};
        st.settings_export_export_rect = {row_x + btn_w + ui.px(10), y,
                                          row_w - btn_w - ui.px(10), btn_h};
        auto draw_cancel = [&](bool hover) {
            const SDL_Rect& r = st.settings_export_cancel_rect;
            ui.fill_rect(r.x, r.y, r.w, r.h, hover ? 130 : 46, hover ? 40 : 22,
                         hover ? 40 : 22);
            if (hover) ui.stroke_rect(r.x, r.y, r.w, r.h, 255, 120, 120);
            ui.render_text(ui.button(), "Cancel", r.x + r.w / 2, r.y + r.h / 2,
                           hover ? 255 : 231, hover ? 120 : 76, hover ? 120 : 60);
        };
        auto draw_export = [&](bool hover) {
            const SDL_Rect& r = st.settings_export_export_rect;
            ui.fill_rect(r.x, r.y, r.w, r.h, hover ? 56 : 20, hover ? 110 : 40,
                         hover ? 62 : 24);
            if (hover) ui.stroke_rect(r.x, r.y, r.w, r.h, 150, 255, 175);
            ui.render_text(ui.button(), "Export", r.x + r.w / 2, r.y + r.h / 2,
                           hover ? 150 : 46, hover ? 255 : 204, hover ? 175 : 113);
        };
        draw_cancel(st.settings_export_hover == 0);
        draw_export(st.settings_export_hover == 1);
        (void)title_w;
        return;
    }
    if (st.settings_data_popup) {
        ui.draw_dim(160);
        const int cx = ui.lay_w() / 2;
        const int cy = ui.lay_h() / 2;
        const int win_w = ui.lay_w();
        const int win_h = ui.lay_h();

        int title_w = 0, title_h = 0;
        text_size(ui.gameover(), "Stored data", title_w, title_h);
        int lh = 0, lw2 = 0;
        text_size(ui.small(), "Ag", lw2, lh);

        const int pad2 = ui.px(16);
        const int code_pad = ui.px(10);
        const int gap2 = ui.px(2);
        const int btn_h = ui.px(42);
        const int btn_gap = ui.px(10);
        int boxw = std::max(1, std::min(ui.px(900), win_w - ui.px(12)));
        int boxh = std::max(1, win_h - ui.px(12));
        int bx = cx - boxw / 2;
        int by = cy - boxh / 2;
        ui.fill_rect(bx, by, boxw, boxh, 26, 26, 26);
        ui.stroke_rect(bx, by, boxw, boxh, 70, 70, 70);

        int y = by + pad2;
        ui.render_text(ui.gameover(), "Stored data", cx, y + title_h / 2, 255, 255, 255);
        y += title_h + ui.px(10);

        // Код-блок.
        const int code_x = bx + pad2;
        const int code_w = boxw - pad2 * 2;
        const int code_y = y;
        const int code_h = std::max(1, (by + boxh - pad2 - btn_h - btn_gap) - code_y);
        ui.fill_rect(code_x, code_y, code_w, code_h, 18, 18, 18);
        ui.stroke_rect(code_x, code_y, code_w, code_h, 55, 55, 55);

        const int bar_w = ui.px(16);
        const int text_x = code_x + code_pad;
        const int text_w = std::max(1, code_w - code_pad * 2 - bar_w - ui.px(8));
        const int view_h = std::max(1, code_h - code_pad * 2);
        const int line_step = std::max(1, lh + gap2);

        auto wrap_line = [&](const std::string& s) -> std::vector<std::string> {
            std::vector<std::string> out;
            if (s.empty()) {
                out.push_back("");
                return out;
            }
            size_t start = 0;
            while (start < s.size()) {
                size_t end = start;
                size_t last_good = start;
                while (end < s.size()) {
                    size_t next = end + 1;
                    unsigned char ch = static_cast<unsigned char>(s[end]);
                    size_t char_len = 1;
                    if ((ch & 0x80) == 0) char_len = 1;
                    else if ((ch & 0xE0) == 0xC0) char_len = 2;
                    else if ((ch & 0xF0) == 0xE0) char_len = 3;
                    else if ((ch & 0xF8) == 0xF0) char_len = 4;
                    next = std::min(s.size(), end + char_len);
                    std::string cand = s.substr(start, next - start);
                    int w = 0, h = 0;
                    text_size(ui.small(), cand.c_str(), w, h);
                    if (w > text_w && last_good > start) break;
                    last_good = next;
                    end = next;
                    if (w > text_w && last_good == next) break;
                }
                if (last_good <= start) last_good = std::min(s.size(), start + 1);
                out.push_back(s.substr(start, last_good - start));
                start = last_good;
            }
            if (out.empty()) out.push_back("");
            return out;
        };

        // Пересчитываем содержимое только при открытии/изменении ширины, а не каждый кадр.
        if (!st.settings_data_lines_cache_valid || st.settings_data_wrap_w != text_w) {
            std::vector<std::string> code = build_data_view_lines(
                f.pref_dir ? *f.pref_dir : std::string(),
                f.scores_path ? *f.scores_path : std::string(),
                f.settings_path ? *f.settings_path : std::string(),
                f.best_score,
                f.export_path ? *f.export_path : std::string());

            std::string full;
            full.reserve(code.size() * 24);
            for (size_t i = 0; i < code.size(); ++i) {
                full += code[i];
                if (i + 1 < code.size()) full += "\n";
            }
            st.settings_data_json = full;

            st.settings_data_lines_cache.clear();
            st.settings_data_lines_cache.reserve(code.size() + 16);
            for (const std::string& l : code) {
                std::vector<std::string> parts = wrap_line(l);
                st.settings_data_lines_cache.insert(st.settings_data_lines_cache.end(),
                                                    parts.begin(), parts.end());
            }
            st.settings_data_lines_cache_valid = true;
            st.settings_data_wrap_w = text_w;
        }

        const std::vector<std::string>& wrapped = st.settings_data_lines_cache;
        const int total = static_cast<int>(wrapped.size());
        const int content_h = std::max(view_h, total * line_step);
        const int max_scroll = std::max(0, content_h - view_h);
        if (st.settings_data_scroll > max_scroll) st.settings_data_scroll = max_scroll;
        if (st.settings_data_scroll < 0) st.settings_data_scroll = 0;
        st.settings_data_scroll_max = max_scroll;
        st.settings_data_total_lines = total;
        st.settings_data_visible_lines = std::max(1, view_h / line_step);

        ui.set_clip_rect(text_x, code_y + code_pad, code_w - code_pad - bar_w - ui.px(6), view_h);
        const int first = std::max(0, st.settings_data_scroll / line_step);
        const int y_offset = st.settings_data_scroll % line_step;
        int ty = code_y + code_pad - y_offset;
        for (int i = first; i < total && ty < code_y + code_pad + view_h; ++i) {
            const std::string& line = wrapped[i];
            int tw2 = 0, th2 = 0;
            text_size(ui.small(), line.c_str(), tw2, th2);
            ui.render_text(ui.small(), line.c_str(), text_x + tw2 / 2, ty + lh / 2, 210, 210, 210);
            ty += line_step;
        }
        ui.clear_clip_rect();

        // Скроллбар.
        const int bar_x = code_x + code_w - bar_w - ui.px(3);
        const int bar_y = code_y + ui.px(4);
        const int bar_h_track = std::max(1, code_h - ui.px(8));
        st.settings_data_scroll_track = {bar_x, bar_y, bar_w, bar_h_track};
        ui.fill_rect(bar_x, bar_y, bar_w, bar_h_track, 40, 40, 40);
        if (max_scroll > 0) {
            const int thumb_h = std::min(bar_h_track,
                                         std::max(ui.px(18), bar_h_track * view_h / content_h));
            const int denom = std::max(1, max_scroll);
            const int thumb_y = bar_y + (bar_h_track - thumb_h) * st.settings_data_scroll / denom;
            st.settings_data_scroll_thumb = {bar_x, thumb_y, bar_w, thumb_h};
            ui.fill_rect(bar_x, thumb_y, bar_w, thumb_h, 120, 120, 120);
            ui.stroke_rect(bar_x, thumb_y, bar_w, thumb_h, 175, 175, 175);
        } else {
            st.settings_data_scroll_thumb = {bar_x, bar_y, bar_w, bar_h_track};
        }

        // Кнопки снизу.
        const int btn_w = (code_w - ui.px(10)) / 2;
        const int btn_y = code_y + code_h + btn_gap;
        st.settings_data_copy_rect = {code_x, btn_y, btn_w, btn_h};
        st.settings_data_back_rect = {code_x + btn_w + ui.px(10), btn_y, code_w - btn_w - ui.px(10), btn_h};
        auto draw_red = [&](const SDL_Rect& r, const char* label, bool hover) {
            ui.fill_rect(r.x, r.y, r.w, r.h, hover ? 130 : 46, hover ? 40 : 22, hover ? 40 : 22);
            if (hover) ui.stroke_rect(r.x, r.y, r.w, r.h, 255, 120, 120);
            ui.render_text(ui.button(), label, r.x + r.w / 2, r.y + r.h / 2,
                           hover ? 255 : 231, hover ? 120 : 76, hover ? 120 : 60);
        };
        // Copy с эффектом "Copied!" (как Coming soon: затухание/перекрестное исчезновение).
        {
            const SDL_Rect& r = st.settings_data_copy_rect;
            const bool hover = (st.settings_data_hover == 0);
            ui.fill_rect(r.x, r.y, r.w, r.h, hover ? 56 : 20, hover ? 110 : 40, hover ? 62 : 24);
            if (hover) ui.stroke_rect(r.x, r.y, r.w, r.h, 150, 255, 175);
            const uint8_t tr = hover ? 150 : 46;
            const uint8_t tg = hover ? 255 : 204;
            const uint8_t tb = hover ? 175 : 113;
            bool is_copied = st.settings_data_copied && f.now < st.settings_data_copied_until;
            if (is_copied) {
                float progress = static_cast<float>(f.now - st.settings_data_copied_start) / 1500.0f;
                if (progress < 0.0f) progress = 0.0f;
                if (progress > 1.0f) progress = 1.0f;
                ui.render_text(ui.button(), "Copied!", r.x + r.w / 2, r.y + r.h / 2,
                               200, 245, 200, static_cast<uint8_t>(255.0f * (1.0f - progress)));
                ui.render_text(ui.button(), "Copy", r.x + r.w / 2, r.y + r.h / 2,
                               tr, tg, tb, static_cast<uint8_t>(255.0f * progress));
            } else {
                if (st.settings_data_copied && f.now >= st.settings_data_copied_until) {
                    st.settings_data_copied = false;
                }
                ui.render_text(ui.button(), "Copy", r.x + r.w / 2, r.y + r.h / 2, tr, tg, tb);
            }
        }
        draw_red(st.settings_data_back_rect, "Back", st.settings_data_hover == 1);
        return;
    }
    ui.draw_dim(150);
    const int cx = ui.lay_w() / 2;
    const int cy = ui.lay_h() / 2;
    const int win_w = ui.lay_w();
    const int win_h = ui.lay_h();

    int title_w = 0, title_h = 0;
    text_size(ui.gameover(), "Settings", title_w, title_h);
    int line_w = 0, line_h = 0;
    text_size(ui.small(), "Ag", line_w, line_h);

    // Размеры элементов фиксированы относительно масштаба UI и не зависят от высоты
    // окна: на маленьком окне контент прокручивается, а не сжимается.
    int pad = ui.px(24);
    int title_gap = ui.px(14);
    int tab_h = ui.px(40);
    int tab_gap = ui.px(14);
    int row_gap = ui.px(5);
    int row_h = ui.px(42);
    int back_h = ui.px(48);

    // Фиксированный размер панели относительно окна (не прыгает при смене вкладки).
    const int outer_margin = ui.px(16);
    // Почти вся высота окна: при 960x540 вкладка Video с шестью строками должна
    // помещаться без прокрутки, а размеры строк остаются фиксированными.
    const double h_ratio = 0.94;
    const int pw = std::max(1, std::min(ui.px(620), win_w - outer_margin));
    const int ph = std::max(1, std::min(std::max(ui.px(280), static_cast<int>(win_h * h_ratio)),
                                        win_h - outer_margin));

    const int panel_x = cx - pw / 2;
    const int panel_top = cy - ph / 2;
    ui.fill_rect(panel_x, panel_top, pw, ph, 26, 26, 26);
    ui.stroke_rect(panel_x, panel_top, pw, ph, 70, 70, 70);

    int y = panel_top + pad;
    ui.render_text(ui.gameover(), "Settings", cx, y + title_h / 2, 255, 255, 255);
    y += title_h + title_gap;

    const int row_x = panel_x + pad;
    const int row_w = pw - 2 * pad;

    // Вкладки Sound / Video / Data.
    const char* tab_labels[SETTINGS_TAB_COUNT] = {"Sound", "Video", "Data"};
    const int tab_gap_x = ui.px(8);
    const int tab_w = (row_w - tab_gap_x * (SETTINGS_TAB_COUNT - 1)) / SETTINGS_TAB_COUNT;
    for (int t = 0; t < SETTINGS_TAB_COUNT; ++t) {
        SDL_Rect tr{row_x + t * (tab_w + tab_gap_x), y, tab_w, tab_h};
        st.settings_tab_rects[t] = tr;
        const bool active = st.settings_tab == t;
        const bool hover = st.settings_hover == (100 + t);
        ui.fill_rect(tr.x, tr.y, tr.w, tr.h, active ? 46 : (hover ? 42 : 30),
                     active ? 120 : (hover ? 50 : 30), active ? 66 : (hover ? 42 : 30));
        if (active || hover) {
            ui.stroke_rect(tr.x, tr.y, tr.w, tr.h, active ? 150 : 100,
                           active ? 255 : 120, active ? 175 : 110);
        }
        const uint8_t tc = active ? 255 : (hover ? 230 : 180);
        ui.render_text(ui.button(), tab_labels[t], tr.x + tr.w / 2, tr.y + tr.h / 2, tc, tc, tc);
    }
    y += tab_h + tab_gap;

    const int line_cy_off = std::max(line_h / 2, ui.px(11));
    const int track_h = ui.px(12);
    const int bar_h = std::max(1, ui.px(4));
    const int knob_w = std::max(2, ui.px(6));
    const int toggle_w = std::max(1, ui.px(68));
    const int toggle_h = std::max(1, ui.px(28));

    // Сбрасываем rects всех элементов; видимые заполним ниже.
    for (int i = 0; i < SETTING_COUNT; ++i) {
        st.settings_rects[i] = {0, 0, 0, 0};
        st.settings_tracks[i] = {0, 0, 0, 0};
        st.settings_help_rects[i] = {0, 0, 0, 0};
    }
    st.settings_bar_max_scroll = 0;
    st.settings_bar_track = {0, 0, 0, 0};
    st.settings_bar_thumb = {0, 0, 0, 0};

    const char* tooltip = nullptr;
    SDL_Rect tooltip_anchor{0, 0, 0, 0};

    const int back_y_pos = panel_top + ph - pad - back_h;
    const int content_top = y;
    const int content_bottom_limit = back_y_pos - ui.px(6);
    const int view_h = std::max(0, content_bottom_limit - content_top);

    // Прячем частично прокрученные строки за границами области контента.
    auto clip_to_content = [&](SDL_Rect r) -> SDL_Rect {
        if (r.y < content_top) {
            r.h -= content_top - r.y;
            r.y = content_top;
        }
        if (r.y + r.h > content_bottom_limit) r.h = content_bottom_limit - r.y;
        if (r.w <= 0 || r.h <= 0) return {0, 0, 0, 0};
        return r;
    };

    if (st.settings_tab != SETTINGS_TAB_DATA) {
        st.settings_scroll = 0;
    } else {
        st.settings_panel_scroll = 0;
    }

    if (st.settings_tab == SETTINGS_TAB_DATA) {
        auto draw_gray = [&](int id, const char* label, int by) {
            SDL_Rect r{row_x, by, row_w, row_h};
            st.settings_rects[id] = clip_to_content(r);
            const bool hover = st.settings_hover == id;
            ui.fill_rect(r.x, r.y, r.w, r.h, hover ? 62 : 42, hover ? 62 : 42, hover ? 62 : 42);
            if (hover) ui.stroke_rect(r.x, r.y, r.w, r.h, 150, 150, 150);
            ui.render_text(ui.button(), label, r.x + r.w / 2, r.y + r.h / 2,
                           hover ? 235 : 200, hover ? 235 : 200, hover ? 235 : 200);
        };
        const bool status_active =
            !st.settings_data_status.empty() && f.now < st.settings_data_status_until;
        const int total_slots =
            3 + ((st.settings_confirm_action == 0) ? 3 : 2) + (status_active ? 1 : 0);
        const int slot_h = row_h + row_gap;
        const int content_height =
            (total_slots > 0) ? total_slots * row_h + (total_slots - 1) * row_gap : 0;
        const int max_scroll = std::max(0, content_height - view_h);
        if (st.settings_scroll > max_scroll) st.settings_scroll = max_scroll;
        if (st.settings_scroll < 0) st.settings_scroll = 0;
        const int scroll_px = st.settings_scroll;

        auto slot_visible = [&](int slot) -> bool {
            const int sy = content_top + slot * slot_h - scroll_px;
            return sy + row_h > content_top && sy < content_bottom_limit;
        };
        auto slot_y = [&](int slot) -> int {
            return content_top + slot * slot_h - scroll_px;
        };

        // Сбрасываем rects data-кнопок (на случай прокрутки/переключения режима).
        st.settings_rects[SETTING_DATA_SHOW] = {0,0,0,0};
        st.settings_rects[SETTING_DATA_EXPORT] = {0,0,0,0};
        st.settings_rects[SETTING_DATA_IMPORT] = {0,0,0,0};
        st.settings_rects[SETTING_DATA_DELETE_SCORES] = {0,0,0,0};
        st.settings_rects[SETTING_DATA_DELETE_SETTINGS] = {0,0,0,0};
        st.settings_rects[SETTING_DATA_DELETE_ALL] = {0,0,0,0};
        st.settings_rects[SETTING_DATA_CONFIRM_YES] = {0,0,0,0};
        st.settings_rects[SETTING_DATA_CONFIRM_NO] = {0,0,0,0};

        ui.set_clip_rect(panel_x + 1, content_top, pw - 2, view_h);
        int slot = 0;
        if (slot_visible(slot)) draw_gray(SETTING_DATA_SHOW, "Show all stored data", slot_y(slot));
        slot++;
        if (slot_visible(slot)) draw_gray(SETTING_DATA_EXPORT, "Export data", slot_y(slot));
        slot++;
        if (slot_visible(slot)) draw_gray(SETTING_DATA_IMPORT, "Import data", slot_y(slot));
        slot++;

        if (st.settings_confirm_action == 0) {
            if (slot_visible(slot)) draw_gray(SETTING_DATA_DELETE_SCORES, "Delete score data", slot_y(slot));
            slot++;
            if (slot_visible(slot)) draw_gray(SETTING_DATA_DELETE_SETTINGS, "Delete settings data", slot_y(slot));
            slot++;
            if (slot_visible(slot)) draw_gray(SETTING_DATA_DELETE_ALL, "Delete all data", slot_y(slot));
            slot++;
        } else {
            std::string msg = "Delete score data? This cannot be undone.";
            if (st.settings_confirm_action == 2)
                msg = "Delete settings data and return to menu?";
            else if (st.settings_confirm_action == 3)
                msg = "Delete ALL data and return to menu?";
            else if (st.settings_confirm_action == 4) {
                const std::string name = st.settings_import_path.empty()
                                             ? std::string("selected file")
                                             : st.settings_import_path;
                msg = "Are you sure? Import will replace current data: " + name;
            }
            if (slot_visible(slot)) {
                const int yy = slot_y(slot);
                const std::string shown = ui.ellipsize(ui.small(), msg, row_w - ui.px(12));
                ui.render_text(ui.small(), shown.c_str(), row_x + row_w / 2, yy + row_h / 2, 220, 220, 220);
            }
            slot++;
            if (slot_visible(slot)) {
                const int yy = slot_y(slot);
                const int bw2 = (row_w - ui.px(12)) / 2;
                SDL_Rect yes_r{row_x, yy, bw2, row_h};
                SDL_Rect no_r{row_x + bw2 + ui.px(12), yy, bw2, row_h};
                st.settings_rects[SETTING_DATA_CONFIRM_YES] = clip_to_content(yes_r);
                st.settings_rects[SETTING_DATA_CONFIRM_NO] = clip_to_content(no_r);
                const bool hy = st.settings_hover == SETTING_DATA_CONFIRM_YES;
                const bool hn = st.settings_hover == SETTING_DATA_CONFIRM_NO;
                const bool yes_red = (st.settings_confirm_action == 3);
                if (yes_red) {
                    ui.fill_rect(yes_r.x, yes_r.y, yes_r.w, yes_r.h, hy ? 130 : 60, hy ? 40 : 24, hy ? 40 : 24);
                    if (hy) ui.stroke_rect(yes_r.x, yes_r.y, yes_r.w, yes_r.h, 255, 120, 120);
                    ui.render_text(ui.button(), "Yes", yes_r.x + yes_r.w / 2, yes_r.y + yes_r.h / 2,
                                   hy ? 255 : 231, hy ? 120 : 90, hy ? 120 : 90);
                } else {
                    ui.fill_rect(yes_r.x, yes_r.y, yes_r.w, yes_r.h, hy ? 62 : 42, hy ? 62 : 42, hy ? 62 : 42);
                    if (hy) ui.stroke_rect(yes_r.x, yes_r.y, yes_r.w, yes_r.h, 150, 150, 150);
                    ui.render_text(ui.button(), "Yes", yes_r.x + yes_r.w / 2, yes_r.y + yes_r.h / 2,
                                   hy ? 235 : 200, hy ? 235 : 200, hy ? 235 : 200);
                }
                ui.fill_rect(no_r.x, no_r.y, no_r.w, no_r.h, hn ? 62 : 42, hn ? 62 : 42, hn ? 62 : 42);
                if (hn) ui.stroke_rect(no_r.x, no_r.y, no_r.w, no_r.h, 150, 150, 150);
                ui.render_text(ui.button(), "No", no_r.x + no_r.w / 2, no_r.y + no_r.h / 2,
                               hn ? 235 : 200, hn ? 235 : 200, hn ? 235 : 200);
            }
            slot++;
        }

        if (status_active) {
            if (slot_visible(slot)) {
                ui.render_text(ui.small(), st.settings_data_status.c_str(), row_x + row_w / 2,
                               slot_y(slot) + row_h / 2, 180, 220, 180);
            }
            slot++;
        }

        ui.clear_clip_rect();

        // Скроллбар вкладки Data: его можно тянуть мышью и кликать по треку.
        st.settings_bar_max_scroll = max_scroll;
        if (max_scroll > 0) {
            const int bar_w = ui.px(16);
            const int bar_x = panel_x + pw - bar_w - ui.px(2);
            const int bar_y = content_top;
            const int bar_h = std::max(1, view_h);
            const int thumb_h =
                std::min(bar_h, std::max(ui.px(18), bar_h * view_h / std::max(1, content_height)));
            const int thumb_y =
                bar_y + (bar_h - thumb_h) * st.settings_scroll / std::max(1, max_scroll);
            st.settings_bar_track = {bar_x, bar_y, bar_w, bar_h};
            st.settings_bar_thumb = {bar_x, thumb_y, bar_w, thumb_h};
            ui.fill_rect(bar_x, bar_y, bar_w, bar_h, 40, 40, 40);
            ui.fill_rect(bar_x, thumb_y, bar_w, thumb_h, 120, 120, 120);
            ui.stroke_rect(bar_x, thumb_y, bar_w, thumb_h, 175, 175, 175);
        } else {
            st.settings_bar_drag = false;
        }
    } else {
        enum class RowKind { Slider, Toggle, FpsInput };
        struct RowDef {
            int id;
            const char* label;
            RowKind kind;
            const char* help;
        };
        const RowDef sound_rows_def[5] = {
            {SETTING_VOLUME, "Volume", RowKind::Slider, nullptr},
            {SETTING_PITCH_RANGE, "Pitch range", RowKind::Slider, nullptr},
            {SETTING_MUTE, "Mute", RowKind::Toggle, nullptr},
            {SETTING_PITCH_ENABLED, "Pitch variation", RowKind::Toggle, nullptr},
            {SETTING_CLICK_SOUNDS, "Click sounds", RowKind::Toggle, nullptr},
        };
        const RowDef video_rows_def[6] = {
            {SETTING_VSYNC, "VSync", RowKind::Toggle, nullptr},
            {SETTING_FPS_UNLOCK, "SCFL", RowKind::Toggle, "Set Custom Fps Limit"},
            {SETTING_FPS_LIMIT, "FPS limit", RowKind::FpsInput, nullptr},
            {SETTING_SHOW_FPS, "Show FPS counter", RowKind::Toggle, nullptr},
            {SETTING_HIDE_CURSOR, "Hide cursor in game", RowKind::Toggle, nullptr},
            {SETTING_FULLSCREEN, "Fullscreen on start", RowKind::Toggle, nullptr},
        };
        const bool sound_tab = st.settings_tab == SETTINGS_TAB_SOUND;
        const RowDef* rows = sound_tab ? sound_rows_def : video_rows_def;
        const int row_count = sound_tab ? 5 : 6;

        auto item_value = [&](int id) -> int {
            if (id == SETTING_VOLUME) return s.volume;
            if (id == SETTING_PITCH_RANGE) return s.pitch_percent;
            if (id == SETTING_FPS_LIMIT) return s.fps_limit;
            return 0;
        };
        auto item_on = [&](int id) -> bool {
            if (id == SETTING_MUTE) return s.muted;
            if (id == SETTING_PITCH_ENABLED) return s.pitch_enabled;
            if (id == SETTING_CLICK_SOUNDS) return s.click_sounds;
            if (id == SETTING_VSYNC) return s.vsync;
            if (id == SETTING_FPS_UNLOCK) return s.fps_unlock;
            if (id == SETTING_SHOW_FPS) return s.show_fps;
            if (id == SETTING_HIDE_CURSOR) return s.hide_cursor;
            if (id == SETTING_FULLSCREEN) return s.fullscreen_on_start;
            return false;
        };

        const int rows_total_h = row_count * row_h + std::max(0, row_count - 1) * row_gap;
        const int max_panel_scroll = std::max(0, rows_total_h - view_h);
        if (st.settings_panel_scroll > max_panel_scroll) st.settings_panel_scroll = max_panel_scroll;
        if (st.settings_panel_scroll < 0) st.settings_panel_scroll = 0;

        ui.set_clip_rect(panel_x + 1, content_top, pw - 2, view_h);
        for (int i = 0; i < row_count; ++i) {
            const RowDef& def = rows[i];
            const int draw_y = content_top + i * (row_h + row_gap) - st.settings_panel_scroll;
            const SDL_Rect row{row_x, draw_y, row_w, row_h};
            const bool visible = (draw_y + row_h > content_top && draw_y < content_bottom_limit);
            if (!visible) {
                st.settings_rects[def.id] = {0,0,0,0};
                st.settings_tracks[def.id] = {0,0,0,0};
                st.settings_help_rects[def.id] = {0,0,0,0};
                continue;
            }
            st.settings_rects[def.id] = clip_to_content(row);
            const bool hover = st.settings_hover == def.id;
            const bool dimmed = settings_item_dimmed(s, def.id);
            if (hover && !dimmed) ui.fill_rect(row.x, row.y, row.w, row.h, 34, 34, 34);

            const int cy_row = row.y + row.h / 2;
            const uint8_t lr = dimmed ? 120 : (hover ? 255 : 225);
            int lw = 0, lh = 0;
            text_size(ui.small(), def.label, lw, lh);
            ui.render_text(ui.small(), def.label, row.x + lw / 2, cy_row, lr, lr, lr);

            // Иконка-подсказка "(?)" рядом с названием.
            if (def.help) {
                const std::string help = "(?)";
                int hw = 0, hh = 0;
                text_size(ui.small(), help.c_str(), hw, hh);
                SDL_Rect hr{row.x + lw + ui.px(8), cy_row - hh / 2 - ui.px(2), hw + ui.px(4), hh + ui.px(4)};
                st.settings_help_rects[def.id] = clip_to_content(hr);
                const bool hhover = st.settings_hover == (200 + def.id);
                ui.render_text(ui.small(), help.c_str(), hr.x + hr.w / 2, cy_row,
                               hhover ? 255 : 140, hhover ? 220 : 170, hhover ? 120 : 140);
                if (hhover) {
                    tooltip = def.help;
                    tooltip_anchor = hr;
                }
            }

            if (def.kind == RowKind::Slider) {
                const int line_cy = row.y + line_cy_off;
                const int value = item_value(def.id);
                const std::string val_str = std::to_string(value) + "%";
                int vw = 0, vh = 0;
                text_size(ui.small(), val_str.c_str(), vw, vh);
                const uint8_t vr = dimmed ? 120 : 255;
                ui.render_text(ui.small(), val_str.c_str(), row.x + row.w - vw / 2, line_cy, vr, vr, vr);

                SDL_Rect track{row.x + ui.px(4), row.y + row.h - ui.px(14),
                               row.w - 2 * ui.px(4), track_h};
                if (track.w < 1) track.w = 1;
                if (track.h < 1) track.h = 1;
                st.settings_tracks[def.id] = track;
                const int bar_y = track.y + (track.h - bar_h) / 2;
                const int maxv = settings_slider_max(def.id);
                const int fill_w = static_cast<int>(std::lround(
                    static_cast<double>(track.w) * value / std::max(1, maxv)));
                ui.fill_rect(track.x, bar_y, track.w, bar_h, 58, 58, 58);
                if (fill_w > 0) {
                    ui.fill_rect(track.x, bar_y, std::min(fill_w, track.w), bar_h,
                                 dimmed ? 70 : 46, dimmed ? 90 : 204, dimmed ? 78 : 113);
                }
                int knob_x = track.x + fill_w - knob_w / 2;
                if (knob_x < track.x) knob_x = track.x;
                if (knob_x + knob_w > track.x + track.w) knob_x = track.x + track.w - knob_w;
                if (knob_x < track.x) knob_x = track.x;
                ui.fill_rect(knob_x, bar_y - ui.px(2), knob_w, bar_h + 2 * ui.px(2),
                             dimmed ? 150 : 255, dimmed ? 150 : 255, dimmed ? 150 : 255);
            } else if (def.kind == RowKind::Toggle) {
                const bool on = item_on(def.id);
                const int sw = std::min(toggle_w, std::max(1, row.w / 3));
                const int sh = std::min(toggle_h, std::max(1, row.h - ui.px(6)));
                const int sx = row.x + row.w - sw;
                const int sy = cy_row - sh / 2;
                st.settings_tracks[def.id] = {sx, sy, sw, sh};
                ui.fill_rect(sx, sy, sw, sh, on ? 46 : 52, on ? 204 : 52, on ? 113 : 52);
                if (hover && !dimmed) {
                    ui.stroke_rect(sx, sy, sw, sh, on ? 150 : 120, on ? 255 : 120,
                                   on ? 175 : 120);
                }
                const char* txt = on ? "On" : "Off";
                const uint8_t tc = on ? 20 : 190;
                ui.render_text(ui.small(), txt, sx + sw / 2, sy + sh / 2, tc, tc, tc);
            } else {  // FpsInput
                const int box_w = std::max(ui.px(84), std::min(ui.px(110), row.w / 3));
                const int box_h = std::min(toggle_h, std::max(1, row.h - ui.px(6)));
                const int bx = row.x + row.w - box_w;
                const int by = cy_row - box_h / 2;
                st.settings_tracks[def.id] = {bx, by, box_w, box_h};
                const bool active = st.settings_fps_input_active && !dimmed;
                ui.fill_rect(bx, by, box_w, box_h, active ? 40 : 30, active ? 40 : 30, active ? 40 : 30);
                ui.stroke_rect(bx, by, box_w, box_h,
                               active ? 150 : (hover && !dimmed ? 110 : 70),
                               active ? 255 : (hover && !dimmed ? 110 : 70),
                               active ? 175 : (hover && !dimmed ? 110 : 70));
                std::string shown;
                if (active) shown = st.settings_fps_input + "_";
                else shown = (s.fps_limit == SETTINGS_FPS_LIMIT_UNLIMITED)
                                 ? std::string(u8"∞")
                                 : std::to_string(s.fps_limit);
                const uint8_t vc = dimmed ? 120 : 235;
                ui.render_text(ui.small(), shown.c_str(), bx + box_w / 2, cy_row, vc, vc, vc);
            }
        }
        ui.clear_clip_rect();

        // Скроллбар для Sound/Video вкладок.
        st.settings_bar_max_scroll = max_panel_scroll;
        if (max_panel_scroll > 0) {
            const int bar_w = ui.px(16);
            const int bar_x = panel_x + pw - bar_w - ui.px(2);
            const int bar_y = content_top;
            const int bar_h = std::max(1, view_h);
            const int thumb_h =
                std::min(bar_h, std::max(ui.px(18), bar_h * view_h / std::max(1, rows_total_h)));
            const int thumb_y =
                bar_y + (bar_h - thumb_h) * st.settings_panel_scroll / std::max(1, max_panel_scroll);
            st.settings_bar_track = {bar_x, bar_y, bar_w, bar_h};
            st.settings_bar_thumb = {bar_x, thumb_y, bar_w, thumb_h};
            ui.fill_rect(bar_x, bar_y, bar_w, bar_h, 40, 40, 40);
            ui.fill_rect(bar_x, thumb_y, bar_w, thumb_h, 120, 120, 120);
            ui.stroke_rect(bar_x, thumb_y, bar_w, thumb_h, 175, 175, 175);
        } else {
            st.settings_bar_drag = false;
        }
    }

    const int bw = row_w;
    const int back_y = panel_top + ph - pad - back_h;
    // Фон под кнопкой Back, чтобы элементы вкладки Data не просвечивали/заезжали.
    const int footer_top = back_y - ui.px(4);
    ui.fill_rect(panel_x + 1, footer_top, pw - 2, panel_top + ph - footer_top - 1, 26, 26, 26);
    const SDL_Rect back{row_x, back_y, bw, back_h};
    st.settings_rects[SETTING_BACK] = back;
    st.settings_tracks[SETTING_BACK] = back;
    const bool bhover = st.settings_hover == SETTING_BACK;
    ui.fill_rect(back.x, back.y, back.w, back.h, bhover ? 130 : 46, bhover ? 40 : 22,
                 bhover ? 40 : 22);
    if (bhover) ui.stroke_rect(back.x, back.y, back.w, back.h, 255, 120, 120);
    ui.render_text(ui.button(), "Back", cx, back.y + back.h / 2, bhover ? 255 : 231,
                   bhover ? 120 : 76, bhover ? 120 : 60);

    // Tooltip поверх всего.
    if (tooltip) {
        int tw = 0, th = 0;
        text_size(ui.small(), tooltip, tw, th);
        const int tpadx = ui.px(8);
        const int tpady = ui.px(5);
        int tx = tooltip_anchor.x + tooltip_anchor.w + ui.px(6);
        int ty = tooltip_anchor.y - th - tpady * 2 - ui.px(4);
        int boxw = tw + tpadx * 2;
        int boxh = th + tpady * 2;
        if (tx + boxw > panel_x + pw - ui.px(4)) tx = panel_x + pw - ui.px(4) - boxw;
        if (tx < panel_x + ui.px(4)) tx = panel_x + ui.px(4);
        if (ty < panel_top + ui.px(4)) ty = tooltip_anchor.y + tooltip_anchor.h + ui.px(4);
        ui.fill_rect(tx, ty, boxw, boxh, 18, 18, 18);
        ui.stroke_rect(tx, ty, boxw, boxh, 120, 120, 120);
        ui.render_text(ui.small(), tooltip, tx + boxw / 2, ty + boxh / 2, 235, 235, 235);
    }
}

// Маленькое живое поле для карточки скина: тот же шахматный фон, градиент
// змейки и цвет еды, что и в игре. Градиент тела рисуется плавно (не ступенями).
void draw_skin_preview(Ui& ui, const SDL_Rect& area, const SkinDef& skin, Uint32 now) {
    if (area.w < 8 || area.h < 6) return;
    const int cols = 10;
    const int rows = 6;
    const float cellf = std::min(static_cast<float>(area.w - 2) / static_cast<float>(cols),
                                 static_cast<float>(area.h - 2) / static_cast<float>(rows));
    if (cellf < 2.0f) return;
    const float bw = cellf * cols;
    const float bh = cellf * rows;
    const float ox = static_cast<float>(area.x) + (static_cast<float>(area.w) - bw) * 0.5f;
    const float oy = static_cast<float>(area.y) + (static_cast<float>(area.h) - bh) * 0.5f;
    auto ir = [](float v) -> int { return static_cast<int>(std::lround(v)); };
    ui.fill_rect(ir(ox - 1.0f), ir(oy - 1.0f), ir(bw + 2.0f), ir(bh + 2.0f), 10, 10, 10);
    ui.stroke_rect(ir(ox - 1.0f), ir(oy - 1.0f), ir(bw + 2.0f), ir(bh + 2.0f), 70, 70, 70);
    for (int gy = 0; gy < rows; ++gy) {
        for (int gx = 0; gx < cols; ++gx) {
            const uint8_t c = ((gx + gy) % 2 == 0) ? 0 : 24;
            const int x0 = ir(ox + gx * cellf);
            const int y0 = ir(oy + gy * cellf);
            const int x1 = ir(ox + (gx + 1) * cellf);
            const int y1 = ir(oy + (gy + 1) * cellf);
            ui.fill_rect(x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0), c, c, c);
        }
    }

    // Еда.
    {
        const int fx0 = ir(ox + 8 * cellf);
        const int fy0 = ir(oy + 1 * cellf);
        const int fx1 = ir(ox + 9 * cellf);
        const int fy1 = ir(oy + 2 * cellf);
        ui.fill_rect(fx0, fy0, std::max(1, fx1 - fx0), std::max(1, fy1 - fy0),
                     skin.food.r, skin.food.g, skin.food.b);
    }

    // Змейка плавно едет в одну сторону и циклично появляется снова.
    constexpr int body_cells = 7;
    const int row = 3;
    const float y = oy + row * cellf;
    const float h = cellf;
    const float total_w = static_cast<float>(body_cells) * cellf;
    constexpr Uint32 step_ms = 170;
    const Uint32 cycle = step_ms * static_cast<Uint32>(cols + body_cells);
    const float phase = static_cast<float>(now % cycle) / static_cast<float>(cycle);
    const float travel_px = static_cast<float>(cols + body_cells) * cellf;
    const float head_right = ox - total_w + phase * travel_px + total_w;
    const float body_left = head_right - total_w;

    // Плавный градиент: тело режется на тонкие вертикальные срезы.
    const int slices = std::max(18, body_cells * 6);
    for (int i = 0; i < slices; ++i) {
        const float t0 = static_cast<float>(i) / static_cast<float>(slices);
        const float t1 = static_cast<float>(i + 1) / static_cast<float>(slices);
        // t0/t1: 0 = хвост, 1 = голова (вдоль тела).
        float x0 = body_left + t0 * total_w;
        float x1 = body_left + t1 * total_w;
        const float min_x = ox;
        const float max_x = ox + bw;
        if (x1 <= min_x || x0 >= max_x) continue;
        // Обрезаем по полю превью.
        float cx0 = std::max(x0, min_x);
        float cx1 = std::min(x1, max_x);
        if (cx1 <= cx0) continue;
        // Корректируем цвета на обрезанных краях, чтобы градиент оставался плавным.
        auto lerp_color = [&](float tt) -> SkinColor { return skin_snake_color(skin, tt); };
        const float tt0 = t0 + (t1 - t0) * ((cx0 - x0) / std::max(0.0001f, (x1 - x0)));
        const float tt1 = t0 + (t1 - t0) * ((cx1 - x0) / std::max(0.0001f, (x1 - x0)));
        const SkinColor cc0 = lerp_color(tt0);
        const SkinColor cc1 = lerp_color(tt1);
        const QuadVertex q[4] = {
            {cx0, y, {cc0.r, cc0.g, cc0.b}},
            {cx1, y, {cc1.r, cc1.g, cc1.b}},
            {cx1, y + h, {cc1.r, cc1.g, cc1.b}},
            {cx0, y + h, {cc0.r, cc0.g, cc0.b}},
        };
        ui.fill_quad(q);
    }

    // Глаза на голове (цвет головы уже задан градиентом).
    const float head_xf = head_right - cellf;
    if (head_xf + cellf >= ox && head_xf < ox + bw) {
        const int eye = std::max(1, ir(cellf / 7.0f));
        const int hx = ir(head_xf);
        const int hy = ir(y);
        const int hc = ir(cellf);
        ui.fill_rect(hx + hc - eye * 2, hy + eye * 2, eye, eye, 20, 20, 20);
        ui.fill_rect(hx + hc - eye * 2, hy + hc - eye * 3, eye, eye, 20, 20, 20);
    }
}

void draw_skins(Ui& ui, ScreenState& st, const ScreenFrame& f) {
    ui.draw_dim(150);
    const int cx = ui.lay_w() / 2;
    const int cy = ui.lay_h() / 2;
    const int win_w = ui.lay_w();
    const int win_h = ui.lay_h();

    int title_w = 0, title_h = 0;
    text_size(ui.gameover(), "Skins", title_w, title_h);

    const int pad = ui.px(20);
    const int title_gap = ui.px(14);
    const int back_h = ui.px(46);
    const int outer_margin = ui.px(16);
    const double h_ratio = 0.94;
    const int pw = std::max(1, std::min(ui.px(660), win_w - outer_margin));
    const int ph = std::max(1, std::min(std::max(ui.px(280), static_cast<int>(win_h * h_ratio)),
                                        win_h - outer_margin));
    const int panel_x = cx - pw / 2;
    const int panel_top = cy - ph / 2;
    ui.fill_rect(panel_x, panel_top, pw, ph, 26, 26, 26);
    ui.stroke_rect(panel_x, panel_top, pw, ph, 70, 70, 70);

    int y = panel_top + pad;
    ui.render_text(ui.gameover(), "Skins", cx, y + title_h / 2, 255, 255, 255);
    y += title_h + title_gap;

    const int row_x = panel_x + pad;
    const int row_w = pw - 2 * pad;
    const int back_y = panel_top + ph - pad - back_h;
    const int content_top = y;
    const int content_bottom = back_y - ui.px(8);
    const int view_h = std::max(1, content_bottom - content_top);

    // Сбрасываем кликабельные области, чтобы не оставались старые координаты.
    st.skins_up_rect = {0, 0, 0, 0};
    st.skins_down_rect = {0, 0, 0, 0};
    st.skins_back_rect = {0, 0, 0, 0};
    st.skins_bar_track = {0, 0, 0, 0};
    st.skins_bar_thumb = {0, 0, 0, 0};
    for (int i = 0; i < SKIN_COUNT; ++i) st.skins_card_rects[i] = {0, 0, 0, 0};

    const int arrow_w = ui.px(54);
    const int arrow_gap = ui.px(12);
    const int list_w = std::max(1, row_w - arrow_w - arrow_gap);
    const int list_x = row_x;
    const int arrow_x = list_x + list_w + arrow_gap;

    int selected = skin_find_index(f.settings ? f.settings->skin : std::string(SKIN_DEFAULT_ID));
    if (selected < 0) selected = 0;
    if (selected >= SKIN_COUNT) selected = SKIN_COUNT - 1;

    // Плавная анимация фокуса списка при смене скина (easing).
    if (!st.skins_anim_valid) {
        st.skins_anim_index = static_cast<float>(selected);
        st.skins_anim_valid = true;
        st.skins_anim_last_ms = f.now;
    }
    Uint32 dt_ms = f.now - st.skins_anim_last_ms;
    if (dt_ms > 80) dt_ms = 80;
    st.skins_anim_last_ms = f.now;
    if (st.skins_drag) {
        // Во время drag фокус следует за пальцем/мышью (без автодоводки к selected).
        st.skins_anim_index =
            std::clamp(st.skins_anim_index, -0.25f, static_cast<float>(SKIN_COUNT - 1) + 0.25f);
    } else {
        const float target = static_cast<float>(selected);
        const float diff = target - st.skins_anim_index;
        const float dt = static_cast<float>(dt_ms) / 1000.0f;
        // Экспоненциальное сглаживание (ease-out): быстро стартует, мягко останавливается.
        const float k = 1.0f - std::exp(-12.0f * dt);
        if (std::fabs(diff) < 0.01f) {
            st.skins_anim_index = target;
        } else {
            st.skins_anim_index += diff * k;
        }
    }
    const float focus = st.skins_anim_index;

    // Карточки дальше от фокуса становятся меньше; фокус плавно едет к выбранной.
    const int base_h = ui.px(150);
    const int card_gap = ui.px(10);
    float scales[SKIN_COUNT];
    int heights[SKIN_COUNT];
    int widths[SKIN_COUNT];
    int total_h = 0;
    for (int i = 0; i < SKIN_COUNT; ++i) {
        const float dist = std::fabs(static_cast<float>(i) - focus);
        float s = 1.0f - 0.18f * dist;
        if (s < 0.48f) s = 0.48f;
        scales[i] = s;
        heights[i] = std::max(ui.px(36), static_cast<int>(std::lround(base_h * s)));
        widths[i] = std::max(ui.px(90), static_cast<int>(std::lround(list_w * s)));
        widths[i] = std::min(widths[i], list_w);
        heights[i] = std::min(heights[i], view_h);
        total_h += heights[i];
        if (i + 1 < SKIN_COUNT) total_h += card_gap;
    }

    auto top_of = [&](float index) -> float {
        float t = 0.0f;
        int base = static_cast<int>(std::floor(index));
        if (base < 0) base = 0;
        if (base >= SKIN_COUNT) base = SKIN_COUNT - 1;
        for (int i = 0; i < base; ++i) t += static_cast<float>(heights[i] + card_gap);
        const float frac = index - static_cast<float>(base);
        t += frac * static_cast<float>(heights[base] + (base + 1 < SKIN_COUNT ? card_gap : 0));
        return t;
    };

    const int max_scroll = std::max(0, total_h - view_h);
    int scroll = 0;
    if (max_scroll > 0) {
        const float focus_center = top_of(focus) + static_cast<float>(heights[selected]) * 0.5f;
        scroll = static_cast<int>(std::lround(focus_center - view_h * 0.5f));
        if (scroll < 0) scroll = 0;
        if (scroll > max_scroll) scroll = max_scroll;
    }

    ui.set_clip_rect(list_x, content_top, list_w, view_h);
    int card_y = content_top - scroll;
    for (int i = 0; i < SKIN_COUNT; ++i) {
        const SkinDef& skin = skin_at(i);
        const int card_w = widths[i];
        const int card_h = heights[i];
        const int card_x = list_x + (list_w - card_w) / 2;
        const SDL_Rect full{card_x, card_y, card_w, card_h};
        card_y += card_h + card_gap;

        if (full.y + full.h <= content_top || full.y >= content_bottom) continue;
        SDL_Rect clipped = full;
        if (clipped.y < content_top) {
            clipped.h -= content_top - clipped.y;
            clipped.y = content_top;
        }
        if (clipped.y + clipped.h > content_bottom) clipped.h = content_bottom - clipped.y;
        if (clipped.w > 0 && clipped.h > 0) st.skins_card_rects[i] = clipped;

        const bool is_selected = (i == selected);
        const bool hovered = (st.skins_hover == i) && !is_selected;
        if (is_selected) {
            const uint8_t bg_r = static_cast<uint8_t>(12 + skin.snake_head.r * 0.16f);
            const uint8_t bg_g = static_cast<uint8_t>(12 + skin.snake_head.g * 0.16f);
            const uint8_t bg_b = static_cast<uint8_t>(12 + skin.snake_head.b * 0.16f);
            const uint8_t in_r = static_cast<uint8_t>(20 + skin.snake_head.r * 0.28f);
            const uint8_t in_g = static_cast<uint8_t>(20 + skin.snake_head.g * 0.28f);
            const uint8_t in_b = static_cast<uint8_t>(20 + skin.snake_head.b * 0.28f);
            ui.fill_rect(card_x, full.y, card_w, card_h, bg_r, bg_g, bg_b);
            ui.stroke_rect(card_x, full.y, card_w, card_h, skin.snake_head.r,
                           skin.snake_head.g, skin.snake_head.b);
            if (card_w > 4 && card_h > 4) {
                ui.stroke_rect(card_x + 1, full.y + 1, card_w - 2, card_h - 2, in_r, in_g, in_b);
            }
        } else if (hovered) {
            ui.fill_rect(card_x, full.y, card_w, card_h, 46, 46, 46);
            ui.stroke_rect(card_x, full.y, card_w, card_h, 150, 150, 150);
        } else {
            ui.fill_rect(card_x, full.y, card_w, card_h, 34, 34, 34);
            ui.stroke_rect(card_x, full.y, card_w, card_h, 72, 72, 72);
        }

        // Цветная полоска слева показывает палитру скина (градиент голова→хвост).
        const int stripe_w = std::max(ui.px(4), card_w / 90);
        if (stripe_w > 0 && card_h > 2) {
            const int sx = card_x + 1;
            const int sy = full.y + 1;
            const int sh = card_h - 2;
            const int top_h = sh / 2;
            ui.fill_rect(sx, sy, stripe_w, top_h, skin.snake_head.r, skin.snake_head.g,
                         skin.snake_head.b);
            ui.fill_rect(sx, sy + top_h, stripe_w, sh - top_h, skin.snake_tail.r,
                         skin.snake_tail.g, skin.snake_tail.b);
        }

        const float s = scales[i];
        const int cpad = std::max(ui.px(5), static_cast<int>(std::lround(ui.px(14) * s)));
        const int inner_x = card_x + cpad + stripe_w;
        const int inner_y = full.y + cpad;
        const int inner_w = card_w - cpad - stripe_w - cpad;
        const int inner_h = card_h - 2 * cpad;
        if (inner_w <= 4 || inner_h <= 4) continue;

        int preview_w = static_cast<int>(std::lround(inner_h * 1.65));
        preview_w = std::min(preview_w, static_cast<int>(std::lround(inner_w * 0.44)));
        preview_w = std::max(1, std::min(preview_w, inner_w - ui.px(4)));
        const SDL_Rect preview{inner_x, inner_y, preview_w, inner_h};
        draw_skin_preview(ui, preview, skin, f.now);

        const int text_gap = std::max(ui.px(8), cpad);
        const int text_x = preview.x + preview.w + text_gap;
        const int text_w = (inner_x + inner_w) - text_x;
        if (text_w > 0) {
            TTF_Font* name_font = is_selected ? ui.button() : ui.small();
            const std::string name = ui.ellipsize(name_font, skin.name, text_w);
            const int name_cy = full.y + card_h / 2 - (is_selected ? ui.px(10) : 0);
            const uint8_t nr = is_selected ? 255 : (hovered ? 245 : 220);
            const uint8_t ng = is_selected ? 255 : (hovered ? 245 : 220);
            const uint8_t nb = is_selected ? 255 : (hovered ? 245 : 220);
            ui.render_text(name_font, name.c_str(), text_x + text_w / 2, name_cy, nr, ng, nb);
            if (is_selected) {
                ui.render_text(ui.small(), "Selected", text_x + text_w / 2,
                               full.y + card_h / 2 + ui.px(18), skin.snake_head.r,
                               skin.snake_head.g, skin.snake_head.b);
            }
        }
    }
    ui.clear_clip_rect();

    // Кнопки-стрелки вверх/вниз (без полосы прокрутки).
    const int btn_h = ui.px(50);
    const int btn_gap = ui.px(12);
    const int mid_y = content_top + view_h / 2;
    const SDL_Rect up_r{arrow_x, mid_y - btn_gap / 2 - btn_h, arrow_w, btn_h};
    const SDL_Rect down_r{arrow_x, mid_y + btn_gap / 2, arrow_w, btn_h};
    const bool can_up = selected > 0;
    const bool can_down = selected + 1 < SKIN_COUNT;
    auto draw_arrow_button = [&](const SDL_Rect& r, bool up, bool enabled, bool hover) {
        const uint8_t bg = enabled ? (hover ? 58 : 36) : 28;
        ui.fill_rect(r.x, r.y, r.w, r.h, bg, bg, bg);
        if (enabled && hover) {
            ui.stroke_rect(r.x, r.y, r.w, r.h, 200, 200, 200);
        } else {
            const uint8_t bd = enabled ? 80 : 44;
            ui.stroke_rect(r.x, r.y, r.w, r.h, bd, bd, bd);
        }
        const uint8_t ic = enabled ? (hover ? 255 : 225) : 95;
        const int aw = std::max(ui.px(8), r.w / 3);
        const int ah = std::max(ui.px(6), r.h / 3);
        const float tx = r.x + r.w * 0.5f;
        const float ty = r.y + r.h * 0.5f;
        if (up) {
            ui.fill_triangle(tx, ty - ah * 0.5f, tx - aw * 0.5f, ty + ah * 0.5f,
                             tx + aw * 0.5f, ty + ah * 0.5f, ic, ic, ic);
        } else {
            ui.fill_triangle(tx, ty + ah * 0.5f, tx - aw * 0.5f, ty - ah * 0.5f,
                             tx + aw * 0.5f, ty - ah * 0.5f, ic, ic, ic);
        }
    };
    draw_arrow_button(up_r, true, can_up, st.skins_hover == SKINS_ITEM_UP);
    draw_arrow_button(down_r, false, can_down, st.skins_hover == SKINS_ITEM_DOWN);
    if (can_up) st.skins_up_rect = up_r;
    if (can_down) st.skins_down_rect = down_r;

    const SDL_Rect back{row_x, back_y, row_w, back_h};
    st.skins_back_rect = back;
    const bool bhover = st.skins_hover == SKINS_ITEM_BACK;
    ui.fill_rect(back.x, back.y, back.w, back.h, bhover ? 130 : 46, bhover ? 40 : 22,
                 bhover ? 40 : 22);
    if (bhover) ui.stroke_rect(back.x, back.y, back.w, back.h, 255, 120, 120);
    ui.render_text(ui.button(), "Back", cx, back.y + back.h / 2, bhover ? 255 : 231,
                   bhover ? 120 : 76, bhover ? 120 : 60);
}

void draw_menu(Ui& ui, ScreenState& st, const ScreenFrame& f) {
    const int win_w = ui.lay_w();
    const int win_h = ui.lay_h();
    MenuLayout ml = menu_layout(ui, win_w, win_h);
    int btn_h = ml.buttons[0].h;
    int title_cy = ml.title_cy;
    float glow = f.updates ? f.updates->glow() : 0.0f;

    ui.render_text(ui.title(), "KSnake", win_w / 2, title_cy, 255, 255, 255);

    auto draw_button = [&](const char* label, int center_y, int index) {
        int bw = menu_button_width(ui, win_w);
        int bh = btn_h;
        bool active = (index == st.menu_index);
        bool is_coming = st.menu_coming[index] && f.now < st.menu_coming_until[index];

        float progress = 0.0f;
        if (is_coming) {
            progress =
                static_cast<float>(f.now - st.menu_coming_start[index]) / 1500.0f;
            if (progress < 0.0f) progress = 0.0f;
            if (progress > 1.0f) progress = 1.0f;
        }

        int x0 = win_w / 2 - bw / 2;
        int y0 = center_y - bh / 2;

        if (index == MENU_PLAY) {
            uint8_t bg_r = active ? 56 : 20;
            uint8_t bg_g = active ? 110 : 40;
            uint8_t bg_b = active ? 62 : 24;
            uint8_t tx_r = active ? 150 : 46;
            uint8_t tx_g = active ? 255 : 204;
            uint8_t tx_b = active ? 175 : 113;
            ui.fill_rect(x0, y0, bw, bh, bg_r, bg_g, bg_b);
            if (active) ui.stroke_rect(x0, y0, bw, bh, tx_r, tx_g, tx_b);
            ui.render_text(ui.menu(), label, win_w / 2, center_y, tx_r, tx_g, tx_b);
        } else if (index == MENU_EXIT) {
            uint8_t bg_r = active ? 130 : 46;
            uint8_t bg_g = active ? 40 : 22;
            uint8_t bg_b = active ? 40 : 22;
            uint8_t tx_r = active ? 255 : 231;
            uint8_t tx_g = active ? 120 : 76;
            uint8_t tx_b = active ? 120 : 60;
            ui.fill_rect(x0, y0, bw, bh, bg_r, bg_g, bg_b);
            if (active) ui.stroke_rect(x0, y0, bw, bh, tx_r, tx_g, tx_b);
            ui.render_text(ui.menu(), label, win_w / 2, center_y, tx_r, tx_g, tx_b);
        } else {
            // обычные пункты: подсветка при наведении, как у Play и Exit,
            // а у Check for updates сверху подмешивается жёлтый, если есть обновление
            float g = (index == MENU_UPDATES) ? glow : 0.0f;
            float h = active ? 1.0f : 0.0f;
            auto mixh = [&](uint8_t rest_c, uint8_t hover_c) {
                return static_cast<uint8_t>(rest_c + (hover_c - rest_c) * h);
            };
            auto mixc = [&](uint8_t from_c, uint8_t to_c) {
                return static_cast<uint8_t>(from_c + (to_c - from_c) * g);
            };
            ui.fill_rect(x0, y0, bw, bh, mixc(mixh(30, 54), 92), mixc(mixh(30, 56), 80),
                         mixc(mixh(34, 60), 10));
            if (active) {
                ui.stroke_rect(x0, y0, bw, bh, mixc(mixh(190, 205), 255),
                               mixc(mixh(190, 205), 228), mixc(mixh(190, 210), 96));
            }
            if (is_coming) {
                ui.render_text(ui.menu(), "Coming soon..", win_w / 2, center_y, 200, 205, 200,
                               static_cast<uint8_t>(255.0f * (1.0f - progress)));
                ui.render_text(ui.menu(), label, win_w / 2, center_y, active ? 190 : 130,
                               active ? 190 : 130, active ? 190 : 130,
                               static_cast<uint8_t>(255.0f * progress));
            } else {
                ui.render_text(ui.menu(), label, win_w / 2, center_y, mixc(mixh(130, 205), 255),
                               mixc(mixh(130, 205), 216), mixc(mixh(130, 210), 64));
            }
        }
    };

    for (int i = 0; i < MENU_COUNT; ++i) {
        int btn_cy = ml.buttons[i].y + ml.buttons[i].h / 2;
        draw_button(MENU_ITEMS[i].label, btn_cy, i);
        if (st.menu_coming[i] && f.now >= st.menu_coming_until[i]) {
            st.menu_coming[i] = false;
        }
    }
}

}  // namespace

const MenuItem MENU_ITEMS[MENU_COUNT] = {
    {"Play"},
    {"Skins"},
    {"Achievements"},
    {"Settings"},
    {"Credits"},
    {"Check for updates"},
    {"Exit"},
};

const CreditLink CREDIT_LINKS[CREDIT_LINK_COUNT] = {
    {"My github: ", "https://github.com/kusokmedi", -40},
    {"Source code: ", "https://github.com/KusokMedi/KSnake", -12},
    {"Telegram: ", "https://t.me/kusokmedi52", 16},
    {"About me: ", "https://kusokmedi.vercel.app", 44},
};

int menu_button_width(const Ui& ui, int win_w) {
    int pad_x = ui.px(28);
    int bw = ui.px(230);
    for (int i = 0; i < MENU_COUNT; ++i) {
        int tw = 0, th = 0;
        text_size(ui.menu(), MENU_ITEMS[i].label, tw, th);
        bw = std::max(bw, tw + 2 * pad_x);
    }
    return std::max(1, std::min(bw, win_w - ui.px(24)));
}

MenuLayout menu_layout(const Ui& ui, int win_w, int win_h) {
    int margin = ui.px(8);
    int btn_h = ui.px(48);
    int gap = ui.px(20);
    int head_step = ui.px(80);  // title centre -> first button centre
    int header = ui.px(40);     // top -> title centre
    int avail = std::max(win_h - 2 * margin, 1);
    int total = header + head_step + (btn_h + gap) * (MENU_COUNT - 1) + btn_h / 2;
    if (total > avail) {
        float s = static_cast<float>(avail) / static_cast<float>(total);
        header = std::max(1, static_cast<int>(header * s));
        head_step = std::max(1, static_cast<int>(head_step * s));
        btn_h = std::max(1, static_cast<int>(btn_h * s));
        gap = std::max(1, static_cast<int>(gap * s));
        total = header + head_step + (btn_h + gap) * (MENU_COUNT - 1) + btn_h / 2;
    }
    int top = std::max((win_h - total) / 2, margin);
    MenuLayout ml;
    ml.title_cy = top + header;
    int bw = menu_button_width(ui, win_w);
    int cy = ml.title_cy + head_step;
    for (int i = 0; i < MENU_COUNT; ++i) {
        ml.buttons[i] = {win_w / 2 - bw / 2, cy - btn_h / 2, bw, btn_h};
        cy += btn_h + gap;
    }
    return ml;
}

int hint_at(const ScreenState& st, const SDL_Point* pt, Screen screen) {
    if (screen != st.screen) return -1;
    for (int i = 0; i < st.hint_count; ++i) {
        if (SDL_PointInRect(pt, &st.hint_rects[i])) return i;
    }
    return -1;
}

int overlay_at(const ScreenState& st, const SDL_Point* pt, Screen screen, bool paused,
               bool game_over, bool won) {
    if (screen != Screen::Game) return -1;
    if (!(paused || game_over || won)) return -1;
    for (int i = 0; i < st.overlay_button_count; ++i) {
        if (SDL_PointInRect(pt, &st.overlay_buttons[i].rect)) return i;
    }
    return -1;
}

int settings_at(const ScreenState& st, const SDL_Point* pt) {
    if (st.screen != Screen::Settings || !pt) return -1;
    // Вкладки.
    for (int t = 0; t < SETTINGS_TAB_COUNT; ++t) {
        if (SDL_PointInRect(pt, &st.settings_tab_rects[t])) return 100 + t;
    }
    // Иконки подсказок.
    for (int i = 0; i < SETTING_COUNT; ++i) {
        if (st.settings_help_rects[i].w <= 0) continue;
        if (SDL_PointInRect(pt, &st.settings_help_rects[i])) return 200 + i;
    }
    // Элементы текущей вкладки + Back.
    for (int i = 0; i < SETTING_COUNT; ++i) {
        if (st.settings_rects[i].w <= 0) continue;
        if (SDL_PointInRect(pt, &st.settings_rects[i])) return i;
    }
    return -1;
}

int skins_at(const ScreenState& st, const SDL_Point* pt) {
    if (st.screen != Screen::Skins || !pt) return -1;
    for (int i = 0; i < SKIN_COUNT; ++i) {
        if (st.skins_card_rects[i].w <= 0 || st.skins_card_rects[i].h <= 0) continue;
        if (SDL_PointInRect(pt, &st.skins_card_rects[i])) return i;
    }
    if (st.skins_up_rect.w > 0 && SDL_PointInRect(pt, &st.skins_up_rect)) {
        return SKINS_ITEM_UP;
    }
    if (st.skins_down_rect.w > 0 && SDL_PointInRect(pt, &st.skins_down_rect)) {
        return SKINS_ITEM_DOWN;
    }
    if (st.skins_back_rect.w > 0 && SDL_PointInRect(pt, &st.skins_back_rect)) {
        return SKINS_ITEM_BACK;
    }
    return -1;
}

bool settings_is_slider(int item) {
    return item == SETTING_VOLUME || item == SETTING_PITCH_RANGE;
}

int settings_slider_max(int item) {
    if (item == SETTING_VOLUME) return SETTINGS_VOLUME_MAX;
    if (item == SETTING_PITCH_RANGE) return SETTINGS_PITCH_MAX;
    return 0;
}

bool settings_item_dimmed(const Settings& s, int item) {
    if (item == SETTING_VOLUME) return s.muted;
    if (item == SETTING_PITCH_RANGE) return !s.pitch_enabled;
    if (item == SETTING_FPS_LIMIT) return !s.fps_unlock;
    return false;
}

int settings_slider_value_at(const ScreenState& st, int item, int x) {
    const int maxv = settings_slider_max(item);
    if (maxv <= 0 || item < 0 || item >= SETTING_COUNT) return -1;
    const SDL_Rect& r = st.settings_tracks[item];
    if (r.w <= 1) return -1;
    int rel = x - r.x;
    if (rel < 0) rel = 0;
    if (rel > r.w - 1) rel = r.w - 1;
    return static_cast<int>(
        std::lround(static_cast<double>(rel) * maxv / static_cast<double>(r.w - 1)));
}

void credit_link_rects(const Ui& ui, int win_w, int win_h, SDL_Rect rects[CREDIT_LINK_COUNT]) {
    int cx = win_w / 2;
    int cy = win_h / 2;
    for (int i = 0; i < CREDIT_LINK_COUNT; ++i) {
        int wl = 0, hl = 0, wu = 0, hu = 0;
        text_size(ui.small(), CREDIT_LINKS[i].label, wl, hl);
        text_size(ui.small(), CREDIT_LINKS[i].url, wu, hu);
        int x0 = cx - (wl + wu) / 2;
        int y = cy + ui.px(CREDIT_LINKS[i].dy) - hu / 2;
        rects[i] = {x0 + wl, y, wu, hu};
    }
}

void render_screen(Ui& ui, ScreenState& st, const ScreenFrame& f) {
    if (st.screen != Screen::Game && st.screen != Screen::ExitPrompt) {
        ui.draw_checker(ui.lay_w(), ui.lay_h());
    }

    // Сбрасываем подсказки каждый кадр: у игрового экрана их нет, и без сброса
    // оставались прямоугольники прошлого экрана — по ним можно было кликнуть.
    st.hint_count = 0;

    switch (st.screen) {
        case Screen::Game: {
            const SkinDef skin =
                skin_by_id(f.settings ? f.settings->skin : std::string(SKIN_DEFAULT_ID));
            draw_field(ui, *f.game, f.move_t, skin);
            if (f.paused) {
                draw_paused(ui, st, f);
            } else if (f.game_over || f.won) {
                draw_game_over(ui, st, f);
            }
            break;
        }
        case Screen::ExitPrompt:
            draw_exit_prompt(ui, st);
            break;
        case Screen::Credits:
            draw_credits(ui, st);
            break;
        case Screen::Update:
            draw_updates(ui, st, *f.updates, *f.app_version);
            break;
        case Screen::Settings:
            if (f.settings) draw_settings(ui, st, f);
            break;
        case Screen::Skins:
            if (f.settings) draw_skins(ui, st, f);
            break;
        case Screen::Menu:
            draw_menu(ui, st, f);
            break;
    }

    // Счётчик FPS поверх любого экрана в левом верхнем углу окна. Во время
    // первого полусекундного замера показываем прочерки.
    if (f.settings && f.settings->show_fps) {
        const std::string text =
            "FPS: " + (f.fps > 0 ? std::to_string(f.fps) : std::string("--"));
        int tw = 0, th = 0;
        text_size(ui.small(), text.c_str(), tw, th);
        (void)th;
        ui.render_text(ui.small(), text.c_str(), ui.px(8) + tw / 2, ui.px(11), 200, 230, 200);
    }
}

}  // namespace ks
