// Nota de arranque "la próxima vez, abre X" entre las apps y el bootloader multiboot
// (ESP32-S3-Touch-AMOLED-1.75C).
//
// Vive en la partición de datos "bootsel" (subtipo 0x40, 4 KB). Una app la escribe y
// reinicia; el bootloader la lee, borra el sector (la nota vale una sola vez) y arranca
// la partición app con esa etiqueta. Sector borrado (0xFF) = sin nota.
//
// Copia canónica: amoled/bootloader/bootloader_components/main/bootsel.h. Hay copias idénticas
// en amoled/menu/components/TamaPokeLauncher/ y en TamaPoke; flash_multiboot.sh comprueba que
// coinciden.
#pragma once
#include <stdint.h>
#include <string.h>

#define BOOTSEL_PART_LABEL   "bootsel"
#define BOOTSEL_PART_SUBTYPE 0x40
#define BOOTSEL_MAGIC        0x4C455342u  // "BSEL"
#define BOOTSEL_LABEL_LEN    16           // como esp_partition_info_t.label

typedef struct {
  uint32_t magic;                  // BOOTSEL_MAGIC
  char label[BOOTSEL_LABEL_LEN];   // etiqueta de la partición app, terminada en 0
  uint32_t check;                  // ~magic ^ suma de label: descarta escrituras a medias
} bootsel_record_t;

static inline uint32_t bootsel_check(const bootsel_record_t *r) {
  uint32_t s = ~r->magic;
  for (int i = 0; i < BOOTSEL_LABEL_LEN; i++) s = (s << 5 | s >> 27) ^ (uint8_t)r->label[i];
  return s;
}

static inline int bootsel_valid(const bootsel_record_t *r) {
  return r->magic == BOOTSEL_MAGIC && memchr(r->label, 0, BOOTSEL_LABEL_LEN) != NULL &&
         r->label[0] != 0 && r->check == bootsel_check(r);
}

#ifndef BOOTLOADER_BUILD
// Lado de las apps (ESP-IDF / Arduino): escribe la nota. Devuelve 1 si quedó escrita.
#include "esp_partition.h"
static inline int bootselWrite(const char *label) {
  const esp_partition_t *p = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)BOOTSEL_PART_SUBTYPE, BOOTSEL_PART_LABEL);
  if (!p || strlen(label) >= BOOTSEL_LABEL_LEN) return 0;
  bootsel_record_t r;
  memset(&r, 0, sizeof(r));
  r.magic = BOOTSEL_MAGIC;
  strncpy(r.label, label, BOOTSEL_LABEL_LEN - 1);
  r.check = bootsel_check(&r);
  if (esp_partition_erase_range(p, 0, p->erase_size) != ESP_OK) return 0;
  return esp_partition_write(p, 0, &r, sizeof(r)) == ESP_OK;
}
#endif
