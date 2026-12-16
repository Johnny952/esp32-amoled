// Virtual pet fish for the Waveshare ESP32-S3-LCD-1.3-C (prism cube).
//
// The QMI8658 on this unit is partly broken (accel Y, gyro X/Y stuck), so the pet ignores the
// *direction* of motion and only uses its presence and intensity, taken from the accel X/Z channels:
//   * tap (short sharp knock, after calm) ...... food falls, the fish eats
//   * gentle rocking ........................... play: the fish swims happily, hearts
//   * strong shaking ........................... scared: it hides behind the rock
//   * very strong shaking for a while .......... dizzy: spiral eyes, swims in circles
//   * nothing for a long time .................. it falls asleep (screen dims); any motion wakes it
// Hunger and happiness evolve over time and are kept in NVS.
#include <Preferences.h>
#include "board.h"

static LGFX lcd;
static LGFX_Sprite fb(&lcd), bg(&lcd);
static QMI8658 imu;
static Preferences prefs;

// ======================================================================= helpers
static uint16_t rgb(uint32_t c) { return lgfx::color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF); }
static uint32_t mix(uint32_t a, uint32_t b, float t) {
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  auto ch = [&](int s) { return (uint32_t)(((a >> s) & 0xFF) * (1 - t) + ((b >> s) & 0xFF) * t) << s; };
  return ch(16) | ch(8) | ch(0);
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float frand(float a, float b) { return a + (b - a) * (esp_random() % 10000) / 10000.0f; }

// ======================================================================= motion intensity
// 200 Hz task: high-pass of accel X/Z (direction-free), a short energy envelope and the peak.
static volatile float energy = 0;  // ~150 ms envelope of |high-passed accel| (g)
static volatile float peak = 0;    // max high-passed sample since last read (g)

static void imuTask(void *) {
  float lx = 0, lz = 0;
  int warm = 0;  // the first samples after power-up read as 0: just track them for ~0.4 s
  TickType_t wake = xTaskGetTickCount();
  while (true) {
    if (imu.read()) {
      if (warm < 80) { warm++; lx = imu.ax; lz = imu.az; vTaskDelayUntil(&wake, pdMS_TO_TICKS(5)); continue; }
      lx += 0.01f * (imu.ax - lx);
      lz += 0.01f * (imu.az - lz);
      float hp = fabsf(imu.ax - lx) + fabsf(imu.az - lz);
      energy = energy + 0.035f * (hp - energy);
      if (hp > peak) peak = hp;
    }
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(5));
  }
}

// thresholds (g); tuned from serial logs: print "[m]" lines
constexpr float E_NOTICE = 0.025f;  // something is moving
constexpr float E_SHAKE = 0.09f;    // clearly shaking
constexpr float E_STRONG = 0.22f;   // violent shaking
constexpr float TAP_PEAK = 0.16f;   // sharp knock

enum Event { EV_NONE, EV_TAP };
static uint32_t calmSince = 0, tapPendingAt = 0;
static Event pollEvents(float e, float pk, uint32_t now) {
  if (e < E_NOTICE * 0.8f) { if (!calmSince) calmSince = now; }
  else if (e > E_NOTICE * 1.5f) calmSince = 0;
  bool wasCalm = calmSince && now - calmSince > 400;
  if (!tapPendingAt && pk > TAP_PEAK && wasCalm) tapPendingAt = now;
  if (tapPendingAt && now - tapPendingAt > 260) {
    bool shortKnock = e < E_SHAKE * 0.7f;  // a tap dies out quickly; a shake keeps the energy up
    tapPendingAt = 0;
    if (shortKnock) return EV_TAP;
  }
  return EV_NONE;
}

// ======================================================================= scene
constexpr int SAND_Y = 206;
constexpr uint32_t C_WATER_TOP = 0x2C8FC9, C_WATER_BOT = 0x0B2A52;
constexpr uint32_t C_SAND = 0xE6C98F, C_SAND_DARK = 0xB8965E;
constexpr int ROCK_X = 52, ROCK_Y = 214;  // hiding spot

