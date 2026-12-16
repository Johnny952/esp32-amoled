// Live diagnostic for the external GY-521 (MPU-6050) on GPIO1 (SDA) / GPIO2 (SCL).
// While the bus is not healthy it shows each line's state (ALTO / BAJO / SUELTO) on screen, so the
// press-fit header can be adjusted by hand; once both lines idle high it connects to the MPU and
// shows live accel / gyro / temperature. If reads start failing it goes back to probing.
#include "board.h"

static LGFX lcd;
static LGFX_Sprite fb(&lcd);
static MPU6050 mpu;
static bool ok = false;
static int fails = 0;

enum Line { L_HIGH, L_LOW, L_FLOAT };
static Line probe(int pin) {
  pinMode(pin, INPUT_PULLUP);   delay(2); int up = digitalRead(pin);
  pinMode(pin, INPUT_PULLDOWN); delay(2); int dn = digitalRead(pin);
  pinMode(pin, INPUT);
  return up && dn ? L_HIGH : (!up && !dn ? L_LOW : L_FLOAT);
}
static const char *LNAME[] = {"ALTO (bien)", "BAJO (a GND)", "SUELTO"};
static const uint16_t LCOL[] = {TFT_GREEN, TFT_RED, TFT_YELLOW};

static void bar(int y, const char *label, float v, float range, uint32_t col) {
  fb.setFont(&fonts::Font2);
  fb.setTextDatum(middle_left);
  fb.setTextColor(TFT_WHITE);
  fb.drawString(label, 6, y);
  fb.drawRect(28, y - 5, 140, 10, 0x4208);
  fb.drawFastVLine(98, y - 7, 14, 0x8410);
  int w = (int)(70 * fmaxf(-1, fminf(1, v / range)));
  if (w > 0) fb.fillRect(98, y - 4, w, 8, col);
  else fb.fillRect(98 + w, y - 4, -w, 8, col);
  char t[16];
  snprintf(t, sizeof t, "%+7.2f", v);
  fb.setTextDatum(middle_right);
  fb.drawString(t, 236, y);
}

static void dumpRegs() {
  Serial.print("[mpu] regs");
  for (uint8_t r : {0x19, 0x1A, 0x1B, 0x1C, 0x6B, 0x6C}) {
    Wire1.beginTransmission(mpu.addr); Wire1.write(r); Wire1.endTransmission(false);
    Wire1.requestFrom(mpu.addr, (uint8_t)1);
    Serial.printf(" %02X=%02X", r, Wire1.read());
  }
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.setBrightness(200);
  fb.setPsram(true);
  fb.setColorDepth(16);
  fb.createSprite(240, 240);
}

static void probeScreen() {
  Wire1.end();
  Line sda = probe(pins::EXT_SDA), scl = probe(pins::EXT_SCL), in4 = probe(4);
  static uint32_t goodSince = 0;
  if (sda == L_HIGH && scl == L_HIGH) { if (!goodSince) goodSince = millis(); }
  else goodSince = 0;

  fb.fillScreen(TFT_BLACK);
  fb.setTextDatum(middle_center);
  fb.setFont(&fonts::FreeSansBold9pt7b);
  fb.setTextColor(TFT_ORANGE);
  fb.drawString("Revisando cables", 120, 22);
  const struct { const char *n; Line l; int y; } rows[] = {{"SDA GPIO1", sda, 70}, {"SCL GPIO2", scl, 105}, {"INT GPIO4", in4, 140}};
  for (auto &r : rows) {
    fb.setTextDatum(middle_left);
    fb.setTextColor(TFT_WHITE);
    fb.drawString(r.n, 10, r.y);
    fb.setTextDatum(middle_right);
    fb.setTextColor(LCOL[r.l]);
    fb.drawString(LNAME[r.l], 232, r.y);
  }
  fb.setFont(&fonts::Font2);
  fb.setTextDatum(middle_center);
  fb.setTextColor(0xBDF7);
  fb.drawString("SDA y SCL deben estar en ALTO", 120, 180);
  fb.drawString("Ajusta la tira de pines", 120, 198);
  presentFlipped(lcd, fb);

  static uint32_t lastLog = 0;
  if (millis() - lastLog > 500) {
    lastLog = millis();
    Serial.printf("[probe] SDA=%s SCL=%s INT=%s\n", LNAME[sda], LNAME[scl], LNAME[in4]);
  }
  if (goodSince && millis() - goodSince > 300) {  // lines steady high: try to talk to the MPU
    ok = mpu.begin(Wire1, 400000);
    fails = 0;
    Serial.printf("[mpu] %s addr=0x%02X WHO_AM_I=0x%02X\n", ok ? "FOUND" : "NOT FOUND", mpu.addr, mpu.whoami);
    if (ok) dumpRegs();
    else goodSince = 0;
  }
}

void loop() {
  if (!ok) { probeScreen(); delay(30); return; }
  static uint32_t lastLog = 0;
  if (mpu.read()) fails = 0;
  else if (++fails > 10) { Serial.println("[mpu] lost, back to probing"); ok = false; return; }

  fb.fillScreen(TFT_BLACK);
  fb.setTextDatum(top_center);
  fb.setFont(&fonts::FreeSansBold9pt7b);
  fb.setTextColor(TFT_GREEN);
  char t[48];
  snprintf(t, sizeof t, "MPU OK  0x%02X  ID 0x%02X", mpu.addr, mpu.whoami);
  fb.drawString(t, 120, 8);
  bar(55, "AX", mpu.ax, 1.2f, TFT_RED);
  bar(75, "AY", mpu.ay, 1.2f, TFT_GREEN);
  bar(95, "AZ", mpu.az, 1.2f, TFT_CYAN);
  bar(130, "GX", mpu.gx, 250, TFT_ORANGE);
  bar(150, "GY", mpu.gy, 250, TFT_YELLOW);
  bar(170, "GZ", mpu.gz, 250, TFT_MAGENTA);
  float g = sqrtf(mpu.ax * mpu.ax + mpu.ay * mpu.ay + mpu.az * mpu.az);
  snprintf(t, sizeof t, "|g| %.3f    T %.1f C", g, mpu.temp);
  fb.setTextDatum(middle_center);
  fb.setFont(&fonts::Font2);
  fb.setTextColor(TFT_WHITE);
  fb.drawString(t, 120, 205);
  presentFlipped(lcd, fb);
  if (millis() - lastLog > 100) {
    lastLog = millis();
    Serial.printf("A %+.3f %+.3f %+.3f |g| %.3f  G %+7.2f %+7.2f %+7.2f  T %.1f\n", mpu.ax, mpu.ay, mpu.az, g, mpu.gx,
                  mpu.gy, mpu.gz, mpu.temp);
  }
  delay(20);
}
