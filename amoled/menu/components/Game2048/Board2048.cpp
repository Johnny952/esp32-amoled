#include "Board2048.hpp"

#include <algorithm>

namespace esp_brookesia::apps {

void Board2048::start(int size)
{
    _now = {};
    _now.size = static_cast<uint8_t>(std::clamp(size, MIN_SIZE, MAX_SIZE));
    _can_undo = false;
    spawn();
    spawn();
}

bool Board2048::restore(const Snapshot &snapshot)
{
    if (snapshot.version != Snapshot::VERSION || snapshot.size < MIN_SIZE || snapshot.size > MAX_SIZE) {
        return false;
    }
    const int count = snapshot.size * snapshot.size;
    // 2^(N*N+1) es la ficha más alta posible: un valor mayor son datos dañados.
    const auto invalid = [&](uint8_t exponent) {
        return exponent > std::min(count + 1, 31);
    };
    if (std::any_of(snapshot.cells.begin(), snapshot.cells.begin() + count, invalid) ||
            std::all_of(snapshot.cells.begin(), snapshot.cells.begin() + count, [](uint8_t e) { return e == 0; })) {
        return false;
    }
    _now = snapshot;
    _can_undo = false;
    return true;
}

int Board2048::spawn()
{
    std::array<uint8_t, MAX_CELLS> empty;
    int count = 0;
    for (int cell = 0; cell < cellCount(); ++cell) {
        if (_now.cells[cell] == 0) {
            empty[count++] = static_cast<uint8_t>(cell);
        }
    }
    if (count == 0) {
        return NO_CELL;
    }
    const int cell = empty[_random() % count];
    _now.cells[cell] = _random() % 10 == 0 ? 2 : 1;
    return cell;
}

bool Board2048::move(Direction direction, Move &result)
{
    const int n = _now.size;
    const Snapshot before = _now;
    bool moved = false;
    result = {};

    for (int line = 0; line < n; ++line) {
        // Recorre la línea desde el lado hacia el que se mueven las fichas.
        const auto cell_at = [&](int step) {
            switch (direction) {
            case Direction::Up:    return step * n + line;
            case Direction::Down:  return (n - 1 - step) * n + line;
            case Direction::Left:  return line * n + step;
            default:               return line * n + (n - 1 - step);
            }
        };
        int target = -1;
        bool target_merged = false;
        for (int step = 0; step < n; ++step) {
            const int from = cell_at(step);
            const uint8_t exponent = _now.cells[from];
            if (exponent == 0) {
                continue;
            }
            _now.cells[from] = 0;
            if (target >= 0 && !target_merged && _now.cells[cell_at(target)] == exponent) {
                const int to = cell_at(target);
                _now.cells[to] = exponent + 1;
                _now.score += 1U << (exponent + 1);
                result.merged[result.merged_count++] = static_cast<uint8_t>(to);
                target_merged = true;
            } else {
                ++target;
                target_merged = false;
                _now.cells[cell_at(target)] = exponent;
            }
            const int to = cell_at(target);
            moved = moved || to != from;
            result.motions[result.motion_count++] = {
                static_cast<uint8_t>(from), static_cast<uint8_t>(to), exponent
            };
        }
    }
    if (!moved) {
        return false;    // sin desplazamiento tampoco hubo combinaciones: el tablero queda igual
    }
    _previous = before;
    _can_undo = true;
    result.spawned = spawn();
    return true;
}

bool Board2048::canMove() const
{
    const int n = _now.size;
    for (int cell = 0; cell < cellCount(); ++cell) {
        const uint8_t exponent = _now.cells[cell];
        if (exponent == 0 || (cell % n < n - 1 && exponent == _now.cells[cell + 1]) ||
                (cell / n < n - 1 && exponent == _now.cells[cell + n])) {
            return true;
        }
    }
    return false;
}

bool Board2048::undo()
{
    if (!_can_undo) {
        return false;
    }
    const uint8_t celebrated = _now.celebrated;    // no volver a celebrar la misma meta
    _now = _previous;
    _now.celebrated = celebrated;
    _can_undo = false;
    return true;
}

uint8_t Board2048::highest() const
{
    return *std::max_element(_now.cells.begin(), _now.cells.begin() + cellCount());
}

} // namespace esp_brookesia::apps
