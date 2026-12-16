// Hardware test: display geometry/colors + live QMI8658 readings (screen and serial).
#include "board.h"

static LGFX lcd;
static LGFX_Sprite fb(&lcd);
static QMI8658 imu;
static bool imuOk = false;

void setup() {
  Serial.begin(115200);
  pinMode(pins::RST_CONTROL, INPUT);
  Serial.printf("\n[hwtest] RST_Control(GPIO19) level at boot = %d\n", digitalRead(pins::RST_CONTROL));
  lcd.init();
  lcd.setBrightness(200);
  fb.setPsram(true);
  fb.setColorDepth(16);
  if (!fb.createSprite(240, 240)) Serial.println("[hwtest] sprite alloc FAILED");
  imuOk = imu.begin();
  Serial.printf("[hwtest] IMU %s addr=0x%02X  PSRAM=%u bytes\n", imuOk ? "OK" : "NOT FOUND", imu.addr, ESP.getPsramSize());
}

void loop() {
  if (imuOk) imu.read();
  fb.fillScreen(TFT_BLACK);
  fb.drawRect(0, 0, 240, 240, TFT_WHITE);  // edge check: all 4 lines must be visible
  fb.fillRect(0, 0, 30, 30, TFT_RED);       // top-left red
  fb.fillRect(210, 0, 30, 30, TFT_GREEN);   // top-right green
  fb.fillRect(0, 210, 30, 30, TFT_BLUE);    // bottom-left blue
  fb.fillRect(210, 210, 30, 30, TFT_YELLOW);// bottom-right yellow
  fb.setTextDatum(middle_center);
  fb.setFont(&fonts::FreeSansBold12pt7b);
  fb.setTextColor(TFT_WHITE);
  fb.drawString("ARRIBA", 120, 18);
  fb.setFont(&fonts::FreeSans9pt7b);
  fb.drawString("abajo", 120, 225);
  fb.setFont(&fonts::FreeMonoBold12pt7b);
  char s[32];
  if (imuOk) {
    snprintf(s, sizeof s, "X %+5.2f", imu.ax); fb.setTextColor(TFT_RED);    fb.drawString(s, 120, 80);
    snprintf(s, sizeof s, "Y %+5.2f", imu.ay); fb.setTextColor(TFT_GREEN);  fb.drawString(s, 120, 110);
    snprintf(s, sizeof s, "Z %+5.2f", imu.az); fb.setTextColor(TFT_CYAN);   fb.drawString(s, 120, 140);
    // bubble: moves with the x/y gravity components
    int bx = 120 + (int)(imu.ax * 60), by = 185 + (int)(imu.ay * 20);
    fb.fillCircle(bx, by, 6, TFT_MAGENTA);
  } else {
    fb.setTextColor(TFT_RED);
    fb.drawString("IMU ERROR", 120, 110);
  }
  fb.pushSprite(0, 0);
  static uint32_t last = 0;
  static uint32_t lastDump = 0;
  if (imuOk && millis() - lastDump > 2000) {
    lastDump = millis();
    Serial.print("REG");
    for (int r = 0; r <= 0x41; r++) {
      Wire.beginTransmission(imu.addr); Wire.write(r); Wire.endTransmission(false);
      Wire.requestFrom(imu.addr, (uint8_t)1);
      Serial.printf(" %02X:%02X", r, Wire.read());
    }
    Serial.println();
  }
  if (millis() - last > 250) {
    last = millis();
    Serial.printf("A %+.2f %+.2f %+.2f  G %+7.1f %+7.1f %+7.1f\n", imu.ax, imu.ay, imu.az, imu.gx, imu.gy, imu.gz);
  }
  delay(20);
}
