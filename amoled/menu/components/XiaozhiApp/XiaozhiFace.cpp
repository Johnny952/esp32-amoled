#include "XiaozhiFace.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace esp_brookesia::apps {

namespace {

constexpr uint32_t FRAME_MS = 40;
constexpr uint32_t BLINK_MS = 200;
constexpr uint32_t EMOTION_HOLD_MS = 6000;   // en reposo, cuánto dura la última emoción
constexpr uint32_t SLEEPY_AFTER_MS = 60000;
constexpr float EYE_DISTANCE = 78;           // del centro de la cara al centro de cada ojo

constexpr uint32_t CYAN = 0x35D6FF;
constexpr uint32_t RED = 0xFF5A4F;
constexpr uint32_t BLUE = 0x5B9BFF;
constexpr uint32_t PINK = 0xFF6F91;
constexpr uint32_t YELLOW = 0xFFC857;
constexpr uint32_t GRAY = 0x4A5560;

enum Extra { NONE, HEARTS, TEAR, TEARS, GLASSES, BLUSH, ZZZ };

// Índices de los valores que se animan.
enum { LW, LH, LTOP_IN, LTOP_OUT, LSMILE, RW, RH, RTOP_IN, RTOP_OUT, RSMILE, RADIUS, GAZE_X, GAZE_Y, RED_C, GREEN_C, BLUE_C, CENTER_Y };

float random_between(float low, float high)
{
    return low + (high - low) * static_cast<float>(lv_rand(0, 1000)) / 1000.0f;
}

void fill(lv_layer_t *layer, float x1, float y1, float x2, float y2, float radius, lv_color_t color)
{
    lv_area_t area = {
        static_cast<int32_t>(lroundf(x1)), static_cast<int32_t>(lroundf(y1)),
        static_cast<int32_t>(lroundf(x2)) - 1, static_cast<int32_t>(lroundf(y2)) - 1
    };
    if (area.x2 < area.x1 || area.y2 < area.y1) {
        return;
    }
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = static_cast<int32_t>(radius);
    lv_draw_rect(layer, &dsc, &area);
}

void triangle(lv_layer_t *layer, float x1, float y1, float x2, float y2, float x3, float y3, lv_color_t color)
{
    lv_draw_triangle_dsc_t dsc;
    lv_draw_triangle_dsc_init(&dsc);
    dsc.color = color;
    dsc.opa = LV_OPA_COVER;
    dsc.p[0] = {static_cast<lv_value_precise_t>(x1), static_cast<lv_value_precise_t>(y1)};
    dsc.p[1] = {static_cast<lv_value_precise_t>(x2), static_cast<lv_value_precise_t>(y2)};
    dsc.p[2] = {static_cast<lv_value_precise_t>(x3), static_cast<lv_value_precise_t>(y3)};
    lv_draw_triangle(layer, &dsc);
}

void circle(lv_layer_t *layer, float x, float y, float radius, lv_color_t color)
{
    fill(layer, x - radius, y - radius, x + radius, y + radius, LV_RADIUS_CIRCLE, color);
}

void heart(lv_layer_t *layer, float x, float y, float size, float open, lv_color_t color)
{
    const float r = size * 0.28f;
    const float h = size * open;
    if (open < 0.35f) {
        fill(layer, x - size / 2, y - 4, x + size / 2, y + 4, 4, color);
        return;
    }
    circle(layer, x - r * 0.88f, y - h * 0.18f, r, color);
    circle(layer, x + r * 0.88f, y - h * 0.18f, r, color);
    triangle(layer, x - r * 1.72f, y - h * 0.02f, x + r * 1.72f, y - h * 0.02f, x, y + h * 0.48f, color);
    fill(layer, x - r * 0.9f, y - h * 0.2f, x + r * 0.9f, y + h * 0.02f, 0, color);
}

} // namespace

struct XiaozhiFace::Expression {
    const char *name;
    // Ancho, alto, párpado superior por dentro y por fuera, y curva de sonrisa (fracciones del alto).
    float left[5];
    float right[5];
    float radius;
    float gaze_x;
    float gaze_y;
    uint32_t color;
    int extra;
};

