// 1024 for the Waveshare ESP32-S3-LCD-1.3-C (prism cube).
// 2048 rules, 4x4 board, you win when a 1024 tile appears. Moves come from tilting the cube.
//
// Notes on this unit:
//  * The prism mirrors the screen vertically, so every frame is pushed with its rows reversed.
//  * The QMI8658's Y accel channel (and gyro X/Y) are stuck at full scale, so tilt is read only
//    from accel X and Z. Directions are learnt in a calibration wizard (first boot, or hold any
//    tilt for 4 s) and stored in NVS; a move is the calibrated direction closest to the current tilt.
#include <Preferences.h>
#include "board.h"

static LGFX lcd;
static LGFX_Sprite fb(&lcd);
static QMI8658 imu;
static Preferences prefs;

// ======================================================================= colors / helpers
static uint16_t rgb(uint32_t c) { return lgfx::color565((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF); }
static uint32_t mix(uint32_t a, uint32_t b, float t) {
  auto ch = [&](int s) { return (uint32_t)(((a >> s) & 0xFF) * (1 - t) + ((b >> s) & 0xFF) * t) << s; };
  return ch(16) | ch(8) | ch(0);
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float easeOut(float t) { t = clampf(t, 0, 1); return 1 - (1 - t) * (1 - t) * (1 - t); }

constexpr uint32_t C_BG_TOP = 0x14173A, C_BG_BOT = 0x0A0C1E;
constexpr uint32_t C_BOARD = 0x23285A, C_CELL = 0x2E3470, C_PILL = 0x23285A;
constexpr uint32_t C_TEXT = 0xF4F1FF, C_MUTED = 0x9AA0D0, C_GOLD = 0xFFC94A;

// tile colors by exponent (2^1 .. 2^10), dark-theme palette
static const uint32_t TILE[11] = {0x000000, 0x5EEAD4, 0x60A5FA, 0x818CF8, 0xC084FC, 0xF472B6,
                                  0xFB7185, 0xFB923C, 0xFBBF24, 0xA3E635, 0xFFD34D};
static const uint32_t TILE_TXT_DARK = 0x10132E;

// ======================================================================= layout
constexpr int BOARD_X = 25, BOARD_Y = 46, TILE_SZ = 40, GAP = 6, BOARD_SZ = 4 * TILE_SZ + 5 * GAP;  // 190
static int cellX(float c) { return BOARD_X + GAP + (int)(c * (TILE_SZ + GAP)); }
static int cellY(float r) { return BOARD_Y + GAP + (int)(r * (TILE_SZ + GAP)); }

// ======================================================================= game state
enum Dir : int8_t { UP = 0, DOWN = 1, LEFT = 2, RIGHT = 3, NONE = -1 };
static const char *DIR_NAME[4] = {"ARRIBA", "ABAJO", "IZQUIERDA", "DERECHA"};
constexpr uint8_t WIN_EXP = 10;  // 2^10 = 1024

static uint8_t board[4][4];  // exponent, 0 = empty
static uint32_t score = 0, best = 0;

struct Anim {
  int8_t fr, fc, tr, tc;
  uint8_t exp;
  enum Kind : uint8_t { SLIDE, POP, SPAWN } kind;
};
static Anim anims[48];
static int nAnims = 0;
static uint32_t animStart = 0;
constexpr uint32_t SLIDE_MS = 110, POP_MS = 140;
static bool animating = false;

enum Screen { PLAY, WIN, OVER, CALIB };
static Screen screen = PLAY;
static uint32_t screenSince = 0;

static void spawnTile(bool animate) {
  int empty[16], n = 0;
  for (int i = 0; i < 16; i++) if (!board[i / 4][i % 4]) empty[n++] = i;
  if (!n) return;
  int i = empty[esp_random() % n];
  uint8_t e = (esp_random() % 10 == 0) ? 2 : 1;
  board[i / 4][i % 4] = e;
  if (animate && nAnims < 48) anims[nAnims++] = {(int8_t)(i / 4), (int8_t)(i % 4), (int8_t)(i / 4), (int8_t)(i % 4), e, Anim::SPAWN};
}

static bool canMove() {
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 4; c++) {
      if (!board[r][c]) return true;
      if (c < 3 && board[r][c] == board[r][c + 1]) return true;
      if (r < 3 && board[r][c] == board[r + 1][c]) return true;
    }
  return false;
}
static bool hasWon() {
  for (auto &row : board) for (uint8_t v : row) if (v >= WIN_EXP) return true;
  return false;
}

static void saveGame() {
  prefs.putBytes("board", board, sizeof board);
  prefs.putUInt("score", score);
  prefs.putUInt("best", best);
}

static void newGame() {
  memset(board, 0, sizeof board);
  score = 0;
  nAnims = 0;
  spawnTile(true);
  spawnTile(true);
  animating = true;
  animStart = millis();
  screen = PLAY;
  screenSince = millis();
  saveGame();
}

// Slides the board; fills anims with SLIDE (every moving/staying tile) + POP (merge results).
static bool doMove(Dir d) {
  nAnims = 0;
  bool moved = false;
  for (int line = 0; line < 4; line++) {
    // walk the line starting from the side tiles move toward
    int rr[4], cc[4];
    for (int k = 0; k < 4; k++) {
      switch (d) {
        case LEFT:  rr[k] = line; cc[k] = k; break;
        case RIGHT: rr[k] = line; cc[k] = 3 - k; break;
        case UP:    rr[k] = k; cc[k] = line; break;
        default:    rr[k] = 3 - k; cc[k] = line; break;
      }
    }
    uint8_t out[4] = {0, 0, 0, 0};
    bool merged[4] = {false, false, false, false};
    int w = -1;
    for (int k = 0; k < 4; k++) {
      uint8_t v = board[rr[k]][cc[k]];
      if (!v) continue;
      int dest;
      if (w >= 0 && out[w] == v && !merged[w]) {
        dest = w;
        out[w]++;
        merged[w] = true;
        score += 1u << out[w];
      } else {
        dest = ++w;
        out[w] = v;
      }
      if (dest != k) moved = true;
      anims[nAnims++] = {(int8_t)rr[k], (int8_t)cc[k], (int8_t)rr[dest], (int8_t)cc[dest], v, Anim::SLIDE};
    }
    for (int k = 0; k < 4; k++) {
      board[rr[k]][cc[k]] = out[k];
      if (merged[k]) anims[nAnims++] = {(int8_t)rr[k], (int8_t)cc[k], (int8_t)rr[k], (int8_t)cc[k], out[k], Anim::POP};
    }
  }
  if (!moved) { nAnims = 0; return false; }
  if (score > best) best = score;
  spawnTile(true);
  animating = true;
  animStart = millis();
  saveGame();
  return true;
}

// ======================================================================= tilt input
// Left/right: accel X, which changes roughly linearly with the tilt; learnt as held poses.
// Up/down: only accel Z is usable, and the screen rests close to level, so Z barely changes and
// eventually moves the same way for both directions. What does differ is the *onset*: tilting one
// way Z starts rising, the other way it starts falling. A move fires on that first change, then
// input locks until the cube rests again.
struct Calib {
  uint32_t magic;
  float rx, rz;          // rest
  float leftX, rightX;   // X offset from rest at a comfortable left / right tilt
  float upSign;          // +1: tilting "up" makes Z rise; -1: makes it fall
};
constexpr uint32_t CAL_MAGIC = 0x1024CA12;
static Calib cal;
static bool calOk = false;

// The side where Z rises has very little travel (~+0.04 g on this unit before the screen passes
// level), so it gets a much lower threshold than the falling side.
constexpr float Z_ONSET_RISE = 0.022f;  // g of Z rise that fires
constexpr float Z_ONSET_FALL = 0.045f;  // g of Z fall that fires
constexpr float Z_NEUTRAL = 0.014f;     // |dz| considered resting
constexpr float X_GATE = 0.10f;      // up/down only while the lateral tilt is small

static volatile float fx = 0, fz = 0;  // filtered accel, updated at 200 Hz by imuTask
static bool armed = false;    // must return to neutral between moves
static uint32_t neutralSince = 0, tiltSince = 0;
static Dir heldDir = NONE;
static float tiltStrength = 0;  // 0..1 progress toward a move, for the edge glow
static Dir tiltDir = NONE;

static void imuTask(void *) {
  TickType_t wake = xTaskGetTickCount();
  while (true) {
    if (imu.read()) {
      fx = fx + 0.2f * (imu.ax - fx);
      fz = fz + 0.2f * (imu.az - fz);
    }
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(5));
  }
}
static void readImu() {}  // sampling happens in imuTask

