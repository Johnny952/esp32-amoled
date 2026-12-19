# Menú propio para la ESP32-S3-Touch-AMOLED-1.75C

Análisis del menú de fábrica y propuesta para reemplazarlo. Fecha: 2026-12-19.
**Estado (19-12-2026):** enfoque A elegido. La base portada está en `amoled/menu/`, probada en la placa
(5,56 MB), y el WiFi desde el celular ya funciona (una sola red guardada por ahora). AIChats ya conversa con el
servidor propio: botón para hablar, ojos animados y dirección editable desde la página del celular. También se
activa con una frase propia, que se enseña a la placa en Settings → Frase de voz.
TamaPoke ya es un icono del menú (un toque de PWR vuelve). El 2048 (3x3 a 6x6, deslizando) y el
laberinto (50 niveles, inclinando) están hechos. El Pomodoro y el
reloj de reposo también. Siguiente: el resto de la fase 5 (sección 8).

Compilar: `IDF=v5.5.4 amoled/docker/idf.sh amoled/menu build` · Grabar: `amoled/flash_menu.sh`
(más detalles, y cómo grabar TamaPoke y el arranque, en `README.md`).

## 1. Resumen

| Pregunta | Respuesta |
|---|---|
| ¿Se puede reemplazar el menú de fábrica? | Sí. Waveshare no publica la fuente exacta de la 1.75C, pero sí la de su placa hermana (1.75), con licencia Apache 2.0 y casi todas las apps. |
| ¿AIChats puede usar mi servidor? | Sí. Con la fuente, la dirección pasa de estar fija en el código a ser un ajuste. El formato coincide con el de tu servidor; falta probarlo en la placa. |
| ¿WiFi desde el celular? | Sí, sin instalar nada: la placa muestra un QR, el celular se une a su red temporal y eliges el WiFi en una página web. |
| ¿Qué hay que escribir de cero? | Pomodoro y tres de las cuatro pantallas de Motion, más los juegos nuevos. |
| ¿Se pierde TamaPoke? | No. Pasa a ser un icono más del menú. |
| ¿Se puede volver atrás? | Sí, hay copia completa del firmware de fábrica en `backup/amoled/`. |

**Recomendación:** portar la fuente de la 1.75 a la 1.75C, quitar lo que necesita microSD y añadir
WiFi por celular, servidor XiaoZhi configurable y las apps que faltan.

## 2. Qué es ESP-Brookesia

Es el framework de Espressif para interfaces tipo teléfono sobre LVGL: pantalla de inicio con
iconos, barra de estado, gestos, apps recientes y ciclo de vida de las apps.

| Versión | ESP-IDF | Situación | ¿Nos sirve? |
|---|---|---|---|
| **0.6** (beta2 en el ejemplo de la 1.75C) | 5.3 a 5.5 | Fin de mantenimiento | **Sí**: es la que usa Waveshare, ya adaptada a pantalla redonda |
| 0.7 | 5.5 a 6.0 | Estable, solo correcciones | Cambia a componentes separados; habría que migrar |
| 0.8 (`master`) | 6.0 a 6.2 | En desarrollo | No por ahora: su sistema estándar está pensado para pantallas **rectangulares** |

La 0.8 trae cosas atractivas (tienda de apps, apps en JS/Lua/WASM, servicio WiFi, agente XiaoZhi),
pero obligaría a rehacer la interfaz redonda. Quedarse en 0.6 implica no recibir más correcciones
de Espressif; es asumible en un dispositivo personal.

## 3. Funciones de fábrica y qué haría con cada una

"Fuente" indica si el código está publicado en el repositorio de la 1.75. El esfuerzo es relativo.