const XiaozhiFace::Expression XiaozhiFace::EXPRESSIONS[] = {
    {"neutral",     {88, 112, 0, 0, 0},          {88, 112, 0, 0, 0},          38, 0, 0, CYAN, NONE},
    {"happy",       {96, 100, 0, 0, .52f},       {96, 100, 0, 0, .52f},       44, 0, -4, CYAN, NONE},
    {"laughing",    {104, 92, 0, 0, .66f},       {104, 92, 0, 0, .66f},       44, 0, -8, YELLOW, NONE},
    {"funny",       {104, 92, 0, 0, .62f},       {88, 112, 0, 0, 0},          42, 0, -4, YELLOW, NONE},
    {"sad",         {86, 100, 0, .42f, 0},       {86, 100, 0, .42f, 0},       36, 0, 12, BLUE, TEAR},
    {"angry",       {92, 98, .48f, .06f, 0},     {92, 98, .48f, .06f, 0},     30, 0, 4, RED, NONE},
    {"crying",      {92, 78, .10f, .52f, 0},     {92, 78, .10f, .52f, 0},     34, 0, 4, BLUE, TEARS},
    {"loving",      {112, 112, 0, 0, 0},         {112, 112, 0, 0, 0},         40, 0, 0, PINK, HEARTS},
    {"embarrassed", {72, 84, 0, .12f, 0},        {72, 84, 0, .12f, 0},        34, 14, 12, CYAN, BLUSH},
    {"surprised",   {104, 132, 0, 0, 0},         {104, 132, 0, 0, 0},         52, 0, -6, CYAN, NONE},
    {"shocked",     {116, 140, 0, 0, 0},         {116, 140, 0, 0, 0},         58, 0, -6, YELLOW, NONE},
    {"thinking",    {86, 92, .06f, .06f, 0},     {86, 70, .22f, .10f, 0},     34, 20, -18, CYAN, NONE},
    {"winking",     {88, 112, 0, 0, 0},          {98, 70, 0, 0, .74f},        38, 0, 0, CYAN, NONE},
    {"cool",        {126, 74, 0, 0, 0},          {126, 74, 0, 0, 0},          26, 0, 0, CYAN, GLASSES},
    {"relaxed",     {98, 74, 0, 0, .72f},        {98, 74, 0, 0, .72f},        36, 0, 6, CYAN, NONE},
    {"delicious",   {100, 96, 0, 0, .58f},       {100, 96, 0, 0, .58f},       44, 0, -2, YELLOW, BLUSH},
    {"kissy",       {88, 108, 0, 0, 0},          {98, 70, 0, 0, .74f},        38, 0, 0, PINK, BLUSH},
    {"confident",   {92, 92, .34f, .34f, 0},     {92, 92, .16f, .16f, 0},     32, 12, 0, CYAN, NONE},
    {"sleepy",      {92, 84, .58f, .64f, 0},     {92, 84, .58f, .64f, 0},     30, 0, 14, 0x2F9DBD, ZZZ},
    {"silly",       {108, 128, 0, 0, 0},         {70, 70, 0, 0, 0},           50, 0, 0, YELLOW, NONE},
    {"confused",    {90, 114, 0, 0, 0},          {82, 76, .30f, .05f, 0},     34, -12, -4, CYAN, NONE},
    // Propias del dispositivo; el servidor no las envía.
    {"_listening",  {98, 122, 0, 0, 0},          {98, 122, 0, 0, 0},          42, 0, -2, 0x4DF0C8, NONE},
    {"_offline",    {88, 50, .30f, .34f, 0},     {88, 50, .30f, .34f, 0},     22, 0, 8, GRAY, NONE},
};

const XiaozhiFace::Expression &XiaozhiFace::find(const char *name)
{
    for (const Expression &expression : EXPRESSIONS) {
        if (name && strcmp(expression.name, name) == 0) {
            return expression;
        }
    }
    return EXPRESSIONS[0];
}

XiaozhiFace::~XiaozhiFace()
{
    destroy();
}

