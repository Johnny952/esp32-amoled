# Yuni: menú propio para la ESP32-S3-Touch-AMOLED-1.75C

Firmware para la placa redonda [Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C)
(pantalla AMOLED táctil de 466x466). Reemplaza el menú de fábrica por uno propio, con un asistente de voz
conectado a un servidor propio, juegos y utilidades. Está basado en ESP-Brookesia y en el firmware publicado por
Waveshare para la 1.75.

![Pantallas: asistente, reloj, Pomodoro, 2048 y laberinto](docs/img/pantallas.png)

*Imágenes del simulador de PC.*

## Qué trae

| App | Qué hace |
|---|---|
| **AIChats** | Asistente de voz XiaoZhi contra un servidor propio: ojos animados, botón para hablar y frase de activación propia, que se le enseña a la placa |
| **Reloj** | Hora, fecha y batería. También aparece solo cuando nadie usa la placa, para no marcar la pantalla |
| **Pomodoro** | Foco y descansos con aviso sonoro. Sigue contando al salir de la app |
| **2048** | Tableros de 3x3 a 6x6, con una partida y un récord por tamaño |
| **Laberinto** | 50 niveles circulares; la bola se mueve inclinando la placa |
| **TamaPoke** | Abre el firmware de [TamaPoke](https://github.com/socquique/TamaPoke), que comparte la memoria con el menú |
| **Settings** | WiFi (desde el celular, con un QR), frase de voz, sonido, pantalla, energía e información |
| **De Waveshare** | Gravitysphere, DrawPanel, SpecAnalyzer, MusicPlayer y Button Test |

## Uso rápido

| Acción | Cómo |
|---|---|
| Volver atrás | Deslizar hacia arriba desde el borde inferior |
| Configurar el WiFi | Settings → WLAN → configurar desde el celular, y escanear el QR |
| Cambiar el servidor de AIChats | En la misma página web que abre el QR |
| Enseñar la frase de activación | Settings → Frase de voz |
| Volver de TamaPoke al menú | Un toque corto de PWR |
| Apagar | Mantener PWR 4 segundos |

La placa no guarda la hora al apagarse: la toma de internet, así que necesita WiFi.

## Compilar y grabar

Solo hace falta Docker. La primera vez hay que indicar la MAC de la placa
([cómo](docs/COMPILAR.md#una-vez-datos-propios)). Desde la raíz del proyecto:

```bash
IDF=v5.5.4 amoled/docker/idf.sh amoled/menu build
amoled/flash_menu.sh
```

La primera instalación, TamaPoke y la recuperación están en [docs/COMPILAR.md](docs/COMPILAR.md).

## Contenido

| Ruta | Qué es |
|---|---|
| `amoled/menu/` | El menú y sus apps (ESP-IDF 5.5.4, LVGL 9) |
| `amoled/bootloader/` | Arranque propio, que elige entre el menú y TamaPoke |
| `amoled/tamapoke-patches/` | Cambios sobre TamaPoke para convivir con el menú |
| `amoled/docker/` | Entornos de compilación |
| `amoled/flash_*.sh` | Grabación en la placa |

| Documento | Para qué |
|---|---|
| [COMPILAR.md](docs/COMPILAR.md) | Compilar, grabar, recuperar la placa y mapa de memoria |
| [ARQUITECTURA.md](docs/ARQUITECTURA.md) | Cómo está hecho y cómo agregar una app |
| [HARDWARE.md](docs/HARDWARE.md) | Pines, chips y diferencias con la 1.75 |
| [PENDIENTES.md](docs/PENDIENTES.md) | Ideas y trabajo por hacer |

## Licencias y origen

| Parte | Origen | Licencia |
|---|---|---|
| Base del menú, apps de Waveshare y componente de la placa | [waveshareteam/ESP32-S3-Touch-AMOLED-1.75](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75) (commit `5481619`), modificado | Apache 2.0 (`amoled/menu/LICENSE`) |
| `brookesia_core` | [espressif/esp-brookesia](https://github.com/espressif/esp-brookesia) 0.6.0-beta2, recortado a lo que usa la placa | Apache 2.0 |
| `esp_xiaozhi`, `esp-audio-player` y código de xiaozhi-esp32 | Espressif, chmorgan y 78 | Ver el archivo de licencia de cada carpeta |
| Bootloader | Ejemplo `bootloader_multiboot` de ESP-IDF | Apache 2.0 |
| `tamapoke-patches` | Derivado de [TamaPoke](https://github.com/socquique/TamaPoke) | CC BY-NC-SA 4.0, **sin uso comercial** |

El repositorio no incluye el firmware de fábrica ni los gráficos de TamaPoke.
