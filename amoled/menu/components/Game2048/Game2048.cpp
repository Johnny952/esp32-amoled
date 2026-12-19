#include "Game2048.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "esp_brookesia.hpp"
#include "esp_lib_utils.h"
#include "esp_random.h"
#include "nvs.h"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:2048"

LV_IMG_DECLARE(img_app_2048);
LV_FONT_DECLARE(font_puhui_basic_30_4);    // trae tildes y signos de apertura

namespace esp_brookesia::apps {

namespace {

constexpr char APP_NAME[] = "2048";
constexpr char NVS_NAMESPACE[] = "game2048";

constexpr uint8_t GOAL_EXPONENTS[] = {10, 11, 12};    // 1024, 2048, 4096

constexpr int BOARD_SIDE = 300;
constexpr int BOARD_OFFSET_Y = 9;
constexpr int SWIPE_DISTANCE = 32;
// Los gestos del sistema (atrás, inicio) empiezan pegados al borde: no son jugadas.
constexpr int EDGE_MARGIN = 24;
constexpr uint32_t SLIDE_MS = 110;
constexpr uint32_t POP_MS = 130;
constexpr uint32_t SAVE_DELAY_MS = 4000;    // escribir en la flash congela la animación

constexpr uint32_t COLOR_BACKGROUND = 0x0A0C1E;
constexpr uint32_t COLOR_BOARD = 0x23285A;
constexpr uint32_t COLOR_SLOT = 0x2E3470;
constexpr uint32_t COLOR_TEXT = 0xF4F1FF;
constexpr uint32_t COLOR_MUTED = 0x9AA0D0;
constexpr uint32_t COLOR_GOLD = 0xFFC94A;
constexpr uint32_t COLOR_DARK_TEXT = 0x10132E;
constexpr uint32_t TILE_COLORS[] = {
    0x5EEAD4, 0x60A5FA, 0x818CF8, 0xC084FC, 0xF472B6, 0xFB7185,
    0xFB923C, 0xFBBF24, 0xA3E635, 0xFFD34D, 0xFFF1B8, 0xFFFFFF,
};

const lv_font_t *fit_font(int tile_size, int digits)
{
    static const struct {
        int size;
        const lv_font_t *font;
    } FONTS[] = {
        {44, &lv_font_montserrat_44}, {38, &lv_font_montserrat_38}, {34, &lv_font_montserrat_34},
        {30, &lv_font_montserrat_30}, {26, &lv_font_montserrat_26}, {22, &lv_font_montserrat_22},
        {18, &lv_font_montserrat_18}, {16, &lv_font_montserrat_16}, {14, &lv_font_montserrat_14},
        {12, &lv_font_montserrat_12}, {10, &lv_font_montserrat_10},
    };
    for (const auto &entry : FONTS) {
        // Un dígito de Montserrat mide hasta 0,66 veces el tamaño de la fuente.
        if (entry.size * 2 <= tile_size + 8 && entry.size * digits * 66 / 100 <= tile_size - 4) {
            return entry.font;
        }
    }
    return &lv_font_montserrat_10;
}

lv_obj_t *create_panel(lv_obj_t *parent, uint32_t color, int radius)
{
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_remove_style_all(panel);
    lv_obj_set_style_bg_color(panel, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(panel, radius, 0);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_CLICKABLE);
    return panel;
}

lv_obj_t *create_layer(lv_obj_t *screen)
{
    lv_obj_t *layer = create_panel(screen, COLOR_BACKGROUND, 0);
    lv_obj_set_size(layer, LV_PCT(100), LV_PCT(100));
    lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
    return layer;
}

lv_obj_t *create_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text);
    return label;
}

lv_obj_t *create_button(lv_obj_t *parent, const char *text, const lv_font_t *font, int width, int height,
                        lv_event_cb_t callback, void *user_data)
{
    lv_obj_t *button = create_panel(parent, COLOR_BOARD, height / 2);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(button, width, height);
    lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_SLOT), LV_STATE_PRESSED);
    lv_obj_center(create_label(button, text, font, COLOR_TEXT));
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, user_data);
    return button;
}

