#pragma once

#include "esp_brookesia.hpp"
#include "lvgl.h"

namespace esp_brookesia::apps {

/** Enseña, prueba y borra la frase que activa AIChats. */
class WakePhrasePage : public systems::phone::App {
public:
    static WakePhrasePage *requestInstance(bool use_status_bar = false, bool use_navigation_bar = false);

    WakePhrasePage(bool use_status_bar, bool use_navigation_bar);

    bool run() override;
    bool back() override;
    bool close() override;

private:
    enum class View { Home, Learning, Testing };

    lv_obj_t *makeButton(int32_t width, int32_t x, int32_t y, lv_event_cb_t callback);
    void showView(View view);
    void refresh();
    void refreshHome();
    void refreshLearning();
    void refreshTesting();
    void onMainButton();
    void onDeleteButton();

    static WakePhrasePage *_instance;
    lv_obj_t *_page = nullptr;
    lv_obj_t *_section = nullptr;
    lv_obj_t *_prompt = nullptr;
    lv_obj_t *_hint = nullptr;
    lv_obj_t *_level = nullptr;
    lv_obj_t *_sensitivity[3] = {};
    lv_obj_t *_main = nullptr;
    lv_obj_t *_again = nullptr;
    lv_obj_t *_delete = nullptr;
    lv_timer_t *_timer = nullptr;
    View _view = View::Home;
    bool _has_phrase = false;
    bool _confirm_delete = false;
    int _shown = -1;
};

} // namespace esp_brookesia::apps
