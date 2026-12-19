// g++ -std=c++20 -fsanitize=address,undefined -I.. test_board.cpp ../Board2048.cpp -o /tmp/t && /tmp/t
#include "Board2048.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

using esp_brookesia::apps::Board2048;
using D = Board2048::Direction;

static int checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { printf("FALLA linea %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static uint32_t seed = 1;
static uint32_t rnd() { seed = seed * 1664525 + 1013904223; return seed >> 8; }

static Board2048 board(int n, std::initializer_list<int> cells)
{
    Board2048::Snapshot s;
    s.size = n;
    int i = 0;
    for (int c : cells) s.cells[i++] = c;
    Board2048 b(rnd);
    CHECK(b.restore(s));
    return b;
}

// Compara ignorando la ficha nueva.
static bool is(const Board2048 &b, const Board2048::Move &m, std::initializer_list<int> cells)
{
    int i = 0;
    for (int c : cells) {
        if ((i == m.spawned ? 0 : b.at(i)) != c) return false;
        ++i;
    }
    return true;
}

int main()
{
    Board2048::Move m;
    { auto b = board(4, {1,1,1,1, 2,1,1,0, 1,0,0,1, 3,2,1,0});
      CHECK(b.move(D::Left, m)); CHECK(is(b, m, {2,2,0,0, 2,2,0,0, 2,0,0,0, 3,2,1,0}));
      CHECK(b.score() == 4 + 4 + 4 + 4); CHECK(m.merged_count == 4); CHECK(m.motion_count == 12);
      CHECK(b.undo()); CHECK(b.score() == 0); CHECK(b.at(0) == 1 && b.at(3) == 1); CHECK(!b.undo()); }
    { auto b = board(3, {1,1,1, 0,0,0, 0,0,0});    // se combina primero el lado hacia el que va
      CHECK(b.move(D::Right, m)); CHECK(is(b, m, {0,1,2, 0,0,0, 0,0,0})); }
    { auto b = board(3, {1,0,0, 1,0,0, 2,0,0});    // una ficha recién combinada no se combina otra vez
      CHECK(b.move(D::Down, m)); CHECK(is(b, m, {0,0,0, 2,0,0, 2,0,0})); }
    { auto b = board(3, {0,0,0, 1,0,0, 1,0,0});
      CHECK(b.move(D::Up, m)); CHECK(is(b, m, {2,0,0, 0,0,0, 0,0,0})); }
    { auto b = board(3, {1,2,1, 0,0,0, 0,0,0});    // jugada sin efecto
      CHECK(!b.move(D::Left, m)); CHECK(!b.move(D::Up, m)); CHECK(!b.canUndo()); CHECK(b.score() == 0);
      CHECK(is(b, m, {1,2,1, 0,0,0, 0,0,0})); }
    { auto b = board(3, {1,2,1, 2,1,2, 1,2,1}); CHECK(!b.canMove()); }
    { auto b = board(3, {1,2,1, 2,1,2, 1,2,2}); CHECK(b.canMove()); }
    { auto b = board(3, {1,2,1, 2,1,2, 1,2,0}); CHECK(b.canMove()); }
    { auto b = board(3, {10,10,0, 0,0,0, 0,0,0}); CHECK(!b.reached(11)); CHECK(b.move(D::Left, m));
      CHECK(b.reached(11)); CHECK(!b.reached(12)); b.celebrate(11); CHECK(!b.reached(11)); CHECK(b.undo()); CHECK(b.move(D::Left, m)); CHECK(!b.reached(11)); }
    { Board2048 b(rnd); Board2048::Snapshot s; CHECK(!b.restore(s)); s.size = 4; CHECK(!b.restore(s));
      s.cells[0] = 1; CHECK(b.restore(s)); s.cells[1] = 40; CHECK(!b.restore(s)); s.cells[1] = 0; s.version = 9; CHECK(!b.restore(s)); }

    // Partidas al azar: la suma solo crece por la ficha nueva y los movimientos explican el tablero.
    for (int n = 3; n <= 6; ++n) for (int game = 0; game < 300; ++game) {
        Board2048 b(rnd); b.start(n);
        auto sum = [&] { uint64_t t = 0; for (int i = 0; i < b.cellCount(); ++i) if (b.at(i)) t += 1ULL << b.at(i); return t; };
        CHECK(sum() >= 4 && sum() <= 8);
        while (b.canMove()) {
            const uint64_t before = sum(); const auto old = b.snapshot();
            if (!b.move(static_cast<D>(rnd() % 4), m)) { CHECK(!memcmp(&old, &b.snapshot(), sizeof old)); continue; }
            CHECK(m.spawned >= 0); CHECK(sum() - before == 1ULL << b.at(m.spawned));
            uint64_t landed[36] = {}; int origins = 0;
            for (int i = 0; i < m.motion_count; ++i) { landed[m.motions[i].to] += 1ULL << m.motions[i].exponent; origins += old.cells[m.motions[i].from] == m.motions[i].exponent; }
            CHECK(origins == m.motion_count);
            for (int i = 0; i < b.cellCount(); ++i) if (i != m.spawned) CHECK(landed[i] == (b.at(i) ? 1ULL << b.at(i) : 0));
        }
        for (int d = 0; d < 4; ++d) CHECK(!b.move(static_cast<D>(d), m));
    }
    printf("OK: %d comprobaciones\n", checks);
}