| App | Qué hace hoy | Fuente | Propuesta | Esfuerzo |
|---|---|---|---|---|
| **Gesto atrás** | Deslizar desde el borde inferior hacia arriba | Sí | Mantener igual en todas las apps, juegos incluidos | Bajo |
| **Button Test** | Prueba los botones BOOT y PWR | Sí | Cambiar PWR a GPIO3 (la 1.75 lo lee por otro chip) y ampliar a **Diagnóstico** (ver 3.1) | Medio |
| **Draw Panel** | Pizarra con colores, borrado y deshacer | Parcial: la versión publicada es más simple | Añadir 6 colores, 3 grosores, borrar y deshacer | Medio |
| **Spec Analyzer** | Espectro de sonido, un gráfico por micrófono | Sí | Mantener; opcional: nivel en dB y retención de picos | Bajo |
| **Motion** | Cuatro pantallas deslizables | Solo la bola | Reescribir las otras tres (ver 3.2) | Medio-alto |
| **Pomodoro** | Foco, descanso corto y largo, tiempos editables que se guardan | No | Reescribir; añadir aviso sonoro y contador de sesiones | Medio |
| **AIChats** | XiaoZhi contra el servidor público | Sí | Servidor configurable (sección 4) | Medio |
| **Settings** | WLAN, Sound, Display, Power & Network, About | Sí | Mantener; nuevo WiFi (sección 5) y página de XiaoZhi; quitar la de microSD | Medio |
| **TamaPoke** | Firmware aparte | Propio | Icono que reinicia hacia TamaPoke; BOOT doble vuelve al menú | Bajo |
| **Music Player** | MP3/WAV del almacenamiento interno | Sí | Opcional: no lo mencionaste | Bajo |
| **Calculator, Crosshair** | Calculadora y mira de alineación | Sí | Quitar, salvo que los uses | - |
| **Gallery, Video, Recorder** | Dependen de microSD | Sí | No incluir: la placa no tiene ranura | - |

### 3.1 Diagnóstico (ampliación de Button Test)

- Botones: BOOT (GPIO0) y PWR (GPIO3), con el aviso de que mantener PWR 4 s apaga la placa.
- Táctil: coordenadas en vivo y cuadrícula para detectar zonas muertas.
- IMU: los tres ejes del acelerómetro y los tres del giroscopio, marcando el eje que no cambie.
  Es útil: en tu otra placa, la del cubo, hay ejes del sensor atascados.
- Audio: tono por el altavoz y nivel de cada micrófono.
- Pantalla: colores sólidos para buscar píxeles muertos.
- Sistema: batería, señal WiFi, memoria libre y prueba de conexión con el servidor XiaoZhi.

### 3.2 Motion

| Pantalla | Comportamiento | Fuente |
|---|---|---|
| **Level** | Gráfico radial tipo sonar (2°, 5°, 10°, 20°), esfera según el ángulo respecto de la posición inicial, lectura con 0,1° de precisión. Tocar fija el cero | No |
| **Horizon** | Horizonte artificial de avión según la gravedad, con PITCH y ROLL | No |
| **Marble** | Bola con gravedad y el borde circular como pared | Sí (`Gravitysphere`) |
| **Sensors** | Gráficos de acelerómetro (g) y giroscopio (°/s) | No |

La bola aporta la lectura del sensor y la física, que sirven también para el laberinto.

## 4. AIChats contra tu servidor

**Situación actual.** La app usa la dirección `https://api.tenclass.net/xiaozhi/ota/`, fijada al compilar.
Por eso no hay forma de cambiarla en el menú actual.

**Cómo funciona.** La placa hace un `POST` a esa dirección y la respuesta le indica el WebSocket con el que
conversar. Cambiando solo la primera, todo lo demás va a tu servidor.

**Cambio necesario.** La dirección se lee de esa constante en tres puntos (dos en
`XiaozhiActivationClient.cpp`, uno en `esp_xiaozhi_info.c`). Los tres deben leer un mismo ajuste guardado.

**Compatibilidad, comparando ambos códigos:**

| Punto | Cliente de la placa | Tu servidor | ¿Encaja? |
|---|---|---|---|
| Respuesta inicial | Lee `websocket.url` | La envía | Sí |
| Activación | Solo si la respuesta la pide | En tu `hito1.md` no la pidió | Sí |
| Transporte | WebSocket por defecto, MQTT opcional | Ambos | Sí, empezando por WebSocket |
| Herramientas MCP | Motor incluido, sin herramientas propias registradas | Las acepta | Hay que programar volumen, brillo y estado |
| Audio Opus | Incluido | Incluido | Por probar en la placa |

Las herramientas de música, radio, podcasts y Nextcloud viven en el servidor, así que
deberían funcionar sin tocar la placa.

**Ojo con:**

- **La barra final es obligatoria** en `/api/ota/`. La interfaz debería añadirla sola.
- **Qué IP usar.** `hito1.md` indica `192.168.1.10`, pero ahora mismo hay otro contenedor activo en
  este PC, en `192.168.1.11`. Por eso conviene que sea editable, no compilada.
- **Palabra de activación.** El modelo instalado solo reconoce "Ni hao xiaozhi". Esp-sr ofrece otras, pero
  hay que comprobar que quepan en la partición `model` (960 KB).
- **Recordatorios.** Los que llegan sin que hables primero usan MQTT: segunda etapa.
- **Idioma.** Los textos locales vienen en inglés y chino; añadiría español, comprobando tildes y eñe en la fuente.

