# Hardware: Waveshare ESP32-S3-Touch-AMOLED-1.75C

| Parte | Detalle |
|---|---|
| Procesador | ESP32-S3R8, dos núcleos a 240 MHz, WiFi 2,4 GHz y Bluetooth LE |
| Memoria | 8 MB de PSRAM y **32 MB** de flash (leído en la placa; las fichas de la 1.75 dicen 16 MB) |
| Pantalla | AMOLED redonda de 1,75", 466x466, controlador CO5300 por QSPI |
| Táctil | CST9217, por I2C |
| Movimiento | QMI8658, acelerómetro y giroscopio, por I2C |
| Energía | AXP2101 (0x34): batería, carga y apagado |
| Audio | Altavoz con ES8311 y dos micrófonos con ES7210, que también recibe la referencia de eco |
| Botones | BOOT y PWR |
| USB | Serie y grabación nativas (303a:1001) |

**No tiene** ranura microSD ni reloj que conserve la hora al apagarse.

## Pines

| Función | GPIO |
|---|---|
| I2C (SCL, SDA) | 14, 15 |
| Pantalla (CS, reloj, datos 0 a 3, reset) | 12, 38, 4, 5, 6, 7, 1 |
| Táctil (reset, interrupción) | 2, 11 |
| Audio I2S (BCLK, MCLK, LRCLK, salida, entrada) | 9, 16, 45, 8, 10 |
| Amplificador | 46 |
| BOOT | 0 (bajo = pulsado) |
| PWR | 3 (alto = pulsado) |

## Diferencias con la 1.75

El código de Waveshare es para la 1.75. Al traer algo de ahí:

- **No montar la microSD.** La 1.75 usa los GPIO 1, 2 y 3, que aquí son los reset de pantalla y táctil y el botón PWR.
- PWR se lee por GPIO 3, no por el expansor TCA9554.
- La flash es de 32 MB.

## Aprendido en la placa

- **Ejes del acelerómetro:** derecha de la pantalla = +Y del sensor, abajo = +X. Comprobado con el Laberinto.
- **Micrófonos:** captan bajo. AIChats usa 30 dB y una ganancia extra por software.
- **Audio en tiempo real:** llamar a `sinf()` por cada muestra a 24 kHz no da el tiempo y el sonido sale cortado.
- **Flash sobre los 16 MB:** sirve para archivos, pero no se puede ejecutar código ni usar `mmap` desde ahí.
- **Leer la flash:** si `esptool` se detiene siempre en el mismo punto, usar `--no-stub`. Versiones antiguas, como la
  4.5.1, no manejan la mitad superior.
- **PWR 4 segundos** apaga la placa por hardware: el firmware no puede impedirlo.
