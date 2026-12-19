#include "PhoneWifiPage.hpp"
#include "../Settings.hpp"
#include "SettingsUI.hpp"

#include <cstdio>
#include <cstring>

// Los textos evitan tildes y eñes: las fuentes Montserrat de LVGL solo traen ASCII.

namespace esp_brookesia::apps {

using wifi_portal::State;

PhoneWifiPage *PhoneWifiPage::_instance = nullptr;

PhoneWifiPage *PhoneWifiPage::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new PhoneWifiPage(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

PhoneWifiPage::PhoneWifiPage(bool use_status_bar, bool use_navigation_bar)
    : App("WiFi por celular", nullptr, true, use_status_bar, use_navigation_bar)
{
}

bool PhoneWifiPage::run()
{
    lv_obj_clean(lv_scr_act());
    _page = settings_ui::create_page(lv_scr_act());
    settings_ui::create_header(_page, "Por celular", [](lv_event_t *) {
        lv_async_call([](void *) {
            Settings::requestInstance()->showRootPage();
        }, nullptr);
    });

    lv_obj_update_layout(_page);
    const int32_t top = settings_ui::get_header_top(_page) + settings_ui::PAGE_HEADER_HEIGHT + 8;
    const int32_t height = lv_obj_get_height(_page) - top - 24;

    lv_obj_t *column = lv_obj_create(_page);
    lv_obj_remove_style_all(column);
    lv_obj_set_size(column, lv_obj_get_width(_page) * 70 / 100, height);
    lv_obj_align(column, LV_ALIGN_TOP_MID, 0, top);
    lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(column, 6, LV_PART_MAIN);

    _qr = lv_qrcode_create(column);
    lv_qrcode_set_size(_qr, LV_CLAMP(130, height - 110, 190));
    lv_qrcode_set_dark_color(_qr, lv_color_black());
    lv_qrcode_set_light_color(_qr, lv_color_white());
    lv_obj_set_style_border_color(_qr, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_width(_qr, 8, LV_PART_MAIN);
    lv_obj_add_flag(_qr, LV_OBJ_FLAG_HIDDEN);

    _icon = lv_label_create(column);
    lv_obj_set_style_text_font(_icon, &lv_font_montserrat_44, LV_PART_MAIN);
    lv_obj_set_style_text_color(_icon, lv_color_hex(settings_ui::COLOR_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_pad_ver(_icon, 20, LV_PART_MAIN);

    auto make_label = [column](const lv_font_t *font, uint32_t color) {
        lv_obj_t *label = lv_label_create(column);
        lv_obj_set_width(label, lv_pct(100));
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
        lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
        return label;
    };
    _title = make_label(&lv_font_montserrat_20, settings_ui::COLOR_PRIMARY_TEXT);
    _detail = make_label(&lv_font_montserrat_18, settings_ui::COLOR_SECONDARY_TEXT);

    _retry = lv_button_create(column);
    lv_obj_set_size(_retry, 200, 52);
    lv_obj_set_style_bg_color(_retry, lv_color_hex(settings_ui::COLOR_SURFACE_PRESSED), LV_PART_MAIN);
    lv_obj_t *retry_label = lv_label_create(_retry);
    lv_label_set_text(retry_label, "Abrir de nuevo");
    lv_obj_set_style_text_font(retry_label, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_center(retry_label);
    lv_obj_add_flag(_retry, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(_retry, [](lv_event_t *e) {
        static_cast<PhoneWifiPage *>(lv_event_get_user_data(e))->_start_pending = true;
    }, LV_EVENT_CLICKED, this);

    _start_pending = true;
    _shown_state = -1;
    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<PhoneWifiPage *>(lv_timer_get_user_data(timer))->refresh();
    }, 250, this);
    refresh();
    return true;
}

void PhoneWifiPage::showQr(const char *text)
{
    lv_qrcode_update(_qr, text, strlen(text));
    lv_obj_remove_flag(_qr, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_icon, LV_OBJ_FLAG_HIDDEN);
}

void PhoneWifiPage::refresh()
{
    // start() falla mientras el portal anterior termina de cerrarse: se reintenta.
    if (_start_pending && wifi_portal::start() != ESP_ERR_INVALID_STATE) {
        _start_pending = false;
        _shown_state = -1;
    }
    const wifi_portal::Info info = wifi_portal::get_info();
    const State state = _start_pending ? State::STARTING : info.state;
    if (static_cast<int>(state) == _shown_state) {
        return;
    }
    _shown_state = static_cast<int>(state);

    const bool can_retry = state == State::TIMED_OUT || state == State::ERROR || state == State::OFF;
    lv_obj_set_flag(_retry, LV_OBJ_FLAG_HIDDEN, !can_retry);
    lv_obj_add_flag(_qr, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(_icon, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(_icon, LV_SYMBOL_WIFI);
    lv_label_set_text(_detail, "");

    char text[96];
    switch (state) {
    case State::STARTING:
        lv_label_set_text(_title, "Preparando...");
        break;
    case State::WAITING_PHONE:
        // El nombre y la clave los genera el portal sin caracteres que requieran escape.
        snprintf(text, sizeof(text), "WIFI:T:WPA;S:%s;P:%s;;", info.ap_ssid, info.ap_password);
        showQr(text);
        lv_label_set_text(_title, "Escanea con tu celular");
        lv_label_set_text_fmt(_detail, "Red: %s\nClave: %s", info.ap_ssid, info.ap_password);
        break;
    case State::PHONE_JOINED:
        showQr("http://192.168.4.1");
        lv_label_set_text(_title, "Elige tu red en el celular");
        lv_label_set_text(_detail, "Si no se abre, escanea\no entra a 192.168.4.1");
        break;
    case State::CONNECTING:
        lv_label_set_text(_title, "Conectando...");
        lv_label_set_text(_detail, info.sta_ssid);
        break;
    case State::CONNECTED:
        lv_label_set_text(_icon, LV_SYMBOL_OK);
        lv_label_set_text(_title, "Conectado");
        lv_label_set_text_fmt(_detail, "%s\n%s", info.sta_ssid, info.ip);
        break;
    case State::FAILED:
        lv_label_set_text(_icon, LV_SYMBOL_WARNING);
        lv_label_set_text(_title, info.error);
        lv_label_set_text(_detail, "Intenta de nuevo desde\nla pagina del celular");
        break;
    case State::TIMED_OUT:
        lv_label_set_text(_title, "Cerrado por inactividad");
        break;
    case State::ERROR:
        lv_label_set_text(_icon, LV_SYMBOL_WARNING);
        lv_label_set_text(_title, info.error);
        break;
    case State::OFF:
        lv_label_set_text(_title, "Configuracion cerrada");
        break;
    }
}

bool PhoneWifiPage::back()
{
    Settings::requestInstance()->showRootPage();
    return true;
}

bool PhoneWifiPage::close()
{
    wifi_portal::stop();
    if (_timer != nullptr) {
        lv_timer_delete(_timer);
        _timer = nullptr;
    }
    if (_page != nullptr) {
        lv_obj_delete(_page);
        _page = nullptr;
    }
    return true;
}

} // namespace esp_brookesia::apps
