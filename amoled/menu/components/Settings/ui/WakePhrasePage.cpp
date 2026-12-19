#include "WakePhrasePage.hpp"
#include "../Settings.hpp"
#include "SettingsUI.hpp"
#include "VoiceRecorder.hpp"
#include "WakePhrase.hpp"

#include <iterator>

// A diferencia de Montserrat, esta fuente trae tildes, eñes y signos de apertura.
LV_FONT_DECLARE(font_puhui_basic_30_4);

namespace esp_brookesia::apps {

namespace {

using State = VoiceRecorder::State;

constexpr int PHRASES = 8;
constexpr int OTHERS = 8;

constexpr VoiceRecorder::Step STEPS[] = {
    {"Di tu frase", true}, {"Di tu frase", true}, {"Di tu frase", true},
    {"Di tu frase", true}, {"Di tu frase", true}, {"Di tu frase", true},
    {"Di tu frase a dos metros", true, 350}, {"Di tu frase a dos metros", true, 350},
    {"Di: \"oye weón\"", false}, {"Di: \"oye weón\"", false}, {"Di: \"oye\"", false}, {"Di: \"oye, ven\"", false},
    {"Di: \"¿qué hora es?\"", false}, {"Di: \"pásame la sal\"", false},
    {"Di: \"hasta mañana\"", false}, {"Di: \"quiero agua\"", false},
};
static_assert(std::size(STEPS) == PHRASES + OTHERS);

constexpr const char *SENSITIVITY_NAMES[] = {"Baja", "Media", "Alta"};
static_assert(std::size(SENSITIVITY_NAMES) == wake_phrase::SENSITIVITY_LEVELS);

constexpr uint32_t COLOR_MAIN = 0x0098D8;
constexpr uint32_t COLOR_GOOD = 0x4DF0C8;
constexpr uint32_t COLOR_WARNING = 0xFFC857;
constexpr uint32_t COLOR_DANGER = 0xC0392B;

void set_button(lv_obj_t *button, const char *text, uint32_t color)
{
    lv_label_set_text(lv_obj_get_child(button, 0), text);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_HIDDEN);
}

void set_text(lv_obj_t *label, const char *text, uint32_t color)
{
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
}

} // namespace

WakePhrasePage *WakePhrasePage::_instance = nullptr;

WakePhrasePage *WakePhrasePage::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new WakePhrasePage(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

WakePhrasePage::WakePhrasePage(bool use_status_bar, bool use_navigation_bar)
    : App("Frase de voz", nullptr, true, use_status_bar, use_navigation_bar)
{
}

lv_obj_t *WakePhrasePage::makeButton(int32_t width, int32_t x, int32_t y, lv_event_cb_t callback)
{
    lv_obj_t *button = lv_button_create(_page);
    lv_obj_set_size(button, width, 52);
    lv_obj_align(button, LV_ALIGN_TOP_MID, x, y);
    lv_obj_set_style_radius(button, 26, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(button, 4, LV_PART_MAIN);
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_22, LV_PART_MAIN);
    lv_obj_center(label);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, this);
    return button;
}