// direction the cube is leaning toward and its progress (1 = fires)
static Dir classify(float &progress) {
  float ox = fx - cal.rx, oz = fz - cal.rz;
  float pl = ox / (0.55f * cal.leftX), pr = ox / (0.55f * cal.rightX);
  float pu = 0, pd = 0;
  if (fabsf(ox) < X_GATE) {
    float pz = oz > 0 ? oz / Z_ONSET_RISE : -oz / Z_ONSET_FALL;  // progress on whichever side Z moved
    bool towardUp = (oz > 0) == (cal.upSign > 0);
    (towardUp ? pu : pd) = pz;
  }
  Dir d = NONE;
  progress = 0.0f;
  const float ps[4] = {pu, pd, pl, pr};
  for (int k = 0; k < 4; k++) if (ps[k] > progress) { progress = ps[k]; d = (Dir)k; }
  return d;
}

static bool isNeutral() {
  float ox = fx - cal.rx, oz = fz - cal.rz;
  float xr = 0.30f * fminf(fabsf(cal.leftX), fabsf(cal.rightX));
  return fabsf(ox) < fmaxf(0.03f, xr) && fabsf(oz) < Z_NEUTRAL;
}

// returns a move once per tilt; also tracks a long hold (for recalibration)
static Dir pollTilt(uint32_t &holdMs) {
  float p;
  Dir d = classify(p);
  uint32_t now = millis();
  tiltDir = d;
  tiltStrength = armed ? clampf(p, 0, 1) : 0;
  // follow slow drift of the resting pose (the cube moved on the desk): when still and below a trigger
  static float lx = 0, lz = 0;
  static uint32_t stillSince = 0;
  bool still = fabsf(fx - lx) + fabsf(fz - lz) < 0.006f;
  lx = fx; lz = fz;
  if (!still) stillSince = 0;
  else if (!stillSince) stillSince = now;
  if (stillSince && now - stillSince > 1200 && p < 0.6f) {
    cal.rx += 0.02f * (fx - cal.rx);
    cal.rz += 0.02f * (fz - cal.rz);
  }
  // long hold of a strong left/right tilt (for recalibration)
  static uint32_t strongSince = 0;
  if (fabsf(fx - cal.rx) > 0.8f * fminf(fabsf(cal.leftX), fabsf(cal.rightX))) {
    if (!strongSince) strongSince = now;
    holdMs = now - strongSince;
  } else {
    strongSince = 0;
    holdMs = 0;
  }
  if (isNeutral()) {
    if (!neutralSince) neutralSince = now;
    if (now - neutralSince > 180) armed = true;  // must rest briefly (avoids double moves)
    heldDir = NONE;
    return NONE;
  }
  neutralSince = 0;
  if (d != NONE && p >= 1.0f) {
    if (heldDir != d) { heldDir = d; tiltSince = now; }
    if (armed && now - tiltSince > 30) { armed = false; return d; }
  } else {
    heldDir = NONE;
  }
  return NONE;
}

