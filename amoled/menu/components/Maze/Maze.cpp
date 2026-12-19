#include "Maze.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "bsp/esp-bsp.h"
#include "esp_brookesia.hpp"
#include "esp_heap_caps.h"
#include "esp_lib_utils.h"
#include "nvs.h"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:Maze"

LV_IMG_DECLARE(img_app_maze);
LV_FONT_DECLARE(font_puhui_basic_30_4);    // trae tildes y signos de apertura

namespace esp_brookesia::apps {

namespace {

constexpr char APP_NAME[] = "Laberinto";
constexpr char NVS_NAMESPACE[] = "maze";

constexpr int SCREEN = 466;
constexpr int CENTER = SCREEN / 2;
constexpr uint32_t FRAME_MS = 16;
constexpr uint32_t MAX_FRAME_MS = 100;
constexpr uint32_t FALL_MS = 260;
constexpr float TILT_FILTER = 0.35F;
constexpr float TILT_DEADZONE = 0.08F;    // m/s²
constexpr float MAX_NEUTRAL = 6.0F;       // m/s²: unos 38 grados

constexpr uint32_t COLOR_BACKGROUND = 0x0A0C1E;
constexpr uint32_t COLOR_FLOOR = 0x171B3D;
constexpr uint32_t COLOR_WALL = 0x7C8CFF;
constexpr uint32_t COLOR_GOAL = 0x34D399;
constexpr uint32_t COLOR_HOLE = 0x000000;
constexpr uint32_t COLOR_HOLE_EDGE = 0xF43F5E;
constexpr uint32_t COLOR_BUTTON = 0x2E3470;
constexpr uint32_t COLOR_TEXT = 0xF4F1FF;
constexpr uint32_t COLOR_GOLD = 0xFFC94A;
constexpr uint32_t COLOR_DARK_TEXT = 0x10132E;

int degrees(float radians)
{
    return static_cast<int>(lroundf(radians * 57.2957795F));
}

lv_obj_t *create_plain(lv_obj_t *parent, uint32_t color, int radius)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(object, radius, 0);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    return object;
}

lv_obj_t *create_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    return label;
}

lv_obj_t *create_button(lv_obj_t *parent, const char *text, bool primary, int width, int height, int x, int y,
                        lv_event_cb_t callback, void *user_data)
{
    lv_obj_t *button = create_plain(parent, primary ? COLOR_GOLD : COLOR_BUTTON, height / 2);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(button, width, height);
    lv_obj_align(button, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_opa(button, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_t *label = create_label(button, &lv_font_montserrat_24, primary ? COLOR_DARK_TEXT : COLOR_TEXT);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, user_data);
    return button;
}

void set_hidden(lv_obj_t *object, bool hidden)
{
    if (hidden) {
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
}

void fill_circle(lv_layer_t *layer, float x, float y, float radius, uint32_t color, uint32_t border, int border_width)
{
    lv_draw_rect_dsc_t circle;
    lv_draw_rect_dsc_init(&circle);
    circle.radius = LV_RADIUS_CIRCLE;
    circle.bg_color = lv_color_hex(color);
    circle.border_color = lv_color_hex(border);
    circle.border_width = border_width;
    const int left = static_cast<int>(lroundf(CENTER + x - radius));
    const int top = static_cast<int>(lroundf(CENTER + y - radius));
    const int size = static_cast<int>(lroundf(2 * radius));
    const lv_area_t area = {left, top, left + size, top + size};
    lv_draw_rect(layer, &circle, &area);
}

} // namespace

Maze *Maze::_instance = nullptr;

Maze *Maze::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new Maze(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

Maze::Maze(bool use_status_bar, bool use_navigation_bar)
    : App(APP_NAME, &img_app_maze, true, use_status_bar, use_navigation_bar)
{
}

bool Maze::init()
{
    // Sin sensor la app se instala igual y lo avisa al abrirla: no debe impedir que arranque el menú.
    // Mismos ajustes que Gravitysphere, porque comparten el sensor.
    const i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    _imu_ready = bus != nullptr && qmi8658_init(&_imu, bus, QMI8658_ADDRESS_HIGH) == ESP_OK &&
                 qmi8658_set_accel_odr(&_imu, QMI8658_ACCEL_ODR_500HZ) == ESP_OK &&
                 qmi8658_write_register(&_imu, QMI8658_CTRL5, 0x03) == ESP_OK;
    if (_imu_ready) {
        qmi8658_set_accel_unit_mps2(&_imu, true);
    } else {
        ESP_UTILS_LOGE("Initialize QMI8658 failed");
    }
    return true;
}

bool Maze::run()
{
    load();
    _canvas_buffer = static_cast<uint8_t *>(heap_caps_malloc(SCREEN * SCREEN * 2, MALLOC_CAP_SPIRAM));
    ESP_UTILS_CHECK_NULL_RETURN(_canvas_buffer, false, "Allocate canvas failed");
    createUi();
    _tilt = {};
    readTilt();
    loadLevel(_level);
    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<Maze *>(lv_timer_get_user_data(timer))->onFrame();
    }, FRAME_MS, this);
    ESP_UTILS_CHECK_NULL_RETURN(_timer, false, "Create frame timer failed");
    return true;
}

