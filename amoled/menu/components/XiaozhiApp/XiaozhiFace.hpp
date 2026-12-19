/*
 * Cara de AIChats: dos ojos animados que muestran la emoción que envía el servidor.
 * Solo depende de LVGL (se puede compilar y dibujar en el PC). Usar con LVGL bloqueado.
 */
#pragma once

#include <cstdint>

#include "lvgl.h"

namespace esp_brookesia::apps {

class XiaozhiFace {
public:
    enum class Mode : uint8_t {
        Offline,     // sin conexión: apagados
        Idle,        // muestra la última emoción y vuelve a neutral
        Listening,
        Thinking,
        Speaking,
    };

    ~XiaozhiFace();

    /** Crea la cara como hija de parent, que debe tener fondo negro. */
    bool create(lv_obj_t *parent, int32_t width, int32_t height);
    void destroy();

    lv_obj_t *object() const { return _object; }

    void setMode(Mode mode);
    /** Nombre de la emoción de XiaoZhi ("happy", "sad"...). Las desconocidas son neutral. */
    void setEmotion(const char *emotion);
    /** Volumen de la voz que entra o sale, de 0 a 1. */
    void setLevel(float level);
    /** Altura del centro de los ojos dentro del objeto. */
    void setCenterY(int32_t y);

private:
    static constexpr int VALUE_COUNT = 17;

    struct Expression;
    struct Geometry;

    static const Expression EXPRESSIONS[];
    static const Expression &find(const char *name);

    void tick();
    void retarget();
    void draw(lv_layer_t *layer) const;
    lv_area_t bounds() const;

    lv_obj_t *_object = nullptr;
    lv_timer_t *_timer = nullptr;

    Mode _mode = Mode::Offline;
    const Expression *_emotion = nullptr;   // la pedida por el servidor
    const Expression *_active = nullptr;    // la que se está mostrando, según el modo
    int _extra = 0;                         // adorno visible; cambia con los ojos cerrados

    float _value[VALUE_COUNT] = {};
    float _target[VALUE_COUNT] = {};
    float _level = 0;
    float _level_target = 0;
    float _open = 1;
    uint32_t _now = 0;
    uint32_t _emotion_at = 0;
    uint32_t _idle_at = 0;
    uint32_t _blink_at = 0;
    uint32_t _blink_start = 0;
    uint32_t _gaze_at = 0;
    lv_area_t _drawn = {};
    uint32_t _signature = 0;
};

} // namespace esp_brookesia::apps
