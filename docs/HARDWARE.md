# Hardware del kit: Waveshare ESP32-S3-LCD-1.3-C

Documentación de la unidad conectada a este PC. Lo marcado **[medido]** se comprobó directamente en esta placa; lo marcado **[doc]** sale de la documentación o el esquemático de Waveshare y no se ha verificado en la placa.

Última actualización: 2026-12-05.

## 1. Identificación

| | |
|---|---|
| Producto | Waveshare **ESP32-S3-LCD-1.3-C** (SKU 30559): placa ESP32-S3-LCD-1.3 con carcasa y **cubo prisma** transparente [doc] |
| Variantes | -1.3 (solo placa, SKU 30558), -1.3-B (con carcasa, SKU 29962), -1.3-C (carcasa + prisma) [doc] |
| Documentación | https://docs.waveshare.com/ESP32-S3-LCD-1.3 (la wiki antigua `www.waveshare.com/wiki/...` devuelve 403 a descargas automáticas) |
| Esquemático | https://files.waveshare.com/wiki/ESP32-S3-LCD-1.3/ESP32S3_1.3inch.pdf |
| Repositorio oficial de ejemplos | No existe en GitHub para este modelo (búsqueda del 2026-12-05) |

## 2. Microcontrolador y memoria

| | Valor |
|---|---|
| SoC | **ESP32-S3R8** (QFN56), **revisión v0.2** [medido] |
| CPU | Xtensa LX7 de doble núcleo a 240 MHz, más un núcleo LP [medido] |
| Radio | Wi-Fi 2.4 GHz y Bluetooth 5 LE, sin Bluetooth clásico. Antena cerámica en la placa [medido/doc] |
| PSRAM | **8 MB** integrada, octal, a 3,3 V ("Embedded PSRAM 8MB (AP_3v3)"); el software detecta 8 386 199 bytes [medido] |
| Flash | **16 MB** quad SPI, a 3,3 V según el eFuse. Código JEDEC: fabricante 0x20, dispositivo 0x4018 [medido]. El esquemático la lista como W25Q128 [doc] |
| Cristal | 40 MHz [medido] |
| MAC Wi-Fi | 00:00:00:00:00:00 [medido] |

## 3. USB y programación

- La placa **no usa el USB nativo del S3**. Tiene un puente USB-UART **WCH CH343P** (VID:PID `1a86:55d3`, número de serie `542A034987`) conectado a U0TXD/U0RXD (GPIO43/44) [medido/doc].
- En este PC aparece como **`/dev/ttyACM2`**. `ttyACM0` es un monitor USB Turing y `ttyACM1` unos audífonos Logitech: no tocarlos [medido].
- Hay un circuito de auto-descarga (transistores MMBT3904 en DTR/RTS), así que esptool entra y sale del bootloader solo, sin pulsar botones [medido].
- Hay que estar en el grupo `dialout` (ya configurado). Si el puerto da "Permission denied" antes de volver a iniciar sesión: `sudo chmod a+rw /dev/ttyACM2`.
- Velocidades probadas: subida a 921 600 baud y monitor serie a 115 200 baud [medido].

## 4. Mapa de pines

Fuente: la tabla de GPIO de docs.waveshare.com y el esquemático [doc]. Los que dicen **[medido]** se probaron con firmware propio.

