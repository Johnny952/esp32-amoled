# Arquitectura

## Arranque

```
 encendido
    |
 bootloader --- ¿hay nota en "bootsel"? --- sí --> abre esa partición (la nota vale una vez)
    |
    +---------- ¿PWR pulsado? ------------- sí --> TamaPoke
    |
    +--------------------------------------------> menú
```

El menú y TamaPoke son dos firmwares distintos. Para pasar de uno a otro, se escribe una nota en la partición
`bootsel` y se reinicia. El formato está en `bootsel.h`.

## El menú

`amoled/menu/main/main.cpp` inicia la placa e instala las apps. Cada app es un componente en
`amoled/menu/components/`.

| Componente | Qué es |
|---|---|
| `Game2048`, `Maze`, `Pomodoro`, `ScreenClock`, `TamaPokeLauncher` | Apps propias |
| `XiaozhiApp` | AIChats, con la cara animada (`XiaozhiFace`) y la frase propia (`WakePhrase`, `PhraseMatcher`) |
| `Settings` | Ajustes |
| `wifi_portal` | Red temporal y página web para configurar desde el celular |
| `ai_server` | Dirección del servidor de AIChats |
| `system_status` | Batería y WiFi. Es el único que maneja la conexión |
| `bsp_extra` | Audio. Solo una app a la vez puede usarlo |
| `DigitFont` | Números grandes |
| `waveshare__esp32_s3_touch_amoled_1_75` | Componente de la placa, con los pines de la 1.75C |
| `brookesia_core` | Sistema de ventanas, gestos e iconos. Recortado: sin la interfaz de altavoz, el marco de IA, los servicios ni los estilos para otras pantallas |
| `esp_xiaozhi_safe`, `esp_audio_player_safe` | Versiones corregidas de componentes externos |
| `ButtonTest`, `draw`, `Gravitysphere`, `MusicPlayer`, `SpecAnalyzer`, `chat_history`, `storage_service` | De Waveshare |

## AIChats

La placa consulta la dirección del servidor (`/api/ota/`), que le indica con qué WebSocket conversar. El audio viaja
comprimido en Opus.

La frase de activación se reconoce en la placa, comparando la voz con las muestras que se grabaron en Settings. Después
de la frase se habla, y la pregunta termina tras 1 segundo de silencio.

## Agregar una app

`components/Pomodoro` sirve de modelo.

1. Crear `components/MiApp/` con su `CMakeLists.txt`. Necesita `WHOLE_ARCHIVE` y `REQUIRES brookesia_core`.
2. Heredar de `systems::phone::App` y escribir:
   - `init()`: una vez, al encender.
   - `run()`: al abrirla. Aquí se crea la pantalla, sobre `lv_screen_active()`.
   - `back()`: con el gesto atrás. Para salir, `return notifyCoreClosed();`.
   - `close()`: al cerrarla. Guardar y dejar en `nullptr` los punteros de la pantalla.
3. Agregar un icono de 112x112 en ARGB8888.
4. En `main/`, sumarla a `REQUIRES` en `CMakeLists.txt` y a `install_app(...)` en `main.cpp`.

### Reglas que evitan problemas

- **LVGL no admite varias tareas a la vez.** Desde otra tarea hay que tomar `LvLockGuard`.
- **Brookesia borra los temporizadores creados en `run()`** cuando se cierra la app. Si algo debe seguir funcionando,
  se crea en `init()`.
- **Audio:** pedirlo con `bsp_extra_audio_session_acquire()` y devolverlo siempre. Puede estar ocupado.
- **NVS:** no escribir desde una tarea cuya pila esté en PSRAM. Escribir detiene un momento la animación, así que conviene
  hacerlo al cerrar o al terminar una partida.
- **Reloj de reposo:** si la app se usa sin tocar la pantalla, agregarla en `clock_place()` de `main.cpp` o llamar a
  `lv_display_trigger_activity(nullptr)`. Si no, el reloj la tapa a los 5 minutos.
- **AMOLED:** una imagen fija y brillante deja marcas. Atenuar lo que quede mucho rato en pantalla.
- **Letras:** `font_puhui_basic_30_4` tiene tildes y `¡¿`. Las Montserrat no.
- **Tamaño:** el menú no puede pasar de 0x5FF000 bytes (6 MB menos 4 KB). `flash_menu.sh` lo comprueba.

## Datos guardados (NVS)

| Espacio | Contenido |
|---|---|
| `storage` | Red WiFi |
| `ai_server` | Servidor de AIChats |
| `audio` | Volumen |
| `wake_phrase` | Muestras de la frase de activación |
| `chat_history` | Ajuste del historial de AIChats |
| `game2048`, `maze`, `pomodoro`, `clock` | Progreso y ajustes de cada app |

TamaPoke guarda su partida en la misma partición.
