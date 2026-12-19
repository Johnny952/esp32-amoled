#include "ClockFace.hpp"

#include <cmath>
#include <ctime>

#include "system_status.hpp"

LV_FONT_DECLARE(font_puhui_basic_30_4);    // trae tildes
LV_FONT_DECLARE(font_digits_96);

namespace esp_brookesia::apps {

namespace {

constexpr uint32_t COLOR_TEXT = 0xF4F1FF;
constexpr uint32_t COLOR_MUTED = 0x9AA0D0;
constexpr uint32_t COLOR_SECONDS = 0x60A5FA;
constexpr uint32_t COLOR_CHARGING = 0x34D399;
constexpr uint32_t COLOR_LOW = 0xF87171;
constexpr int LOW_BATTERY = 15;
constexpr int SECONDS_RADIUS = 220;

constexpr const char *DAYS[] = {"domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado"};
constexpr const char *MONTHS[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};

lv_obj_t *create_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, "");
    return label;
}

// Evita repintar cuando el texto no cambió.
void set_text(lv_obj_t *label, const char *text)
{
    if (lv_strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

} // namespace

void ClockFace::create(lv_obj_t *parent)
{
    _time = create_label(parent, &font_digits_96, COLOR_TEXT);
    _date = create_label(parent, &font_puhui_basic_30_4, COLOR_MUTED);
    _battery = create_label(parent, &lv_font_montserrat_24, COLOR_MUTED);
    _seconds = lv_obj_create(parent);
    lv_obj_remove_style_all(_seconds);
    lv_obj_set_size(_seconds, 10, 10);
    lv_obj_set_style_radius(_seconds, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(_seconds, lv_color_hex(COLOR_SECONDS), 0);
    lv_obj_set_style_bg_opa(_seconds, LV_OPA_COVER, 0);
    lv_obj_remove_flag(_seconds, LV_OBJ_FLAG_CLICKABLE);
    update();
}

void ClockFace::setDimmed(bool dimmed)
{
    const lv_opa_t opa = dimmed ? LV_OPA_60 : LV_OPA_COVER;
    lv_obj_set_style_text_opa(_time, opa, 0);
    lv_obj_set_style_text_opa(_date, opa, 0);
    lv_obj_set_style_text_opa(_battery, opa, 0);
    lv_obj_set_style_bg_opa(_seconds, opa, 0);
}

void ClockFace::update()
{
    const time_t now = time(nullptr);
    struct tm local = {};
    localtime_r(&now, &local);
    char text[48];

    // La placa no tiene reloj propio: hasta conectarse al WiFi no sabe la hora.
    if (local.tm_year + 1900 < 2025) {
        set_text(_time, "");
        set_text(_date, "Esperando la hora");
    } else {
        lv_snprintf(text, sizeof(text), "%02d:%02d", local.tm_hour, local.tm_min);
        set_text(_time, text);
        lv_snprintf(text, sizeof(text), "%s %d %s", DAYS[local.tm_wday], local.tm_mday, MONTHS[local.tm_mon]);
        set_text(_date, text);
    }

    brookesia::system_status::Snapshot status;
    if (brookesia::system_status::get_snapshot(status) && status.battery_valid && status.battery_present &&
            status.battery_percent >= 0) {
        lv_snprintf(text, sizeof(text), "%s%d%%", status.charging ? LV_SYMBOL_CHARGE " " : "", status.battery_percent);
        set_text(_battery, text);
        const uint32_t color = status.charging ? COLOR_CHARGING :
                               status.battery_percent <= LOW_BATTERY ? COLOR_LOW : COLOR_MUTED;
        if (!lv_color_eq(lv_obj_get_style_text_color(_battery, LV_PART_MAIN), lv_color_hex(color))) {
            lv_obj_set_style_text_color(_battery, lv_color_hex(color), 0);
        }
    } else {
        set_text(_battery, "");
    }

    const int x = (local.tm_min % 5 - 2) * 8;
    const int y = (local.tm_min % 7 - 3) * 8;
    lv_obj_align(_time, LV_ALIGN_CENTER, x, y - 30);
    lv_obj_align(_date, LV_ALIGN_CENTER, x, y + 42);
    lv_obj_align(_battery, LV_ALIGN_CENTER, x, y + 88);
    const float angle = local.tm_sec * 0.10471976F;
    lv_obj_align(_seconds, LV_ALIGN_CENTER, static_cast<int>(lroundf(SECONDS_RADIUS * sinf(angle))),
                 static_cast<int>(lroundf(-SECONDS_RADIUS * cosf(angle))));
}

} // namespace esp_brookesia::apps