// ======================================================================= drawing
static void present() {  // push the frame with rows reversed (prism mirrors vertically)
  auto *buf = (lgfx::swap565_t *)fb.getBuffer();
  lcd.startWrite();
  lcd.setAddrWindow(0, 0, 240, 240);
  for (int y = 239; y >= 0; y--) lcd.writePixels(buf + y * 240, 240);
  lcd.endWrite();
}

static void drawBackground() {
  for (int y = 0; y < 240; y += 4) fb.fillRect(0, y, 240, 4, rgb(mix(C_BG_TOP, C_BG_BOT, y / 240.0f)));
}

static void darken(float k) {  // dim the whole frame (overlay backdrop)
  auto *p = (uint16_t *)fb.getBuffer();
  int mul = (int)(k * 256);
  for (int i = 0; i < 240 * 240; i++) {
    uint16_t v = __builtin_bswap16(p[i]);
    int r = ((v >> 11) & 31) * mul >> 8, g = ((v >> 5) & 63) * mul >> 8, b = (v & 31) * mul >> 8;
    p[i] = __builtin_bswap16((r << 11) | (g << 5) | b);
  }
}

static const lgfx::IFont *fitFont(const char *s, int maxW) {
  static const lgfx::IFont *fonts[] = {&fonts::FreeSansBold18pt7b, &fonts::FreeSansBold12pt7b, &fonts::FreeSansBold9pt7b};
  for (auto f : fonts) {
    fb.setFont(f);
    if (fb.textWidth(s) <= maxW) return f;
  }
  return &fonts::Font2;
}

