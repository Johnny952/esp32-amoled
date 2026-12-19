#include "Pomodoro.hpp"

#include <algorithm>
#include <ctime>

#include "Chime.hpp"
#include "esp_brookesia.hpp"
#include "esp_lib_utils.h"
#include "nvs.h"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:Pomodoro"

LV_IMG_DECLARE(img_app_pomodoro);
LV_FONT_DECLARE(font_puhui_basic_30_4);    // trae tildes y signos de apertura
LV_FONT_DECLARE(font_digits_96);

namespace esp_brookesia::apps {

namespace {

using Phase = PomodoroClock::Phase;

constexpr char APP_NAME[] = "Pomodoro";
constexpr char NVS_NAMESPACE[] = "pomodoro";
constexpr std::array<const char *, PomodoroClock::PHASES> NVS_KEYS = {"focus", "short", "long"};

constexpr uint32_t TICK_MS = 200;
constexpr uint32_t DIM_AFTER_MS = 30000;
constexpr uint32_t NOTICE_DIM_AFTER_MS = 60000;
constexpr int ARC_STEPS = 3600;

constexpr uint32_t COLOR_BACKGROUND = 0x0A0C1E;
constexpr uint32_t COLOR_TRACK = 0x23285A;
constexpr uint32_t COLOR_BUTTON = 0x2E3470;
constexpr uint32_t COLOR_TEXT = 0xF4F1FF;
constexpr uint32_t COLOR_MUTED = 0x9AA0D0;
constexpr uint32_t COLOR_DARK_TEXT = 0x10132E;

uint32_t phase_color(Phase phase)
{
    switch (phase) {
    case Phase::Focus:
        return 0xFF7A5C;
    case Phase::ShortBreak:
        return 0x34D399;
    default:
        return 0x60A5FA;
    }
}

const char *phase_name(Phase phase)
{
    switch (phase) {
    case Phase::Focus:
        return "Foco";
    case Phase::ShortBreak:
        return "Descanso corto";
    default:
        return "Descanso largo";
    }
}

int current_date()
{
    const time_t now = time(nullptr);
    struct tm local = {};
    localtime_r(&now, &local);
    const int year = local.tm_year + 1900;
    return year < 2025 ? 0 : year * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday;
}

lv_obj_t *create_panel(lv_obj_t *parent, uint32_t color, int radius)
{
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_remove_style_all(panel);
    lv_obj_set_style_bg_color(panel, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(panel, radius, 0);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    return panel;
}

lv_obj_t *create_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int x, int y)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(label, LV_ALIGN_CENTER, x, y);
    return label;
}

lv_obj_t *create_button(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color, uint32_t text_color,
                        int width, int height, int x, int y, lv_event_cb_t callback, void *user_data)
{
    lv_obj_t *button = create_panel(parent, color, height / 2);
    lv_obj_set_size(button, width, height);
    lv_obj_align(button, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_opa(button, LV_OPA_70, LV_STATE_PRESSED);
    lv_label_set_text(create_label(button, font, text_color, 0, 0), text);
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

// Evita repintar cuando el texto no cambió.
void set_text(lv_obj_t *label, const char *text)
{
    if (lv_strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

Pomodoro *app_of(lv_event_t *event)
{
    return static_cast<Pomodoro *>(lv_event_get_user_data(event));
}

} // namespace

Pomodoro *Pomodoro::_instance = nullptr;

Pomodoro *Pomodoro::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new Pomodoro(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

Pomodoro::Pomodoro(bool use_status_bar, bool use_navigation_bar)
    : App(APP_NAME, &img_app_pomodoro, true, use_status_bar, use_navigation_bar)
{
}

bool Pomodoro::init()
{
    load();
    _last_tick = lv_tick_get();
    // Se crea aquí y no en run(): Brookesia borra al cerrar la app los temporizadores creados en run().
    lv_timer_t *timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<Pomodoro *>(lv_timer_get_user_data(timer))->onTick();
    }, TICK_MS, this);
    ESP_UTILS_CHECK_NULL_RETURN(timer, false, "Create timer failed");
    return true;
}

bool Pomodoro::run()
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    createMain(screen);
    createSettings(screen);
    _dimmed = false;
    _last_touch = lv_tick_get();
    updateToday();
    refresh();
    return true;
}

bool Pomodoro::back()
{
    if (!lv_obj_has_flag(_settings, LV_OBJ_FLAG_HIDDEN)) {
        setSettingsVisible(false);
        return true;
    }
    return notifyCoreClosed();
}

bool Pomodoro::close()
{
    if (_settings_changed) {
        save();
        _settings_changed = false;
    }
    _arc = nullptr;    // indica que no hay pantalla; la cuenta sigue
    _settings = nullptr;
    return true;
}

void Pomodoro::createMain(lv_obj_t *screen)
{
    _arc = lv_arc_create(screen);
    lv_obj_set_size(_arc, 448, 448);
    lv_obj_center(_arc);
    lv_arc_set_rotation(_arc, 270);
    lv_arc_set_bg_angles(_arc, 0, 360);
    lv_arc_set_range(_arc, 0, ARC_STEPS);
    lv_obj_remove_style(_arc, nullptr, LV_PART_KNOB);
    lv_obj_set_style_arc_width(_arc, 14, LV_PART_MAIN);
    lv_obj_set_style_arc_width(_arc, 14, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(_arc, lv_color_hex(COLOR_TRACK), LV_PART_MAIN);
    lv_obj_remove_flag(_arc, LV_OBJ_FLAG_CLICKABLE);

    _phase_label = create_label(screen, &font_puhui_basic_30_4, COLOR_TEXT, 0, -112);
    _time_label = create_label(screen, &font_digits_96, COLOR_TEXT, 0, -44);

    _controls = create_panel(screen, COLOR_BACKGROUND, 0);
    lv_obj_set_style_bg_opa(_controls, LV_OPA_TRANSP, 0);
    lv_obj_set_size(_controls, 380, 400);
    lv_obj_center(_controls);
    lv_obj_remove_flag(_controls, LV_OBJ_FLAG_CLICKABLE);

    create_button(_controls, LV_SYMBOL_SETTINGS, &lv_font_montserrat_24, COLOR_BUTTON, COLOR_TEXT, 60, 60, 0, -166,
    [](lv_event_t *event) {
        app_of(event)->setSettingsVisible(true);
    }, this);
    for (int i = 0; i < PomodoroClock::FOCUS_PER_CYCLE; ++i) {
        _dots[i] = create_panel(_controls, COLOR_BUTTON, LV_RADIUS_CIRCLE);
        lv_obj_set_size(_dots[i], 14, 14);
        lv_obj_align(_dots[i], LV_ALIGN_CENTER, (2 * i - PomodoroClock::FOCUS_PER_CYCLE + 1) * 14, 24);
    }
    _today_label = create_label(_controls, &font_puhui_basic_30_4, COLOR_MUTED, 0, 58);

    create_button(_controls, LV_SYMBOL_REFRESH, &lv_font_montserrat_24, COLOR_BUTTON, COLOR_TEXT, 68, 68, -100, 128,
    [](lv_event_t *event) {
        Pomodoro *app = app_of(event);
        app->_clock.restart();
        app->refresh();
    }, this);
    _play_button = create_button(_controls, LV_SYMBOL_PLAY, &lv_font_montserrat_32, COLOR_TEXT, COLOR_DARK_TEXT,
                                 92, 92, 0, 134, [](lv_event_t *event) {
        Pomodoro *app = app_of(event);
        if (app->_clock.running()) {
            app->_clock.pause();
        } else {
            app->_clock.start();
        }
        app->refresh();
    }, this);
    create_button(_controls, LV_SYMBOL_NEXT, &lv_font_montserrat_24, COLOR_BUTTON, COLOR_TEXT, 68, 68, 100, 128,
    [](lv_event_t *event) {
        Pomodoro *app = app_of(event);
        app->_clock.skip();
        app->refresh();
    }, this);
}

void Pomodoro::createSettings(lv_obj_t *screen)
{
    _settings = create_panel(screen, COLOR_BACKGROUND, 0);
    lv_obj_set_size(_settings, lv_pct(100), lv_pct(100));
    lv_obj_add_flag(_settings, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(create_label(_settings, &font_puhui_basic_30_4, COLOR_MUTED, 0, -172), "Minutos");

    static constexpr std::array<const char *, PomodoroClock::PHASES> NAMES = {"Foco", "Corto", "Largo"};
    for (int i = 0; i < PomodoroClock::PHASES; ++i) {
        const int y = -105 + i * 78;
        const uint32_t color = phase_color(static_cast<Phase>(i));
        lv_label_set_text(create_label(_settings, &font_puhui_basic_30_4, color, -138, y), NAMES[i]);
        _minute_labels[i] = create_label(_settings, &lv_font_montserrat_36, COLOR_TEXT, 72, y);
        for (const int direction : {-1, 1}) {
            // El botón lleva su fase y su sentido en los datos del objeto.
            lv_obj_t *button = create_button(_settings, direction < 0 ? LV_SYMBOL_MINUS : LV_SYMBOL_PLUS,
                                             &lv_font_montserrat_24, COLOR_BUTTON, COLOR_TEXT, 64, 64,
                                             72 + direction * 74, y, [](lv_event_t *event) {
                auto *target = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
                const int code = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(target)));
                app_of(event)->changeMinutes(static_cast<Phase>(code / 2), code % 2 == 0 ? -1 : 1);
            }, this);
            lv_obj_set_user_data(button, reinterpret_cast<void *>(static_cast<intptr_t>(i * 2 + (direction > 0))));
        }
    }
    create_button(_settings, "Listo", &font_puhui_basic_30_4, COLOR_TEXT, COLOR_DARK_TEXT, 170, 62, 0, 148,
    [](lv_event_t *event) {
        app_of(event)->setSettingsVisible(false);
    }, this);
    refreshSettings();
}

void Pomodoro::setSettingsVisible(bool visible)
{
    set_hidden(_settings, !visible);
    if (!visible && _settings_changed) {
        save();
        _settings_changed = false;
    }
    refresh();
}

void Pomodoro::changeMinutes(Phase phase, int direction)
{
    const int step = PomodoroClock::range(phase).step;
    _clock.setMinutes(phase, _clock.minutes(phase) + direction * step);
    _settings_changed = true;
    refreshSettings();
}

void Pomodoro::refreshSettings()
{
    for (int i = 0; i < PomodoroClock::PHASES; ++i) {
        lv_label_set_text_fmt(_minute_labels[i], "%d", _clock.minutes(static_cast<Phase>(i)));
    }
}

void Pomodoro::refresh()
{
    if (_arc == nullptr) {
        return;
    }
    const lv_color_t color = lv_color_hex(phase_color(_clock.phase()));
    const uint32_t seconds = (_clock.remainingMs() + 999) / 1000;
    _shown_second = seconds;
    char text[24];
    lv_snprintf(text, sizeof(text), "%02u:%02u", static_cast<unsigned>(seconds / 60), static_cast<unsigned>(seconds % 60));
    set_text(_time_label, text);
    set_text(_phase_label, phase_name(_clock.phase()));
    lv_obj_set_style_text_color(_phase_label, color, 0);
    lv_obj_set_style_arc_color(_arc, color, LV_PART_INDICATOR);
    lv_arc_set_value(_arc, static_cast<int>(static_cast<uint64_t>(_clock.remainingMs()) * ARC_STEPS / _clock.totalMs()));
    lv_snprintf(text, sizeof(text), "Hoy: %d", _today_count);
    set_text(_today_label, text);
    set_text(lv_obj_get_child(_play_button, 0), _clock.running() ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    lv_obj_set_style_bg_color(_play_button, color, 0);
    for (int i = 0; i < PomodoroClock::FOCUS_PER_CYCLE; ++i) {
        lv_obj_set_style_bg_color(_dots[i], i < _clock.cycleFocus() ? lv_color_hex(phase_color(Phase::Focus)) :
                                  lv_color_hex(COLOR_BUTTON), 0);
    }
}

// Con la cuenta andando y sin tocar la pantalla: solo la hora y el anillo, tenues y moviéndose un poco
// cada minuto, para no marcar el AMOLED.
void Pomodoro::setDimmed(bool dimmed)
{
    const int minute = static_cast<int>(_clock.remainingMs() / 60000);
    if (dimmed == _dimmed && (!dimmed || minute == _dimmed_minute)) {
        return;
    }
    if (dimmed != _dimmed) {
        _dimmed = dimmed;
        set_hidden(_controls, dimmed);
        lv_obj_set_style_text_opa(_time_label, dimmed ? LV_OPA_60 : LV_OPA_COVER, 0);
        lv_obj_set_style_text_opa(_phase_label, dimmed ? LV_OPA_60 : LV_OPA_COVER, 0);
        lv_obj_set_style_arc_opa(_arc, dimmed ? LV_OPA_40 : LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_set_style_arc_opa(_arc, dimmed ? LV_OPA_TRANSP : LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(lv_obj_get_screen(_arc), lv_color_hex(dimmed ? 0x000000 : COLOR_BACKGROUND), 0);
    }
    _dimmed_minute = minute;
    const int x = dimmed ? (minute % 5 - 2) * 8 : 0;
    const int y = dimmed ? (minute % 7 - 3) * 8 + 30 : 0;
    lv_obj_align(_time_label, LV_ALIGN_CENTER, x, -44 + y);
    lv_obj_align(_phase_label, LV_ALIGN_CENTER, x, -112 + y);
}

void Pomodoro::onTick()
{
    const uint32_t elapsed = lv_tick_elaps(_last_tick);
    _last_tick = lv_tick_get();
    const Phase phase = _clock.phase();
    if (_clock.advance(elapsed)) {
        onPhaseEnd(phase);
    }
    if (_notice != nullptr && lv_tick_elaps(_notice_tick) > NOTICE_DIM_AFTER_MS &&
            lv_display_get_inactive_time(nullptr) > NOTICE_DIM_AFTER_MS) {
        set_hidden(_notice_shade, false);
    }
    if (_arc == nullptr) {
        return;
    }
    if (lv_display_get_inactive_time(nullptr) < TICK_MS * 2) {
        _last_touch = _last_tick;
    }
    const bool settings_open = !lv_obj_has_flag(_settings, LV_OBJ_FLAG_HIDDEN);
    setDimmed(_clock.running() && !settings_open && lv_tick_elaps(_last_touch) > DIM_AFTER_MS);
    if (_clock.running() && (_clock.remainingMs() + 999) / 1000 != _shown_second) {
        refresh();
    }
}

void Pomodoro::onPhaseEnd(Phase finished)
{
    if (finished == Phase::Focus) {
        updateToday();
        ++_today_count;
        save();
    }
    _last_touch = _last_tick;
    refresh();
    showNotice(finished);
    chime::start();
    ESP_UTILS_LOGI("Phase %d finished, today=%d", static_cast<int>(finished), _today_count);
}

void Pomodoro::showNotice(Phase finished)
{
    closeNotice(false);
    const Phase next = _clock.phase();
    _notice = create_panel(lv_layer_top(), COLOR_BACKGROUND, 0);
    lv_obj_set_size(_notice, lv_pct(100), lv_pct(100));
    lv_obj_t *ring = create_panel(_notice, COLOR_BACKGROUND, LV_RADIUS_CIRCLE);
    lv_obj_set_size(ring, 448, 448);
    lv_obj_center(ring);
    lv_obj_set_style_border_color(ring, lv_color_hex(phase_color(next)), 0);
    lv_obj_set_style_border_width(ring, 14, 0);

    const bool was_focus = finished == Phase::Focus;
    lv_label_set_text(create_label(_notice, &font_puhui_basic_30_4, COLOR_TEXT, 0, -104),
                      was_focus ? "¡Buen trabajo!" : "Fin del descanso");
    lv_label_set_text_fmt(create_label(_notice, &font_puhui_basic_30_4, phase_color(next), 0, -50),
                          was_focus ? "Descansa %d min" : "Foco de %d min", _clock.minutes(next));
    create_button(_notice, "Empezar", &font_puhui_basic_30_4, phase_color(next), COLOR_DARK_TEXT, 220, 76, 0, 36,
    [](lv_event_t *event) {
        app_of(event)->closeNotice(true);
    }, this);
    create_button(_notice, "Después", &font_puhui_basic_30_4, COLOR_BUTTON, COLOR_TEXT, 180, 62, 0, 124,
    [](lv_event_t *event) {
        app_of(event)->closeNotice(false);
    }, this);

    // Si nadie lo atiende se oscurece, para no marcar el AMOLED. El primer toque solo lo enciende.
    _notice_shade = create_panel(_notice, 0x000000, 0);
    lv_obj_set_size(_notice_shade, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_opa(_notice_shade, LV_OPA_80, 0);
    lv_obj_add_flag(_notice_shade, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(_notice_shade, [](lv_event_t *event) {
        set_hidden(static_cast<lv_obj_t *>(lv_event_get_current_target(event)), true);
    }, LV_EVENT_RELEASED, nullptr);
    _notice_tick = lv_tick_get();
}

void Pomodoro::closeNotice(bool start_next)
{
    chime::stop();
    if (_notice != nullptr) {
        lv_obj_delete_async(_notice);    // se llama desde uno de sus botones
        _notice = nullptr;
        _notice_shade = nullptr;
    }
    if (start_next) {
        _clock.start();
    }
    refresh();
}

void Pomodoro::updateToday()
{
    const int date = current_date();
    if (date == 0 || date == _today_date) {
        return;
    }
    // Lo contado antes de conocer la hora se toma como de hoy.
    if (_today_date != 0) {
        _today_count = 0;
    }
    _today_date = date;
}

void Pomodoro::load()
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
        return;    // primera vez
    }
    for (int i = 0; i < PomodoroClock::PHASES; ++i) {
        uint8_t minutes = 0;
        if (nvs_get_u8(handle, NVS_KEYS[i], &minutes) == ESP_OK) {
            _clock.setMinutes(static_cast<Phase>(i), minutes);
        }
    }
    int32_t value = 0;
    if (nvs_get_i32(handle, "date", &value) == ESP_OK) {
        _today_date = value;
    }
    if (nvs_get_i32(handle, "count", &value) == ESP_OK) {
        _today_count = value;
    }
    nvs_close(handle);
}

void Pomodoro::save() const
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
        ESP_UTILS_LOGE("Open NVS failed");
        return;
    }
    bool ok = true;
    for (int i = 0; i < PomodoroClock::PHASES; ++i) {
        ok = nvs_set_u8(handle, NVS_KEYS[i], _clock.minutes(static_cast<Phase>(i))) == ESP_OK && ok;
    }
    ok = nvs_set_i32(handle, "date", _today_date) == ESP_OK && ok;
    ok = nvs_set_i32(handle, "count", _today_count) == ESP_OK && ok;
    if (!ok || nvs_commit(handle) != ESP_OK) {
        ESP_UTILS_LOGE("Save failed");
    }
    nvs_close(handle);
}

} // namespace esp_brookesia::apps