**Mejoras sugeridas:** botón "Probar conexión" con errores claros, interrumpir la respuesta tocando la
pantalla, y perfiles de servidor (casa, pruebas, público).

## 5. WiFi desde el celular

| Opción | Instalar app | iPhone y Android | ¿Configura también XiaoZhi? | Valoración |
|---|---|---|---|---|
| **A. Red temporal + página web, con QR** | No | Sí | Sí | **Recomendada** |
| B. Bluetooth con la app de Espressif | Sí | Sí | No sin desarrollo extra | Más cómoda de emparejar, pero unos 110 KB de RAM mientras se usa |
| C. Web Bluetooth | No | No en Safari | Sí | Descartada por iPhone |
| D. Agrandar el teclado en pantalla | No | No aplica | Incómodo para una URL | Solo como respaldo |

### Flujo propuesto (opción A)

```
 Placa: Ajustes > WLAN          Celular                        Placa
 .-----------------.      1. Escanear el QR              .-----------------.
/  Configurar desde \     2. Unirse a "Yuni-XXXX"       /                   \
|    el celular      |    3. Se abre la página:         |    Conectado a     |
|     [ QR ]         | ->    - elegir red            -> |     MiCasa         |
|  Yuni-XXXX         |       - escribir la clave        |   192.168.1.x    |
\  [Cancelar]       /        - URL XiaoZhi (opcional)    \      [ OK ]       /
 '-----------------'         - Guardar                   '-----------------'
```

- El QR contiene la red y la clave temporal: la cámara del celular ofrece unirse directamente.
- Si la página no se abre sola, un segundo QR lleva a `http://192.168.4.1`.
- **El resultado se muestra en la placa**, porque el celular puede perder la red temporal mientras se prueba la clave.
- Se abriría sola la primera vez, si no hay ninguna red guardada.
- Guardar varias redes y conectarse a la que esté disponible.
- La placa solo ve redes de **2,4 GHz**; la página debe decirlo.

**Seguridad:** red temporal con clave aleatoria en cada uso, activa solo cuando la pides y con cierre
automático a los 5 minutos. Las claves guardadas nunca se muestran.

**Implementación:** existe `78/esp-wifi-connect` (MIT), el portal que usaste en tu otro XiaoZhi. Pero
trae su propio control del WiFi, y en este firmware ya lo lleva `system_status`. Propongo una página propia
pequeña que entregue las credenciales a `system_status`, usando aquel como referencia.

**Extra:** la misma página, ya dentro de tu red, podría servir para cambiar servidor, brillo o
volumen, protegida con un PIN mostrado en pantalla.

## 6. Apps nuevas

| App | Idea | Esfuerzo |
|---|---|---|
| **2048 NxN** | Tablero de 3x3 a 6x6, deslizando o inclinando. Meta configurable (1024, 2048...), récord por tamaño. Reutiliza las reglas de `firmware/src/game`; la interfaz se rehace | Medio |
| **Laberinto** | Bola por inclinación, mapas circulares que aprovechan la pantalla, agujeros, cronómetro y niveles. Parte de la física de Marble | Medio |
| **Reloj** | Esfera al quedar inactivo, hora por internet, batería | Medio |
| **Control de música** | Botones para tu music-bot; requiere definir cómo hablarle sin pasar por la voz | Medio-alto |
| **Recordatorios** | Mostrar y sonar los que ya gestiona tu servidor por MQTT | Medio-alto |

En los juegos, el deslizamiento hacia arriba compite con el gesto de atrás: este se limitaría al
borde inferior y el tablero quedaría fuera de esa franja.

**Hora:** `docs/HARDWARE2.md` menciona un reloj PCF85063, pero describe la 1.75. El componente de
Waveshare para la 1.75C habla de un RTC en el bus I2C, aunque el firmware de fábrica no lo usa. Hay que
comprobarlo en la placa; mientras tanto, la hora se tomaría de internet.

### Mejoras generales

- Interfaz en español y orden de iconos por uso.
- Atenuar y apagar la pantalla por inactividad: ahorra batería y evita marcas en el AMOLED.
- Fondo negro, que en AMOLED consume menos.
- Actualización por WiFi: más adelante, porque exige reservar espacio para una segunda copia.

## 7. Cómo construirlo