bool XiaozhiFace::create(lv_obj_t *parent, int32_t width, int32_t height)
{
    destroy();
    _object = lv_obj_create(parent);
    if (!_object) {
        return false;
    }
    lv_obj_remove_style_all(_object);
    lv_obj_set_size(_object, width, height);
    lv_obj_remove_flag(_object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(_object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(_object, [](lv_event_t *event) {
        static_cast<XiaozhiFace *>(lv_event_get_user_data(event))->draw(lv_event_get_layer(event));
    }, LV_EVENT_DRAW_MAIN, this);

    _now = lv_tick_get();
    _emotion = &EXPRESSIONS[0];
    _active = nullptr;
    _mode = Mode::Offline;
    _emotion_at = _idle_at = _now;
    _blink_start = 0;
    _blink_at = _now + 2000;
    _gaze_at = _now + 2500;
    _open = 1;
    _level = _level_target = 0;
    _signature = 0;
    _drawn = {0, 0, -1, -1};
    _target[CENTER_Y] = height / 2.0f;
    retarget();
    std::copy(std::begin(_target), std::end(_target), std::begin(_value));
    _extra = _active->extra;

    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<XiaozhiFace *>(lv_timer_get_user_data(timer))->tick();
    }, FRAME_MS, this);
    return _timer != nullptr;
}

void XiaozhiFace::destroy()
{
    if (_timer) {
        lv_timer_delete(_timer);
        _timer = nullptr;
    }
    if (_object) {
        lv_obj_delete(_object);
        _object = nullptr;
    }
}

void XiaozhiFace::setMode(Mode mode)
{
    if (!_object || mode == _mode) {
        return;
    }
    _mode = mode;
    _emotion_at = _idle_at = lv_tick_get();
    retarget();
}

void XiaozhiFace::setEmotion(const char *emotion)
{
    const Expression &wanted = find(emotion);
    if (!_object || &wanted == _emotion) {
        return;
    }
    _emotion = &wanted;
    _emotion_at = lv_tick_get();
    retarget();
}

void XiaozhiFace::setLevel(float level)
{
    _level_target = std::clamp(level, 0.0f, 1.0f);
}

void XiaozhiFace::setCenterY(int32_t y)
{
    _target[CENTER_Y] = y;
}

void XiaozhiFace::retarget()
{
    const Expression *wanted = _emotion;
    switch (_mode) {
    case Mode::Offline:
        wanted = &find("_offline");
        break;
    case Mode::Listening:
        wanted = &find("_listening");
        break;
    case Mode::Thinking:
        wanted = &find("thinking");
        break;
    case Mode::Idle:
        if (_now - _idle_at > SLEEPY_AFTER_MS && _now >= _idle_at) {
            wanted = &find("sleepy");
        } else if (_now - _emotion_at > EMOTION_HOLD_MS && _now >= _emotion_at) {
            wanted = &EXPRESSIONS[0];
        }
        break;
    case Mode::Speaking:
        break;
    }
    if (wanted == _active) {
        return;
    }
    // Se parpadea al cambiar de adorno para que no aparezca de golpe.
    if (_active && wanted->extra != _extra && _blink_start == 0) {
        _blink_start = _now ? _now : 1;
    }
    _active = wanted;
    for (int i = 0; i < 5; ++i) {
        _target[LW + i] = wanted->left[i];
        _target[RW + i] = wanted->right[i];
    }
    _target[RADIUS] = wanted->radius;
    _target[GAZE_X] = wanted->gaze_x;
    _target[GAZE_Y] = wanted->gaze_y;
    _target[RED_C] = (wanted->color >> 16) & 0xFF;
    _target[GREEN_C] = (wanted->color >> 8) & 0xFF;
    _target[BLUE_C] = wanted->color & 0xFF;
    _gaze_at = _now + 2000;
}