static void buildBackground() {
  bg.setPsram(true);
  bg.setColorDepth(16);
  bg.createSprite(240, 240);
  for (int y = 0; y < 240; y++) bg.drawFastHLine(0, y, 240, rgb(mix(C_WATER_TOP, C_WATER_BOT, y / 220.0f)));
  // soft light rays
  for (int r = 0; r < 4; r++) {
    int x0 = 30 + r * 55;
    for (int y = 0; y < SAND_Y; y++) {
      int w = 10 + y / 10, x = x0 + y / 3;
      float k = 0.10f * (1 - y / (float)SAND_Y);
      for (int i = 0; i < w; i++) {
        int xx = x + i;
        if (xx < 0 || xx >= 240) continue;
        uint32_t base = mix(C_WATER_TOP, C_WATER_BOT, y / 220.0f);
        bg.drawPixel(xx, y, rgb(mix(base, 0xBFE9FF, k)));
      }
    }
  }
  // sand with a gentle dune
  for (int x = 0; x < 240; x++) {
    int top = SAND_Y + (int)(4 * sinf(x / 30.0f)) + (int)(2 * sinf(x / 9.0f));
    for (int y = top; y < 240; y++) bg.drawPixel(x, y, rgb(mix(C_SAND, C_SAND_DARK, (y - top) / 34.0f)));
  }
  for (int i = 0; i < 70; i++) {  // pebbles
    int x = esp_random() % 240, y = SAND_Y + 6 + esp_random() % 30;
    bg.fillCircle(x, y, 1 + esp_random() % 2, rgb(mix(C_SAND_DARK, 0x7A5C3A, frand(0, 1))));
  }
  // rock / cave on the left
  bg.fillEllipse(ROCK_X, ROCK_Y, 46, 30, rgb(0x4B5563));
  bg.fillEllipse(ROCK_X - 6, ROCK_Y - 8, 34, 20, rgb(0x6B7280));
  bg.fillEllipse(ROCK_X + 14, ROCK_Y + 6, 16, 12, rgb(0x1F2937));  // cave mouth
  bg.fillEllipse(ROCK_X - 14, ROCK_Y - 16, 12, 5, rgb(0x9CA3AF));  // highlight
  // shells and a starfish
  bg.fillEllipse(170, 226, 7, 5, rgb(0xFBCFE8));
  bg.drawLine(165, 226, 175, 226, rgb(0xF9A8D4));
  for (int a = 0; a < 5; a++) {
    float t = a * 2 * PI / 5 - PI / 2;
    bg.fillTriangle(212, 228, 212 + (int)(9 * cosf(t)), 228 + (int)(9 * sinf(t)), 212 + (int)(3 * cosf(t + 0.6f)),
                    228 + (int)(3 * sinf(t + 0.6f)), rgb(0xF97316));
  }
  bg.fillCircle(212, 228, 3, rgb(0xFB923C));
  // aerator stone (bubbles come from here)
  bg.fillRoundRect(118, SAND_Y + 2, 16, 7, 3, rgb(0x94A3B8));
}

struct Weed { float x; int h; uint32_t col; float ph; };
static Weed weeds[] = {{96, 70, 0x22C55E, 0}, {104, 52, 0x16A34A, 1.3f}, {188, 92, 0x15803D, 2.1f},
                       {198, 64, 0x4ADE80, 0.6f}, {226, 80, 0x22C55E, 3.0f}};

static void drawWeeds(float t, float sway) {
  for (auto &w : weeds) {
    float px = w.x, py = SAND_Y + 4;
    int segs = w.h / 6;
    for (int i = 1; i <= segs; i++) {
      float k = i / (float)segs;
      float x = w.x + (4 + sway * 14) * k * sinf(t * (1.3f + sway * 4) + w.ph + k * 2.2f);
      float y = SAND_Y + 4 - i * 6;
      int r = (int)(4 - 2.5f * k);
      fb.drawWideLine(px, py, x, y, r + 1, rgb(mix(w.col, 0x052e16, 0.15f + 0.3f * (1 - k))));
      px = x; py = y;
    }
  }
}

