#include <Wire.h>
#include <math.h>

#define OLED_ADDR  0x3C
#define SCREEN_W   128
#define SCREEN_H   64
#define COL_OFFSET 0    // 0 = SSD1306 (0.96"), 2 = SH1106 (1.3")

#define M_STARE 0
#define M_BLINK 1
#define M_LAUGH 2
#define M_MANIC 3

uint8_t buf[1024];
uint8_t mode = M_STARE;
unsigned long tStart = 0, modeDur = 2000;
int8_t lookX = 0, lookY = 0;

const int8_t HAIR[][4] PROGMEM = {
  {17,13,35,8},  {35,8,47,12},  {20,17,40,13}, {40,13,53,16},
  {21,21,43,19}, {43,19,51,23}, {21,25,40,26}, {40,26,47,29},
  {19,29,34,33}, {34,33,40,35}, {25,14,37,17}, {27,22,39,24},
  {24,27,33,30}, {31,10,44,15}, {34,20,46,25}
};

// ---------------- OLED driver raw I2C ----------------
void cmd(uint8_t c) {
  Wire.beginTransmission(OLED_ADDR);
  Wire.write(0x00); Wire.write(c);
  Wire.endTransmission();
}

void sendData(const uint8_t* d, uint16_t n) {
  for (uint16_t i = 0; i < n; i += 16) {
    Wire.beginTransmission(OLED_ADDR);
    Wire.write(0x40);
    for (uint16_t j = 0; j < 16 && (i + j) < n; j++) Wire.write(d[i + j]);
    Wire.endTransmission();
  }
}

void displayBuffer() {
  for (uint8_t p = 0; p < 8; p++) {
    cmd(0xB0 + p);
    cmd(0x00 | (COL_OFFSET & 0x0F));
    cmd(0x10 | ((COL_OFFSET >> 4) & 0x0F));
    sendData(&buf[p * SCREEN_W], SCREEN_W);
  }
}

void oledInit() {
  delay(100);
  cmd(0xAE); cmd(0x20); cmd(0x00); cmd(0xC8); cmd(0x40);
  cmd(0xA8); cmd(0x3F); cmd(0xD3); cmd(0x00); cmd(0xD5); cmd(0x80);
  cmd(0xD9); cmd(0xF1); cmd(0xDA); cmd(0x12); cmd(0xDB); cmd(0x40);
  cmd(0xA1); cmd(0xA6); cmd(0x8D); cmd(0x14); cmd(0x81); cmd(0xCF);
  cmd(0xA4); cmd(0xAF);
}

// ---------------- primitif gambar ----------------
void setPx(int x, int y, bool on) {
  if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
  uint16_t i = x + (y >> 3) * SCREEN_W;
  if (on) buf[i] |= (1 << (y & 7));
  else    buf[i] &= ~(1 << (y & 7));
}

void hLine(int x0, int x1, int y, bool on) {
  if (y < 0 || y >= SCREEN_H) return;
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  if (x0 < 0) x0 = 0;
  if (x1 >= SCREEN_W) x1 = SCREEN_W - 1;
  for (int x = x0; x <= x1; x++) setPx(x, y, on);
}

void vLine(int x, int y0, int y1, bool on) {
  if (x < 0 || x >= SCREEN_W) return;
  if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
  if (y0 < 0) y0 = 0;
  if (y1 >= SCREEN_H) y1 = SCREEN_H - 1;
  for (int y = y0; y <= y1; y++) setPx(x, y, on);
}

void fillRect(int x, int y, int w, int h, bool on) {
  for (int j = 0; j < h; j++) hLine(x, x + w - 1, y + j, on);
}

void fillCircle(int cx, int cy, int r, bool on) {
  if (r < 1) { setPx(cx, cy, on); return; }
  for (int y = cy - r; y <= cy + r; y++) {
    int dy = y - cy;
    int dx = (int)sqrt((float)(r * r - dy * dy));
    hLine(cx - dx, cx + dx, y, on);
  }
}

void fillEllipse(int cx, int cy, int rx, int ry, bool on) {
  if (rx < 1 || ry < 1) { setPx(cx, cy, on); return; }
  float ry2 = (float)ry * ry;
  for (int y = cy - ry; y <= cy + ry; y++) {
    float dy = (float)(y - cy), v = 1.0f - (dy * dy) / ry2;
    if (v < 0) continue;
    int dx = (int)(rx * sqrt(v));
    hLine(cx - dx, cx + dx, y, on);
  }
}

