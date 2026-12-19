#pragma once

#include <array>
#include <cstdint>

namespace esp_brookesia::apps {

// Cuenta de foco y descansos, sin pantalla ni hardware: se prueba en el PC.
class PomodoroClock {
public:
    enum class Phase : uint8_t { Focus, ShortBreak, LongBreak };

    static constexpr int PHASES = 3;
    static constexpr int FOCUS_PER_CYCLE = 4;    // focos hasta el descanso largo

    struct Range {
        int min;
        int max;
        int step;
    };
    static Range range(Phase phase);

    int minutes(Phase phase) const { return _minutes[static_cast<int>(phase)]; }
    // Una fase ya empezada termina con la duración que tenía.
    void setMinutes(Phase phase, int minutes);

    Phase phase() const { return _phase; }
    bool running() const { return _running; }
    bool started() const { return _elapsed_ms > 0 || _running; }
    int cycleFocus() const { return _cycle_focus; }    // focos terminados del ciclo, de 0 a 4
    uint32_t totalMs() const { return _total_ms; }
    uint32_t remainingMs() const { return _total_ms - _elapsed_ms; }

    void start() { _running = true; }
    void pause() { _running = false; }
    void restart();    // vuelve al inicio de la fase, detenida
    void skip();       // pasa a la fase siguiente, detenida; un foco saltado no cuenta
    // Avanza el tiempo. Devuelve true cuando la fase termina: queda lista la siguiente, detenida.
    bool advance(uint32_t elapsed_ms);

private:
    void enter(Phase phase);

    std::array<int, PHASES> _minutes{25, 5, 15};
    Phase _phase = Phase::Focus;
    bool _running = false;
    int _cycle_focus = 0;
    uint32_t _total_ms = 25 * 60000;
    uint32_t _elapsed_ms = 0;
};

} // namespace esp_brookesia::apps