struct Bubble { float x, y, r, ph; bool live; };
static Bubble bubbles[24];
static void addBubble(float x, float y, float r) {
  for (auto &b : bubbles) if (!b.live) { b = {x, y, r, frand(0, 6.28f), true}; return; }
}
static void drawBubbles(float dt) {
  for (auto &b : bubbles) {
    if (!b.live) continue;
    b.y -= (18 + b.r * 6) * dt;
    b.ph += dt * 4;
    float x = b.x + 2.5f * sinf(b.ph);
    if (b.y < 10) { b.live = false; continue; }
    fb.drawCircle((int)x, (int)b.y, (int)b.r, rgb(0xD6F3FF));
    fb.drawPixel((int)x - (int)(b.r / 2), (int)b.y - (int)(b.r / 2), rgb(0xFFFFFF));
  }
}

static void drawSurface(float t, float amp) {  // wavy water line, choppier when shaken
  for (int x = 0; x < 240; x += 2) {
    int y = 9 + (int)((1.5f + amp * 7) * sinf(x / 14.0f + t * (2 + amp * 6))) + (int)(amp * 3 * sinf(x / 5.0f - t * 9));
    fb.drawFastVLine(x, 0, max(0, y), rgb(0x7DD3FC));
    fb.drawFastVLine(x + 1, 0, max(0, y), rgb(0x7DD3FC));
    fb.fillRect(x, y, 2, 2, rgb(0xE0F7FF));
  }
}

// ======================================================================= pet state
enum State { IDLE, PLAY, SCARED, DIZZY, EAT, SLEEP };
static const char *STATE_NAME[] = {"IDLE", "PLAY", "SCARED", "DIZZY", "EAT", "SLEEP"};
static State state = IDLE;
static uint32_t stateSince = 0;
static float hunger = 30, happy = 70;  // 0..100

struct Fish { float x = 140, y = 110, vx = 0, vy = 0, tx = 140, ty = 110, dir = 1, tail = 0; } fish;

struct Food { float x, y; bool live; };
static Food food[6];

struct Fx { float x, y, vy, life; uint8_t kind; };  // 0 heart, 1 star, 2 Z, 3 '!'
static Fx fxs[16];
static void addFx(float x, float y, uint8_t kind) {
  for (auto &f : fxs) if (f.life <= 0) { f = {x, y, -14, 1.6f, kind}; return; }
}

static void setState(State s) {
  if (s == state) return;
  Serial.printf("[fish] %s -> %s  hunger=%.0f happy=%.0f\n", STATE_NAME[state], STATE_NAME[s], hunger, happy);
  state = s;
  stateSince = millis();
  if (s == SCARED) { addFx(fish.x, fish.y - 30, 3); happy = clampf(happy - 4, 0, 100); }
  if (s == DIZZY) happy = clampf(happy - 6, 0, 100);
  if (s == SLEEP) lcd.setBrightness(45);
  else lcd.setBrightness(210);
}

static void dropFood() {
  int n = 0;
  for (auto &f : food)
    if (!f.live && n < 3) { f = {frand(60, 200), frand(14, 24), true}; n++; }
}

static void saveStats() {
  prefs.putFloat("hunger", hunger);
  prefs.putFloat("happy", happy);
}

