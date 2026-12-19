#pragma once

#include "lvgl.h"
#include "systems/phone/esp_brookesia_phone_app.hpp"

namespace esp_brookesia::apps {

// TamaPoke es un firmware aparte (partición "tamapoke"). Este icono deja la nota de
// arranque (bootsel.h) y reinicia; un toque corto de PWR en TamaPoke vuelve al menú.
class TamaPokeLauncher : public systems::phone::App {
public:
    static TamaPokeLauncher *requestInstance(bool use_status_bar = false, bool use_navigation_bar = false);

protected:
    TamaPokeLauncher(bool use_status_bar, bool use_navigation_bar);

    bool init() override;
    bool run() override;
    bool back() override;
    bool close() override;

private:
    static TamaPokeLauncher *_instance;

    static bool isInstalled();
    static void onRestart(lv_timer_t *timer);

    lv_obj_t *_title = nullptr;
    lv_obj_t *_hint = nullptr;
    lv_timer_t *_restart_timer = nullptr;
};

} // namespace esp_brookesia::apps
