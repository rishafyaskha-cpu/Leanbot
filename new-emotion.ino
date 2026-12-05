#include <Wire.h>

// =========================================================================
// PENGATURAN LAYAR OLED
// Ubah jadi true jika layar 1.3 inci (SH1106) dan tampilannya bergeser
// Ubah jadi false jika layar 0.96 inci (SSD1306)
#define USE_SH1106_1_3_INCH false
// =========================================================================

#define OLED_ADDR 0x3C
#define SCREEN_W 128
#define SCREEN_H 64

// Framebuffer 1024 byte (128 x 64 / 8)
uint8_t buf[1024];

// Konfigurasi dimensi dan posisi mata
const int EYE_W = 36;
const int EYE_H = 40;
const int EYE_R = 10;
const int EYE_LX = 20;
const int EYE_RX = 72;
const int EYE_CY = 30;

// Variabel pergerakan & kedipan mata
float lookX = 0, lookY = 0;
float tgtX = 0, tgtY = 0;
unsigned long nextLook = 0;
unsigned long nextBlink = 0;
unsigned long blinkStart = 0;
bool blinking = false;
unsigned long lastFrame = 0;

// Variabel ekspresi (Mood)
enum Mood { MOOD_NORMAL = 0, MOOD_ANGRY, MOOD_FUNNY, MOOD_LOVE, MOOD_SLEEPY, MOOD_SAD };
Mood mood = MOOD_NORMAL;
Mood lastMood = MOOD_NORMAL;
unsigned long nextMoodAt = 0;
unsigned long moodEnd = 0;
int funnyStyle = 0;

// Font bitmap mini khusus huruf "z" dan "Z" untuk animasi tidur (Sleepy)
const uint8_t FONT_z[5] = { 0x22, 0x32, 0x2A, 0x26, 0x22 }; // 5x5 px
const uint8_t FONT_Z[7] = { 0x7F, 0x40, 0x20, 0x10, 0x08, 0x04, 0x7F }; // 7x7 px

// =========================================================================
// ENGINE GRAFIS & DRIVER I2C (PENGGANTI ADAFRUIT)
// =========================================================================

void oledCmd(uint8_t cmd) {
  Wire.beginTransmission(OLED_ADDR);
  Wire.write(0x00); // Control byte: Command
  Wire.write(cmd);
  Wire.endTransmission();
}

void oledInit() {
  const uint8_t initSeq[] = {
    0xAE,       // Display OFF
    0xD5, 0x80, // Set display clock divide
    0xA8, 0x3F, // Set multiplex ratio (64)
    0xD3, 0x00, // Set display offset
    0x40,       // Set start line 0
    0x8D, 0x14, // Charge pump ON
    0x20, 0x02, // Page addressing mode (kompatibel SSD1306 & SH1106)
    0xA1,       // Segment re-map (mirror horizontal)
    0xC8,       // COM output scan direction (mirror vertical)
    0xDA, 0x12, // COM pins hardware config
    0x81, 0xCF, // Contrast
    0xD9, 0xF1, // Pre-charge period
    0xDB, 0x40, // VCOMH deselect level
    0xA4,       // Entire display ON (resume)
    0xA6,       // Normal display (not inverted)
    0xAF        // Display ON
  };
  for (uint8_t i = 0; i < sizeof(initSeq); i++) {
    oledCmd(initSeq[i]);
  }
}

void oledDisplay() {
  uint8_t colOffset = USE_SH1106_1_3_INCH ? 2 : 0;
  for (uint8_t page = 0; page < 8; page++) {
    oledCmd(0xB0 + page);                  // Pilih halaman (0-7)
    oledCmd(0x00 + (colOffset & 0x0F));    // Lower column start address
    oledCmd(0x10 + (colOffset >> 4));      // Higher column start address

    uint16_t idx = page * 128;
    // Kirim per 16 byte agar muat di buffer I2C Arduino Nano (maks 32 byte)
    for (uint8_t chunk = 0; chunk < 8; chunk++) {
      Wire.beginTransmission(OLED_ADDR);
      Wire.write(0x40); // Control byte: Data
      for (uint8_t b = 0; b < 16; b++) {
        Wire.write(buf[idx++]);
      }
      Wire.endTransmission();
    }
  }
}

inline void clearBuf() {
  memset(buf, 0, sizeof(buf));
}

inline void drawPixel(int x, int y, bool white) {
  if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
  uint16_t idx = x + (y >> 3) * SCREEN_W;
  uint8_t bitMask = 1 << (y & 7);
  if (white) buf[idx] |= bitMask;
  else       buf[idx] &= ~bitMask;
}

void drawHLine(int x, int y, int w, bool white) {
  for (int i = 0; i < w; i++) drawPixel(x + i, y, white);
}

void drawVLine(int x, int y, int h, bool white) {
  for (int i = 0; i < h; i++) drawPixel(x, y + i, white);
}

void fillRect(int x, int y, int w, int h, bool white) {
  for (int j = 0; j < h; j++) {
    drawHLine(x, y + j, w, white);
  }
}