bool Maze::back()
{
    return notifyCoreClosed();
}

bool Maze::pause()
{
    if (_state == State::Playing || _state == State::Falling) {
        showPanel(State::Paused);
    }
    if (_timer != nullptr) {
        lv_timer_pause(_timer);
    }
    return true;
}

bool Maze::resume()
{
    _last_tick = lv_tick_get();
    if (_timer != nullptr) {
        lv_timer_resume(_timer);
    }
    return true;
}

bool Maze::close()
{
    if (_timer != nullptr) {
        lv_timer_delete(_timer);
        _timer = nullptr;
    }
    if (_ball != nullptr) {
        lv_anim_delete(this, nullptr);
        _ball = nullptr;
    }
    if (_canvas != nullptr) {
        lv_obj_delete(_canvas);    // antes de liberar el buffer que muestra
        _canvas = nullptr;
    }
    heap_caps_free(_canvas_buffer);
    _canvas_buffer = nullptr;
    save();
    return true;
}

void Maze::createUi()
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    _canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(_canvas, _canvas_buffer, SCREEN, SCREEN, LV_COLOR_FORMAT_RGB565);
    lv_obj_center(_canvas);
    lv_obj_add_flag(_canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(_canvas, [](lv_event_t *event) {
        auto *app = static_cast<Maze *>(lv_event_get_user_data(event));
        if (app->_state == State::Playing) {
            app->showPanel(State::Paused);
        }
    }, LV_EVENT_CLICKED, this);

    _ball = create_plain(_canvas, 0xFFE3A3, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_grad_color(_ball, lv_color_hex(0xF97316), 0);
    lv_obj_set_style_bg_grad_dir(_ball, LV_GRAD_DIR_VER, 0);

    _panel = create_plain(screen, COLOR_BACKGROUND, LV_RADIUS_CIRCLE);
    lv_obj_set_size(_panel, 400, 400);
    lv_obj_center(_panel);
    lv_obj_set_style_bg_opa(_panel, LV_OPA_80, 0);
    _title = create_label(_panel, &font_puhui_basic_30_4, COLOR_TEXT);
    lv_obj_align(_title, LV_ALIGN_CENTER, 0, -92);
    _detail = create_label(_panel, &font_puhui_basic_30_4, COLOR_GOLD);
    lv_obj_align(_detail, LV_ALIGN_CENTER, 0, -30);

    _previous_button = create_button(_panel, LV_SYMBOL_LEFT, false, 64, 64, -140, -92, [](lv_event_t *event) {
        auto *app = static_cast<Maze *>(lv_event_get_user_data(event));
        app->loadLevel(app->_level - 1);
    }, this);
    _next_button = create_button(_panel, LV_SYMBOL_RIGHT, false, 64, 64, 140, -92, [](lv_event_t *event) {
        auto *app = static_cast<Maze *>(lv_event_get_user_data(event));
        app->loadLevel(app->_level + 1);
    }, this);
    _main_button = create_button(_panel, "", true, 210, 64, 0, 50, [](lv_event_t *event) {
        static_cast<Maze *>(lv_event_get_user_data(event))->onMainButton();
    }, this);
    _second_button = create_button(_panel, "", false, 170, 52, 0, 124, [](lv_event_t *event) {
        static_cast<Maze *>(lv_event_get_user_data(event))->onSecondButton();
    }, this);
}

// El mapa se dibuja una sola vez por nivel; en cada cuadro solo se mueve la bola.
void Maze::drawMaze()
{
    lv_canvas_fill_bg(_canvas, lv_color_hex(COLOR_BACKGROUND), LV_OPA_COVER);
    lv_layer_t layer;
    lv_canvas_init_layer(_canvas, &layer);

    fill_circle(&layer, 0, 0, MazeWorld::RADIUS, COLOR_FLOOR, 0, 0);
    fill_circle(&layer, 0, 0, _world.goalRadius() - 6, COLOR_GOAL, 0xA7F3D0, 4);
    const MazeWorld::Point start = _world.start();
    fill_circle(&layer, start.x, start.y, _world.ballRadius() + 3, COLOR_BUTTON, 0, 0);
    for (const MazeWorld::Point &hole : _world.holes()) {
        fill_circle(&layer, hole.x, hole.y, _world.holeRadius(), COLOR_HOLE, COLOR_HOLE_EDGE, 2);
    }

    lv_draw_arc_dsc_t arc_style;
    lv_draw_arc_dsc_init(&arc_style);
    arc_style.color = lv_color_hex(COLOR_WALL);
    arc_style.width = static_cast<int>(MazeWorld::WALL);
    arc_style.center = {CENTER, CENTER};
    arc_style.rounded = 1;
    for (const MazeWorld::Arc &arc : _world.arcs()) {
        arc_style.radius = static_cast<uint16_t>(lroundf(arc.radius + MazeWorld::WALL / 2));
        arc_style.start_angle = degrees(arc.start);
        arc_style.end_angle = degrees(arc.end);
        lv_draw_arc(&layer, &arc_style);
    }

    lv_draw_line_dsc_t line_style;
    lv_draw_line_dsc_init(&line_style);
    line_style.color = lv_color_hex(COLOR_WALL);
    line_style.width = static_cast<int>(MazeWorld::WALL);
    line_style.round_start = 1;
    line_style.round_end = 1;
    for (const MazeWorld::Spoke &spoke : _world.spokes()) {
        line_style.p1 = {static_cast<lv_value_precise_t>(lroundf(CENTER + spoke.inner.x)),
                         static_cast<lv_value_precise_t>(lroundf(CENTER + spoke.inner.y))};
        line_style.p2 = {static_cast<lv_value_precise_t>(lroundf(CENTER + spoke.outer.x)),
                         static_cast<lv_value_precise_t>(lroundf(CENTER + spoke.outer.y))};
        lv_draw_line(&layer, &line_style);
    }
    lv_canvas_finish_layer(_canvas, &layer);
}

void Maze::loadLevel(int level)
{
    lv_anim_delete(this, nullptr);
    _level = std::clamp(level, 1, _unlocked);
    _world.load(_level);
    _elapsed_ms = 0;
    _falls = 0;
    drawMaze();
    const int size = static_cast<int>(lroundf(2 * _world.ballRadius()));
    lv_obj_set_size(_ball, size, size);
    moveBall();
    showPanel(State::Ready);
}

void Maze::showPanel(State state)
{
    _state = state;
    const char *main_text = "Jugar";
    const char *second_text = nullptr;
    lv_label_set_text_fmt(_title, "Nivel %d", _level);
    const unsigned best = _best[_level - 1];
    switch (state) {
    case State::Paused:
        lv_label_set_text(_detail, "Pausa");
        main_text = "Seguir";
        second_text = "Reiniciar";
        break;
    case State::Finished:
        lv_label_set_text_fmt(_detail, "%s%u.%u s, %d %s", _record ? "¡Récord! " : "",
                              static_cast<unsigned>(_elapsed_ms / 1000),
                              static_cast<unsigned>(_elapsed_ms / 100 % 10), _falls, _falls == 1 ? "caída" : "caídas");
        main_text = _level < MazeWorld::LEVELS ? "Siguiente" : "Repetir";
        second_text = _level < MazeWorld::LEVELS ? "Repetir" : nullptr;
        break;
    default:
        if (!_imu_ready) {
            lv_label_set_text(_detail, "El sensor no responde");
        } else if (best != 0) {
            lv_label_set_text_fmt(_detail, "Mejor: %u.%u s", best / 10, best % 10);
        } else {
            lv_label_set_text(_detail, "Inclina hacia el centro");
        }
        break;
    }
    lv_label_set_text(lv_obj_get_child(_main_button, 0), main_text);
    set_hidden(_second_button, second_text == nullptr);
    if (second_text != nullptr) {
        lv_label_set_text(lv_obj_get_child(_second_button, 0), second_text);
    }
    set_hidden(_previous_button, _level <= 1);
    set_hidden(_next_button, _level >= _unlocked);
    set_hidden(_panel, false);
}

void Maze::onMainButton()
{
    if (_state == State::Finished) {
        loadLevel(_level < MazeWorld::LEVELS ? _level + 1 : _level);
        return;
    }
    start();
}

void Maze::onSecondButton()
{
    loadLevel(_level);
    start();
}

void Maze::start()
{
    if (!_imu_ready) {
        return;
    }
    // La postura de este momento pasa a ser "plano": se puede jugar sentado o recostado.
    const float size = hypotf(_tilt.x, _tilt.y);
    const float scale = size > MAX_NEUTRAL ? MAX_NEUTRAL / size : 1.0F;
    _neutral = {_tilt.x * scale, _tilt.y * scale};
    // Si la pausa llegó a media caída, la bola vuelve a la salida.
    if (lv_anim_delete(this, nullptr)) {
        _world.resetBall();
        const int diameter = static_cast<int>(lroundf(2 * _world.ballRadius()));
        lv_obj_set_size(_ball, diameter, diameter);
        moveBall();
    }
    _last_tick = lv_tick_get();
    _state = State::Playing;
    set_hidden(_panel, true);
}

bool Maze::readTilt()
{
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
    if (!_imu_ready || qmi8658_read_accel(&_imu, &x, &y, &z) != ESP_OK) {
        return false;
    }
    // El sensor está girado respecto a la pantalla; sentidos comprobados en la placa.
    _tilt.x += TILT_FILTER * (y - _tilt.x);
    _tilt.y += TILT_FILTER * (x - _tilt.y);
    return true;
}

void Maze::onFrame()
{
    const uint32_t elapsed = std::min(lv_tick_elaps(_last_tick), MAX_FRAME_MS);
    _last_tick = lv_tick_get();
    readTilt();
    if (_state != State::Playing && _state != State::Falling) {
        return;
    }
    lv_display_trigger_activity(nullptr);    // se juega sin tocar: que no aparezca el reloj
    _elapsed_ms += elapsed;
    if (_state == State::Falling) {
        return;
    }
    MazeWorld::Point push = {_tilt.x - _neutral.x, _tilt.y - _neutral.y};
    if (hypotf(push.x, push.y) < TILT_DEADZONE) {
        push = {};
    }
    const MazeWorld::Event event = _world.step(elapsed / 1000.0F, push);
    moveBall();
    if (event == MazeWorld::Event::Fell) {
        fall();
    } else if (event == MazeWorld::Event::Finished) {
        finish();
    }
}

void Maze::moveBall()
{
    const MazeWorld::Point ball = _world.ball();
    const float half = lv_obj_get_style_width(_ball, LV_PART_MAIN) / 2.0F;
    lv_obj_set_pos(_ball, static_cast<int>(lroundf(CENTER + ball.x - half)),
                   static_cast<int>(lroundf(CENTER + ball.y - half)));
}

void Maze::fall()
{
    ++_falls;
    _state = State::Falling;
    lv_anim_t shrink;
    lv_anim_init(&shrink);
    lv_anim_set_var(&shrink, this);
    lv_anim_set_values(&shrink, static_cast<int>(lroundf(2 * _world.ballRadius())), 0);
    lv_anim_set_duration(&shrink, FALL_MS);
    lv_anim_set_exec_cb(&shrink, [](void *var, int32_t size) {
        auto *app = static_cast<Maze *>(var);
        lv_obj_set_size(app->_ball, size, size);
        app->moveBall();
    });
    lv_anim_set_completed_cb(&shrink, [](lv_anim_t *anim) {
        auto *app = static_cast<Maze *>(anim->var);
        const int size = static_cast<int>(lroundf(2 * app->_world.ballRadius()));
        app->_world.resetBall();
        lv_obj_set_size(app->_ball, size, size);
        app->moveBall();
        if (app->_state == State::Falling) {    // pudo pausarse a media caída
            app->_state = State::Playing;
        }
    });
    lv_anim_start(&shrink);
}

void Maze::finish()
{
    const uint16_t tenths = static_cast<uint16_t>(std::clamp<uint32_t>(_elapsed_ms / 100, 1, UINT16_MAX));
    uint16_t &best = _best[_level - 1];
    _record = best == 0 || tenths < best;
    if (_record) {
        best = tenths;
    }
    _unlocked = std::max(_unlocked, std::min(_level + 1, MazeWorld::LEVELS));
    save();
    showPanel(State::Finished);
}

void Maze::load()
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
        return;    // primera vez
    }
    uint8_t value = 0;
    if (nvs_get_u8(handle, "unlocked", &value) == ESP_OK) {
        _unlocked = std::clamp<int>(value, 1, MazeWorld::LEVELS);
    }
    if (nvs_get_u8(handle, "level", &value) == ESP_OK) {
        _level = std::clamp<int>(value, 1, _unlocked);
    }
    size_t length = sizeof(_best);
    nvs_get_blob(handle, "best", _best.data(), &length);
    nvs_close(handle);
}

void Maze::save() const
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
        ESP_UTILS_LOGE("Open NVS failed");
        return;
    }
    // NVS no reescribe los valores que no cambiaron.
    if (nvs_set_u8(handle, "unlocked", _unlocked) != ESP_OK || nvs_set_u8(handle, "level", _level) != ESP_OK ||
            nvs_set_blob(handle, "best", _best.data(), sizeof(_best)) != ESP_OK || nvs_commit(handle) != ESP_OK) {
        ESP_UTILS_LOGE("Save progress failed");
    }
    nvs_close(handle);
}

} // namespace esp_brookesia::apps
