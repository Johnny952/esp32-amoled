#include "PomodoroClock.hpp"

#include <algorithm>

namespace esp_brookesia::apps {

PomodoroClock::Range PomodoroClock::range(Phase phase)
{
    switch (phase) {
    case Phase::Focus:
        return {5, 90, 5};
    case Phase::ShortBreak:
        return {1, 30, 1};
    default:
        return {5, 60, 5};
    }
}

void PomodoroClock::setMinutes(Phase phase, int minutes)
{
    const Range limits = range(phase);
    _minutes[static_cast<int>(phase)] = std::clamp(minutes, limits.min, limits.max);
    if (phase == _phase && !started()) {
        restart();
    }
}

void PomodoroClock::enter(Phase phase)
{
    if (phase == Phase::Focus && _cycle_focus >= FOCUS_PER_CYCLE) {
        _cycle_focus = 0;
    }
    _phase = phase;
    restart();
}

void PomodoroClock::restart()
{
    _running = false;
    _elapsed_ms = 0;
    _total_ms = static_cast<uint32_t>(minutes(_phase)) * 60000;
}

void PomodoroClock::skip()
{
    enter(_phase == Phase::Focus ? Phase::ShortBreak : Phase::Focus);
}

bool PomodoroClock::advance(uint32_t elapsed_ms)
{
    if (!_running) {
        return false;
    }
    if (elapsed_ms < remainingMs()) {
        _elapsed_ms += elapsed_ms;
        return false;
    }
    if (_phase == Phase::Focus) {
        ++_cycle_focus;
        enter(_cycle_focus >= FOCUS_PER_CYCLE ? Phase::LongBreak : Phase::ShortBreak);
    } else {
        enter(Phase::Focus);
    }
    return true;
}

} // namespace esp_brookesia::apps
