#!/usr/bin/env bash
# Graba el arranque doble (menú de fábrica + TamaPoke) en la ESP32-S3-Touch-AMOLED-1.75C.
#
# Escribe SOLO:
#   0x0       bootloader multiboot (IDF 6.1)       bootloader/build/bootloader/bootloader.bin
#   0x8000    tabla de particiones nueva           bootloader/build/partition_table/partition-table.bin
#   0x800000  app TamaPoke (partición "test")      out/multiboot/TamaPoke.ino.bin
#   0x1000000 sprites TPZ1 (LittleFS "tpdata")     out/multiboot/tpdata.littlefs.bin
# No toca: app de fábrica (0x200000), nvs (ajustes/WiFi), model, storage (MP3/fuentes).
#
# Restaurar el estado de fábrica: ../backup/amoled/README.md
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
PORT="${PORT:-/dev/ttyACM2}"

BL="$HERE/bootloader/build/bootloader/bootloader.bin"
PT="$HERE/bootloader/build/partition_table/partition-table.bin"
APP="$HERE/out/multiboot/TamaPoke.ino.bin"
FS="$HERE/out/multiboot/tpdata.littlefs.bin"
for f in "$BL" "$PT" "$APP" "$FS"; do [[ -f "$f" ]] || { echo "Falta $f" >&2; exit 1; }; done

# La tabla con la que se compiló TamaPoke debe ser la misma que la que se graba.
strip() { grep -v '^#' "$1" | tr -d ' \r' | grep -v '^$'; }
if ! diff -q <(strip "$HERE/bootloader/partitions.csv") <(strip "$HERE/TamaPoke/boards/175c-multiboot/partitions.csv") >/dev/null; then
  echo "bootloader/partitions.csv y TamaPoke/boards/175c-multiboot/partitions.csv difieren" >&2
  exit 1
fi
# Tamaños frente a sus particiones (test 2 MB, tpdata 4 MB).
(( $(stat -c%s "$APP") <= 0x200000 )) || { echo "TamaPoke no cabe en la partición test (2 MB)" >&2; exit 1; }
(( $(stat -c%s "$FS")  == 0x400000 )) || { echo "La imagen tpdata no mide 4 MB" >&2; exit 1; }

# esptool 5.x de la imagen IDF 6.1: el esptool 4.5.1 local no direcciona por encima de 16 MB.
docker run --rm --memory=1g --device "$PORT" -v "$HERE:/w:ro" espressif/idf:v6.1 \
  bash -c "esptool --chip esp32s3 --port $PORT --baud 921600 write-flash --flash-mode keep --flash-freq keep --flash-size keep \
    0x0       /w/bootloader/build/bootloader/bootloader.bin \
    0x8000    /w/bootloader/build/partition_table/partition-table.bin \
    0x800000  /w/out/multiboot/TamaPoke.ino.bin \
    0x1000000 /w/out/multiboot/tpdata.littlefs.bin" 2>&1 | grep -v -E '^\*|^Checking|^Python|detected|^Activating|^Setting IDF|^Done!|^Go to the|^  idf.py build|^$'
