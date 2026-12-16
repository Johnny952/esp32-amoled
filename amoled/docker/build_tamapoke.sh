#!/usr/bin/env bash
# Compila TamaPoke (1.75C) dentro de la imagen tamapoke-builder.
#
#   docker/build_tamapoke.sh orig        -> out/orig/       build 1.75C original, sin cambios
#   docker/build_tamapoke.sh multiboot   -> out/multiboot/  app con -DBOARD_MULTIBOOT=1 +
#                                           tabla boards/175c-multiboot + imagen tpdata (sprites TPZ1)
# El log queda en out/<modo>.log.
#
# Límites: sin ellos la compilación paralela (16 núcleos) agota la RAM y systemd-oomd
# mata VS Code (y Claude Code con él). --cpuset-cpus reduce también los trabajos de arduino-cli.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
MODE="${1:?modo: orig | multiboot}"

case "$MODE" in
  orig)
    CMD='tools/build_175c.sh --out /out/orig' ;;
  multiboot)
    CMD='PARTS_175C=/work/TamaPoke/boards/175c-multiboot/partitions.csv tools/build_175c.sh --out /out/multiboot --flags -DBOARD_MULTIBOOT=1 \
         && tools/build_tpdata.sh /out/multiboot/tpdata.littlefs.bin' ;;
  *) echo "modo desconocido: $MODE" >&2; exit 1 ;;
esac

mkdir -p "$HERE/out"
docker run --rm --name "tp-build-$$" --memory=5g --memory-swap=7g --cpuset-cpus=0-5 \
  -v "$HERE/TamaPoke:/work/TamaPoke" -v "$HERE/out:/out" \
  tamapoke-builder:3.3.10 bash -c "
    git config --global --add safe.directory /work/TamaPoke
    cd /work/TamaPoke
    ( $CMD ) > /out/$MODE.log 2>&1; rc=\$?
    chown -R $(id -u):$(id -g) /out /work/TamaPoke/tools/build 2>/dev/null; exit \$rc"