void XiaozhiFace::tick()
{
    if (!_object || !lv_obj_is_visible(_object)) {
        return;
    }
    _now = lv_tick_get();
    retarget();

    // Mirada: pequeños saltos alrededor de la posición de la emoción.
    if (_now >= _gaze_at) {
        const bool wander = _mode == Mode::Idle || _mode == Mode::Thinking;
        const bool home = !wander || lv_rand(0, 2) == 0;
        _target[GAZE_X] = home ? _active->gaze_x :
                          _mode == Mode::Thinking ? (_target[GAZE_X] > 0 ? -20 : 20) : random_between(-22, 22);
        _target[GAZE_Y] = home || _mode == Mode::Thinking ? _active->gaze_y : random_between(-8, 8);
        _gaze_at = _now + static_cast<uint32_t>(_mode == Mode::Thinking ? 900 : random_between(1400, 4200));
    }

    for (int i = 0; i < VALUE_COUNT; ++i) {
        const float difference = _target[i] - _value[i];
        _value[i] = fabsf(difference) < 0.01f ? _target[i] : _value[i] + difference * 0.34f;
    }
    _level += (_level_target - _level) * (_level_target > _level ? 0.6f : 0.25f);

    if (_blink_start == 0 && _now >= _blink_at) {
        _blink_start = _now ? _now : 1;
    }
    _open = 1;
    if (_blink_start != 0) {
        const float phase = static_cast<float>(_now - _blink_start) / BLINK_MS;
        if (phase >= 1) {
            _blink_start = 0;
            _blink_at = _now + static_cast<uint32_t>(random_between(2200, 5500));
            _extra = _active->extra;
        } else {
            _open = std::max(0.08f, fabsf(phase * 2 - 1));
            if (phase >= 0.5f) {
                _extra = _active->extra;
            }
        }
    } else {
        _extra = _active->extra;
    }

    // Solo se redibuja si algo cambió, y solo la zona de los ojos.
    uint32_t signature = 2166136261u;
    auto mix = [&signature](int value) {
        signature = (signature ^ static_cast<uint32_t>(value)) * 16777619u;
    };
    for (int i = 0; i < VALUE_COUNT; ++i) {
        const bool fraction = (i >= LTOP_IN && i <= LSMILE) || (i >= RTOP_IN && i <= RSMILE);
        mix(static_cast<int>(lroundf(_value[i] * (fraction ? 100 : i >= RED_C && i <= BLUE_C ? 0.25f : 1))));
    }
    mix(static_cast<int>(lroundf(_open * 50)));
    mix(static_cast<int>(lroundf(_level * 30)));
    mix(_extra);
    if (_extra == TEAR || _extra == TEARS || _extra == ZZZ) {
        mix(static_cast<int>(_now / (FRAME_MS * 2)));
    }
    if (signature == _signature) {
        return;
    }
    if (_signature == 0) {
        lv_obj_invalidate(_object);   // primer cuadro: borra lo que se dibujó al crearla
    }
    _signature = signature;
    const lv_area_t area = bounds();
    if (_drawn.x2 >= _drawn.x1) {
        lv_obj_invalidate_area(_object, &_drawn);
    }
    lv_obj_invalidate_area(_object, &area);
    _drawn = area;
}

lv_area_t XiaozhiFace::bounds() const
{
    lv_area_t face;
    lv_obj_get_coords(_object, &face);
    const float cx = (face.x1 + face.x2 + 1) / 2.0f + _value[GAZE_X];
    const float cy = face.y1 + _value[CENTER_Y] + _value[GAZE_Y];
    const float half_height = std::max(_value[LH], _value[RH]) * 0.62f + 6;
    const bool below = _extra == TEAR || _extra == TEARS || _extra == BLUSH;
    const float above = _extra == ZZZ ? 46 : 0;
    return {
        static_cast<int32_t>(cx - EYE_DISTANCE - _value[LW] * 0.55f - 16),
        static_cast<int32_t>(cy - half_height - above),
        static_cast<int32_t>(cx + EYE_DISTANCE + _value[RW] * 0.55f + (_extra == ZZZ ? 56 : 16)),
        static_cast<int32_t>(cy + half_height + (below ? 52 : 4)),
    };
}