// ======================================================================= fish drawing
static void drawFish(float t) {
  float s = 22;
  float x = fish.x, y = fish.y, d = fish.dir;
  bool sleeping = state == SLEEP;
  uint32_t body = 0xFF8C42, belly = 0xFFC48C, stripe = 0xFFFFFF, edge = 0x2B1B12;
  if (sleeping) { body = mix(body, 0x0B2A52, 0.35f); belly = mix(belly, 0x0B2A52, 0.35f); stripe = 0xC9D6E8; }
  auto X = [&](float dx) { return (int)(x + d * dx); };

  // tail (wags faster when swimming fast)
  float wag = sinf(fish.tail) * 0.45f;
  float bx = -s * 0.8f;
  float tx1 = -s * 1.55f, ty1 = -s * 0.65f, tx2 = -s * 1.55f, ty2 = s * 0.65f;
  auto rot = [&](float px, float py, float &ox, float &oy) {
    float dx = px - bx, dy = py;
    ox = bx + dx * cosf(wag) - dy * sinf(wag);
    oy = dx * sinf(wag) + dy * cosf(wag);
  };
  float ax, ay, cx, cy;
  rot(tx1, ty1, ax, ay);
  rot(tx2, ty2, cx, cy);
  fb.fillTriangle(X(bx), (int)y, X(ax), (int)(y + ay), X(cx), (int)(y + cy), rgb(mix(body, 0xE05A1B, 0.4f)));
  // dorsal fin
  fb.fillTriangle(X(-s * 0.35f), (int)(y - s * 0.5f), X(s * 0.25f), (int)(y - s * 0.55f), X(-s * 0.15f),
                  (int)(y - s * 0.95f), rgb(mix(body, 0xE05A1B, 0.3f)));
  // body
  fb.fillEllipse((int)x, (int)y, (int)s, (int)(s * 0.62f), rgb(body));
  fb.fillEllipse(X(s * 0.05f), (int)(y + s * 0.22f), (int)(s * 0.7f), (int)(s * 0.3f), rgb(belly));
  // white stripes clipped to the body outline
  for (float sx : {0.32f, -0.28f}) {
    float hh = s * 0.62f * sqrtf(1 - sx * sx) - 1;
    fb.fillRect(X(s * sx) - 2, (int)(y - hh), 5, (int)(2 * hh), rgb(stripe));
    fb.drawFastVLine(X(s * sx) - 3, (int)(y - hh), (int)(2 * hh), rgb(edge));
    fb.drawFastVLine(X(s * sx) + 3, (int)(y - hh), (int)(2 * hh), rgb(edge));
  }
  // pectoral fin (flaps)
  float flap = sinf(t * 7) * 3;
  fb.fillEllipse(X(s * 0.05f), (int)(y + s * 0.12f + flap * 0.3f), 5, (int)(3 + fabsf(flap) * 0.5f), rgb(mix(body, 0xE05A1B, 0.5f)));

  // eye
  int ex = X(s * 0.55f), ey = (int)(y - s * 0.15f);
  int er = (int)(s * (state == SCARED ? 0.26f : 0.2f));
  if (sleeping) {
    fb.drawWideLine(ex - 4, ey + 1, ex + 4, ey + 1, 1.2f, rgb(edge));
  } else if (state == DIZZY) {
    fb.fillCircle(ex, ey, er, rgb(0xFFFFFF));
    for (int i = 0; i < 3; i++) {  // spiral
      float a0 = t * 8 + i * 2.1f;
      fb.drawArc(ex, ey, 1 + i * 1.6f, 1 + i * 1.6f, (int)(a0 * 57) % 360, ((int)(a0 * 57) + 250) % 360, rgb(edge));
    }
  } else {
    fb.fillCircle(ex, ey, er, rgb(0xFFFFFF));
    float lookX = d * 1.5f, lookY = 0;
    for (auto &f : food) if (f.live) { lookY = clampf((f.y - y) / 30, -1.5f, 1.5f); break; }
    int pr = state == SCARED ? 2 : (int)(s * 0.11f);
    fb.fillCircle(ex + (int)lookX, ey + (int)lookY, pr, rgb(0x111111));
    fb.fillCircle(ex + (int)lookX - 1, ey + (int)lookY - 1, 1, rgb(0xFFFFFF));
  }
  // mouth: open when eating, smile / frown by happiness
  int mx = X(s * 0.92f), my = (int)(y + s * 0.18f);
  if (state == EAT && fmodf(t, 0.5f) < 0.25f) fb.fillCircle(mx, my, 3, rgb(edge));
  else if (happy > 60) fb.drawArc(mx - (int)(d * 3), my - 3, 4, 3, d > 0 ? 20 : 90, d > 0 ? 90 : 160, rgb(edge));
  else if (happy < 30) fb.drawArc(mx - (int)(d * 3), my + 4, 4, 3, d > 0 ? 270 : 200, d > 0 ? 340 : 270, rgb(edge));
  else fb.drawFastHLine(mx - (d > 0 ? 4 : 0), my, 4, rgb(edge));
}

