#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Reglas del 2048 en un tablero NxN. Sin dependencias de la placa ni de LVGL (ver test/).
namespace esp_brookesia::apps {

class Board2048 {
public:
    static constexpr int MIN_SIZE = 3;
    static constexpr int MAX_SIZE = 6;
    static constexpr int MAX_CELLS = MAX_SIZE * MAX_SIZE;
    static constexpr int NO_CELL = -1;

    enum class Direction : uint8_t { Up, Down, Left, Right };

    using Random = uint32_t (*)();
    using Cells = std::array<uint8_t, MAX_CELLS>;    // exponente (1 = "2"); 0 = vacía; fila * N + columna

    struct Motion {
        uint8_t from;
        uint8_t to;
        uint8_t exponent;    // antes de combinarse
    };

    // Lo que hay que animar tras una jugada.
    struct Move {
        std::array<Motion, MAX_CELLS> motions;
        int motion_count = 0;
        std::array<uint8_t, MAX_CELLS / 2> merged;
        int merged_count = 0;
        int spawned = NO_CELL;
    };

    // Se guarda tal cual en NVS: si cambia, subir VERSION.
    struct Snapshot {
        static constexpr uint8_t VERSION = 1;
        uint8_t version = VERSION;
        uint8_t size = 0;
        uint8_t celebrated = 0;    // mayor meta ya celebrada (exponente)
        uint8_t reserved = 0;
        uint32_t score = 0;
        Cells cells{};
    };

    explicit Board2048(Random random) : _random(random) {}

    void start(int size);
    bool restore(const Snapshot &snapshot);    // false si los datos no son válidos
    const Snapshot &snapshot() const { return _now; }

    // Devuelve false (y no cambia nada) si la jugada no mueve ninguna ficha.
    bool move(Direction direction, Move &result);
    bool canMove() const;
    bool canUndo() const { return _can_undo; }
    bool undo();

    int size() const { return _now.size; }
    int cellCount() const { return _now.size * _now.size; }
    uint8_t at(int cell) const { return _now.cells[cell]; }
    uint32_t score() const { return _now.score; }
    uint8_t highest() const;

    bool reached(uint8_t goal) const { return _now.celebrated < goal && highest() >= goal; }
    void celebrate(uint8_t goal) { _now.celebrated = goal; }

private:
    int spawn();

    Random _random;
    Snapshot _now;
    Snapshot _previous;
    bool _can_undo = false;
};

} // namespace esp_brookesia::apps
