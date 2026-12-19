#pragma once

#include <array>

#include "Board2048.hpp"
#include "lvgl.h"
#include "systems/phone/esp_brookesia_phone_app.hpp"

namespace esp_brookesia::apps {

// 2048 en tableros de 3x3 a 6x6, deslizando el dedo. Una partida y un récord por tamaño, en NVS.
class Game2048 : public systems::phone::App {
public:
    static Game2048 *requestInstance(bool use_status_bar = false, bool use_navigation_bar = false);

protected:
    Game2048(bool use_status_bar, bool use_navigation_bar);

    bool init() override;
    bool run() override;
    bool back() override;
    bool pause() override;
    bool close() override;

private:
    static constexpr int SIZES = Board2048::MAX_SIZE - Board2048::MIN_SIZE + 1;
    static constexpr int GOALS = 3;

    static Game2048 *_instance;

    // Menú de la partida
    void createMenu();
    void showMenu();
    void refreshMenu();
    void selectSize(int size);
    void selectGoal(int index);

    // Partida
    void createGame();
    void startGame(bool resume);
    void layoutBoard();
    void onTouch(lv_event_t *event);
    void play(Board2048::Direction direction);
    void undo();
    void stopAnimations();
    void drawTiles();
    void drawTile(int index, int cell, uint8_t exponent);
    void finishSlide();
    void refreshScore();
    void checkEnd();
    void showEnd(bool won);
    void onEndPrimary();

    lv_point_t cellPosition(int cell) const;
    uint8_t goalExponent() const;

    // Guardado
    bool loadGame(int size, Board2048::Snapshot &snapshot) const;
    void loadSettings();
    void saveSettings() const;
    void save();

    Board2048 _board;
    Board2048::Move _move;
    std::array<uint32_t, SIZES> _best{};
    int _size = 4;
    int _goal = 1;
    bool _dirty = false;        // hay jugadas sin guardar
    bool _ended_won = false;
    bool _swipe_ready = false;
    lv_point_t _touch_start{};
    int _tile_size = 0;
    int _gap = 0;

    lv_obj_t *_menu = nullptr;
    lv_obj_t *_best_label = nullptr;
    std::array<lv_obj_t *, SIZES> _size_buttons{};
    std::array<lv_obj_t *, GOALS> _goal_buttons{};
    lv_obj_t *_play_button = nullptr;
    lv_obj_t *_new_button = nullptr;

    lv_obj_t *_game = nullptr;
    lv_obj_t *_score_value = nullptr;
    lv_obj_t *_best_value = nullptr;
    lv_obj_t *_undo_button = nullptr;
    lv_obj_t *_board_panel = nullptr;
    std::array<lv_obj_t *, Board2048::MAX_CELLS> _slots{};
    std::array<lv_obj_t *, Board2048::MAX_CELLS> _tiles{};
    lv_obj_t *_end = nullptr;
    lv_obj_t *_end_title = nullptr;
    lv_obj_t *_end_primary = nullptr;

    lv_timer_t *_save_timer = nullptr;
};

} // namespace esp_brookesia::apps