static void drawHeart(int x, int y, int r, uint16_t c) {
  fb.fillCircle(x - r / 2, y, r / 2 + 1, c);
  fb.fillCircle(x + r / 2, y, r / 2 + 1, c);
  fb.fillTriangle(x - r - 1, y + 1, x + r + 1, y + 1, x, y + r + 2, c);
}

static void drawFx(float dt) {
  for (auto &f : fxs) {
    if (f.life <= 0) continue;
    f.life -= dt;
    f.y += f.vy * dt;
    switch (f.kind) {
      case 0: drawHeart((int)f.x, (int)f.y, 5, rgb(0xF43F5E)); break;
      case 1:
        fb.fillTriangle((int)f.x, (int)f.y - 5, (int)f.x - 4, (int)f.y + 3, (int)f.x + 4, (int)f.y + 3, rgb(0xFDE047));
        fb.fillTriangle((int)f.x, (int)f.y + 5, (int)f.x - 4, (int)f.y - 2, (int)f.x + 4, (int)f.y - 2, rgb(0xFDE047));
        break;
      case 2:
        fb.setFont(&fonts::FreeSansBold9pt7b);
        fb.setTextDatum(middle_center);
        fb.setTextColor(rgb(0xE0E7FF));
        fb.drawString("z", (int)f.x, (int)f.y);
        break;
      case 3:
        fb.setFont(&fonts::FreeSansBold12pt7b);
        fb.setTextDatum(middle_center);
        fb.setTextColor(rgb(0xFDE047));
        fb.drawString("!", (int)f.x, (int)f.y);
        break;
    }
  }
}

static void drawFood(float dt) {
  for (auto &f : food) {
    if (!f.live) continue;
    if (f.y < SAND_Y + 2) f.y += 16 * dt;
    fb.fillCircle((int)f.x, (int)f.y, 3, rgb(0x92400E));
    fb.fillCircle((int)f.x - 1, (int)f.y - 1, 1, rgb(0xD97706));
  }
}

static void drawHud() {
  auto bar = [&](int y, float v, uint32_t col) {
    fb.fillRoundRect(26, y - 3, 44, 6, 3, rgb(0x0B2A52));
    fb.fillRoundRect(26, y - 3, max(4, (int)(44 * v / 100)), 6, 3, rgb(col));
  };
  drawHeart(14, 18, 5, rgb(0xF43F5E));
  bar(20, happy, 0xF43F5E);
  fb.fillCircle(14, 33, 4, rgb(0x92400E));
  fb.fillCircle(13, 32, 1, rgb(0xD97706));
  bar(33, 100 - hunger, 0xF59E0B);
}

// ======================================================================= behaviour
static void newTarget() {
  fish.tx = frand(40, 200);
  fish.ty = frand(50, 180);
}