void fillTri(int ax, int ay, int bx, int by, int cx, int cy, bool on) {
  int mnx = ax; if (bx < mnx) mnx = bx; if (cx < mnx) mnx = cx; if (mnx < 0) mnx = 0;
  int mxx = ax; if (bx > mxx) mxx = bx; if (cx > mxx) mxx = cx; if (mxx >= SCREEN_W) mxx = SCREEN_W - 1;
  int mny = ay; if (by < mny) mny = by; if (cy < mny) mny = cy; if (mny < 0) mny = 0;
  int mxy = ay; if (by > mxy) mxy = by; if (cy > mxy) mxy = cy; if (mxy >= SCREEN_H) mxy = SCREEN_H - 1;
  for (int y = mny; y <= mxy; y++) {
    for (int x = mnx; x <= mxx; x++) {
      long d1 = (long)(x - bx) * (ay - by) - (long)(ax - bx) * (y - by);
      long d2 = (long)(x - cx) * (by - cy) - (long)(bx - cx) * (y - cy);
      long d3 = (long)(x - ax) * (cy - ay) - (long)(cx - ax) * (y - ay);
      if (!(((d1 < 0) || (d2 < 0) || (d3 < 0)) && ((d1 > 0) || (d2 > 0) || (d3 > 0))))
        setPx(x, y, on);
    }
  }
}

void drawLine(int x0, int y0, int x1, int y1, bool on) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    setPx(x0, y0, on);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void thickLine(int x0, int y0, int x1, int y1, int r, bool on) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    fillCircle(x0, y0, r, on);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

// ---------------- wajah badut ----------------
void drawHair(int cx, int oy, int sw) {
  for (int s = -1; s <= 1; s += 2) {
    for (uint8_t i = 0; i < 15; i++) {
      int x0 = cx + s * (int8_t)pgm_read_byte(&HAIR[i][0]);
      int y0 = oy + (int8_t)pgm_read_byte(&HAIR[i][1]) + ((i < 4) ? sw : 0);
      int x1 = cx + s * (int8_t)pgm_read_byte(&HAIR[i][2]);
      int y1 = oy + (int8_t)pgm_read_byte(&HAIR[i][3]) + ((i >= 4 && i < 8) ? -sw : 0);
      drawLine(x0, y0, x1, y1, true);
    }
  }
}

void drawHat(int cx, int oy) {
  fillTri(cx - 6, oy - 1, cx + 6, oy - 1, cx + 15, 13 + oy, true);
  fillTri(cx - 6, oy - 1, cx + 15, 13 + oy, cx - 15, 13 + oy, true);
  drawLine(cx - 6, oy, cx - 15, 13 + oy, false);
  drawLine(cx + 6, oy, cx + 15, 13 + oy, false);
  drawLine(cx + 2, oy + 1, cx + 8, 12 + oy, false);
  drawLine(cx + 4, oy + 1, cx + 11, 12 + oy, false);
  setPx(cx - 3, 5 + oy, false); setPx(cx - 6, 9 + oy, false); setPx(cx + 1, 4 + oy, false);
  for (int dx = -15; dx <= 15; dx++) {
    float t = (float)dx / 15.0f;
    int yb = 12 + oy + (int)(2.2f * (1.0f - t * t));
    setPx(cx + dx, yb, false); setPx(cx + dx, yb + 1, false);
  }
}

void drawEye(int ex, int ey, int px, int py, float bl) {
  fillTri(ex - 2, ey - 5, ex + 2, ey - 5, ex, ey - 13, false);
  fillTri(ex - 2, ey + 5, ex + 2, ey + 5, ex, ey + 12, false);
  fillEllipse(ex, ey, 6, 5, false);
  fillEllipse(ex, ey, 5, 4, true);
  fillCircle(ex + px, ey + py, 2, false);
  setPx(ex + px - 1, ey + py - 1, true);
  if (bl > 0.05f) {
    int lid = (int)(bl * 5.0f);
    fillRect(ex - 5, ey - 5, 11, lid, true);
    fillRect(ex - 5, ey + 5 - lid, 11, lid, true);
    hLine(ex - 5, ex + 5, ey - 5 + lid, false);
    if (bl > 0.85f) hLine(ex - 5, ex + 5, ey, false);
  }
}

void drawMouth(int cx, int oy, float op) {
  int hw = 17, cy = 40 + oy, openPx = 8 + (int)(op * 7.0f);
  for (int dx = -hw; dx <= hw; dx++) {
    float t = (float)dx / hw, k = 1.0f - t * t;
    vLine(cx + dx, cy + (int)(4 * k), cy + (int)((4 + openPx) * k), false);
  }
  for (int dx = -12; dx <= 12; dx += 4) {
    float t = (float)dx / hw, k = 1.0f - t * t;
    int yT = cy + (int)(4 * k), yB = cy + (int)((4 + openPx) * k);
    int th = (yB - yT) / 2; if (th > 4) th = 4;
    if (th >= 2) fillTri(cx + dx - 1, yT, cx + dx + 1, yT, cx + dx, yT + th, true);
  }
  for (int dx = -10; dx <= 10; dx += 4) {
    float t = (float)dx / hw, k = 1.0f - t * t;
    int yT = cy + (int)(4 * k), yB = cy + (int)((4 + openPx) * k);
    int th = (yB - yT) / 2; if (th > 4) th = 4;
    if (th >= 2) fillTri(cx + dx - 1, yB, cx + dx + 1, yB, cx + dx, yB - th, true);
  }
  drawLine(cx - hw - 1, cy - 1, cx - hw + 1, cy + 2, false);
  drawLine(cx + hw + 1, cy - 1, cx + hw - 1, cy + 2, false);
}

