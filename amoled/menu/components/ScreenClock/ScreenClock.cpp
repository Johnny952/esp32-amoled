#include "ScreenClock.hpp"

#include <algorithm>
#include <array>

#include "esp_brookesia.hpp"
#include "esp_lib_utils.h"
#include "nvs.h"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:Clock"

LV_IMG_DECLARE(img_app_clock);
LV_FONT_DECLARE(font_puhui_basic_30_4);

namespace esp_brookesia::apps {

namespace {

constexpr char APP_NAME[] = "Reloj";
constexpr char NVS_NAMESPACE[] = "clock";
constexpr uint32_t TICK_MS = 500;
constexpr uint32_t APP_DIM_AFTER_MS = 10000;
constexpr uint32_t MIN_WAIT_IN_APP_MS = 5 * 60000;
constexpr uint32_t COLOR_BUTTON = 0x2E3470;
constexpr uint32_t COLOR_TEXT = 0xF4F1FF;

struct Delay {
    uint32_t ms;
    const char *text;
};
constexpr std::array<Delay, 4> DELAYS = {{
    {30000, "Auto: 30 s"}, {60000, "Auto: 1 min"}, {5 * 60000, "Auto: 5 min"}, {0, "Auto: nunca"}
}};

bool is_touching()
{
    for (lv_indev_t *indev = lv_indev_get_next(nullptr); indev != nullptr; indev = lv_indev_get_next(indev)) {
        if (lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED) {
            return true;
        }
    }
    return false;
}

void set_hidden(lv_obj_t *object, bool hidden)
{
    if (hidden) {
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
}

} // namespace

ScreenClock *ScreenClock::_instance = nullptr;

ScreenClock *ScreenClock::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new ScreenClock(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

ScreenClock::ScreenClock(bool use_status_bar, bool use_navigation_bar)
    : App(APP_NAME, &img_app_clock, true, use_status_bar, use_navigation_bar)
{
}

bool ScreenClock::init()
{
    load();
    return true;
}

bool ScreenClock::startWatching(PlaceCallback place)
{
    _place = place;
    _cover = lv_obj_create(lv_layer_top());
    ESP_UTILS_CHECK_NULL_RETURN(_cover, false, "Create cover failed");
    lv_obj_remove_style_all(_cover);
    lv_obj_set_size(_cover, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(_cover, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(_cover, LV_OPA_COVER, 0);
    lv_obj_remove_flag(_cover, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(_cover, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_to_index(_cover, 0);    // los avisos, como el del Pomodoro, quedan encima
    _cover_face.create(_cover);
    _cover_face.setDimmed(true);
    // Al soltar, y no al tocar: así ese toque no llega a lo que hay debajo.
    lv_obj_add_event_cb(_cover, [](lv_event_t *event) {
        static_cast<ScreenClock *>(lv_event_get_user_data(event))->setCoverVisible(false);
    }, LV_EVENT_RELEASED, this);

    // Fuera de run(): Brookesia borra al cerrar la app los temporizadores creados ahí.
    lv_timer_t *timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<ScreenClock *>(lv_timer_get_user_data(timer))->onTick();
    }, TICK_MS, this);
    ESP_UTILS_CHECK_NULL_RETURN(timer, false, "Create timer failed");
    return true;
}

bool ScreenClock::run()
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    _app_face.create(screen);
    _app_dimmed = false;

    _delay_button = lv_obj_create(screen);
    lv_obj_remove_style_all(_delay_button);
    lv_obj_set_size(_delay_button, 210, 60);
    lv_obj_align(_delay_button, LV_ALIGN_CENTER, 0, 160);
    lv_obj_set_style_radius(_delay_button, 30, 0);
    lv_obj_set_style_bg_color(_delay_button, lv_color_hex(COLOR_BUTTON), 0);
    lv_obj_set_style_bg_opa(_delay_button, LV_OPA_COVER, 0);
    lv_obj_set_style_opa(_delay_button, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_t *label = lv_label_create(_delay_button);
    lv_obj_set_style_text_font(label, &font_puhui_basic_30_4, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_center(label);
    lv_obj_add_event_cb(_delay_button, [](lv_event_t *event) {
        static_cast<ScreenClock *>(lv_event_get_user_data(event))->nextDelay();
    }, LV_EVENT_CLICKED, this);
    refreshDelay();
    return true;
}

bool ScreenClock::back()
{
    return notifyCoreClosed();
}

bool ScreenClock::close()
{
    _app_face.forget();
    _delay_button = nullptr;
    if (_delay_changed) {
        save();
        _delay_changed = false;
    }
    return true;
}

uint32_t ScreenClock::waitMs() const
{
    const uint32_t chosen = DELAYS[_delay].ms;
    switch (_place()) {
    case Place::Menu:
        return chosen;
    case Place::App:
        return chosen == 0 ? 0 : std::max(chosen, MIN_WAIT_IN_APP_MS);
    default:
        return 0;
    }
}

void ScreenClock::onTick()
{
    const uint32_t inactive = lv_display_get_inactive_time(nullptr);
    if (_app_face.exists()) {
        _app_face.update();
        setAppDimmed(inactive > APP_DIM_AFTER_MS);
    }
    const bool visible = !lv_obj_has_flag(_cover, LV_OBJ_FLAG_HIDDEN);
    if (!visible) {
        const uint32_t wait = waitMs();
        if (wait != 0 && inactive > wait) {
            setCoverVisible(true);
        }
        return;
    }
    // También se quita si se tocó un aviso que estaba encima.
    if (inactive < APP_DIM_AFTER_MS && !is_touching()) {
        setCoverVisible(false);
        return;
    }
    _cover_face.update();
}

void ScreenClock::setCoverVisible(bool visible)
{
    if (visible) {
        _cover_face.update();
    }
    set_hidden(_cover, !visible);
}

void ScreenClock::setAppDimmed(bool dimmed)
{
    if (dimmed == _app_dimmed) {
        return;
    }
    _app_dimmed = dimmed;
    _app_face.setDimmed(dimmed);
    set_hidden(_delay_button, dimmed);
}

void ScreenClock::nextDelay()
{
    _delay = (_delay + 1) % static_cast<int>(DELAYS.size());
    _delay_changed = true;
    refreshDelay();
}

void ScreenClock::refreshDelay()
{
    lv_label_set_text(lv_obj_get_child(_delay_button, 0), DELAYS[_delay].text);
}

void ScreenClock::load()
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) {
        return;    // primera vez
    }
    uint8_t value = 0;
    if (nvs_get_u8(handle, "delay", &value) == ESP_OK && value < DELAYS.size()) {
        _delay = value;
    }
    nvs_close(handle);
}

void ScreenClock::save() const
{
    nvs_handle_t handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
        ESP_UTILS_LOGE("Open NVS failed");
        return;
    }
    if (nvs_set_u8(handle, "delay", _delay) != ESP_OK || nvs_commit(handle) != ESP_OK) {
        ESP_UTILS_LOGE("Save failed");
    }
    nvs_close(handle);
}

} // namespace esp_brookesia::apps