static void drawTile(int cx, int cy, float scale, uint8_t e) {
  int s = (int)(TILE_SZ * scale);
  if (s < 4) return;
  int x = cx - s / 2, y = cy - s / 2, r = max(3, s / 6);
  uint32_t col = TILE[min<int>(e, 10)];
  if (e >= WIN_EXP) {  // golden glow around the winning tile
    float pulse = 0.5f + 0.5f * sinf(millis() / 180.0f);
    fb.fillSmoothRoundRect(x - 3, y - 3, s + 6, s + 6, r + 3, rgb(mix(C_BOARD, C_GOLD, 0.35f + 0.35f * pulse)));
  }
  fb.fillSmoothRoundRect(x, y + 2, s, s, r, rgb(mix(col, 0x000000, 0.45f)));  // bottom shadow (3D)
  fb.fillSmoothRoundRect(x, y, s, s, r, rgb(col));
  fb.fillSmoothRoundRect(x + 3, y + 2, s - 6, max(2, s / 5), r / 2, rgb(mix(col, 0xFFFFFF, 0.30f)));  // gloss
  char t[8];
  snprintf(t, sizeof t, "%u", 1u << e);
  fb.setFont(fitFont(t, s - 6));
  fb.setTextDatum(middle_center);
  fb.setTextColor(rgb(TILE_TXT_DARK));
  fb.drawString(t, cx, cy + 1);
}

static void drawPill(int x, int w, const char *label, uint32_t value) {
  fb.fillSmoothRoundRect(x, 7, w, 32, 8, rgb(C_PILL));
  fb.setTextDatum(top_center);
  fb.setFont(&fonts::Font0);
  fb.setTextColor(rgb(C_MUTED));
  fb.drawString(label, x + w / 2, 10);
  char t[12];
  snprintf(t, sizeof t, "%lu", (unsigned long)value);
  fb.setFont(&fonts::FreeSansBold9pt7b);
  if (fb.textWidth(t) > w - 6) fb.setFont(&fonts::Font2);
  fb.setTextColor(rgb(C_TEXT));
  fb.drawString(t, x + w / 2, 20);
}

static void drawHeader() {
  fb.setFont(&fonts::FreeSansBold18pt7b);
  fb.setTextDatum(middle_left);
  fb.setTextColor(rgb(mix(C_GOLD, 0x000000, 0.5f)));
  fb.drawString("1024", 9, 25);
  fb.setTextColor(rgb(C_GOLD));
  fb.drawString("1024", 8, 23);
  drawPill(108, 62, "PUNTOS", score);
  drawPill(174, 60, "MEJOR", best);
}