void set_selected(lv_obj_t *button, bool selected)
{
    lv_obj_set_style_bg_color(button, lv_color_hex(selected ? COLOR_GOLD : COLOR_BOARD), 0);
    lv_obj_set_style_text_color(
        lv_obj_get_child(button, 0), lv_color_hex(selected ? COLOR_DARK_TEXT : COLOR_TEXT), 0
    );
}

void set_hidden(lv_obj_t *object, bool hidden)
{
    if (hidden) {
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
}

int index_of(const lv_obj_t *const *buttons, int count, const void *target)
{
    return static_cast<int>(std::find(buttons, buttons + count, target) - buttons);
}

} // namespace

Game2048 *Game2048::_instance = nullptr;

Game2048 *Game2048::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new Game2048(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

Game2048::Game2048(bool use_status_bar, bool use_navigation_bar)
    : App(APP_NAME, &img_app_2048, true, use_status_bar, use_navigation_bar), _board(esp_random)
{
}

bool Game2048::init()
{
    return true;
}

bool Game2048::run()
{
    loadSettings();
    lv_obj_t *screen = lv_screen_active();
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    createMenu();
    createGame();
    _save_timer = lv_timer_create([](lv_timer_t *timer) {
        lv_timer_pause(timer);
        static_cast<Game2048 *>(lv_timer_get_user_data(timer))->save();
    }, SAVE_DELAY_MS, this);
    ESP_UTILS_CHECK_NULL_RETURN(_save_timer, false, "Create save timer failed");
    lv_timer_pause(_save_timer);
    showMenu();
    return true;
}

bool Game2048::back()
{
    if (_game != nullptr && !lv_obj_has_flag(_game, LV_OBJ_FLAG_HIDDEN)) {
        showMenu();
        return true;
    }
    return notifyCoreClosed();
}

bool Game2048::pause()
{
    save();
    return true;
}

bool Game2048::close()
{
    save();
    stopAnimations();
    if (_save_timer != nullptr) {
        lv_timer_delete(_save_timer);
        _save_timer = nullptr;
    }
    _menu = nullptr;    // la pantalla la libera Brookesia
    _game = nullptr;
    return true;
}

// ---------- menú de la partida ----------

void Game2048::createMenu()
{
    _menu = create_layer(lv_screen_active());

    lv_obj_align(create_label(_menu, "2048", &lv_font_montserrat_44, COLOR_GOLD), LV_ALIGN_CENTER, 0, -172);
    _best_label = create_label(_menu, "", &lv_font_montserrat_20, COLOR_MUTED);
    lv_obj_align(_best_label, LV_ALIGN_CENTER, 0, -134);

    lv_obj_align(create_label(_menu, "Tablero", &lv_font_montserrat_18, COLOR_MUTED), LV_ALIGN_CENTER, 0, -98);
    for (int i = 0; i < SIZES; ++i) {
        char text[8];
        const int size = Board2048::MIN_SIZE + i;
        snprintf(text, sizeof(text), "%dx%d", size, size);
        _size_buttons[i] = create_button(_menu, text, &lv_font_montserrat_24, 86, 56, [](lv_event_t *event) {
            auto *app = static_cast<Game2048 *>(lv_event_get_user_data(event));
            app->selectSize(Board2048::MIN_SIZE +
                            index_of(app->_size_buttons.data(), SIZES, lv_event_get_current_target(event)));
        }, this);
        lv_obj_align(_size_buttons[i], LV_ALIGN_CENTER, (2 * i - (SIZES - 1)) * 48, -54);
    }

    lv_obj_align(create_label(_menu, "Meta", &lv_font_montserrat_18, COLOR_MUTED), LV_ALIGN_CENTER, 0, -4);
    for (int i = 0; i < GOALS; ++i) {
        char text[8];
        snprintf(text, sizeof(text), "%d", 1 << GOAL_EXPONENTS[i]);
        _goal_buttons[i] = create_button(_menu, text, &lv_font_montserrat_24, 112, 56, [](lv_event_t *event) {
            auto *app = static_cast<Game2048 *>(lv_event_get_user_data(event));
            app->selectGoal(index_of(app->_goal_buttons.data(), GOALS, lv_event_get_current_target(event)));
        }, this);
        lv_obj_align(_goal_buttons[i], LV_ALIGN_CENTER, (i - 1) * 122, 40);
    }

    _play_button = create_button(_menu, "Continuar", &lv_font_montserrat_26, 220, 64, [](lv_event_t *event) {
        static_cast<Game2048 *>(lv_event_get_user_data(event))->startGame(true);
    }, this);
    lv_obj_align(_play_button, LV_ALIGN_CENTER, 0, 118);
    set_selected(_play_button, true);
    _new_button = create_button(_menu, "Nueva partida", &lv_font_montserrat_20, 180, 46, [](lv_event_t *event) {
        static_cast<Game2048 *>(lv_event_get_user_data(event))->startGame(false);
    }, this);
    lv_obj_align(_new_button, LV_ALIGN_CENTER, 0, 180);
}

void Game2048::showMenu()
{
    save();
    stopAnimations();
    set_hidden(_game, true);
    set_hidden(_menu, false);
    refreshMenu();
}

void Game2048::refreshMenu()
{
    for (int i = 0; i < SIZES; ++i) {
        set_selected(_size_buttons[i], Board2048::MIN_SIZE + i == _size);
    }
    for (int i = 0; i < GOALS; ++i) {
        set_selected(_goal_buttons[i], i == _goal);
    }
    const uint32_t best = _best[_size - Board2048::MIN_SIZE];
    if (best == 0) {
        lv_label_set_text(_best_label, "Desliza para juntar iguales");
    } else {
        lv_label_set_text_fmt(_best_label, "Mejor %dx%d: %lu", _size, _size, static_cast<unsigned long>(best));
    }
    Board2048::Snapshot saved;
    const bool resumable = loadGame(_size, saved);
    lv_label_set_text(lv_obj_get_child(_play_button, 0), resumable ? "Continuar" : "Jugar");
    set_hidden(_new_button, !resumable);
}

void Game2048::selectSize(int size)
{
    _size = size;
    saveSettings();
    refreshMenu();
}

void Game2048::selectGoal(int index)
{
    _goal = index;
    saveSettings();
    refreshMenu();
}

uint8_t Game2048::goalExponent() const
{
    return GOAL_EXPONENTS[_goal];
}

// ---------- partida ----------

void Game2048::createGame()
{
    _game = create_layer(lv_screen_active());
    lv_obj_add_flag(_game, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(_game, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(_game, [](lv_event_t *event) {
        static_cast<Game2048 *>(lv_event_get_user_data(event))->onTouch(event);
    }, LV_EVENT_ALL, this);

    const auto create_counter = [this](const char *title, int x) {
        lv_obj_t *panel = create_panel(_game, COLOR_BOARD, 14);
        lv_obj_set_size(panel, 116, 52);
        lv_obj_align(panel, LV_ALIGN_CENTER, x, -176);
        lv_obj_align(create_label(panel, title, &lv_font_montserrat_14, COLOR_MUTED), LV_ALIGN_TOP_MID, 0, 4);
        lv_obj_t *value = create_label(panel, "0", &lv_font_montserrat_22, COLOR_TEXT);
        lv_obj_align(value, LV_ALIGN_BOTTOM_MID, 0, -4);
        return value;
    };
    _score_value = create_counter("PUNTOS", -62);
    _best_value = create_counter("MEJOR", 62);

    _board_panel = create_panel(_game, COLOR_BOARD, 16);
    lv_obj_set_size(_board_panel, BOARD_SIDE, BOARD_SIDE);
    lv_obj_align(_board_panel, LV_ALIGN_CENTER, 0, BOARD_OFFSET_Y);
    for (lv_obj_t *&slot : _slots) {
        slot = create_panel(_board_panel, COLOR_SLOT, 8);
    }
    for (lv_obj_t *&tile : _tiles) {
        tile = create_panel(_board_panel, COLOR_SLOT, 8);
        lv_obj_center(create_label(tile, "", &lv_font_montserrat_22, COLOR_DARK_TEXT));
    }

    _undo_button = create_button(_game, "Deshacer", &lv_font_montserrat_20, 124, 40, [](lv_event_t *event) {
        static_cast<Game2048 *>(lv_event_get_user_data(event))->undo();
    }, this);
    lv_obj_align(_undo_button, LV_ALIGN_CENTER, -38, 184);
    lv_obj_t *menu = create_button(_game, LV_SYMBOL_LIST, &lv_font_montserrat_22, 68, 40, [](lv_event_t *event) {
        static_cast<Game2048 *>(lv_event_get_user_data(event))->showMenu();
    }, this);
    lv_obj_align(menu, LV_ALIGN_CENTER, 66, 184);

    _end = create_panel(_game, COLOR_BACKGROUND, 16);
    lv_obj_set_size(_end, BOARD_SIDE, BOARD_SIDE);
    lv_obj_align(_end, LV_ALIGN_CENTER, 0, BOARD_OFFSET_Y);
    lv_obj_set_style_bg_opa(_end, LV_OPA_90, 0);
    _end_title = create_label(_end, "", &font_puhui_basic_30_4, COLOR_GOLD);
    lv_obj_set_style_text_align(_end_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(_end_title, LV_ALIGN_CENTER, 0, -70);
    _end_primary = create_button(_end, "", &lv_font_montserrat_24, 200, 60, [](lv_event_t *event) {
        static_cast<Game2048 *>(lv_event_get_user_data(event))->onEndPrimary();
    }, this);
    lv_obj_align(_end_primary, LV_ALIGN_CENTER, 0, 20);
    set_selected(_end_primary, true);
}

void Game2048::startGame(bool resume)
{
    Board2048::Snapshot saved;
    if (!resume || !loadGame(_size, saved) || !_board.restore(saved)) {
        _board.start(_size);
        _dirty = true;
    }
    stopAnimations();
    layoutBoard();
    drawTiles();
    refreshScore();
    _swipe_ready = false;
    set_hidden(_end, true);
    set_hidden(_menu, true);
    set_hidden(_game, false);
    save();
    checkEnd();
}

void Game2048::layoutBoard()
{
    const int n = _board.size();
    _gap = n <= 4 ? 8 : 6;
    _tile_size = (BOARD_SIDE - _gap * (n + 1)) / n;
    for (int cell = 0; cell < Board2048::MAX_CELLS; ++cell) {
        const bool used = cell < _board.cellCount();
        set_hidden(_slots[cell], !used);
        if (used) {
            const lv_point_t position = cellPosition(cell);
            lv_obj_set_size(_slots[cell], _tile_size, _tile_size);
            lv_obj_set_pos(_slots[cell], position.x, position.y);
        }
    }
}

lv_point_t Game2048::cellPosition(int cell) const
{
    const int n = _board.size();
    const int step = _tile_size + _gap;
    const int margin = (BOARD_SIDE - step * n + _gap) / 2;    // reparte los píxeles sobrantes
    return {margin + cell % n * step, margin + cell / n * step};
}

void Game2048::drawTile(int index, int cell, uint8_t exponent)
{
    lv_obj_t *tile = _tiles[index];
    lv_obj_t *label = lv_obj_get_child(tile, 0);
    const int color = std::min<int>(exponent, std::size(TILE_COLORS)) - 1;
    char text[12];
    const int digits = snprintf(text, sizeof(text), "%lu", 1UL << exponent);
    lv_obj_set_style_bg_color(tile, lv_color_hex(TILE_COLORS[color]), 0);
    lv_obj_set_style_text_font(label, fit_font(_tile_size, digits), 0);
    lv_label_set_text(label, text);
    const lv_point_t position = cellPosition(cell);
    lv_obj_set_size(tile, _tile_size, _tile_size);
    lv_obj_set_pos(tile, position.x, position.y);
    set_hidden(tile, false);
}

// En reposo, la ficha de cada casilla es la de su mismo índice.
void Game2048::drawTiles()
{
    for (int cell = 0; cell < Board2048::MAX_CELLS; ++cell) {
        if (cell < _board.cellCount() && _board.at(cell) != 0) {
            drawTile(cell, cell, _board.at(cell));
        } else {
            set_hidden(_tiles[cell], true);
        }
    }
}

void Game2048::onTouch(lv_event_t *event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING) {
        return;
    }
    lv_point_t point;
    lv_indev_get_point(lv_indev_active(), &point);
    if (code == LV_EVENT_PRESSED) {
        const int width = lv_obj_get_width(_game);
        const int height = lv_obj_get_height(_game);
        _touch_start = point;
        _swipe_ready = lv_obj_has_flag(_end, LV_OBJ_FLAG_HIDDEN) && point.x >= EDGE_MARGIN &&
                       point.x < width - EDGE_MARGIN && point.y >= EDGE_MARGIN && point.y < height - EDGE_MARGIN;
        return;
    }
    const int dx = point.x - _touch_start.x;
    const int dy = point.y - _touch_start.y;
    if (!_swipe_ready || std::max(std::abs(dx), std::abs(dy)) < SWIPE_DISTANCE) {
        return;
    }
    _swipe_ready = false;    // una jugada por cada toque
    using Direction = Board2048::Direction;
    if (std::abs(dx) > std::abs(dy)) {
        play(dx > 0 ? Direction::Right : Direction::Left);
    } else {
        play(dy > 0 ? Direction::Down : Direction::Up);
    }
}

void Game2048::play(Board2048::Direction direction)
{
    // Si llega otra jugada a mitad de la animación, la anterior termina al instante.
    stopAnimations();
    drawTiles();
    if (!_board.move(direction, _move)) {
        return;
    }
    _dirty = true;
    lv_timer_reset(_save_timer);
    lv_timer_resume(_save_timer);

    for (lv_obj_t *tile : _tiles) {
        lv_obj_add_flag(tile, LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < _move.motion_count; ++i) {
        drawTile(i, _move.motions[i].from, _move.motions[i].exponent);
    }
    refreshScore();

    lv_anim_t slide;
    lv_anim_init(&slide);
    lv_anim_set_var(&slide, this);
    lv_anim_set_values(&slide, 0, 256);
    lv_anim_set_duration(&slide, SLIDE_MS);
    lv_anim_set_path_cb(&slide, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&slide, [](void *var, int32_t progress) {
        auto *app = static_cast<Game2048 *>(var);
        for (int i = 0; i < app->_move.motion_count; ++i) {
            const auto &motion = app->_move.motions[i];
            if (motion.from != motion.to) {
                const lv_point_t from = app->cellPosition(motion.from);
                const lv_point_t to = app->cellPosition(motion.to);
                lv_obj_set_pos(app->_tiles[i], from.x + (to.x - from.x) * progress / 256,
                               from.y + (to.y - from.y) * progress / 256);
            }
        }
    });
    lv_anim_set_completed_cb(&slide, [](lv_anim_t *anim) {
        static_cast<Game2048 *>(anim->var)->finishSlide();
    });
    lv_anim_start(&slide);
}

void Game2048::finishSlide()
{
    drawTiles();

    // Las fichas combinadas se hinchan un momento y la nueva aparece creciendo.
    const auto resize = [](void *var, int32_t percent) {
        auto *tile = static_cast<lv_obj_t *>(var);
        auto *app = _instance;
        const int cell = index_of(app->_tiles.data(), app->_tiles.size(), tile);
        const lv_point_t position = app->cellPosition(cell);
        const int size = app->_tile_size * percent / 100;
        const int offset = (app->_tile_size - size) / 2;
        lv_obj_set_size(tile, size, size);
        lv_obj_set_pos(tile, position.x + offset, position.y + offset);
    };
    const auto pop = [&resize](lv_obj_t *tile, int from) {
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, tile);
        lv_anim_set_values(&anim, from, 100);
        lv_anim_set_duration(&anim, POP_MS);
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
        lv_anim_set_exec_cb(&anim, resize);
        lv_anim_start(&anim);
    };
    for (int i = 0; i < _move.merged_count; ++i) {
        lv_obj_move_foreground(_tiles[_move.merged[i]]);
        pop(_tiles[_move.merged[i]], 114);
    }
    if (_move.spawned != Board2048::NO_CELL) {
        pop(_tiles[_move.spawned], 30);
    }
    checkEnd();
}

void Game2048::stopAnimations()
{
    if (_game == nullptr) {
        return;
    }
    lv_anim_delete(this, nullptr);
    for (lv_obj_t *tile : _tiles) {
        lv_anim_delete(tile, nullptr);
    }
}

void Game2048::undo()
{
    stopAnimations();
    const bool undone = _board.undo();
    drawTiles();
    if (undone) {
        _dirty = true;
        lv_timer_reset(_save_timer);
        lv_timer_resume(_save_timer);
        set_hidden(_end, true);
        refreshScore();
    }
}

void Game2048::refreshScore()
{
    uint32_t &best = _best[_board.size() - Board2048::MIN_SIZE];
    best = std::max(best, _board.score());
    lv_label_set_text_fmt(_score_value, "%lu", static_cast<unsigned long>(_board.score()));
    lv_label_set_text_fmt(_best_value, "%lu", static_cast<unsigned long>(best));
    lv_obj_set_style_opa(_undo_button, _board.canUndo() ? LV_OPA_COVER : LV_OPA_40, 0);
}

void Game2048::checkEnd()
{
    if (_board.reached(goalExponent())) {
        _board.celebrate(goalExponent());
        _dirty = true;
        showEnd(true);
    } else if (!_board.canMove()) {
        showEnd(false);
    }
}

void Game2048::showEnd(bool won)
{
    _ended_won = won;
    if (won) {
        lv_label_set_text_fmt(_end_title, "¡Llegaste a %d!", 1 << goalExponent());
    } else {
        lv_label_set_text(_end_title, "No quedan jugadas");
    }
    lv_label_set_text(lv_obj_get_child(_end_primary, 0), won ? "Seguir" : "Otra vez");
    set_hidden(_end, false);
    lv_obj_move_foreground(_end);
}

void Game2048::onEndPrimary()
{
    if (!_ended_won) {
        startGame(false);
        return;
    }
    set_hidden(_end, true);
    checkEnd();    // la jugada ganadora pudo llenar el tablero
}

// ---------- guardado ----------

bool Game2048::loadGame(int size, Board2048::Snapshot &snapshot) const
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
        return false;
    }
    char key[8];
    snprintf(key, sizeof(key), "game%d", size);
    size_t length = sizeof(snapshot);
    const esp_err_t result = nvs_get_blob(handle, key, &snapshot, &length);
    nvs_close(handle);
    if (result != ESP_OK || length != sizeof(snapshot) || snapshot.size != size) {
        return false;
    }
    Board2048 board(esp_random);
    return board.restore(snapshot) && board.canMove();
}

void Game2048::loadSettings()
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
        return;    // primera vez
    }
    uint8_t value = 0;
    if (nvs_get_u8(handle, "size", &value) == ESP_OK) {
        _size = std::clamp<int>(value, Board2048::MIN_SIZE, Board2048::MAX_SIZE);
    }
    if (nvs_get_u8(handle, "goal", &value) == ESP_OK) {
        _goal = std::min<int>(value, GOALS - 1);
    }
    size_t length = sizeof(_best);
    nvs_get_blob(handle, "best", _best.data(), &length);
    nvs_close(handle);
}

void Game2048::saveSettings() const
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
        ESP_UTILS_LOGE("Open NVS failed");
        return;
    }
    if (nvs_set_u8(handle, "size", _size) != ESP_OK || nvs_set_u8(handle, "goal", _goal) != ESP_OK ||
            nvs_commit(handle) != ESP_OK) {
        ESP_UTILS_LOGE("Save settings failed");
    }
    nvs_close(handle);
}

void Game2048::save()
{
    if (!_dirty) {
        return;
    }
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
        ESP_UTILS_LOGE("Open NVS failed");
        return;
    }
    char key[8];
    snprintf(key, sizeof(key), "game%d", _board.size());
    if (nvs_set_blob(handle, key, &_board.snapshot(), sizeof(Board2048::Snapshot)) == ESP_OK &&
            nvs_set_blob(handle, "best", _best.data(), sizeof(_best)) == ESP_OK &&
            nvs_commit(handle) == ESP_OK) {
        _dirty = false;
    } else {
        ESP_UTILS_LOGE("Save game failed");
    }
    nvs_close(handle);
}

} // namespace esp_brookesia::apps