| GPIO | Función | Notas |
|---|---|---|
| 38 | LCD **DC** | [medido] |
| 39 | LCD **CS** | [medido] |
| 40 | LCD **CLK** (SCLK) | [medido] |
| 41 | LCD **MOSI** | [medido] |
| 42 | LCD **RST** | [medido] |
| 20 | LCD **luz de fondo** (BL_PWM) | Activa en alto, mediante un transistor NPN MMBT3904. Acepta PWM a 20 kHz [medido] |
| 47 | IMU **SDA** | I²C a 400 kHz [medido] |
| 48 | IMU **SCL** | [medido] |
| 46 | IMU INT1 | Sin usar |
| 45 | IMU INT2 | Sin usar. Es un pin de *strapping* del S3 |
| 16 | microSD MISO | Modo SPI [doc] |
| 17 | microSD CS | [doc] |
| 18 | microSD MOSI | [doc] |
| 21 | microSD CLK | [doc] |
| 15 | LED RGB **WS2812B** | En el esquemático. Sin probar [doc] |
| 6 | VBAT_ADC | Divisor de la batería. La razón del divisor está por verificar [doc] |
| 19 | RST_Control | En el bloque "Switching of Power" del esquemático. Leído como entrada al arrancar = 0. **Función exacta sin confirmar**; el firmware actual no lo toca [doc/medido] |
| 43 / 44 | U0TXD / U0RXD | Al CH343P (consola serie) |
| 0 | BOOT | Pin de *strapping*. La placa no tiene botones de usuario [doc] |
| **1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14** | **Libres en el conector** | Conector macho de 2,54 mm y 13 pines. Ver la serigrafía para el orden exacto y los pines de 3V3/GND [doc] |

## 5. Pantalla

| | |
|---|---|
| Panel | LCD IPS de 1,3", **240×240**, 262K colores, controlador **ST7789V2**, SPI de 4 hilos [doc/medido] |
| Configuración que funciona (LovyanGFX) | `Panel_ST7789`, SPI2_HOST, modo 0, **80 MHz**, `invert = true`, `rgb_order = false`, memoria de 240×320, offsets 0 con rotación 0 [medido] |
| Rendimiento | Un framebuffer de 240×240×16 bit (115 KB) en PSRAM, enviado completo en cada cuadro, va fluido a unos 30–60 fps [medido] |
| **Prisma (variante -C)** | El cubo refleja la imagen **invertida verticalmente** (efecto espejo). La pantalla queda casi horizontal dentro del cubo y el prisma la proyecta hacia el frente. Solución: enviar las filas del framebuffer en orden inverso (`present()` en el código) [medido] |
| Táctil | No tiene [doc] |

## 6. Sensor de movimiento QMI8658: ⚠️ DAÑADO

| | |
|---|---|
| Chip | QST **QMI8658A** (WHO_AM_I = 0x05, revisión 0x7C) en la dirección I²C **0x6B** [medido] |
| Estado | **Defectuoso** [medido] |

Síntomas, medidos con el cubo quieto y repetidos con distintas configuraciones (con y sin reset, CTRL1 0x40/0x60, rangos de ±4 g/±512 dps y de ±16 g/±2048 dps):

- **Acelerómetro Y**: siempre `0x7FFF` (saturado a fondo de escala, en todos los rangos).
- **Giroscopio X** = `0x8000` y **giroscopio Y** = `0x7FFF`: siempre saturados.
- **Temperatura interna**: unos −47 °C (`0xD0xx`), un valor imposible.
- **Acelerómetro X y Z**: responden a la inclinación con valores razonables. En reposo, X ≈ −0,10 g y Z ≈ +0,84 g.
- El chip acepta y conserva la configuración (CTRL1–CTRL7 se leen de vuelta bien) y el estado indica datos listos (STATUS0 = 0x03).

En la práctica:
- Izquierda y derecha se detectan bien con X.
- Arriba y abajo son casi indistinguibles con solo Z, porque la pantalla está casi horizontal (función coseno). Hacia un lado Z apenas sube +0,04 g antes de volver a bajar.
- Lo que sí se detecta bien es la **existencia y la intensidad del movimiento** (cambios en X y Z).

Opciones:
1. Reclamo de garantía a Waveshare o al vendedor (no abrir ni soldar antes).
2. Reemplazo por un **GY-521 (MPU-6050)** externo: ver la sección 9.

Configuración de registros usada (por si se vuelve a probar): reset por software `0x60 = 0xB0`, esperar `0x4D == 0x80`, `CTRL1 (0x02) = 0x60`, `CTRL2 (0x03) = 0x15` (±4 g), `CTRL3 (0x04) = 0x55` (±512 dps), `CTRL5 (0x06) = 0x00`, `CTRL7 (0x08) = 0x03`. Datos desde 0x35: AX, AY, AZ, GX, GY, GZ en little-endian; ±4 g → 8192 LSB/g; ±512 dps → 64 LSB/dps.