static void updateFish(float dt, float t, float e) {
  float speed = 28, steer = 1.4f;
  switch (state) {
    case IDLE:
      if (fabsf(fish.tx - fish.x) + fabsf(fish.ty - fish.y) < 12 || esp_random() % 400 == 0) newTarget();
      break;
    case PLAY:
      speed = 70; steer = 3.0f;
      if (fabsf(fish.tx - fish.x) + fabsf(fish.ty - fish.y) < 18) newTarget();
      break;
    case SCARED:
      speed = 110; steer = 5;
      fish.tx = ROCK_X + 26; fish.ty = ROCK_Y - 6;
      break;
    case DIZZY: {
      speed = 50; steer = 4;
      float a = t * 3.2f;
      fish.tx = 130 + 45 * cosf(a); fish.ty = 115 + 30 * sinf(a);
      break;
    }
    case EAT: {
      speed = 60; steer = 3;
      Food *best = nullptr;
      float bd = 1e9;
      for (auto &f : food)
        if (f.live) {
          float dd = fabsf(f.x - fish.x) + fabsf(f.y - fish.y);
          if (dd < bd) { bd = dd; best = &f; }
        }
      if (!best) { setState(IDLE); break; }
      fish.tx = best->x - fish.dir * 18; fish.ty = best->y - 3;
      if (bd < 26) {  // gulp
        best->live = false;
        hunger = clampf(hunger - 9, 0, 100);
        happy = clampf(happy + 4, 0, 100);
        addBubble(fish.x + fish.dir * 22, fish.y, 2);
        addFx(fish.x, fish.y - 26, 0);
        saveStats();
      }
      break;
    }
    case SLEEP:
      speed = 8; steer = 0.6f;
      fish.tx = 160; fish.ty = SAND_Y - 16 + 3 * sinf(t);
      break;
  }
  float ax = (fish.tx - fish.x) * steer, ay = (fish.ty - fish.y) * steer;
  fish.vx += ax * dt;
  fish.vy += ay * dt;
  if (state == PLAY || state == SCARED) {  // the water sloshes the fish around
    fish.vx += frand(-1, 1) * e * 600 * dt;
    fish.vy += frand(-1, 1) * e * 400 * dt;
  }
  float v = sqrtf(fish.vx * fish.vx + fish.vy * fish.vy);
  if (v > speed) { fish.vx *= speed / v; fish.vy *= speed / v; }
  fish.vx *= 1 - 0.9f * dt;
  fish.vy *= 1 - 1.2f * dt;
  fish.x = clampf(fish.x + fish.vx * dt, 30, 210);
  fish.y = clampf(fish.y + fish.vy * dt, 34, SAND_Y - 12);
  if (fish.vx > 4) fish.dir = 1;
  else if (fish.vx < -4) fish.dir = -1;
  fish.tail += dt * (5 + v * 0.25f);
}

// ======================================================================= main
void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.setBrightness(0);
  fb.setPsram(true);
  fb.setColorDepth(16);
  fb.createSprite(240, 240);
  buildBackground();
  bg.pushSprite(&fb, 0, 0);
  presentFlipped(lcd, fb);
  lcd.setBrightness(210);

  if (imu.begin()) {
    imu.read();
    xTaskCreatePinnedToCore(imuTask, "imu", 3072, nullptr, 2, nullptr, 0);
  } else {
    Serial.println("[fish] IMU not found: the fish will just swim");
  }
  prefs.begin("fish", false);
  hunger = prefs.getFloat("hunger", 30);
  happy = prefs.getFloat("happy", 70);
  newTarget();
  stateSince = millis();
  Serial.printf("[fish] start hunger=%.0f happy=%.0f\n", hunger, happy);
}

