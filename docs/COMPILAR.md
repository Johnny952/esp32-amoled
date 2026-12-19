# Compilar, grabar y recuperar

Todo se compila en Docker. Los comandos van desde la raíz del proyecto.

> **No quitar los límites de `amoled/docker/`.** Sin ellos, la compilación llena la RAM y Linux puede cerrar otros
> programas. Conviene compilar una cosa a la vez.

## Una vez: datos propios

Estos dos archivos no se suben a git.

```bash
# MAC de la placa. Se ve con: udevadm info -q property -n /dev/ttyACM2 | grep ID_SERIAL
echo ': "${MAC:=AA:BB:CC:DD:EE:FF}"' > amoled/local.env

# Servidor de AIChats (opcional: también se cambia desde la página del celular)
echo 'CONFIG_XIAOZHI_OTA_URL="http://192.168.1.10:8180/api/ota/"' > amoled/menu/sdkconfig.local
```

## El menú (lo habitual)

```bash
IDF=v5.5.4 amoled/docker/idf.sh amoled/menu build
amoled/flash_menu.sh
```

La primera vez descarga la imagen de ESP-IDF y los componentes fijados en `dependencies.lock`.

| Variable | Para qué | Por defecto |
|---|---|---|
| `PORT` | Puerto de la placa | `/dev/ttyACM2` |
| `MAC` | Placa en la que se permite grabar; evita escribir en otro dispositivo | La de `amoled/local.env` |
| `FULL=1` | `flash_menu.sh` graba también el modelo de voz y los archivos | Solo el menú |
| `SKIP_TPDATA=1` | `flash_multiboot.sh` no reescribe los gráficos de TamaPoke | Los reescribe |

Si se cambia `sdkconfig.local` después de haber compilado, hay que borrar `amoled/menu/sdkconfig` para que se aplique.

## TamaPoke y arranque

TamaPoke se descarga de su repositorio y se le aplican los cambios de `amoled/tamapoke-patches/`:

```bash
git clone https://github.com/socquique/TamaPoke amoled/TamaPoke
git -C amoled/TamaPoke checkout -b amoled-multiboot 5dd2fbb
git -C amoled/TamaPoke am "$PWD"/amoled/tamapoke-patches/*.patch
```

```bash
docker build -f amoled/docker/Dockerfile.arduino -t tamapoke-builder:3.3.10 amoled/docker   # una vez
amoled/docker/build_tamapoke.sh multiboot
amoled/docker/idf.sh amoled/bootloader build
amoled/flash_multiboot.sh
```

Si se cambia algo en TamaPoke, hay que regenerar los parches:

```bash
rm amoled/tamapoke-patches/*.patch
git -C amoled/TamaPoke format-patch -o "$PWD/amoled/tamapoke-patches" 5dd2fbb
```

## Placa nueva o borrada

1. **Guardar antes una copia** de lo que trae (ver abajo).
2. Compilar el menú, TamaPoke y el bootloader.
3. `amoled/flash_multiboot.sh` graba el arranque, la tabla de particiones y TamaPoke.
4. `FULL=1 amoled/flash_menu.sh` graba el menú, el modelo de voz y los archivos.
5. En la placa, configurar el WiFi desde Settings.

Ninguno de los scripts borra `nvs`, donde están el WiFi, los ajustes, los récords, la frase de voz y la partida de
TamaPoke.

## Mapa de la flash (32 MB)

| Partición | Posición | Tamaño | Contenido |
|---|---|---|---|
| nvsfactory, nvs, otadata, phy_init | 0x9000 | | Ajustes, compartidos por el menú y TamaPoke |
| model | 0x110000 | 960 KB | Modelos de voz; deben quedar bajo los 16 MB |
| factory | 0x200000 | 6 MB menos 4 KB | Menú |
| bootsel | 0x7FF000 | 4 KB | Nota de arranque |
| tamapoke | 0x800000 | 2 MB | TamaPoke |
| storage | 0xA00000 | 6 MB | Archivos del menú |
| tpdata | 0x1000000 | 4 MB | Gráficos de TamaPoke |
| libre | 0x1400000 | 12 MB | |

La tabla está copiada en `amoled/menu`, `amoled/bootloader` y TamaPoke, y `bootsel.h` también. Deben ser iguales:
`flash_multiboot.sh` lo comprueba antes de grabar.

## Copias de seguridad

Guardar toda la flash:

```bash
mkdir -p backup
docker run --rm --device /dev/ttyACM2 -v "$PWD/backup:/b" espressif/idf:v6.1 \
  esptool --chip esp32s3 --port /dev/ttyACM2 --no-stub read-flash 0x0 0x2000000 /b/flash_completa_32MB.bin
```

Restaurarla:

```bash
docker run --rm --device /dev/ttyACM2 -v "$PWD/backup:/b:ro" espressif/idf:v6.1 \
  esptool --chip esp32s3 --port /dev/ttyACM2 write-flash \
  --flash-mode keep --flash-freq keep --flash-size keep 0x0 /b/flash_completa_32MB.bin
```

**Estas copias contienen la clave del WiFi.** La carpeta `backup/` está excluida de git: no subirla ni compartirla.

## Pruebas en el PC

La lógica de los juegos y del Pomodoro se prueba sin la placa:

```bash
cd amoled/menu/components
for t in "Game2048 test_board Board2048" "Maze test_maze MazeWorld" "Pomodoro test_clock PomodoroClock"; do
  set -- $t
  g++ -std=c++20 -O1 -I$1 $1/test/$2.cpp $1/$3.cpp -o /tmp/$2 && /tmp/$2 | tail -1
done
```
