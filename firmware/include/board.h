// Waveshare ESP32-S3-LCD-1.3 / -C pin map and drivers.
// Pins come from docs.waveshare.com/ESP32-S3-LCD-1.3 (GPIO table) and the board schematic.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

namespace pins {
constexpr int LCD_DC = 38, LCD_CS = 39, LCD_CLK = 40, LCD_MOSI = 41, LCD_RST = 42, LCD_BL = 20;
constexpr int IMU_SDA = 47, IMU_SCL = 48, IMU_INT1 = 46, IMU_INT2 = 45;
constexpr int RGB = 15, VBAT_ADC = 6, RST_CONTROL = 19;
constexpr int EXT_SDA = 1, EXT_SCL = 2;  // external GY-521 (MPU-6050) on the header, bus Wire1
}  // namespace pins

// ---------------------------------------------------------------- display
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 panel_;
  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM light_;

 public:
  LGFX() {
    {
      auto c = bus_.config();
      c.spi_host = SPI2_HOST;
      c.spi_mode = 0;
      c.freq_write = 80000000;
      c.freq_read = 16000000;
      c.spi_3wire = true;
      c.use_lock = true;
      c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk = pins::LCD_CLK;
      c.pin_mosi = pins::LCD_MOSI;
      c.pin_miso = -1;
      c.pin_dc = pins::LCD_DC;
      bus_.config(c);
      panel_.setBus(&bus_);
    }
    {
      auto c = panel_.config();
      c.pin_cs = pins::LCD_CS;
      c.pin_rst = pins::LCD_RST;
      c.pin_busy = -1;
      c.panel_width = 240;
      c.panel_height = 240;
      c.memory_width = 240;
      c.memory_height = 320;
      c.offset_x = 0;
      c.offset_y = 0;
      c.offset_rotation = 0;
      c.readable = false;
      c.invert = true;
      c.rgb_order = false;
      c.dlen_16bit = false;
      c.bus_shared = false;
      panel_.config(c);
    }
    {
      auto c = light_.config();
      c.pin_bl = pins::LCD_BL;
      c.invert = false;
      c.freq = 20000;
      c.pwm_channel = 7;
      light_.config(c);
      panel_.setLight(&light_);
    }
    setPanel(&panel_);
  }
};

// ---------------------------------------------------------------- IMU (QMI8658)
class QMI8658 {
 public:
  float ax = 0, ay = 0, az = 0;  // g
  float gx = 0, gy = 0, gz = 0;  // deg/s
  uint8_t addr = 0;

  bool begin() {
    Wire.begin(pins::IMU_SDA, pins::IMU_SCL, 400000);
    for (uint8_t a : {0x6B, 0x6A}) {
      if (read8(a, 0x00) == 0x05) { addr = a; break; }
    }
    if (!addr) return false;
    write8(0x60, 0xB0);  // soft reset
    for (int i = 0; i < 50 && read8(addr, 0x4D) != 0x80; i++) delay(2);  // wait reset done
    write8(0x02, 0x60);  // CTRL1: address auto-increment (+ bit5 as in Waveshare examples)
    write8(0x08, 0x00);  // CTRL7: sensors off while configuring
    write8(0x03, 0x15);  // CTRL2: accel +-4g, ~235 Hz
    write8(0x04, 0x55);  // CTRL3: gyro +-512 dps, ~235 Hz
    write8(0x06, 0x00);  // CTRL5: no low-pass filter (we filter in software)
    write8(0x08, 0x03);  // CTRL7: enable accel + gyro
    delay(50);
    return true;
  }

  bool read() {
    uint8_t b[12];
    Wire.beginTransmission(addr);
    Wire.write(0x35);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(addr, (uint8_t)12) != 12) return false;
    for (auto &x : b) x = Wire.read();
    auto s16 = [&](int i) { return (int16_t)(b[i] | (b[i + 1] << 8)); };
    ax = s16(0) / 8192.0f; ay = s16(2) / 8192.0f; az = s16(4) / 8192.0f;
    gx = s16(6) / 64.0f;   gy = s16(8) / 64.0f;   gz = s16(10) / 64.0f;
    return true;
  }

 private:
  uint8_t read8(uint8_t a, uint8_t reg) {
    Wire.beginTransmission(a);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return 0xFF;
    if (Wire.requestFrom(a, (uint8_t)1) != 1) return 0xFF;
    return Wire.read();
  }
  void write8(uint8_t reg, uint8_t v) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(v);
    Wire.endTransmission();
  }
};