void loop() {
  static uint32_t last = millis(), lastLog = 0, lastSave = 0, quietSince = millis(), strongSince = 0,
                  shakeSince = 0, lastDecay = millis();
  uint32_t now = millis();
  if (now - last < 30) { delay(1); return; }
  float dt = (now - last) / 1000.0f;
  last = now;
  float t = now / 1000.0f;

  float e = energy, pk = peak;
  peak = 0;
  Event ev = pollEvents(e, pk, now);

  if (now - lastLog > 200) {
    lastLog = now;
    Serial.printf("[m] e=%.3f pk=%.3f %s fps=%.0f\n", e, pk, STATE_NAME[state], 1 / dt);
  }

  // ---- needs drift
  if (now - lastDecay > 1000) {
    lastDecay = now;
    float mins = 1 / 60.0f;
    hunger = clampf(hunger + 0.7f * mins * (state == SLEEP ? 0.4f : 1), 0, 100);  // +~42/hour
    happy = clampf(happy - (hunger > 70 ? 1.5f : 0.4f) * mins, 0, 100);
  }

  // ---- motion -> state
  if (e > E_NOTICE) quietSince = now;
  if (e > E_STRONG) { if (!strongSince) strongSince = now; } else strongSince = 0;
  if (e > E_NOTICE && e < E_STRONG) { if (!shakeSince) shakeSince = now; } else if (e < E_NOTICE) shakeSince = 0;

  if (state == SLEEP) {
    if (e > E_NOTICE * 1.4f || ev == EV_TAP) { setState(IDLE); addFx(fish.x, fish.y - 28, 3); }
  } else if (strongSince && now - strongSince > 1200) {
    setState(DIZZY);
  } else if (e > E_SHAKE && state != DIZZY) {
    setState(SCARED);
  } else if (e > E_NOTICE && shakeSince && now - shakeSince > 500 && state != SCARED && state != DIZZY) {
    setState(PLAY);
  } else if (ev == EV_TAP && state != SCARED && state != DIZZY) {
    if (hunger > 10) { dropFood(); setState(EAT); }
    else addFx(fish.x, fish.y - 26, 0);  // full: just happy to see you
  }
  // calming down
  uint32_t calm = now - quietSince;
  if (state == PLAY && calm > 1200) setState(IDLE);
  if (state == SCARED && calm > 3500) setState(IDLE);
  if (state == DIZZY && calm > 3000) setState(IDLE);
  if ((state == IDLE) && calm > 90000) setState(SLEEP);

  // state side effects
  if (state == PLAY && esp_random() % 25 == 0) { addFx(fish.x, fish.y - 26, 0); happy = clampf(happy + 0.4f, 0, 100); }
  if (state == DIZZY && esp_random() % 10 == 0) addFx(fish.x + frand(-20, 20), fish.y - 26, 1);
  if (state == SLEEP && esp_random() % 45 == 0) addFx(fish.x + fish.dir * 18, fish.y - 18, 2);
  if (state != SLEEP && esp_random() % 90 == 0) addBubble(fish.x + fish.dir * 22, fish.y - 2, frand(1.5f, 2.5f));
  if (esp_random() % (state == SLEEP ? 30 : 8) == 0) addBubble(126 + frand(-2, 2), SAND_Y, frand(1.5f, 3.5f));
  for (auto &f : food)
    if (f.live && f.y >= SAND_Y + 2 && state != EAT) f.live = false;

  updateFish(dt, t, e);

  if (now - lastSave > 60000) { lastSave = now; saveStats(); }

  // ---- render
  bg.pushSprite(&fb, 0, 0);
  float slosh = clampf(e / E_STRONG, 0, 1);
  drawSurface(t, slosh);
  drawBubbles(dt);
  drawWeeds(t, slosh);
  drawFood(dt);
  drawFish(t);
  drawFx(dt);
  drawHud();
  if (hunger > 70 && state == IDLE && fmodf(t, 6) < 2.5f) {  // thought bubble: hungry
    int bx = (int)fish.x + 18, by = (int)fish.y - 40;
    fb.fillCircle(bx - 10, by + 16, 2, rgb(0xFFFFFF));
    fb.fillCircle(bx - 5, by + 10, 3, rgb(0xFFFFFF));
    fb.fillEllipse(bx + 6, by, 13, 9, rgb(0xFFFFFF));
    fb.fillCircle(bx + 2, by, 3, rgb(0x92400E));
    fb.fillCircle(bx + 10, by + 1, 3, rgb(0x92400E));
  }
  presentFlipped(lcd, fb);
}