bool WakePhrasePage::run()
{
    lv_obj_clean(lv_scr_act());
    _page = settings_ui::create_page(lv_scr_act());
    settings_ui::create_header(_page, "Frase de voz", [](lv_event_t *) {
        lv_async_call([](void *) {
            Settings::requestInstance()->showRootPage();
        }, nullptr);
    });
    lv_obj_update_layout(_page);
    const int32_t top = settings_ui::get_header_top(_page) + settings_ui::PAGE_HEADER_HEIGHT + 10;

    auto make_label = [this](const lv_font_t *font, uint32_t color, int32_t width, int32_t height, int32_t y) {
        lv_obj_t *label = lv_label_create(_page);
        lv_obj_set_size(label, width, height);
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
        lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
        lv_label_set_text(label, "");
        lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
        return label;
    };
    _section = make_label(&lv_font_montserrat_20, settings_ui::COLOR_SECONDARY_TEXT, 340, 26, top);
    _prompt = make_label(&font_puhui_basic_30_4, settings_ui::COLOR_PRIMARY_TEXT, 390, 112, top + 34);
    _level = lv_bar_create(_page);
    lv_obj_set_size(_level, 260, 12);
    lv_obj_align(_level, LV_ALIGN_TOP_MID, 0, top + 154);
    lv_bar_set_range(_level, 0, 100);
    lv_obj_set_style_bg_color(_level, lv_color_hex(settings_ui::COLOR_SURFACE_PRESSED), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_level, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(_level, lv_color_hex(settings_ui::COLOR_ACCENT), LV_PART_INDICATOR);
    _hint = make_label(&font_puhui_basic_30_4, settings_ui::COLOR_ACCENT, 380, 40, top + 176);

    for (int i = 0; i < wake_phrase::SENSITIVITY_LEVELS; ++i) {
        _sensitivity[i] = makeButton(112, (i - 1) * 120, top + 34, [](lv_event_t *event) {
            auto *self = static_cast<WakePhrasePage *>(lv_event_get_user_data(event));
            for (int level = 0; level < wake_phrase::SENSITIVITY_LEVELS; ++level) {
                if (self->_sensitivity[level] == lv_event_get_current_target(event)) {
                    (void)wake_phrase::set_sensitivity(level);
                }
            }
            self->_shown = -1;
        });
    }
    _main = makeButton(210, 0, top + 226, [](lv_event_t *event) {
        static_cast<WakePhrasePage *>(lv_event_get_user_data(event))->onMainButton();
    });
    _again = makeButton(160, -84, top + 156, [](lv_event_t *event) {
        static_cast<WakePhrasePage *>(lv_event_get_user_data(event))->showView(View::Learning);
    });
    _delete = makeButton(160, 84, top + 156, [](lv_event_t *event) {
        static_cast<WakePhrasePage *>(lv_event_get_user_data(event))->onDeleteButton();
    });

    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<WakePhrasePage *>(lv_timer_get_user_data(timer))->refresh();
    }, 80, this);
    showView(View::Home);
    return true;
}

void WakePhrasePage::showView(View view)
{
    VoiceRecorder &recorder = VoiceRecorder::instance();
    _view = view;
    _shown = -1;
    _confirm_delete = false;
    switch (view) {
    case View::Home:
        recorder.stop();
        _has_phrase = wake_phrase::exists();
        break;
    case View::Learning:
        (void)recorder.startLearning(STEPS, std::size(STEPS));
        break;
    case View::Testing:
        (void)recorder.startTest();
        break;
    }
    refresh();
}

void WakePhrasePage::onMainButton()
{
    VoiceRecorder &recorder = VoiceRecorder::instance();
    const State state = recorder.state();
    const bool failed = state == State::Busy || state == State::Error;
    if (_view == View::Home) {
        showView(_has_phrase ? View::Testing : View::Learning);
    } else if (failed) {
        showView(_view);
    } else if (_view == View::Testing) {
        showView(View::Home);
    } else if (state == State::Learned) {
        showView(View::Testing);
    } else if (state == State::NotDistinct) {
        showView(View::Learning);
    } else {
        recorder.undo();
    }
}

void WakePhrasePage::onDeleteButton()
{
    if (!_confirm_delete) {
        _confirm_delete = true;
        _shown = -1;
        return;
    }
    (void)wake_phrase::erase();
    showView(View::Home);
}

