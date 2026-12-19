#!/usr/bin/env bash
# Graba el arranque doble (menú propio + TamaPoke) en la ESP32-S3-Touch-AMOLED-1.75C.
# El menú en sí se graba con flash_menu.sh.
#
# Escribe SOLO:
#   0x0       bootloader multiboot (IDF 6.1)       bootloader/build/bootloader/bootloader.bin
#   0x8000    tabla de particiones                 bootloader/build/partition_table/partition-table.bin
#   0x7FF000  bootsel en blanco (sin nota)         4 KB de 0xFF
#   0x800000  TamaPoke (partición "test")          out/multiboot/TamaPoke.ino.bin
#   0x1000000 sprites TPZ1 (LittleFS "tpdata")     out/multiboot/tpdata.littlefs.bin
# No toca: menú (0x200000), nvs (WiFi, ajustes, frase y partida), model, storage.
#
#   SKIP_TPDATA=1 ./flash_multiboot.sh    no reescribe los sprites (si no cambiaron)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
PORT="${PORT:-/dev/ttyACM2}"
[ -f "$HERE/local.env" ] && . "$HERE/local.env"
[ -n "${MAC:-}" ] || { echo "Falta la MAC de la placa: ver docs/COMPILAR.md" >&2; exit 1; }

BL="$HERE/bootloader/build/bootloader/bootloader.bin"
PT="$HERE/bootloader/build/partition_table/partition-table.bin"
APP="$HERE/out/multiboot/TamaPoke.ino.bin"
FS="$HERE/out/multiboot/tpdata.littlefs.bin"
for f in "$BL" "$PT" "$APP" "$FS"; do [[ -f "$f" ]] || { echo "Falta $f" >&2; exit 1; }; done
udevadm info -q property -n "$PORT" | grep -q "^ID_SERIAL=.*$MAC" || { echo "$PORT no es la placa AMOLED ($MAC)" >&2; exit 1; }

# Las piezas compartidas deben ser idénticas en los tres programas.
for c in menu/partitions.csv TamaPoke/boards/175c-multiboot/partitions.csv; do
  cmp -s "$HERE/bootloader/partitions.csv" "$HERE/$c" || { echo "$c difiere de bootloader/partitions.csv" >&2; exit 1; }
done
for c in menu/components/TamaPokeLauncher/bootsel.h TamaPoke/bootsel.h; do
  cmp -s "$HERE/bootloader/bootloader_components/main/bootsel.h" "$HERE/$c" || { echo "$c difiere del bootsel.h del bootloader" >&2; exit 1; }
done
# Tamaños frente a sus particiones.
(( $(stat -c%s "$BL")  <= 0x8000 ))   || { echo "El bootloader pisaría la tabla de particiones" >&2; exit 1; }
(( $(stat -c%s "$APP") <= 0x200000 )) || { echo "TamaPoke no cabe en su partición (2 MB)" >&2; exit 1; }
(( $(stat -c%s "$FS")  == 0x400000 )) || { echo "La imagen tpdata no mide 4 MB" >&2; exit 1; }

BLANK="$(mktemp)"; trap 'rm -f "$BLANK"' EXIT
head -c 4096 /dev/zero | tr '\0' '\377' > "$BLANK"

ARGS="0x0 /w/bootloader/build/bootloader/bootloader.bin \
      0x8000 /w/bootloader/build/partition_table/partition-table.bin \
      0x7FF000 /blank.bin \
      0x800000 /w/out/multiboot/TamaPoke.ino.bin"
[[ "${SKIP_TPDATA:-0}" == 1 ]] || ARGS="$ARGS 0x1000000 /w/out/multiboot/tpdata.littlefs.bin"

# esptool 5.x de la imagen IDF 6.1: el esptool 4.5.1 local no direcciona por encima de 16 MB.
docker run --rm --memory=1g --device "$PORT" -v "$HERE:/w:ro" -v "$BLANK:/blank.bin:ro" espressif/idf:v6.1 \
  bash -o pipefail -c "esptool --chip esp32s3 --port $PORT --baud 921600 write-flash --flash-mode keep --flash-freq keep --flash-size keep $ARGS 2>&1 \
  | tr '\r' '\n' | grep -E 'MAC:|Wrote|Hash of|rror'"