static void drawTiltGlow() {
  if (tiltDir == NONE || tiltStrength < 0.15f || animating || screen != PLAY) return;
  uint16_t c = rgb(mix(C_BOARD, 0x7DD3FC, tiltStrength));
  int a = BOARD_X, b = BOARD_Y, s = BOARD_SZ;
  switch (tiltDir) {
    case UP:    fb.fillSmoothRoundRect(a + 20, b - 6, s - 40, 4, 2, c); break;
    case DOWN:  fb.fillSmoothRoundRect(a + 20, b + s + 2, s - 40, 4, 2, c); break;
    case LEFT:  fb.fillSmoothRoundRect(a - 6, b + 20, 4, s - 40, 2, c); break;
    case RIGHT: fb.fillSmoothRoundRect(a + s + 2, b + 20, 4, s - 40, 2, c); break;
    default: break;
  }
}

static void drawBoard() {
  fb.fillSmoothRoundRect(BOARD_X, BOARD_Y, BOARD_SZ, BOARD_SZ, 10, rgb(C_BOARD));
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 4; c++) fb.fillSmoothRoundRect(cellX(c), cellY(r), TILE_SZ, TILE_SZ, 7, rgb(C_CELL));

  uint32_t t = millis() - animStart;
  if (!animating) {
    for (int r = 0; r < 4; r++)
      for (int c = 0; c < 4; c++)
        if (board[r][c]) drawTile(cellX(c) + TILE_SZ / 2, cellY(r) + TILE_SZ / 2, 1.0f, board[r][c]);
    return;
  }
  bool hasSlide = false;
  for (int i = 0; i < nAnims; i++) hasSlide |= anims[i].kind == Anim::SLIDE;
  uint32_t phase2 = hasSlide ? SLIDE_MS : 0;
  if (t < phase2) {  // sliding
    float k = easeOut((float)t / SLIDE_MS);
    for (int i = 0; i < nAnims; i++) {
      auto &a = anims[i];
      if (a.kind != Anim::SLIDE) continue;
      float r = a.fr + (a.tr - a.fr) * k, c = a.fc + (a.tc - a.fc) * k;
      drawTile(cellX(c) + TILE_SZ / 2, cellY(r) + TILE_SZ / 2, 1.0f, a.exp);
    }
    return;
  }
  // settled board, with merge pops and spawns animating in
  float k = (float)(t - phase2) / POP_MS;
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 4; c++) {
      if (!board[r][c]) continue;
      float scale = 1.0f;
      for (int i = 0; i < nAnims; i++) {
        auto &a = anims[i];
        if (a.tr != r || a.tc != c) continue;
        if (a.kind == Anim::POP) scale = 1.0f + 0.18f * sinf(clampf(k, 0, 1) * PI);
        if (a.kind == Anim::SPAWN) scale = easeOut(k);
      }
      drawTile(cellX(c) + TILE_SZ / 2, cellY(r) + TILE_SZ / 2, scale, board[r][c]);
    }
  if (k >= 1) animating = false;
}

// confetti for the win screen
struct Bit { float x, y, vx, vy; uint32_t col; };
static Bit confetti[60];
static void initConfetti() {
  for (auto &b : confetti) {
    b = {(float)(esp_random() % 240), -(float)(esp_random() % 240), ((int)(esp_random() % 100) - 50) / 60.0f,
         1.0f + (esp_random() % 100) / 50.0f, TILE[1 + esp_random() % 10]};
  }
}
static void drawConfetti() {
  for (auto &b : confetti) {
    b.x += b.vx; b.y += b.vy;
    if (b.y > 245) { b.y = -5; b.x = esp_random() % 240; }
    fb.fillRect((int)b.x, (int)b.y, 4, 3, rgb(b.col));
  }
}

