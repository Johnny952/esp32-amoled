// Header pin finder: every header GPIO (1..14) is an input with pull-up. Touch a hole with a wire
// from GND and the screen shows which GPIO it is. Use it with nothing else plugged into the header.
#include "board.h"

static LGFX lcd;
static LGFX_Sprite fb(&lcd);
static const int PINS[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14};
static int lastTouched = -1;
static uint32_t lastTouchedAt = 0;

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.setBrightness(200);
  fb.setPsram(true);
  fb.setColorDepth(16);
  fb.createSprite(240, 240);
  for (int p : PINS) pinMode(p, INPUT_PULLUP);
}

void loop() {
  static uint32_t prevMask = 0xFFFFFFFF;
  uint32_t mask = 0;
  for (int i = 0; i < 14; i++)
    if (digitalRead(PINS[i]) == LOW) { mask |= 1u << i; lastTouched = PINS[i]; lastTouchedAt = millis(); }
  if (mask != prevMask) {
    Serial.print("[pins] LOW:");
    for (int i = 0; i < 14; i++) if (mask & (1u << i)) Serial.printf(" GPIO%d", PINS[i]);
    Serial.println(mask ? "" : " (none)");
    prevMask = mask;
  }

  fb.fillScreen(TFT_BLACK);
  fb.setTextDatum(middle_center);
  fb.setFont(&fonts::FreeSansBold9pt7b);
  fb.setTextColor(TFT_ORANGE);
  fb.drawString("Toca un pin con GND", 120, 16);
  // big readout of the pin touched now (or the last one, dimmed)
  bool now = mask != 0;
  if (lastTouched >= 0) {
    char t[12];
    snprintf(t, sizeof t, "GPIO %d", lastTouched);
    fb.setFont(&fonts::FreeSansBold24pt7b);
    fb.setTextColor(now ? TFT_GREEN : 0x4208);
    fb.drawString(t, 120, 75);
  }
  // grid of all 14: red = currently at GND
  for (int i = 0; i < 14; i++) {
    int col = i % 7, row = i / 7;
    int x = 8 + col * 32, y = 140 + row * 44;
    bool low = mask & (1u << i);
    fb.fillRoundRect(x, y, 28, 36, 5, low ? TFT_RED : 0x2124);
    char t[4];
    snprintf(t, sizeof t, "%d", PINS[i]);
    fb.setFont(&fonts::FreeSansBold9pt7b);
    fb.setTextColor(TFT_WHITE);
    fb.drawString(t, x + 14, y + 18);
  }
  presentFlipped(lcd, fb);
  delay(20);
}
