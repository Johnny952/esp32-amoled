#pragma once

#include <array>

#include "MazeWorld.hpp"
#include "lvgl.h"
#include "qmi8658.h"
#include "systems/phone/esp_brookesia_phone_app.hpp"

namespace esp_brookesia::apps {

// Laberinto circular: se inclina la placa para llevar la bola hasta el centro.
class Maze : public systems::phone::App {
public:
    static Maze *requestInstance(bool use_status_bar = false, bool use_navigation_bar = false);

protected:
    Maze(bool use_status_bar, bool use_navigation_bar);

    bool init() override;
    bool run() override;
    bool back() override;
    bool pause() override;
    bool resume() override;
    bool close() override;

private:
    enum class State : uint8_t { Ready, Playing, Falling, Paused, Finished };

    static Maze *_instance;

    void createUi();
    void drawMaze();
    void loadLevel(int level);
    void showPanel(State state);
    void onMainButton();
    void onSecondButton();
    void start();
    void onFrame();
    bool readTilt();
    void moveBall();
    void fall();
    void finish();
    void load();
    void save() const;

    MazeWorld _world;
    State _state = State::Ready;
    int _level = 1;
    int _unlocked = 1;
    std::array<uint16_t, MazeWorld::LEVELS> _best{};    // décimas de segundo; 0 = sin terminar
    uint32_t _elapsed_ms = 0;
    uint32_t _last_tick = 0;
    int _falls = 0;
    bool _record = false;

    qmi8658_dev_t _imu = {};
    bool _imu_ready = false;
    MazeWorld::Point _tilt;       // aceleración filtrada en el plano de la pantalla
    MazeWorld::Point _neutral;    // la de la postura con la que se empezó

    uint8_t *_canvas_buffer = nullptr;
    lv_obj_t *_canvas = nullptr;
    lv_obj_t *_ball = nullptr;
    lv_obj_t *_panel = nullptr;
    lv_obj_t *_title = nullptr;
    lv_obj_t *_detail = nullptr;
    lv_obj_t *_previous_button = nullptr;
    lv_obj_t *_next_button = nullptr;
    lv_obj_t *_main_button = nullptr;
    lv_obj_t *_second_button = nullptr;
    lv_timer_t *_timer = nullptr;
};

} // namespace esp_brookesia::apps
