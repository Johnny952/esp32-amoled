#pragma once

#include "esp_brookesia.hpp"
#include "lvgl.h"
#include "wifi_portal.hpp"

namespace esp_brookesia::apps {

/** Muestra el QR de la red temporal y el resultado de la configuración hecha desde el celular. */
class PhoneWifiPage : public systems::phone::App {
public:
    static PhoneWifiPage *requestInstance(bool use_status_bar = false, bool use_navigation_bar = false);

    PhoneWifiPage(bool use_status_bar, bool use_navigation_bar);

    bool run() override;
    bool back() override;
    bool close() override;

private:
    void refresh();
    void showQr(const char *text);

    static PhoneWifiPage *_instance;
    lv_obj_t *_page = nullptr;
    lv_obj_t *_qr = nullptr;
    lv_obj_t *_icon = nullptr;
    lv_obj_t *_title = nullptr;
    lv_obj_t *_detail = nullptr;
    lv_obj_t *_retry = nullptr;
    lv_timer_t *_timer = nullptr;
    bool _start_pending = false;
    int _shown_state = -1;
};

} // namespace esp_brookesia::apps