static void drawOverlay(const char *title, uint32_t titleCol, const char *sub) {
  darken(0.35f);
  fb.fillSmoothRoundRect(24, 64, 192, 112, 14, rgb(0x1A1E48));
  fb.drawRoundRect(24, 64, 192, 112, 14, rgb(mix(titleCol, 0x1A1E48, 0.4f)));
  fb.setTextDatum(middle_center);
  fb.setFont(&fonts::FreeSansBold18pt7b);
  fb.setTextColor(rgb(titleCol));
  fb.drawString(title, 120, 96);
  char t[32];
  snprintf(t, sizeof t, "%lu puntos", (unsigned long)score);
  fb.setFont(&fonts::FreeSansBold9pt7b);
  fb.setTextColor(rgb(C_TEXT));
  fb.drawString(t, 120, 128);
  if (millis() - screenSince > 1200) {
    fb.setFont(&fonts::Font2);
    fb.setTextColor(rgb(C_MUTED));
    fb.drawString(sub, 120, 156);
  }
}

static void drawHoldRing(uint32_t holdMs) {  // feedback while holding a tilt to recalibrate
  if (holdMs < 1500) return;
  float k = clampf((holdMs - 1500) / 2500.0f, 0, 1);
  fb.fillSmoothRoundRect(40, 200, 160, 30, 8, rgb(0x1A1E48));
  fb.fillSmoothRoundRect(44, 222, (int)(152 * k), 4, 2, rgb(0x7DD3FC));
  fb.setFont(&fonts::Font2);
  fb.setTextDatum(middle_center);
  fb.setTextColor(rgb(C_TEXT));
  fb.drawString("Manten para recalibrar", 120, 210);
}

// ======================================================================= calibration wizard
static void drawArrow(Dir d, uint16_t col) {
  int cx = 120, cy = 128;
  switch (d) {
    case UP:    fb.fillTriangle(cx, cy - 46, cx - 30, cy - 10, cx + 30, cy - 10, col); fb.fillRect(cx - 10, cy - 12, 20, 44, col); break;
    case DOWN:  fb.fillTriangle(cx, cy + 46, cx - 30, cy + 10, cx + 30, cy + 10, col); fb.fillRect(cx - 10, cy - 32, 20, 44, col); break;
    case LEFT:  fb.fillTriangle(cx - 46, cy, cx - 10, cy - 30, cx - 10, cy + 30, col); fb.fillRect(cx - 12, cy - 10, 44, 20, col); break;
    case RIGHT: fb.fillTriangle(cx + 46, cy, cx + 10, cy - 30, cx + 10, cy + 30, col); fb.fillRect(cx - 32, cy - 10, 44, 20, col); break;
    default: break;
  }
}

static float calRx = 0, calRz = 0;  // rest during calibration (for the live dot)
static bool calHaveRest = false, calDotOk = false;

static void calibFrame(const char *l1, const char *l2, Dir arrow, float progress) {
  drawBackground();
  fb.setTextDatum(middle_center);
  fb.setFont(&fonts::FreeSansBold12pt7b);
  fb.setTextColor(rgb(C_GOLD));
  fb.drawString("Calibrar", 120, 20);
  fb.setFont(&fonts::FreeSansBold9pt7b);
  fb.setTextColor(rgb(C_TEXT));
  fb.drawString(l1, 120, 50);
  if (arrow != NONE) drawArrow(arrow, rgb(TILE[2]));
  else fb.fillSmoothCircle(120, 128, 12 + (int)(6 * sinf(millis() / 200.0f)), rgb(TILE[1]));
  if (calHaveRest) {  // live tilt dot: centre = rest; green when the pose is accepted
    fb.drawCircle(120, 128, 52, rgb(C_CELL));
    int dx = (int)clampf((fx - calRx) * 200, -60, 60), dz = (int)clampf((fz - calRz) * 600, -60, 60);
    fb.fillSmoothCircle(120 + dx, 128 + dz, 7, rgb(calDotOk ? 0x4ADE80 : C_GOLD));
  }
  fb.setFont(&fonts::Font2);
  fb.setTextColor(rgb(C_MUTED));
  fb.drawString(l2, 120, 200);
  fb.fillSmoothRoundRect(40, 218, 160, 6, 3, rgb(C_BOARD));
  fb.fillSmoothRoundRect(40, 218, max(6, (int)(160 * clampf(progress, 0, 1))), 6, 3, rgb(TILE[1]));
  present();
}

