#!/usr/bin/env bash
# Ejecuta idf.py (ESP-IDF v6.1 en Docker; IDF=v5.5.4 para amoled/menu) en el proyecto indicado, con RAM/CPU limitadas
# para no disparar systemd-oomd. Uso: docker/idf.sh <carpeta del proyecto> <args de idf.py...>
set -euo pipefail
PROJ="$(cd "${1:?carpeta del proyecto}" && pwd)"; shift
exec docker run --rm --memory=5g --memory-swap=7g --cpuset-cpus=0-5 \
  -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PROJ:/p" -w /p "espressif/idf:${IDF:-v6.1}" \
  bash -o pipefail -c 'idf.py "$@" 2>&1 | grep -v -E "^\*|^Checking|^Python|detected|^Activating|^Setting IDF|^Done!|^Go to the|^  idf.py build|^$"' _ "$@"