// The -C variant's prism mirrors the screen vertically: push the frame with its rows reversed.
inline void presentFlipped(LGFX &lcd, LGFX_Sprite &fb) {
  auto *buf = (lgfx::swap565_t *)fb.getBuffer();
  lcd.startWrite();
  lcd.setAddrWindow(0, 0, 240, 240);
  for (int y = 239; y >= 0; y--) lcd.writePixels(buf + y * 240, 240);
  lcd.endWrite();
}

// ---------------------------------------------------------------- external IMU (GY-521 / MPU-6050) on Wire1
class MPU6050 {
 public:
  float ax = 0, ay = 0, az = 0;  // g
  float gx = 0, gy = 0, gz = 0;  // deg/s
  float temp = 0;                // deg C
  uint8_t addr = 0, whoami = 0;

  // A reset in the middle of a transfer can leave the slave holding SDA low: clock it out.
  static void busRecover() {
    pinMode(pins::EXT_SDA, INPUT_PULLUP);
    pinMode(pins::EXT_SCL, OUTPUT_OPEN_DRAIN);
    for (int i = 0; i < 9 && digitalRead(pins::EXT_SDA) == LOW; i++) {
      digitalWrite(pins::EXT_SCL, LOW); delayMicroseconds(5);
      digitalWrite(pins::EXT_SCL, HIGH); delayMicroseconds(5);
    }
    pinMode(pins::EXT_SCL, INPUT_PULLUP);
  }

  bool begin(TwoWire &w = Wire1, uint32_t freq = 400000) {
    wire_ = &w;
    busRecover();
    wire_->begin(pins::EXT_SDA, pins::EXT_SCL, freq);
    for (uint8_t a : {0x68, 0x69}) {
      uint8_t id = read8(a, 0x75);
      // genuine MPU-6050 answers 0x68; common clones answer 0x70/0x72/0x98 etc.
      if (id != 0xFF && id != 0x00) { addr = a; whoami = id; break; }
    }
    if (!addr) return false;
    write8(0x6B, 0x80);  // device reset
    delay(100);
    write8(0x6B, 0x01);  // wake, clock = PLL gyro X
    write8(0x1A, 0x03);  // DLPF ~44 Hz
    write8(0x19, 0x04);  // sample rate 1 kHz / 5 = 200 Hz
    write8(0x1B, 0x08);  // gyro +-500 dps
    write8(0x1C, 0x08);  // accel +-4 g
    delay(50);
    return true;
  }

  bool read() {
    uint8_t b[14];
    wire_->beginTransmission(addr);
    wire_->write(0x3B);
    if (wire_->endTransmission(false) != 0) return false;
    if (wire_->requestFrom(addr, (uint8_t)14) != 14) return false;
    for (auto &x : b) x = wire_->read();
    auto s16 = [&](int i) { return (int16_t)((b[i] << 8) | b[i + 1]); };  // big-endian
    ax = s16(0) / 8192.0f; ay = s16(2) / 8192.0f; az = s16(4) / 8192.0f;
    temp = s16(6) / 340.0f + 36.53f;
    gx = s16(8) / 65.5f; gy = s16(10) / 65.5f; gz = s16(12) / 65.5f;
    return true;
  }

 private:
  TwoWire *wire_ = &Wire1;
  uint8_t read8(uint8_t a, uint8_t reg) {
    wire_->beginTransmission(a);
    wire_->write(reg);
    if (wire_->endTransmission(false) != 0) return 0xFF;
    if (wire_->requestFrom(a, (uint8_t)1) != 1) return 0xFF;
    return wire_->read();
  }
  void write8(uint8_t reg, uint8_t v) {
    wire_->beginTransmission(addr);
    wire_->write(reg);
    wire_->write(v);
    wire_->endTransmission();
  }
};
