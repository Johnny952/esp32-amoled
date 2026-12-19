#!/usr/bin/env bash
# Graba el menú propio (amoled/menu) en la ESP32-S3-Touch-AMOLED-1.75C. No toca nvs (ajustes y WiFi).
#   amoled/flash_menu.sh            solo la app (lo habitual tras un cambio)
#   FULL=1 amoled/flash_menu.sh     también modelo de voz y storage
# El bootloader y la tabla de particiones son los de flash_multiboot.sh.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; B="$HERE/menu/build"; PORT="${PORT:-/dev/ttyACM2}"
[ -f "$HERE/local.env" ] && . "$HERE/local.env"
[ -n "${MAC:-}" ] || { echo "Falta la MAC de la placa: ver docs/COMPILAR.md" >&2; exit 1; }
APP=esp32-s3-touch-amoled-brookesia.bin
[ -f "$B/$APP" ] || { echo "Falta compilar: IDF=v5.5.4 amoled/docker/idf.sh amoled/menu build"; exit 1; }
udevadm info -q property -n "$PORT" | grep -q "^ID_SERIAL=.*$MAC" || { echo "$PORT no es la placa AMOLED ($MAC)"; exit 1; }
SIZE=$(stat -c %s "$B/$APP"); [ "$SIZE" -le $((0x5FF000)) ] || { echo "La app no cabe: $SIZE bytes"; exit 1; }
ARGS="--flash_mode dio --flash_freq 80m --flash_size 32MB 0x200000 $APP"
if [ "${FULL:-0}" = 1 ]; then ARGS="$ARGS 0x110000 srmodels/srmodels.bin 0xA00000 storage.bin"; fi
docker run --rm --memory=1g --device "$PORT" -v "$B:/b:ro" -w /b espressif/idf:v5.5.4 \
  bash -o pipefail -c "esptool.py --chip esp32s3 -p $PORT -b 460800 --before default_reset --after hard_reset write_flash $ARGS 2>&1 \
  | tr '\r' '\n' | grep -E 'MAC:|Wrote|Hash of|rror'"
