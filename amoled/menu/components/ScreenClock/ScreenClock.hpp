#pragma once

#include "ClockFace.hpp"
#include "lvgl.h"
#include "systems/phone/esp_brookesia_phone_app.hpp"

namespace esp_brookesia::apps {

// Reloj que cubre la pantalla cuando nadie usa la placa. El icono del menú lo abre y ajusta la espera.
class ScreenClock : public systems::phone::App {
public:
    enum class Place {
        Menu,    // sin app abierta: espera lo elegido
        App,     // espera más
        Busy,    // algo que se mira o se usa sin tocar: no aparece
    };
    using PlaceCallback = Place (*)();

    static ScreenClock *requestInstance(bool use_status_bar = false, bool use_navigation_bar = false);

    // Empieza a vigilar la inactividad. Llamar con el candado de LVGL tomado.
    bool startWatching(PlaceCallback place);

protected:
    ScreenClock(bool use_status_bar, bool use_navigation_bar);

    bool init() override;
    bool run() override;
    bool back() override;
    bool close() override;

private:
    static ScreenClock *_instance;

    void onTick();
    void setCoverVisible(bool visible);
    void setAppDimmed(bool dimmed);
    void nextDelay();
    void refreshDelay();
    uint32_t waitMs() const;    // 0 = no aparece
    void load();
    void save() const;

    PlaceCallback _place = nullptr;
    int _delay = 1;
    bool _delay_changed = false;

    lv_obj_t *_cover = nullptr;    // en la capa superior, debajo de los avisos
    ClockFace _cover_face;

    ClockFace _app_face;    // solo existe con la app abierta
    lv_obj_t *_delay_button = nullptr;
    bool _app_dimmed = false;
};

} // namespace esp_brookesia::apps