// waits until pred() holds with a steady reading for `ms`, returns the average reading
template <typename P>
static void waitStable(const char *l1, const char *l2, Dir arrow, uint32_t ms, P pred, float &ax, float &az,
                       float maxJitter = 0.02f) {
  uint32_t since = 0;
  float sx = 0, sz = 0, px = fx, pz = fz;
  int n = 0;
  while (true) {
    readImu();
    float jitter = fabsf(fx - px) + fabsf(fz - pz);
    px = fx; pz = fz;
    calDotOk = pred();
    if (calDotOk && jitter < maxJitter) {
      if (!since) { since = millis(); sx = sz = 0; n = 0; }
      sx += fx; sz += fz; n++;
      if (millis() - since >= ms) { ax = sx / n; az = sz / n; return; }
    } else {
      since = 0;
    }
    static uint32_t lastLog = 0;
    if (millis() - lastLog > 250) {
      lastLog = millis();
      Serial.printf("[cal] %s | x=%+.3f z=%+.3f ok=%d\n", l1, fx, fz, calDotOk);
    }
    calibFrame(l1, l2, arrow, since ? (millis() - since) / (float)ms : 0);
    delay(10);
  }
}

// waits for the first clear Z change with the lateral tilt small; returns its sign
static float waitZOnset(const char *l1, const char *l2, Dir arrow, float rx, float rz) {
  uint32_t since = 0;
  float sign = 0;
  while (true) {
    readImu();
    float ox = fx - rx, oz = fz - rz;
    float sg = 0;
    if (fabsf(ox) < X_GATE) sg = oz > Z_ONSET_RISE ? 1.0f : (oz < -Z_ONSET_FALL ? -1.0f : 0.0f);
    calDotOk = sg != 0;
    if (sg != 0 && sg == sign) {
      if (millis() - since > 60) return sign;
    } else {
      sign = sg;
      since = millis();
    }
    static uint32_t lastLog = 0;
    if (millis() - lastLog > 250) {
      lastLog = millis();
      Serial.printf("[cal] %s | x=%+.3f z=%+.3f\n", l1, fx, fz);
    }
    calibFrame(l1, l2, arrow, calDotOk ? clampf((millis() - since) / 60.0f, 0, 1) : 0);
    delay(10);
  }
}

static void backToCentre(float rx, float rz) {
  float x, z;
  waitStable("Vuelve al centro", "y dejalo quieto", NONE, 400, [&] {
    return fabsf(fx - rx) < 0.04f && fabsf(fz - rz) < Z_NEUTRAL;
  }, x, z);
}