void fillCircleHelper(int x0, int y0, int r, uint8_t corners, int delta, bool white) {
  int f = 1 - r;
  int ddF_x = 1;
  int ddF_y = -2 * r;
  int x = 0;
  int y = r;

  while (x < y) {
    if (f >= 0) {
      y--;
      ddF_y += 2;
      f += ddF_y;
    }
    x++;
    ddF_x += 2;
    f += ddF_x;

    if (corners & 0x1) {
      drawVLine(x0 + x, y0 - y, 2 * y + 1 + delta, white);
      drawVLine(x0 + y, y0 - x, 2 * x + 1 + delta, white);
    }
    if (corners & 0x2) {
      drawVLine(x0 - x, y0 - y, 2 * y + 1 + delta, white);
      drawVLine(x0 - y, y0 - x, 2 * x + 1 + delta, white);
    }
  }
}

void fillCircle(int x0, int y0, int r, bool white) {
  drawVLine(x0, y0 - r, 2 * r + 1, white);
  fillCircleHelper(x0, y0, r, 3, 0, white);
}

void fillRoundRect(int x, int y, int w, int h, int r, bool white) {
  fillRect(x + r, y, w - 2 * r, h, white);
  fillCircleHelper(x + w - r - 1, y + r, r, 1, h - 2 * r - 1, white);
  fillCircleHelper(x + r, y + r, r, 2, h - 2 * r - 1, white);
}