void XiaozhiFace::draw(lv_layer_t *layer) const
{
    lv_area_t face;
    lv_obj_get_coords(_object, &face);
    const float cx = (face.x1 + face.x2 + 1) / 2.0f + _value[GAZE_X];
    const float cy = face.y1 + _value[CENTER_Y] + _value[GAZE_Y];
    const lv_color_t black = lv_color_black();
    const lv_color_t color = lv_color_make(
        static_cast<uint8_t>(_value[RED_C]), static_cast<uint8_t>(_value[GREEN_C]), static_cast<uint8_t>(_value[BLUE_C])
    );
    const lv_color_t pink = lv_color_hex(0x9C3D55);

    // La voz estira los ojos a lo alto y los estrecha un poco.
    const float stretch = 1 + _level * 0.16f;
    for (int side = -1; side <= 1; side += 2) {
        const float *eye = &_value[side < 0 ? LW : RW];
        const float width = eye[0] * (1 - _level * 0.05f);
        const float full = eye[1] * stretch;
        const float height = std::max(8.0f, full * _open);
        const float x = cx + side * EYE_DISTANCE;
        const float left = x - width / 2;
        const float right = x + width / 2;
        const float top = cy - height / 2;
        const float bottom = cy + height / 2;

        if (_extra == HEARTS) {
            heart(layer, x, cy, width * stretch, _open, color);
        } else {
            fill(layer, left, top, right, bottom, std::min(_value[RADIUS], height / 2), color);
            const float inner = eye[2] * height;
            const float outer = eye[3] * height;
            if (inner > 1 || outer > 1) {
                const float cut_left = top + (side < 0 ? outer : inner);
                const float cut_right = top + (side < 0 ? inner : outer);
                const float level = std::min(cut_left, cut_right);
                fill(layer, left - 3, top - 3, right + 3, level + 1, 0, black);
                if (fabsf(cut_left - cut_right) > 1) {
                    triangle(layer, left - 3, level, right + 3, level,
                             cut_left > cut_right ? left - 3 : right + 3, std::max(cut_left, cut_right), black);
                }
            }
            if (eye[4] > 0.02f && _open > 0.3f) {
                const float radius = width * 0.62f;
                circle(layer, x, bottom - eye[4] * height + radius, radius, black);
            }
        }

        if (_extra == GLASSES) {
            // Brillo del cristal.
            triangle(layer, left + width * .22f, bottom - 14, left + width * .44f, top + 14, left + width * .34f, bottom - 14, lv_color_white());
            triangle(layer, left + width * .34f, bottom - 14, left + width * .44f, top + 14, left + width * .56f, top + 14, lv_color_white());
        } else if (_extra == BLUSH) {
            fill(layer, x - 26 + side * 14, cy + eye[1] * .5f + 14, x + 26 + side * 14, cy + eye[1] * .5f + 34, 10, pink);
        }
        if (_extra == TEARS || (_extra == TEAR && side > 0)) {
            const float phase = static_cast<float>((_now + (side > 0 ? 600 : 0)) % 1200) / 1200;
            const float drop = 5 + 5 * std::min(1.0f, phase * 3);
            const float y = cy + eye[1] * .5f - 4 + phase * 42;
            circle(layer, x + side * 18, y, drop, lv_color_hex(0xBFE6FF));
            triangle(layer, x + side * 18 - drop * .8f, y - drop * .5f, x + side * 18 + drop * .8f, y - drop * .5f,
                     x + side * 18, y - drop * 2, lv_color_hex(0xBFE6FF));
        }
    }

    if (_extra == GLASSES) {
        fill(layer, cx - EYE_DISTANCE, cy - _value[LH] / 2 * stretch, cx + EYE_DISTANCE, cy - _value[LH] / 2 * stretch + 14, 4, color);
    } else if (_extra == ZZZ) {
        const lv_font_t *const fonts[] = {&lv_font_montserrat_20, &lv_font_montserrat_28, &lv_font_montserrat_36};
        const int visible = (_now / 700) % 4;
        for (int i = 0; i < visible; ++i) {
            lv_draw_label_dsc_t dsc;
            lv_draw_label_dsc_init(&dsc);
            dsc.font = fonts[i];
            dsc.color = color;
            dsc.text = "z";
            const int32_t x = static_cast<int32_t>(cx + EYE_DISTANCE + 22 + i * 22);
            const int32_t y = static_cast<int32_t>(cy - 46 - i * 24);
            const lv_area_t area = {x, y, x + 40, y + 44};
            lv_draw_label(layer, &dsc, &area);
        }
    }
}

} // namespace esp_brookesia::apps
