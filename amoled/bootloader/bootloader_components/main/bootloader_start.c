/*
 * Bootloader de arranque doble para Waveshare ESP32-S3-Touch-AMOLED-1.75C.
 *
 * Basado en examples/custom_bootloader/bootloader_multiboot de ESP-IDF v6.1
 * (SPDX-License-Identifier: Apache-2.0, (c) Espressif Systems).
 *
 * Comportamiento:
 *   - Arranque normal            -> app "factory" (menú Brookesia de fábrica, sin tocar).
 *   - PWR pulsado al arrancar    -> app "test" (TamaPoke).
 *   - La app "test" no es válida -> se avisa por el log y se arranca factory.
 *
 * PWR (Key2) en la 1.75C llega al ESP32-S3 por SYS_OUT -> GPIO3: nivel ALTO mientras
 * está pulsado. Mantenerlo 4 s apaga la placa por hardware (AXP2101), así que basta con
 * soltarlo cuando aparezca TamaPoke.
 *
 * Se ignora otadata a propósito: una OTA de XiaoZhi no puede cambiar lo que arranca.
 */
#include <stdbool.h>
#include <sys/reent.h>
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_rom_gpio.h"
#include "esp_rom_sys.h"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"
#include "bootloader_init.h"
#include "bootloader_utility.h"
#include "bootloader_common.h"
#include "bootloader_config.h"
#include "esp_image_format.h"

#define PWR_SENSE_GPIO      3       /* SYS_OUT del AXP2101: ALTO = PWR pulsado */
#define PWR_SAMPLES         10      /* 10 muestras ...                         */
#define PWR_SAMPLE_US       5000    /* ... cada 5 ms = 50 ms seguidos en ALTO  */

static const char *TAG = "multiboot";

static bool pwr_held(void)
{
    esp_rom_gpio_pad_select_gpio(PWR_SENSE_GPIO);
    gpio_ll_pullup_dis(&GPIO, PWR_SENSE_GPIO);   /* el nivel lo fija la placa */
    gpio_ll_pulldown_dis(&GPIO, PWR_SENSE_GPIO);
    gpio_ll_input_enable(&GPIO, PWR_SENSE_GPIO);
    esp_rom_delay_us(100);

    for (int i = 0; i < PWR_SAMPLES; i++) {
        if (!gpio_ll_get_level(&GPIO, PWR_SENSE_GPIO)) {
            return false;
        }
        esp_rom_delay_us(PWR_SAMPLE_US);
    }
    return true;
}

static bool app_valid(const esp_partition_pos_t *pos)
{
    esp_image_metadata_t data = {0};
    return pos->offset != 0 && esp_image_verify(ESP_IMAGE_VERIFY_SILENT, pos, &data) == ESP_OK;
}

void __attribute__((noreturn)) call_start_cpu0(void)
{
    bootloader_state_t bs = {0};

    if (bootloader_init() != ESP_OK) {
        bootloader_reset();
    }

#ifdef CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP
    bootloader_utility_load_boot_image_from_deep_sleep();
#endif

    if (!bootloader_utility_load_partition_table(&bs)) {
        ESP_LOGE(TAG, "load partition table error!");
        bootloader_reset();
    }

    int boot_index = FACTORY_INDEX;
    if (pwr_held()) {
        if (app_valid(&bs.test)) {
            ESP_LOGI(TAG, "PWR pulsado: arrancando la app 'test' (0x%" PRIx32 ")", bs.test.offset);
            boot_index = TEST_APP_INDEX;
        } else {
            ESP_LOGW(TAG, "PWR pulsado pero no hay app 'test' valida: arrancando factory");
        }
    } else {
        ESP_LOGI(TAG, "Arranque normal: factory");
    }

    bootloader_utility_load_boot_image(&bs, boot_index);
}

#if CONFIG_LIBC_NEWLIB
// Return global reent struct if any newlib functions are linked to bootloader
struct _reent *__getreent(void)
{
    return _GLOBAL_REENT;
}
#endif
