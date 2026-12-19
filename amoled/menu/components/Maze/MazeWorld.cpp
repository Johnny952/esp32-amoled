#include "MazeWorld.hpp"

#include <algorithm>
#include <cmath>

namespace esp_brookesia::apps {

namespace {

constexpr float TURN = 6.28318531F;
constexpr float STEP_SECONDS = 0.004F;
constexpr float MAX_CATCH_UP = 0.1F;        // tras una pausa larga no se recupera el tiempo perdido
constexpr float PIXELS_PER_METER = 210.0F;
constexpr float DRAG = 1.1F;                // 1/s
constexpr float BOUNCE = 0.25F;
constexpr float MAX_SPEED = 420.0F;         // px/s: menos de 2 px por paso, no atraviesa paredes

float angle_of(MazeWorld::Point point)
{
    const float angle = atan2f(point.y, point.x);
    return angle < 0.0F ? angle + TURN : angle;
}

MazeWorld::Point polar(float radius, float angle)
{
    return {radius * cosf(angle), radius * sinf(angle)};
}

} // namespace

uint32_t MazeWorld::random(uint32_t limit)
{
    // xorshift32: el resultado no depende de la plataforma.
    _seed ^= _seed << 13;
    _seed ^= _seed >> 17;
    _seed ^= _seed << 5;
    return _seed % limit;
}

void MazeWorld::load(int level)
{
    level = std::clamp(level, 1, LEVELS);
    _seed = 0x9E3779B9U * static_cast<uint32_t>(level) + 7U;

    const int ring_count = level <= 2 ? 3 : level <= 6 ? 4 : level <= 14 ? 5 : 6;
    const float width = RADIUS / (ring_count + 0.8F);
    _ball_radius = std::min(13.0F, width * 0.27F);
    _hole_radius = _ball_radius + 2.0F;

    // Los anillos exteriores tienen el doble de celdas cuando estas se alargan demasiado.
    _rings.clear();
    int cells = 6;
    int first = 1;    // la celda 0 es el centro
    for (int i = 0; i < ring_count; ++i) {
        const float inner = width * (0.8F + i);
        if (i > 0 && TURN * (inner + width / 2) / cells > 2.2F * width) {
            cells *= 2;
        }
        _rings.push_back({inner, inner + width, first, cells});
        first += cells;
    }
    _open.assign(first, {});

    carve();
    measure();
    buildWalls();
    placeHoles(level);
    resetBall();
}

const MazeWorld::Ring &MazeWorld::ringOf(int cell) const
{
    return *std::find_if(_rings.begin(), _rings.end(), [cell](const Ring &ring) {
        return cell < ring.first + ring.cells;
    });
}

bool MazeWorld::isOpen(int a, int b) const
{
    return std::find(_open[a].begin(), _open[a].end(), b) != _open[a].end();
}

// Recorrido en profundidad: un único camino entre dos celdas cualesquiera.
void MazeWorld::carve()
{
    std::vector<std::vector<int>> adjacent(_open.size());
    const auto join = [&adjacent](int a, int b) {
        adjacent[a].push_back(b);
        adjacent[b].push_back(a);
    };
    for (size_t r = 0; r < _rings.size(); ++r) {
        const Ring &ring = _rings[r];
        for (int i = 0; i < ring.cells; ++i) {
            join(ring.first + i, ring.first + (i + 1) % ring.cells);
            join(ring.first + i, r == 0 ? 0 : _rings[r - 1].first + i * _rings[r - 1].cells / ring.cells);
        }
    }

    // Empieza en el borde y el centro solo se abre una vez: es la salida, no un cruce.
    std::vector<bool> visited(_open.size(), false);
    visited[0] = true;
    std::vector<int> path{_rings.back().first + static_cast<int>(random(_rings.back().cells))};
    visited[path.back()] = true;
    while (!path.empty()) {
        const int cell = path.back();
        std::vector<int> options;
        std::copy_if(adjacent[cell].begin(), adjacent[cell].end(), std::back_inserter(options), [&](int next) {
            return !visited[next];
        });
        if (options.empty()) {
            path.pop_back();
            continue;
        }
        const int next = options[random(options.size())];
        visited[next] = true;
        _open[cell].push_back(next);
        _open[next].push_back(cell);
        path.push_back(next);
    }
    const int exit = _rings.front().first + static_cast<int>(random(_rings.front().cells));
    _open[0].push_back(exit);
    _open[exit].push_back(0);
}

// Distancias desde el centro: la bola sale de la celda exterior más lejana.
void MazeWorld::measure()
{
    std::vector<int> distance(_open.size(), -1);
    _parent.assign(_open.size(), 0);
    std::vector<int> queue{0};
    distance[0] = 0;
    for (size_t i = 0; i < queue.size(); ++i) {
        for (const int next : _open[queue[i]]) {
            if (distance[next] < 0) {
                distance[next] = distance[queue[i]] + 1;
                _parent[next] = queue[i];
                queue.push_back(next);
            }
        }
    }
    _start = static_cast<int>(
        std::max_element(distance.begin() + _rings.back().first, distance.end()) - distance.begin()
    );
}

void MazeWorld::buildWalls()
{
    _arcs.clear();
    _spokes.clear();
    for (size_t r = 0; r < _rings.size(); ++r) {
        const Ring &ring = _rings[r];
        const float angle = TURN / ring.cells;
        for (int i = 0; i < ring.cells; ++i) {
            const int cell = ring.first + i;
            const int inner = r == 0 ? 0 : _rings[r - 1].first + i * _rings[r - 1].cells / ring.cells;
            if (!isOpen(cell, inner)) {
                // Une las paredes seguidas para dibujar y comprobar menos piezas.
                if (!_arcs.empty() && _arcs.back().radius == ring.inner && i > 0 &&
                        fabsf(_arcs.back().end - i * angle) < 0.001F) {
                    _arcs.back().end = (i + 1) * angle;
                } else {
                    _arcs.push_back({ring.inner, i * angle, (i + 1) * angle});
                }
            }
            if (!isOpen(cell, ring.first + (i + 1) % ring.cells)) {
                _spokes.push_back({polar(ring.inner, (i + 1) * angle), polar(ring.outer, (i + 1) * angle)});
            }
        }
    }
    _arcs.push_back({RADIUS, 0.0F, TURN});
}

// Solo en callejones sin salida: nunca tapan el camino.
void MazeWorld::placeHoles(int level)
{
    _holes.clear();
    std::vector<int> dead_ends;
    for (int cell = 1; cell < cellCount(); ++cell) {
        if (_open[cell].size() == 1 && cell != _start) {
            dead_ends.push_back(cell);
        }
    }
    size_t count = level < 3 ? 0 : 1 + level / 4;
    while (count > 0 && !dead_ends.empty()) {
        const size_t index = random(dead_ends.size());
        _holes.push_back(cellCenter(dead_ends[index]));
        dead_ends.erase(dead_ends.begin() + index);
        --count;
    }
}

MazeWorld::Point MazeWorld::cellCenter(int cell) const
{
    if (cell == 0) {
        return {};
    }
    const Ring &ring = ringOf(cell);
    return polar((ring.inner + ring.outer) / 2, (cell - ring.first + 0.5F) * TURN / ring.cells);
}

int MazeWorld::cellAt(Point point) const
{
    const float radius = hypotf(point.x, point.y);
    if (radius < _rings.front().inner) {
        return 0;
    }
    const auto ring = std::find_if(_rings.begin(), _rings.end() - 1, [radius](const Ring &item) {
        return radius < item.outer;
    });
    return ring->first + std::min(static_cast<int>(angle_of(point) / TURN * ring->cells), ring->cells - 1);
}

void MazeWorld::resetBall()
{
    _ball = start();
    _speed = {};
    _pending = 0.0F;
}

// Separa la bola de una pared y refleja la velocidad que llevaba hacia ella.
void MazeWorld::collide(Point nearest)
{
    const float dx = _ball.x - nearest.x;
    const float dy = _ball.y - nearest.y;
    const float distance = hypotf(dx, dy);
    const float limit = _ball_radius + WALL / 2;
    if (distance >= limit || distance < 0.001F) {
        return;
    }
    const float nx = dx / distance;
    const float ny = dy / distance;
    _ball.x = nearest.x + nx * limit;
    _ball.y = nearest.y + ny * limit;
    const float approach = _speed.x * nx + _speed.y * ny;
    if (approach < 0.0F) {
        _speed.x -= (1.0F + BOUNCE) * approach * nx;
        _speed.y -= (1.0F + BOUNCE) * approach * ny;
    }
}

MazeWorld::Event MazeWorld::step(float seconds, Point acceleration)
{
    _pending = std::min(_pending + seconds, MAX_CATCH_UP);
    while (_pending >= STEP_SECONDS) {
        _pending -= STEP_SECONDS;
        _speed.x += (acceleration.x * PIXELS_PER_METER - _speed.x * DRAG) * STEP_SECONDS;
        _speed.y += (acceleration.y * PIXELS_PER_METER - _speed.y * DRAG) * STEP_SECONDS;
        const float speed = hypotf(_speed.x, _speed.y);
        if (speed > MAX_SPEED) {
            _speed.x *= MAX_SPEED / speed;
            _speed.y *= MAX_SPEED / speed;
        }
        _ball.x += _speed.x * STEP_SECONDS;
        _ball.y += _speed.y * STEP_SECONDS;

        const float reach = _ball_radius + WALL;
        for (const Spoke &spoke : _spokes) {
            const float lx = spoke.outer.x - spoke.inner.x;
            const float ly = spoke.outer.y - spoke.inner.y;
            const float along = std::clamp(
                ((_ball.x - spoke.inner.x) * lx + (_ball.y - spoke.inner.y) * ly) / (lx * lx + ly * ly), 0.0F, 1.0F
            );
            collide({spoke.inner.x + along * lx, spoke.inner.y + along * ly});
        }
        for (const Arc &arc : _arcs) {
            if (fabsf(hypotf(_ball.x, _ball.y) - arc.radius) > reach) {
                continue;
            }
            float angle = angle_of(_ball);
            if (angle < arc.start || angle > arc.end) {
                // Fuera del arco: cuenta su extremo más cercano.
                const auto apart = [angle](float other) {
                    const float difference = fabsf(angle - other);
                    return std::min(difference, TURN - difference);
                };
                angle = apart(arc.start) < apart(arc.end) ? arc.start : arc.end;
            }
            collide(polar(arc.radius, angle));
        }

        if (hypotf(_ball.x, _ball.y) < goalRadius() - _ball_radius) {
            return Event::Finished;
        }
        for (const Point &hole : _holes) {
            if (hypotf(_ball.x - hole.x, _ball.y - hole.y) < _hole_radius * 0.8F) {
                return Event::Fell;
            }
        }
    }
    return Event::None;
}

} // namespace esp_brookesia::apps