void WakePhrasePage::refresh()
{
    VoiceRecorder &recorder = VoiceRecorder::instance();
    const State state = recorder.state();
    lv_bar_set_value(_level, recorder.level(), LV_ANIM_OFF);
    const int shown = static_cast<int>(recorder.step()) << 8 | static_cast<int>(state);
    if (shown == _shown) {
        return;
    }
    _shown = shown;

    for (lv_obj_t *button : _sensitivity) {
        lv_obj_add_flag(button, LV_OBJ_FLAG_HIDDEN);
    }
    for (lv_obj_t *object : {_level, _main, _again, _delete}) {
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(_section, "");
    lv_label_set_text(_prompt, "");
    lv_label_set_text(_hint, "");

    if (_view == View::Home) {
        refreshHome();
    } else if (state == State::Busy || state == State::Error) {
        lv_label_set_text(_prompt, state == State::Busy ? "Otra app está usando el micrófono"
                                                        : "No se pudo abrir el micrófono");
        set_button(_main, "Reintentar", COLOR_MAIN);
    } else if (_view == View::Learning) {
        refreshLearning();
    } else {
        refreshTesting();
    }
}

void WakePhrasePage::refreshHome()
{
    if (!_has_phrase) {
        lv_label_set_text(_section, "16 grabaciones cortas");
        lv_label_set_text(_prompt, "Enseña tu frase en un lugar tranquilo");
        set_button(_main, "Comenzar", COLOR_MAIN);
        return;
    }
    lv_label_set_text(_section, "Sensibilidad");
    const int level = wake_phrase::sensitivity();
    for (int i = 0; i < wake_phrase::SENSITIVITY_LEVELS; ++i) {
        set_button(_sensitivity[i], SENSITIVITY_NAMES[i], i == level ? COLOR_MAIN : settings_ui::COLOR_SURFACE_PRESSED);
    }
    set_button(_again, "Grabar otra", settings_ui::COLOR_SURFACE_PRESSED);
    set_button(_delete, _confirm_delete ? "Seguro?" : "Borrar",
               _confirm_delete ? COLOR_DANGER : settings_ui::COLOR_SURFACE_PRESSED);
    set_button(_main, "Probar", COLOR_MAIN);
}

void WakePhrasePage::refreshLearning()
{
    VoiceRecorder &recorder = VoiceRecorder::instance();
    const State state = recorder.state();
    const int step = static_cast<int>(recorder.step());
    if (state == State::Learned) {
        lv_label_set_text(_prompt, "¡Listo! Ya aprendí tu frase");
        set_button(_main, "Probar", COLOR_MAIN);
        return;
    }
    if (state == State::NotDistinct) {
        lv_label_set_text(_prompt, "Tu frase se confunde con las otras. Prueba con una más larga");
        set_button(_main, "Reintentar", COLOR_MAIN);
        return;
    }

    lv_obj_remove_flag(_level, LV_OBJ_FLAG_HIDDEN);
    if (step > 0 && (state == State::Waiting || state == State::Saved)) {
        set_button(_main, "Repetir anterior", settings_ui::COLOR_SURFACE_PRESSED);
    }
    // Mientras se confirma un ejemplo, se sigue mostrando el que se acaba de grabar.
    const int index = LV_CLAMP(0, state == State::Saved ? step - 1 : step, PHRASES + OTHERS - 1);
    if (index < PHRASES) {
        lv_label_set_text_fmt(_section, "Tu frase: %d de %d", index + 1, PHRASES);
    } else {
        lv_label_set_text_fmt(_section, "No debe activar: %d de %d", index - PHRASES + 1, OTHERS);
    }
    lv_label_set_text(_prompt, STEPS[index].prompt);

    switch (state) {
    case State::Preparing:
        set_text(_hint, "Preparando...", settings_ui::COLOR_ACCENT);
        break;
    case State::Waiting:
        set_text(_hint, "Habla ahora", settings_ui::COLOR_ACCENT);
        break;
    case State::Hearing:
        set_text(_hint, "Escuchando...", settings_ui::COLOR_ACCENT);
        break;
    case State::Saved:
        set_text(_hint, "¡Bien!", COLOR_GOOD);
        break;
    case State::TooQuiet:
        set_text(_hint, "Muy bajo, otra vez", COLOR_WARNING);
        break;
    case State::TooLong:
        set_text(_hint, "Muy largo, otra vez", COLOR_WARNING);
        break;
    case State::Unclear:
        set_text(_hint, "No se entendió, otra vez", COLOR_WARNING);
        break;
    default:
        break;
    }
}

void WakePhrasePage::refreshTesting()
{
    lv_obj_remove_flag(_level, LV_OBJ_FLAG_HIDDEN);
    set_button(_main, "Terminar", settings_ui::COLOR_SURFACE_PRESSED);
    lv_label_set_text(_section, "Prueba");
    switch (VoiceRecorder::instance().state()) {
    case State::Preparing:
        set_text(_hint, "Preparando...", settings_ui::COLOR_ACCENT);
        break;
    case State::Matched:
        lv_label_set_text(_prompt, "¡Es tu frase!");
        set_text(_hint, "Activaría AIChats", COLOR_GOOD);
        break;
    case State::NotMatched:
        lv_label_set_text(_prompt, "No es tu frase");
        set_text(_hint, "No activaría", COLOR_WARNING);
        break;
    default:
        lv_label_set_text(_prompt, "Di tu frase, o cualquier otra cosa");
        set_text(_hint, "Escuchando...", settings_ui::COLOR_ACCENT);
        break;
    }
}

bool WakePhrasePage::back()
{
    Settings::requestInstance()->showRootPage();
    return true;
}

bool WakePhrasePage::close()
{
    VoiceRecorder::instance().stop();
    if (_timer != nullptr) {
        lv_timer_delete(_timer);
        _timer = nullptr;
    }
    if (_page != nullptr) {
        lv_obj_delete(_page);
        _page = nullptr;
    }
    return true;
}

} // namespace esp_brookesia::apps