## 7. Alimentación

| | |
|---|---|
| Entrada | USB-C (5 V) |
| Batería | Conector **MX1.25** de 2 pines para LiPo de 1 celda (3,7 V) [doc] |
| Cargador | **PL4054**, lineal. Tiene un LED de carga que se **apaga** cuando termina [doc] |
| Regulador | **ME6217C33M5G**, LDO de 3,3 V y 800 mA máximo [doc] |
| Medición de batería | GPIO6 (VBAT_ADC) a través de un divisor [doc] |
| Pendiente | Probar el funcionamiento solo con batería y averiguar si GPIO19 (RST_Control) tiene que quedar en alto para que la placa siga encendida |

## 8. Almacenamiento

- Ranura **microSD** en modo SPI (pines en la sección 4). No se ha probado [doc].
- La flash interna usa la tabla de particiones `default_16MB.csv` de Arduino: app de 6,25 MB ×2, SPIFFS de unos 3,4 MB y NVS. El juego guarda la partida, el récord y la calibración en NVS (espacio de nombres `g1024`).

## 9. Reemplazo del sensor (plan)

Módulos evaluados:

| Módulo | Chip | Mide | ¿Sirve? |
|---|---|---|---|
| **GY-521** | MPU-6050 | Acelerómetro y giroscopio de 3 ejes | ✅ Sí |
| GY-271 | HMC5883L/QMC5883L | Campo magnético | ❌ No mide la gravedad |
| GY-68 | BMP180 | Presión y temperatura | ❌ Nada que ver |

Conexión propuesta para el GY-521:

| GY-521 | Placa |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO1 (u otro libre del conector) |
| SCL | GPIO2 |
| AD0 | Al aire o a GND → dirección 0x68 |
| INT | Opcional, a otro GPIO libre |

En software se usaría un segundo bus I²C (`Wire1`) para no compartir líneas con el QMI8658 dañado. Algunos clones del MPU-6050 tienen otro WHO_AM_I (por ejemplo 0x70 o 0x72); hay que aceptarlo. El módulo mide unos 21×16 mm: hay que fijarlo bien firme a la placa o a la carcasa para que no se mueva.

## 10. Firmware y entorno de desarrollo

**Firmware de fábrica** [medido]:
- Demo que reproduce un GIF de 240×240. Compilado con Arduino-ESP32 2.0.13 (ESP-IDF v4.4.5).
- Respaldo completo: `backup/firmware_original_16MB.bin` (16 MB, SHA-256 `1b11599f502212b76d30b21d92b0c6ed49ea1321ea0ebdffdee73800094cdb28`).
- Para restaurarlo:

```sh
uvx --from esptool esptool --port /dev/ttyACM2 -b 921600 write-flash 0 backup/firmware_original_16MB.bin
```

**Entorno**:
- **PlatformIO** ejecutado con `uvx platformio`, sin instalación global. Los toolchains quedan en `.tools/platformio`.
- Plataforma `espressif32@6.9.0` (Arduino-ESP32 2.0.x), placa `esp32-s3-devkitc-1` con 16 MB de flash y `memory_type = qio_opi`.
- Librería: LovyanGFX 1.2.7.
- Proyecto en `firmware/`. Cada programa es un entorno:

```sh
cd firmware
uvx platformio run -e <env>              # compilar
uvx platformio run -e <env> -t upload    # compilar y cargar
uvx platformio device monitor            # consola serie (cerrarla antes de cargar)
```

| Entorno | Qué es |
|---|---|
| `hwtest` | Prueba de hardware: colores en las esquinas y lecturas del sensor en pantalla y por serie |
| `game` | Juego 1024 (reglas del 2048) controlado por inclinación. Funciona; los movimientos son poco fiables por el sensor (sección 6) |
| `fish` | Mascota virtual (pez) que reacciona a la presencia y la intensidad del movimiento |

El código común del hardware (pines, pantalla y driver del QMI8658) está en `firmware/include/board.h`.
