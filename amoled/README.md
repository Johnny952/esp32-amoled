# Arranque doble para Waveshare ESP32-S3-Touch-AMOLED-1.75C

Menú de fábrica de Waveshare (Brookesia + XiaoZhi, sin modificar) y TamaPoke en la misma placa.

- Encender normal: menú de fábrica.
- Encender con **PWR** pulsado (soltar antes de 4 s): TamaPoke.
- En TamaPoke, **BOOT doble**: guarda la partida y vuelve al menú.

## Contenido

| Ruta | Qué es |
|---|---|
| `bootloader/` | Bootloader propio (ESP-IDF v6.1, basado en `bootloader_multiboot`) y `partitions.csv` |
| `docker/` | Entornos de compilación en Docker, con RAM/CPU limitadas |
| `flash_multiboot.sh` | Graba bootloader, tabla, TamaPoke y sprites (no toca la app de fábrica, nvs ni storage) |
| `TamaPoke/` | Repo git aparte: copia de github.com/socquique/TamaPoke, rama `amoled-multiboot` (commit `4ca248d`). No se versiona aquí |
| `out/` | Salida de las compilaciones (ignorada) |

## Mapa de flash (32 MB)

| Partición | Offset | Tamaño | Contenido |
|---|---|---|---|
| nvsfactory, nvs, otadata, phy_init, model | 0x9000–0x200000 | | de fábrica, sin mover |
| factory | 0x200000 | 6 MB | app de fábrica (usa 5,4 MB) |
| tamapoke (test) | 0x800000 | 2 MB | TamaPoke (1,75 MB) |
| storage | 0xA00000 | 6 MB | de fábrica: MP3, fuentes, sonidos |
| tpdata (littlefs) | 0x1000000 | 4 MB | 302 sprites TPZ1 + miniaturas |
| libre | 0x1400000 | 12 MB | futuras apps |

## Reconstruir

```bash
# TamaPoke recupera su repo (si falta): clonar y crear la rama con el commit 4ca248d
docker build -f docker/Dockerfile.arduino -t tamapoke-builder:3.3.10 docker   # una vez
docker/build_tamapoke.sh multiboot           # -> out/multiboot/ (app + tpdata.littlefs.bin)
docker/idf.sh bootloader build               # -> bootloader/build/
./flash_multiboot.sh                         # PORT=/dev/ttyACM2 por defecto
```

**No compilar sin los límites de `docker/`**: la compilación paralela llena la RAM y
`systemd-oomd` cierra VS Code (y la sesión de Claude Code que corre en él).

Para volver al estado de fábrica, sigue `../backup/amoled/README.md`. La copia de
seguridad (`.bin` de 16 MB) no se versiona: guárdala también fuera de este disco.
