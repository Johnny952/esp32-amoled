/*
 * Bootloader multiboot para Waveshare ESP32-S3-Touch-AMOLED-1.75C.
 *
 * Basado en examples/custom_bootloader/bootloader_multiboot de ESP-IDF v6.1
 * (SPDX-License-Identifier: Apache-2.0, (c) Espressif Systems).
 *
 * Qué arranca, en este orden:
 *   1. Hay nota en "bootsel" (bootsel.h) -> se borra (vale una vez) y se arranca la
 *      partición app con esa etiqueta.
 *   2. PWR pulsado al arrancar            -> "tamapoke" (atajo directo).
 *   3. Por defecto                         -> "factory" (menú propio, amoled/menu).
 *   Si lo elegido no es una app válida, se arranca "factory".
 *
 * PWR (Key2) en la 1.75C llega al ESP32-S3 por SYS_OUT -> GPIO3: nivel ALTO mientras
 * está pulsado. Mantenerlo 4 s apaga la placa por hardware (AXP2101).
 *
 * Se ignora otadata a propósito: una OTA de XiaoZhi no puede cambiar lo que arranca.
 * Las apps que no son "factory" se arrancan apuntando bs.test a su partición.
 */
#include <stdbool.h>
#include <string.h>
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
#include "bootloader_flash_priv.h"
#include "esp_flash_partitions.h"
#include "esp_image_format.h"
#include "bootsel.h"

#define PWR_SENSE_GPIO      3       /* SYS_OUT del AXP2101: ALTO = PWR pulsado */
#define PWR_SAMPLES         10      /* 10 muestras ...                         */
#define PWR_SAMPLE_US       5000    /* ... cada 5 ms = 50 ms seguidos en ALTO  */

#define LABEL_TAMAPOKE      "tamapoke"
#define LABEL_FACTORY       "factory"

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

/* Busca una partición por etiqueta (y tipo) en la tabla. Devuelve false si no está. */
static bool find_partition(const char *label, uint8_t type, esp_partition_pos_t *out)
{
    const esp_partition_info_t *table = bootloader_mmap(ESP_PARTITION_TABLE_OFFSET, ESP_PARTITION_TABLE_MAX_LEN);
    if (!table) {
        return false;
    }
    bool found = false;
    for (int i = 0; i < ESP_PARTITION_TABLE_MAX_ENTRIES; i++) {
        const esp_partition_info_t *p = &table[i];
        if (p->magic != ESP_PARTITION_MAGIC) {
            break;  /* fin de la tabla (o la entrada MD5) */
        }
        if (p->type == type && strncmp((const char *)p->label, label, sizeof(p->label)) == 0) {
            *out = p->pos;
            found = true;
            break;
        }
    }
    bootloader_munmap(table);
    return found;
}

static bool app_valid(const esp_partition_pos_t *pos)
{
    esp_image_metadata_t data = {0};
    return pos->offset != 0 && esp_image_verify(ESP_IMAGE_VERIFY_SILENT, pos, &data) == ESP_OK;
}

/* Lee la nota de bootsel y la borra. Devuelve true y la etiqueta si era válida. */
static bool take_bootsel(char label[BOOTSEL_LABEL_LEN])
{
    esp_partition_pos_t pos;
    if (!find_partition(BOOTSEL_PART_LABEL, PART_TYPE_DATA, &pos)) {
        return false;
    }
    bootsel_record_t r;
    if (bootloader_flash_read(pos.offset, &r, sizeof(r), false) != ESP_OK) {
        return false;
    }
    const uint8_t *raw = (const uint8_t *)&r;
    bool blank = true;
    for (size_t i = 0; i < sizeof(r); i++) {
        if (raw[i] != 0xFF) { blank = false; break; }
    }
    if (blank) {
        return false;
    }
    /* Vale una sola vez: se borra antes de arrancar, sea válida o no. */
    if (bootloader_flash_erase_sector(pos.offset / FLASH_SECTOR_SIZE) != ESP_OK) {
        ESP_LOGW(TAG, "no se pudo borrar bootsel");
    }
    if (!bootsel_valid(&r)) {
        ESP_LOGW(TAG, "nota bootsel invalida, ignorada");
        return false;
    }
    memcpy(label, r.label, BOOTSEL_LABEL_LEN);
    return true;
}

/* Prepara el arranque de la app con esa etiqueta. Devuelve el índice para
 * bootloader_utility_load_boot_image(), o FACTORY_INDEX si no es válida. */
static int index_for(bootloader_state_t *bs, const char *label)
{
    if (strcmp(label, LABEL_FACTORY) == 0) {
        return FACTORY_INDEX;
    }
    esp_partition_pos_t pos;
    if (!find_partition(label, PART_TYPE_APP, &pos) || !app_valid(&pos)) {
        ESP_LOGW(TAG, "'%s' no es una app valida: factory", label);
        return FACTORY_INDEX;
    }
    bs->test = pos;  /* load_boot_image(TEST_APP_INDEX) carga bs->test */
    return TEST_APP_INDEX;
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

    char label[BOOTSEL_LABEL_LEN];
    const char *why;
    if (take_bootsel(label)) {
        why = "nota bootsel";
    } else if (pwr_held()) {
        strcpy(label, LABEL_TAMAPOKE);
        why = "PWR pulsado";
    } else {
        strcpy(label, LABEL_FACTORY);
        why = "por defecto";
    }
    ESP_LOGI(TAG, "%s: arrancando '%s'", why, label);

    bootloader_utility_load_boot_image(&bs, index_for(&bs, label));
}

#if CONFIG_LIBC_NEWLIB
// Return global reent struct if any newlib functions are linked to bootloader
struct _reent *__getreent(void)
{
    return _GLOBAL_REENT;
}
#endif