static void runCalibration() {
  screen = CALIB;
  Calib c{};
  c.magic = CAL_MAGIC;
  float x, z;
  calHaveRest = false;
  waitStable("Deja el cubo quieto", "en su posicion normal", NONE, 1500, [] { return true; }, x, z, 0.008f);
  c.rx = x; c.rz = z;
  calRx = x; calRz = z; calHaveRest = true;

  for (Dir d : {LEFT, RIGHT}) {
    float other = d == RIGHT ? c.leftX : 0;
    waitStable(d == LEFT ? "Inclina a la IZQUIERDA" : "Inclina a la DERECHA", "y mantenlo ahi", d, 600, [&] {
      float ox = fx - c.rx;
      return fabsf(ox) > 0.12f && (other == 0 || ox * other < 0);  // right must be opposite to left
    }, x, z);
    (d == LEFT ? c.leftX : c.rightX) = x - c.rx;
    backToCentre(c.rx, c.rz);
  }

  c.upSign = waitZOnset("Inclina hacia ARRIBA", "despacio, basta con un poco", UP, c.rx, c.rz);
  backToCentre(c.rx, c.rz);
  while (true) {
    float s = waitZOnset("Inclina hacia ABAJO", "despacio, basta con un poco", DOWN, c.rx, c.rz);
    if (s == -c.upSign) break;
    uint32_t t0 = millis();
    while (millis() - t0 < 1800) { readImu(); calibFrame("Eso fue ARRIBA", "inclina hacia el lado contrario", DOWN, 0); delay(10); }
    backToCentre(c.rx, c.rz);
  }
  backToCentre(c.rx, c.rz);

  cal = c;
  calOk = true;
  prefs.putBytes("cal", &cal, sizeof cal);
  Serial.printf("[1024] calib rest(%.3f,%.3f) leftX=%+.3f rightX=%+.3f upSign=%+.0f\n", cal.rx, cal.rz, cal.leftX,
                cal.rightX, cal.upSign);
  armed = false;
  neutralSince = 0;
  screen = hasWon() ? WIN : (canMove() ? PLAY : OVER);
  screenSince = millis();
}

// ======================================================================= main
void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.setBrightness(0);
  fb.setPsram(true);
  fb.setColorDepth(16);
  fb.createSprite(240, 240);
  drawBackground();
  present();
  lcd.setBrightness(210);

  if (!imu.begin()) {
    fb.setTextDatum(middle_center);
    fb.setFont(&fonts::FreeSansBold9pt7b);
    fb.setTextColor(TFT_RED);
    fb.drawString("Sensor no encontrado", 120, 120);
    present();
    while (true) delay(1000);
  }
  imu.read();
  fx = imu.ax; fz = imu.az;
  xTaskCreatePinnedToCore(imuTask, "imu", 3072, nullptr, 2, nullptr, 0);
  delay(100);

  prefs.begin("g1024", false);
  best = prefs.getUInt("best", 0);
  calOk = prefs.getBytes("cal", &cal, sizeof cal) == sizeof cal && cal.magic == CAL_MAGIC;
  bool restored = prefs.getBytes("board", board, sizeof board) == sizeof board;
  score = prefs.getUInt("score", 0);
  if (!restored || hasWon() || !canMove() || score == 0) newGame();
  Serial.printf("[1024] start: calib=%d best=%lu score=%lu\n", calOk, (unsigned long)best, (unsigned long)score);
  if (!calOk) runCalibration();
}

void loop() {
  static uint32_t lastFrame = 0;
  readImu();
  uint32_t holdMs = 0;
  Dir move = pollTilt(holdMs);

  if (holdMs > 4000) { runCalibration(); return; }

  switch (screen) {
    case PLAY:
      if (move != NONE && !animating) {
        if (doMove(move)) Serial.printf("[1024] %s score=%lu\n", DIR_NAME[move], (unsigned long)score);
      }
      if (!animating && nAnims) {
        nAnims = 0;
        if (hasWon()) { screen = WIN; screenSince = millis(); initConfetti(); }
        else if (!canMove()) { screen = OVER; screenSince = millis(); }
      }
      break;
    case WIN:
    case OVER:
      if (move != NONE && millis() - screenSince > 1200) newGame();
      break;
    default: break;
  }

  if (millis() - lastFrame < 16) return;  // ~60 fps cap
  lastFrame = millis();
  drawBackground();
  drawHeader();
  drawBoard();
  drawTiltGlow();
  if (screen == WIN) { drawOverlay("1024!", C_GOLD, "Inclina para jugar otra"); drawConfetti(); }
  if (screen == OVER) drawOverlay("Fin", 0xFB7185, "Inclina para reintentar");
  drawHoldRing(holdMs);
  present();
}
