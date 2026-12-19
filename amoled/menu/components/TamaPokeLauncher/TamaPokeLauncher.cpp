#include "TamaPokeLauncher.hpp"

#include "bootsel.h"
#include "bsp/esp-bsp.h"
#include "esp_brookesia.hpp"
#include "esp_lib_utils.h"
#include "esp_partition.h"
#include "esp_system.h"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:TamaPoke"

LV_IMG_DECLARE(img_app_tamapoke);
LV_FONT_DECLARE(font_puhui_basic_30_4);

namespace esp_brookesia::apps {

namespace {
constexpr char APP_NAME[] = "TamaPoke";
constexpr char PARTITION_LABEL[] = "tamapoke";
constexpr uint8_t APP_IMAGE_MAGIC = 0xE9;
constexpr uint32_t RESTART_DELAY_MS = 1500;    // tiempo para leer cómo volver
} // namespace

TamaPokeLauncher *TamaPokeLauncher::_instance = nullptr;

TamaPokeLauncher *TamaPokeLauncher::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new TamaPokeLauncher(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

TamaPokeLauncher::TamaPokeLauncher(bool use_status_bar, bool use_navigation_bar)
    : App(APP_NAME, &img_app_tamapoke, true, use_status_bar, use_navigation_bar)
{
}

bool TamaPokeLauncher::init()
{
    return true;
}

bool TamaPokeLauncher::isInstalled()
{
    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, PARTITION_LABEL
    );
    uint8_t magic = 0;
    return partition != nullptr && esp_partition_read(partition, 0, &magic, 1) == ESP_OK &&
           magic == APP_IMAGE_MAGIC;
}

bool TamaPokeLauncher::run()
{
    const bool installed = isInstalled();
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    lv_obj_t *icon = lv_image_create(screen);
    lv_image_set_src(icon, &img_app_tamapoke);
    lv_obj_align(icon, LV_ALIGN_CENTER, 0, -80);

    _title = lv_label_create(screen);
    lv_obj_set_style_text_font(_title, &font_puhui_basic_30_4, 0);
    lv_obj_set_style_text_color(_title, lv_color_white(), 0);
    lv_label_set_text(_title, installed ? "Abriendo TamaPoke..." : "TamaPoke no está instalado");
    lv_obj_align(_title, LV_ALIGN_CENTER, 0, 20);

    _hint = lv_label_create(screen);
    lv_obj_set_style_text_font(_hint, &font_puhui_basic_30_4, 0);
    lv_obj_set_style_text_color(_hint, lv_color_hex(0x9AA0A6), 0);
    lv_obj_set_style_text_align(_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(_hint, installed ? "Para volver, pulsa una\nvez el botón de apagado" : "Desliza para salir");
    lv_obj_align(_hint, LV_ALIGN_CENTER, 0, 90);

    if (installed) {
        _restart_timer = lv_timer_create(onRestart, RESTART_DELAY_MS, this);
        ESP_UTILS_CHECK_NULL_RETURN(_restart_timer, false, "Create restart timer failed");
        lv_timer_set_repeat_count(_restart_timer, 1);
    }
    return true;
}

void TamaPokeLauncher::onRestart(lv_timer_t *timer)
{
    auto *app = static_cast<TamaPokeLauncher *>(lv_timer_get_user_data(timer));
    app->_restart_timer = nullptr;    // LVGL lo borra al terminar (una sola repetición)
    if (!bootselWrite(PARTITION_LABEL)) {
        ESP_UTILS_LOGE("Write boot note failed");
        lv_label_set_text(app->_title, "No se pudo abrir");
        lv_label_set_text(app->_hint, "Desliza para salir");
        return;
    }
    ESP_UTILS_LOGI("Restarting into TamaPoke");
    bsp_display_brightness_set(0);
    esp_restart();
}

bool TamaPokeLauncher::back()
{
    return notifyCoreClosed();
}

bool TamaPokeLauncher::close()
{
    if (_restart_timer != nullptr) {
        lv_timer_delete(_restart_timer);
        _restart_timer = nullptr;
    }
    _title = nullptr;
    _hint = nullptr;
    return true;
}

} // namespace esp_brookesia::apps
