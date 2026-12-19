#pragma once

#include <cstdint>
#include <vector>

// Laberinto circular y física de la bola. Sin dependencias de la placa ni de LVGL (ver test/).
// Coordenadas en píxeles con el centro en (0, 0), x a la derecha e y hacia abajo.
namespace esp_brookesia::apps {

class MazeWorld {
public:
    static constexpr int LEVELS = 50;
    static constexpr float RADIUS = 226.0F;
    static constexpr float WALL = 5.0F;

    struct Point {
        float x = 0.0F;
        float y = 0.0F;
    };
    struct Arc {         // pared sobre un anillo
        float radius;
        float start;     // radianes, start < end
        float end;
    };
    struct Spoke {       // pared radial
        Point inner;
        Point outer;
    };
    enum class Event : uint8_t { None, Fell, Finished };

    // El mismo nivel genera siempre el mismo laberinto.
    void load(int level);
    void resetBall();

    // Avanza la simulación. La aceleración es la del plano de la pantalla, en m/s².
    Event step(float seconds, Point acceleration);

    const std::vector<Arc> &arcs() const { return _arcs; }
    const std::vector<Spoke> &spokes() const { return _spokes; }
    const std::vector<Point> &holes() const { return _holes; }
    Point ball() const { return _ball; }
    Point start() const { return cellCenter(_start); }
    float ballRadius() const { return _ball_radius; }
    float holeRadius() const { return _hole_radius; }
    float goalRadius() const { return _rings.front().inner; }

    // Para las pruebas y el jugador automático.
    int cellCount() const { return static_cast<int>(_open.size()); }
    int cellAt(Point point) const;                 // 0 = centro
    Point cellCenter(int cell) const;
    const std::vector<int> &openNeighbors(int cell) const { return _open[cell]; }
    int startCell() const { return _start; }
    int nextTowardsGoal(int cell) const { return _parent[cell]; }

private:
    struct Ring {
        float inner;
        float outer;
        int first;    // índice de su primera celda
        int cells;
    };

    uint32_t random(uint32_t limit);
    const Ring &ringOf(int cell) const;
    bool isOpen(int a, int b) const;
    void carve();
    void measure();
    void buildWalls();
    void placeHoles(int level);
    void collide(Point nearest);

    uint32_t _seed = 1;
    std::vector<Ring> _rings;
    std::vector<std::vector<int>> _open;    // pasos abiertos de cada celda
    std::vector<int> _parent;               // vecino que acerca al centro
    std::vector<Arc> _arcs;
    std::vector<Spoke> _spokes;
    std::vector<Point> _holes;
    int _start = 0;
    float _ball_radius = 10.0F;
    float _hole_radius = 12.0F;
    Point _ball;
    Point _speed;
    float _pending = 0.0F;
};

} // namespace esp_brookesia::apps
