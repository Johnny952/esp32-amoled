// g++ -std=c++20 -O1 -fsanitize=address,undefined -I.. test_maze.cpp ../MazeWorld.cpp -o /tmp/t && /tmp/t
#include "MazeWorld.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

using esp_brookesia::apps::MazeWorld;
using Event = MazeWorld::Event;

#define CHECK(x) do { if (!(x)) { printf("FALLA linea %d, nivel %d: %s\n", __LINE__, level, #x); exit(1); } } while (0)

static bool open(const MazeWorld &w, int a, int b)
{
    const auto &n = w.openNeighbors(a);
    return a == b || std::find(n.begin(), n.end(), b) != n.end();
}

int main()
{
    for (int level = 1; level <= MazeWorld::LEVELS; ++level) {
        MazeWorld w; w.load(level);

        // Árbol: todas las celdas alcanzables y sin ciclos.
        std::set<int> seen{0}; std::vector<int> queue{0}; size_t links = 0;
        for (size_t i = 0; i < queue.size(); ++i) for (int n : w.openNeighbors(queue[i])) { ++links; if (seen.insert(n).second) queue.push_back(n); }
        CHECK((int)seen.size() == w.cellCount()); CHECK(links == 2 * (seen.size() - 1));
        for (int c = 0; c < w.cellCount(); ++c) CHECK(w.cellAt(w.cellCenter(c)) == c);

        // Los agujeros no están en el camino.
        int steps = 0;
        for (int c = w.startCell(); c != 0; c = w.nextTowardsGoal(c), ++steps)
            for (auto h : w.holes()) CHECK(w.cellAt(h) != c);

        MazeWorld again; again.load(level); CHECK(again.startCell() == w.startCell() && again.spokes().size() == w.spokes().size());

        // Jugador automático: inclina hacia el centro de cada celda del camino, con freno.
        int goal = w.startCell();
        float time = 0; auto last = w.ball(); Event e = Event::None;
        while (time < 240 && e == Event::None) {
            const int cell = w.cellAt(w.ball());
            const auto b = w.ball();
            auto target = w.cellCenter(goal);
            if (goal != 0 && hypotf(target.x - b.x, target.y - b.y) < 8) target = w.cellCenter(goal = w.nextTowardsGoal(goal));
            const float dt = 0.016F, vx = (b.x - last.x) / dt, vy = (b.y - last.y) / dt; last = b;
            float ax = (target.x - b.x) * 0.06F - vx * 0.012F, ay = (target.y - b.y) * 0.06F - vy * 0.012F;
            const float a = hypotf(ax, ay); if (a > 2) { ax *= 2 / a; ay *= 2 / a; }
            e = w.step(dt, {ax, ay}); time += dt;
            CHECK(open(w, cell, w.cellAt(w.ball())));
        }
        CHECK(e == Event::Finished);

        // Sacudidas violentas: nunca atraviesa una pared ni sale del círculo.
        srand(level); w.resetBall(); int falls = 0;
        MazeWorld::Point push{};
        for (int i = 0; i < 40000; ++i) {
            if (i % 12 == 0) push = {rand() % 400 / 10.0F - 20, rand() % 400 / 10.0F - 20};
            const int cell = w.cellAt(w.ball());
            // paso a paso, para comparar celdas contiguas
            const Event r = w.step(0.004F, push);
            CHECK(std::isfinite(w.ball().x) && hypotf(w.ball().x, w.ball().y) <= MazeWorld::RADIUS - w.ballRadius() - 1);
            CHECK(open(w, cell, w.cellAt(w.ball())));
            if (r != Event::None) { falls += r == Event::Fell; w.resetBall(); }
        }
        printf("nivel %2d: %3d celdas, camino %2d, agujeros %2zu, arcos %2zu, radios %2zu, bola %.1f, auto %.1f s, caidas %d\n", level, w.cellCount(), steps, w.holes().size(), w.arcs().size(), w.spokes().size(), w.ballRadius(), time, falls);
    }
    puts("OK");
}
