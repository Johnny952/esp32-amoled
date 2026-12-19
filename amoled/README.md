# Menú propio + TamaPoke para Waveshare ESP32-S3-Touch-AMOLED-1.75C

La placa arranca en el menú propio (`menu/`, basado en ESP-Brookesia). TamaPoke es un firmware aparte en la
misma flash, que se abre con su icono.

- **Abrir TamaPoke:** su icono en el menú, o encender con **PWR** pulsado (soltar antes de 4 s).
- **Volver al menú:** un toque corto de **PWR** (o **BOOT** doble, en menos de 0,35 s). Guarda la partida.
- **PWR triple** en TamaPoke bloquea la pantalla; **PWR 4 s** apaga la placa.
- Cualquier otro reinicio abre el menú.

Cómo funciona: la app escribe en la partición `bootsel` qué abrir y reinicia; el bootloader lee la nota, la borra
(vale una vez) y arranca esa partición. Formato en `bootloader/bootloader_components/main/bootsel.h`.

Las funciones del menú, las hechas y las pendientes, están en `functions.md`.

## Contenido

| Ruta | Qué es |
|---|---|
| `menu/` | Menú propio (ESP-IDF v5.5.4): WiFi desde el celular, AIChats, ajustes, apps |
| `bootloader/` | Bootloader propio (ESP-IDF v6.1, basado en `bootloader_multiboot`) y `partitions.csv` |
| `docker/` | Entornos de compilación en Docker, con RAM/CPU limitadas |
| `flash_menu.sh` | Graba solo el menú (`FULL=1`: también modelo de voz y storage) |
| `flash_multiboot.sh` | Graba bootloader, tabla, TamaPoke y sprites |
| `TamaPoke/` | Repo git aparte: copia de github.com/socquique/TamaPoke, rama `amoled-multiboot`. No se versiona aquí |
| `out/` | Salida de las compilaciones (ignorada) |

Ninguno de los scripts toca `nvs`: ahí están el WiFi, los ajustes, la frase de voz y la partida de TamaPoke.

## Mapa de flash (32 MB)

| Partición | Offset | Tamaño | Contenido |
|---|---|---|---|
| nvsfactory, nvs, otadata, phy_init | 0x9000 | | ajustes, compartidos por el menú y TamaPoke |
| model | 0x110000 | 960 KB | modelos ESP-SR (deben quedar por debajo de 16 MB) |
| factory | 0x200000 | 6 MB menos 4 KB | menú propio (5,4 MB) |
| bootsel | 0x7FF000 | 4 KB | nota de arranque |
| tamapoke (test) | 0x800000 | 2 MB | TamaPoke (1,75 MB) |
| storage | 0xA00000 | 6 MB | archivos del menú |
| tpdata (littlefs) | 0x1000000 | 4 MB | 302 sprites TPZ1 + miniaturas |
| libre | 0x1400000 | 12 MB | datos futuros |

La tabla y `bootsel.h` están copiados en los tres programas; `flash_multiboot.sh` comprueba que coincidan.

## Compilar y grabar

Desde la raíz del proyecto:

```bash
# Menú
IDF=v5.5.4 amoled/docker/idf.sh amoled/menu build
amoled/flash_menu.sh                         # PORT=/dev/ttyACM2 por defecto

# Bootloader y TamaPoke (solo si cambian)
docker build -f amoled/docker/Dockerfile.arduino -t tamapoke-builder:3.3.10 amoled/docker   # una vez
amoled/docker/idf.sh amoled/bootloader build
amoled/docker/build_tamapoke.sh multiboot
SKIP_TPDATA=1 amoled/flash_multiboot.sh      # sin SKIP_TPDATA si cambiaron los sprites
```

Con la flash vacía: `FULL=1 amoled/flash_menu.sh` y después `amoled/flash_multiboot.sh`.

**No compilar sin los límites de `docker/`**: la compilación paralela llena la RAM y
`systemd-oomd` cierra VS Code (y la sesión de Claude Code que corre en él).

Las copias de la flash (`../backup/`) no se versionan: contienen la clave del WiFi.
