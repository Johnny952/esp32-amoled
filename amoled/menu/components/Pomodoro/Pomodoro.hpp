#pragma once

#include <array>

#include "PomodoroClock.hpp"
#include "lvgl.h"
#include "systems/phone/esp_brookesia_phone_app.hpp"

namespace esp_brookesia::apps {

// Pomodoro. La cuenta vive en la app instalada, no en su pantalla: sigue aunque se salga al menú.
class Pomodoro : public systems::phone::App {
public:
    static Pomodoro *requestInstance(bool use_status_bar = false, bool use_navigation_bar = false);

    bool running() const { return _clock.running(); }

protected:
    Pomodoro(bool use_status_bar, bool use_navigation_bar);

    bool init() override;
    bool run() override;
    bool back() override;
    bool close() override;

private:
    static Pomodoro *_instance;

    void createMain(lv_obj_t *screen);
    void createSettings(lv_obj_t *screen);
    void refresh();
    void refreshSettings();
    void setSettingsVisible(bool visible);
    void changeMinutes(PomodoroClock::Phase phase, int direction);
    void setDimmed(bool dimmed);
    void onTick();
    void onPhaseEnd(PomodoroClock::Phase finished);
    void showNotice(PomodoroClock::Phase finished);
    void closeNotice(bool start_next);
    void updateToday();
    void load();
    void save() const;

    PomodoroClock _clock;
    uint32_t _last_tick = 0;
    uint32_t _last_touch = 0;
    int _today_count = 0;
    int _today_date = 0;    // aaaammdd; 0 = la hora aún no se conocía
    bool _dimmed = false;
    int _dimmed_minute = 0;
    uint32_t _shown_second = 0;
    bool _settings_changed = false;

    // Pantalla; nullptr con la app cerrada.
    lv_obj_t *_arc = nullptr;
    lv_obj_t *_phase_label = nullptr;
    lv_obj_t *_time_label = nullptr;
    lv_obj_t *_today_label = nullptr;
    lv_obj_t *_controls = nullptr;
    lv_obj_t *_play_button = nullptr;
    std::array<lv_obj_t *, PomodoroClock::FOCUS_PER_CYCLE> _dots{};
    lv_obj_t *_settings = nullptr;
    std::array<lv_obj_t *, PomodoroClock::PHASES> _minute_labels{};

    lv_obj_t *_notice = nullptr;    // en la capa superior: se ve sobre cualquier app
    lv_obj_t *_notice_shade = nullptr;
    uint32_t _notice_tick = 0;
};

} // namespace esp_brookesia::apps
