#pragma once

#include "lvgl.h"

namespace esp_brookesia::apps {

// Esfera con hora, fecha y batería. Se mueve un poco cada minuto para no marcar el AMOLED.
class ClockFace {
public:
    void create(lv_obj_t *parent);
    void update();
    void setDimmed(bool dimmed);
    void forget() { _time = nullptr; }    // su pantalla se borró
    bool exists() const { return _time != nullptr; }

private:
    lv_obj_t *_time = nullptr;
    lv_obj_t *_date = nullptr;
    lv_obj_t *_battery = nullptr;
    lv_obj_t *_seconds = nullptr;
};

} // namespace esp_brookesia::apps