void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, bool white) {
  int a, b, y, last;
  if (y0 > y1) { int t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
  if (y1 > y2) { int t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
  if (y0 > y1) { int t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }

  if (y0 == y2) {
    a = b = x0;
    if (x1 < a) a = x1; else if (x1 > b) b = x1;
    if (x2 < a) a = x2; else if (x2 > b) b = x2;
    drawHLine(a, y0, b - a + 1, white);
    return;
  }

  int dx01 = x1 - x0, dy01 = y1 - y0;
  int dx02 = x2 - x0, dy02 = y2 - y0;
  int dx12 = x2 - x1, dy12 = y2 - y1;
  long sa = 0, sb = 0;

  last = (y1 == y2) ? y1 : y1 - 1;

  for (y = y0; y <= last; y++) {
    a = x0 + sa / dy01;
    b = x0 + sb / dy02;
    sa += dx01;
    sb += dx02;
    if (a > b) { int t = a; a = b; b = t; }
    drawHLine(a, y, b - a + 1, white);
  }

  sa = (long)dx12 * (y - y1);
  sb = (long)dx02 * (y - y0);
  for (; y <= y2; y++) {
    a = x1 + sa / dy12;
    b = x0 + sb / dy02;
    sa += dx12;
    sb += dx02;
    if (a > b) { int t = a; a = b; b = t; }
    drawHLine(a, y, b - a + 1, white);
  }
}

void drawZzz(int x, int y, bool big) {
  if (!big) {
    for (int r = 0; r < 5; r++)
      for (int c = 0; c < 5; c++)
        if (FONT_z[r] & (1 << (4 - c))) drawPixel(x + c, y + r, true);
  } else {
    for (int r = 0; r < 7; r++)
      for (int c = 0; c < 7; c++)
        if (FONT_Z[r] & (1 << (6 - c))) fillRect(x + c * 2, y + r * 2, 2, 2, true);
  }
}

// =========================================================================
// LOGIKA ANIMASI MATA ROBOT
// =========================================================================

void drawEye(int x, int top, int w, int h) {
  int r = EYE_R;
  if (r > h / 2) r = h / 2;
  if (r > w / 2) r = w / 2;
  fillRoundRect(x, top, w, h, r, true);
}

void drawHeart(int cx, int cy, int s) {
  int r = s / 2;
  fillCircle(cx - r, cy - r / 2, r, true);
  fillCircle(cx + r, cy - r / 2, r, true);
  fillTriangle(cx - s, cy - r / 3, cx + s, cy - r / 3, cx, cy + s, true);
}

void updateMood(unsigned long now) {
  if (mood == MOOD_NORMAL) {
    if (now >= nextMoodAt) {
      Mood m;
      do { m = (Mood)random(1, 6); } while (m == lastMood);
      mood = m;
      lastMood = m;
      funnyStyle = random(0, 2);
      moodEnd = now + random(2800, 5000);
    }
  } else if (now >= moodEnd) {
    mood = MOOD_NORMAL;
    nextMoodAt = now + random(6000, 14000);
  }
}

void drawEyes() {
  unsigned long now = millis();
  updateMood(now);

  if (now >= nextLook) {
    tgtX = random(-10, 11);
    tgtY = random(-6, 7);
    if (random(0, 4) == 0) { tgtX = 0; tgtY = 0; }
    nextLook = now + random(1200, 3500);
  }
  lookX += (tgtX - lookX) * 0.25f;
  lookY += (tgtY - lookY) * 0.25f;

  int h = EYE_H;
  if (!blinking && now >= nextBlink) {
    blinking = true;
    blinkStart = now;
  }
  if (blinking) {
    unsigned long t = now - blinkStart;
    if (t < 80)       h = EYE_H - (36 * t) / 80;
    else if (t < 160) h = 4 + (36 * (t - 80)) / 80;
    else {
      blinking = false;
      nextBlink = now + random(2000, 5500);
      if (random(0, 5) == 0) nextBlink = now + 250;
    }
  }
  if (h < 4) h = 4;

  clearBuf();

  if (mood == MOOD_NORMAL) {
    int cy = EYE_CY + (int)lookY;
    int top = cy - h / 2;
    drawEye(EYE_LX + (int)lookX, top, EYE_W, h);
    drawEye(EYE_RX + (int)lookX, top, EYE_W, h);

  } else if (mood == MOOD_ANGRY) {
    int shake = random(-1, 2);
    int cy = EYE_CY + 3;
    int top = cy - h / 2;
    int lx = EYE_LX + (int)(lookX / 3) + shake;
    int rx = EYE_RX + (int)(lookX / 3) + shake;
    int slant = (22 * h) / EYE_H;
    drawEye(lx, top, EYE_W, h);
    drawEye(rx, top, EYE_W, h);

    fillTriangle(lx - 1, top - 1, lx + EYE_W + 1, top - 1, lx + EYE_W + 1, top + slant, false);
    fillTriangle(rx - 1, top - 1, rx + EYE_W + 1, top - 1, rx - 1, top + slant, false);

  } else if (mood == MOOD_FUNNY) {
    if (funnyStyle == 0) {
      int cy = EYE_CY + (int)(3 * sin(now / 120.0));
      int lcx = EYE_LX + EYE_W / 2;
      int rcx = EYE_RX + EYE_W / 2;
      drawEye(EYE_LX, cy - 20, EYE_W, 40);
      drawEye(EYE_RX, cy - 20, EYE_W, 40);
      fillCircle(lcx, cy + 14, 15, false);
      fillCircle(rcx, cy + 14, 15, false);
    } else {
      bool swap = ((now / 450) % 2) == 0;
      int wig = (int)(2 * sin(now / 60.0));
      int lw = swap ? 36 : 26, lh = swap ? 40 : 22;
      int rw = swap ? 26 : 36, rh = swap ? 22 : 40;
      drawEye(38 - lw / 2, EYE_CY - lh / 2 + wig, lw, lh);
      drawEye(90 - rw / 2, EYE_CY - rh / 2 - wig, rw, rh);
    }

  } else if (mood == MOOD_LOVE) {
    int s = (int)(15 + 3 * sin(now / 120.0));
    drawHeart(EYE_LX + EYE_W / 2, EYE_CY - 3, s);
    drawHeart(EYE_RX + EYE_W / 2, EYE_CY - 3, s);

  } else if (mood == MOOD_SLEEPY) {
    int eh = 30;
    int cy = EYE_CY + 4;
    int top = cy - eh / 2;
    int droop = 10 + (int)(10 * (0.5 + 0.5 * sin(now / 500.0)));
    drawEye(EYE_LX, top, EYE_W, eh);
    drawEye(EYE_RX, top, EYE_W, eh);
    fillRect(EYE_LX - 1, top - 1, EYE_W + 2, droop + 1, false);
    fillRect(EYE_RX - 1, top - 1, EYE_W + 2, droop + 1, false);
    int zp = (now / 60) % 40;
    drawZzz(100, 14 - zp / 4, false);
    drawZzz(110, 8 - zp / 5, true);

  } else { // MOOD_SAD
    int cy = EYE_CY - 2;
    int top = cy - h / 2;
    int lx = EYE_LX + (int)(lookX / 4);
    int rx = EYE_RX + (int)(lookX / 4);
    int slant = (18 * h) / EYE_H;
    drawEye(lx, top, EYE_W, h);
    drawEye(rx, top, EYE_W, h);
    fillTriangle(lx - 1, top - 1, lx + EYE_W + 1, top - 1, lx - 1, top + slant, false);
    fillTriangle(rx - 1, top - 1, rx + EYE_W + 1, top - 1, rx + EYE_W + 1, top + slant, false);
    int ty = (cy - EYE_H / 2) + EYE_H - 4 + (int)((now / 60) % 40);
    if (ty < 62) {
      int tx = lx + 8;
      fillCircle(tx, ty, 2, true);
      fillTriangle(tx - 2, ty, tx + 2, ty, tx, ty - 5, true);
    }
  }

  oledDisplay();
}

void setup() {
  Wire.begin();
  Wire.setClock(400000); // Fast I2C 400kHz agar animasi mulus

  oledInit();
  clearBuf();
  oledDisplay();

  randomSeed(analogRead(A0)); // Seed acak dari pin analog kosong

  unsigned long now = millis();
  nextBlink = now + 2000;
  nextLook = now + 1000;
  nextMoodAt = now + random(5000, 9000);
}

void loop() {
  unsigned long now = millis();
  if (now - lastFrame >= 30) {
    lastFrame = now;
    drawEyes();
  }
}
