// g++ -std=c++20 -fsanitize=address,undefined -I.. test_clock.cpp ../PomodoroClock.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstdlib>

#include "PomodoroClock.hpp"

using Clock = esp_brookesia::apps::PomodoroClock;
using Phase = Clock::Phase;

#define CHECK(x) do { if (!(x)) { printf("FALLA %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static int run_phase(Clock &clock)
{
    clock.start();
    int elapsed = 0;
    while (!clock.advance(200)) {
        elapsed += 200;
        CHECK(elapsed < 100 * 60000);
    }
    CHECK(!clock.running() && !clock.started());
    return elapsed + 200;
}

int main()
{
    Clock clock;
    for (int cycle = 0; cycle < 3; ++cycle) {
        for (int i = 1; i <= 4; ++i) {
            CHECK(clock.phase() == Phase::Focus && clock.cycleFocus() == i - 1);
            CHECK(run_phase(clock) == 25 * 60000);
            CHECK(clock.cycleFocus() == i);
            CHECK(clock.phase() == (i == 4 ? Phase::LongBreak : Phase::ShortBreak));
            CHECK(run_phase(clock) == (i == 4 ? 15 : 5) * 60000);
        }
    }
    // Detenido no avanza; en pausa conserva lo que queda.
    CHECK(!clock.advance(99999999) && clock.remainingMs() == 25 * 60000);
    clock.start();
    clock.advance(60000);
    clock.pause();
    CHECK(!clock.advance(60000) && clock.remainingMs() == 24 * 60000);
    // Cambiar la duración no altera una fase empezada, pero sí la próxima.
    clock.setMinutes(Phase::Focus, 50);
    CHECK(clock.remainingMs() == 24 * 60000);
    clock.restart();
    CHECK(clock.remainingMs() == 50 * 60000 && !clock.running());
    clock.setMinutes(Phase::Focus, 1000);
    CHECK(clock.minutes(Phase::Focus) == 90 && clock.remainingMs() == 90 * 60000);
    clock.setMinutes(Phase::ShortBreak, 0);
    CHECK(clock.minutes(Phase::ShortBreak) == 1);
    // Saltar no cuenta el foco.
    clock.start();
    clock.skip();
    CHECK(clock.phase() == Phase::ShortBreak && clock.cycleFocus() == 0 && !clock.running());
    clock.skip();
    CHECK(clock.phase() == Phase::Focus);
    // Un atraso enorme termina una sola fase.
    clock.start();
    CHECK(clock.advance(4000000000U) && clock.phase() == Phase::ShortBreak);
    // Saltar el descanso largo empieza un ciclo nuevo.
    Clock other;
    for (int i = 0; i < 4; ++i) {
        run_phase(other);
        other.skip();
    }
    CHECK(other.phase() == Phase::Focus && other.cycleFocus() == 0);
    puts("OK");
}