void drawClown(int ox, int oy, float op, float bl, int px, int py, int sw) {
  int cx = 64 + ox, jd = (int)(op * 3.5f), yb = 62 + oy / 2;
  drawHair(cx, oy, sw);
  fillCircle(cx - 28, yb, 7, true); fillCircle(cx - 19, yb - 1, 6, true);
  fillCircle(cx + 28, yb, 7, true); fillCircle(cx + 19, yb - 1, 6, true);
  drawLine(cx - 28, yb - 5, cx - 25, yb + 2, false);
  drawLine(cx + 28, yb - 5, cx + 25, yb + 2, false);

  fillEllipse(cx, 27 + oy, 23, 16, false);
  fillEllipse(cx, 40 + oy + jd / 2, 19, 20 + jd / 2, false);
  fillEllipse(cx - 22, 33 + oy, 3, 6, true); fillEllipse(cx - 22, 33 + oy, 1, 3, false);
  fillEllipse(cx + 22, 33 + oy, 3, 6, true); fillEllipse(cx + 22, 33 + oy, 1, 3, false);

  fillEllipse(cx, 27 + oy, 21, 15, true);
  fillEllipse(cx, 39 + oy + jd / 2, 18, 19 + jd / 2, true);
  fillTri(cx - 14, 48 + oy, cx + 14, 48 + oy, cx, 61 + oy + jd, true);
  drawHat(cx, oy);

  int ey = 28 + oy;
  drawEye(cx - 10, ey, px, py, bl);
  drawEye(cx + 10, ey, px, py, bl);
  thickLine(cx - 16, ey - 5, cx - 2, ey - 2, 1, false);
  thickLine(cx + 16, ey - 5, cx + 2, ey - 2, 1, false);

  fillCircle(cx, 35 + oy, 5, false);
  setPx(cx - 2, 33 + oy, true); setPx(cx - 1, 33 + oy, true); setPx(cx - 2, 34 + oy, true);
  drawMouth(cx, oy, op);
}

// ---------------- state machine ----------------
void enterMode(uint8_t m) {
  mode = m; tStart = millis();
  if (m == M_STARE)      { modeDur = random(1500, 3000); lookX = random(-1, 2); lookY = (random(0, 100) < 30) ? -1 : 0; }
  else if (m == M_BLINK) { modeDur = 210; }
  else if (m == M_LAUGH) { modeDur = random(1800, 3000); }
  else                   { modeDur = 1400; }
}

void setup() {
  Wire.begin();
  Wire.setClock(400000);
  oledInit();
  randomSeed(analogRead(A0));
  enterMode(M_LAUGH);
}

void loop() {
  unsigned long el = millis() - tStart;
  memset(buf, 0, sizeof(buf));

  if (mode == M_STARE) {
    drawClown(0, (sin(el / 450.0f) > 0.3f) ? 1 : 0, 0.08f, 0.0f, lookX, lookY, 0);
  } else if (mode == M_BLINK) {
    float t = (float)el / modeDur;
    float p = (t < 0.5f) ? (t * 2.0f) : ((1.0f - t) * 2.0f);
    drawClown(0, 0, 0.08f, p, 0, 0, 0);
  } else if (mode == M_LAUGH) {
    float w = 0.5f + 0.5f * sin(el / 48.0f);
    drawClown(((el / 70) % 2) ? 1 : -1, (w > 0.5f) ? -1 : 1, 0.25f + 0.75f * w, 0.15f * w, 0, 0, (w > 0.5f) ? -2 : 2);
  } else {
    int ox = ((el / 35) % 2) ? 2 : -2;
    float w = 0.5f + 0.5f * sin(el / 30.0f);
    drawClown(ox, ((el / 45) % 2) ? -2 : 1, 0.55f + 0.45f * w, 0.0f, random(-1, 2), 0, ox);
    if ((el < 240 || (el > 700 && el < 860)) && ((el / 60) % 2))
      for (uint16_t i = 0; i < sizeof(buf); i++) buf[i] ^= 0xFF;
  }

  displayBuffer();

  if (el >= modeDur) {
    if (mode == M_STARE) {
      int r = random(0, 100);
      enterMode((r < 25) ? M_BLINK : ((r < 75) ? M_LAUGH : M_MANIC));
    } else {
      enterMode(M_STARE);
    }
  }
  delay(8);
}