| Enfoque | A favor | En contra |
|---|---|---|
| **A. Portar la fuente de la 1.75** (recomendado) | AIChats, Settings, espectro, batería y pantalla redonda ya resueltos | Hereda Brookesia 0.6; hay que adaptar la placa |
| B. Brookesia 0.8 | Framework vigente y más capacidades | Interfaz redonda por hacer, aún en desarrollo |
| C. Cada app como firmware aparte | Apps independientes | Reinicio en cada cambio; AIChats y ajustes duplicados |

### Adaptación de la 1.75 a la 1.75C

- Partir del componente de placa de la **1.75** y cambiarle los pines. El oficial de la 1.75C (3.0.0) no
  trae las funciones de voz de 24 kHz con referencia de eco que usa AIChats.
- Botón PWR por GPIO3 en lugar del expansor TCA9554, y quitar el resto de usos de ese chip.
- Cambiar los pines de reset de pantalla (GPIO1) y táctil (GPIO2) y el reloj de audio (GPIO16).
- **Anular el montaje de microSD:** en la 1.75 usa GPIO1, 2 y 3, que aquí son los reset de pantalla y
  táctil y el botón PWR.
- Ampliar la configuración de flash a 32 MB.

### Memoria flash y arranque

El menú nuevo ocuparía la partición `factory`, así que bootloader, TamaPoke y sprites quedan donde están.

| Partición | Hoy | Propuesta |
|---|---|---|
| `factory` (0x200000) | Menú Waveshare, 5,375 MB | Menú propio |
| `launcher` (0x760000) | Lanzador de arranque, 636 KB | Se elimina: TamaPoke se abre desde el menú |
| `tamapoke`, `storage`, `tpdata` | - | Sin cambios |

**Riesgo principal: el tamaño.** La fuente de la 1.75 está preparada para una partición de 8 MB y un
comentario suyo habla de unos 5,7 MB, más de lo que tenemos. Absorber `launcher` da casi 6 MB. Además se
puede quitar apps de microSD y fuentes sin uso, y optimizar por tamaño. Hay que medirlo primero.

### Otros riesgos

| Riesgo | Mitigación |
|---|---|
| Memoria RAM interna justa con XiaoZhi, WiFi y pantalla a la vez | Medirla en cada fase; no abrir el portal WiFi con AIChats activo |
| AIChats y Spec Analyzer comparten micrófonos | El código ya reserva el audio para una sola app |
| Dejar la placa inservible | Copia de fábrica; el puerto USB sigue permitiendo grabar |
| Ajustes guardados por el menú anterior | Probar conservándolos; si chocan, usar nombres propios |

Para volver al menú de fábrica **sin perder TamaPoke** hay que restaurar solo su partición. La copia
completa de 16 MB también borra la tabla actual y TamaPoke.

## 8. Orden propuesto

Cada fase termina con algo que se puede probar en la placa.

1. **Base:** compilar y arrancar la fuente portada; medir tamaño y RAM. Decide si el enfoque A es viable.
2. **WiFi por celular** y página de ajustes.
3. **AIChats** con servidor configurable y prueba de conexión.
4. **TamaPoke como icono**, sin lanzador de arranque.
5. **Motion, Pomodoro, Draw Panel y Diagnóstico.**
6. **2048 y Laberinto.**
7. **Extras:** reloj, recordatorios, control de música, actualización por WiFi.

## 9. Decisiones pendientes

| Decisión | Mi propuesta |
|---|---|
| Enfoque | A, portar la fuente de la 1.75 |
| Método WiFi | Red temporal con QR y página web |
| Lanzador de arranque | Eliminarlo y arrancar directo en el menú |
| Music Player, Calculator, Crosshair | Conservar solo Music Player si hay espacio |
| Servidor XiaoZhi por defecto | `http://192.168.1.10:8180/api/ota/`, editable |

## 10. Fuentes

- [Firmware Brookesia de la 1.75](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75/tree/main/firmware/brookesia) (commit `5481619`)
- [Repositorio de la 1.75C](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C) (commit `c2f5ee1`)
- [ESP-Brookesia](https://github.com/espressif/esp-brookesia) y su [documentación de sistemas](https://docs.espressif.com/projects/esp-brookesia/en/latest/system/index.html)
- [esp_xiaozhi](https://components.espressif.com/components/espressif/esp_xiaozhi) y [xiaozhi-esp32](https://github.com/78/xiaozhi-esp32)
- [esp-wifi-connect](https://github.com/78/esp-wifi-connect)
- [network_provisioning](https://components.espressif.com/components/espressif/network_provisioning) y [aprovisionamiento en ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.1/esp32s3/api-reference/provisioning/provisioning.html)
- Local: copia del firmware de fábrica, tu descripción del menú y `server/docs/hito1.md` de music-bot
