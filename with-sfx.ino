#include <Leanbot.h>
#include <Wire.h>

// ==========================================
// KONFIGURASI LAYAR OLED & ROBOT
// ==========================================
#define USE_SH1106_1_3_INCH true   // Set true untuk OLED 1.3" (SH1106)
#define OLED_ADDR           0x3C
#define SCREEN_W            128
#define SCREEN_H            64

const uint16_t TIMEOUT_SIGNAL_MS = 1500;
const uint32_t IDLE_SLEEP_MS     = 15000; // 15 detik diam -> mengantuk/tidur
const uint8_t  JARAK_AMAN_CM     = 15;

// ==========================================
// ENGINE SUARA INTERAKTIF (NON-BLOCKING)
// ==========================================
struct Note {
  uint16_t freq;
  uint16_t dur;
};

Note     soundQueue[8];
uint8_t  sqHead     = 0;
uint8_t  sqTail     = 0;
uint32_t noteEndMs  = 0;

void queueTone(uint16_t freq, uint16_t dur) {
  uint8_t next = (sqTail + 1) & 7;
  if (next != sqHead) {
    soundQueue[sqTail] = {freq, dur};
    sqTail = next;
  }
}

void updateSound(uint32_t now) {
  if (sqHead != sqTail && now >= noteEndMs) {
    Note n = soundQueue[sqHead];
    sqHead = (sqHead + 1) & 7;
    if (n.freq > 0) {
      Leanbot.tone(n.freq, n.dur);
    }
    noteEndMs = now + n.dur + 15; // Jeda 15ms antar nada
  }
}

// Kumpulan Melodi Ekspresif
void sfxBoot()       { queueTone(523, 70); queueTone(659, 70); queueTone(784, 100); }
void sfxConnect()    { queueTone(587, 70); queueTone(880, 70); queueTone(1175, 130); }
void sfxDisconnect() { queueTone(880, 80); queueTone(587, 80); queueTone(392, 160); }
void sfxHappy()      { queueTone(988, 60); queueTone(1319, 80); queueTone(1568, 120); }
void sfxLove()       { queueTone(784, 90); queueTone(1047, 90); queueTone(988, 90); queueTone(1319, 160); }
void sfxAngry()      { queueTone(220, 120); queueTone(165, 180); queueTone(147, 220); }
void sfxSad()        { queueTone(659, 120); queueTone(587, 120); queueTone(494, 220); }
void sfxWakeUp()     { queueTone(659, 50); queueTone(988, 80); }
void sfxGripper(bool open) {
  if (open) { queueTone(700, 45); queueTone(1050, 65); }
  else      { queueTone(1050, 45); queueTone(700, 65); }
}

// ==========================================
// STATE ROBOT & KOMUNIKASI
// ==========================================
int16_t  speedNormal   = 1000;
int16_t  speedTurn     = 750;
char     currentDir    = 'S';
bool     autoLineMode  = false;
bool     antiCrashMode = true;
bool     bleConnected  = false; // Hanya berubah oleh perintah Connect / Disconnect

uint32_t lastCmdTime      = 0;
uint32_t lastActivityTime = 0;
uint32_t lastSonarTime    = 0;
uint32_t lastFxTime       = 0;
uint32_t lastNeonTime     = 0;
bool     fxToggle         = false;

int16_t  scanPos       = 0;
int8_t   scanSpeed     = 7;
uint16_t jarakDepanCm  = 999;
uint8_t  crashHits     = 0;
bool     wasBlocked    = false;

// ==========================================
// STATE SENSOR SENTUH (MULTI-CLICK)
// ==========================================
uint8_t  touchCount     = 0;
bool     lastTouchState = false;
uint32_t lastTouchTime  = 0;
const uint16_t CLICK_WINDOW_MS = 600;

// ==========================================
// VARIABEL GRAFIS & EKSPRESI OLED
// ==========================================
uint8_t buf[1024];

const int16_t EYE_W  = 36;
const int16_t EYE_H  = 40;
const int16_t EYE_R  = 10;
const int16_t EYE_LX = 20;
const int16_t EYE_RX = 72;
const int16_t EYE_CY = 30;

float lookX = 0, lookY = 0;
float tgtX = 0, tgtY = 0;
uint32_t nextLook   = 0;
uint32_t nextBlink  = 0;
uint32_t blinkStart = 0;
bool     blinking   = false;
uint32_t lastFrame  = 0;

enum Mood {
  MOOD_NORMAL = 0,
  MOOD_WACKY,   // Belum connect / Disconnect
  MOOD_HAPPY,   // Klik 2x
  MOOD_LOVE,    // Klik 3x
  MOOD_ANGRY,   // Klik > 5x
  MOOD_SLEEPY,  // Idle 15 detik
  MOOD_SAD      // Mau menabrak
};

Mood     currentMood      = MOOD_WACKY;
Mood     overrideMood     = MOOD_NORMAL;
uint32_t overrideMoodEnd  = 0;
uint32_t nextSnoreSfx     = 0;

const uint8_t FONT_z[5] = { 0x22, 0x32, 0x2A, 0x26, 0x22 };
const uint8_t FONT_Z[7] = { 0x7F, 0x40, 0x20, 0x10, 0x08, 0x04, 0x7F };

// ==========================================
// ENGINE GRAFIS & DRIVER I2C OLED
// ==========================================
void oledCmd(uint8_t cmd) {
  Wire.beginTransmission(OLED_ADDR);
  Wire.write(0x00);
  Wire.write(cmd);
  Wire.endTransmission();
}

void oledInit() {
  const uint8_t initSeq[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
    0x8D, 0x14, 0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12,
    0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
  };
  for (uint8_t i = 0; i < sizeof(initSeq); i++) {
    oledCmd(initSeq[i]);
  }
}

void oledDisplay() {
  uint8_t colOffset = USE_SH1106_1_3_INCH ? 2 : 0;
  for (uint8_t page = 0; page < 8; page++) {
    oledCmd(0xB0 + page);
    oledCmd(0x00 + (colOffset & 0x0F));
    oledCmd(0x10 + (colOffset >> 4));

    uint16_t idx = page * 128;
    for (uint8_t chunk = 0; chunk < 8; chunk++) {
      Wire.beginTransmission(OLED_ADDR);
      Wire.write(0x40);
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

inline void drawPixel(int16_t x, int16_t y, bool white) {
  if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
  uint16_t idx = x + (y >> 3) * SCREEN_W;
  uint8_t bitMask = 1 << (y & 7);
  if (white) buf[idx] |= bitMask;
  else       buf[idx] &= ~bitMask;
}

void drawHLine(int16_t x, int16_t y, int16_t w, bool white) {
  for (int16_t i = 0; i < w; i++) drawPixel(x + i, y, white);
}

void drawVLine(int16_t x, int16_t y, int16_t h, bool white) {
  for (int16_t i = 0; i < h; i++) drawPixel(x, y + i, white);
}

void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, bool white) {
  for (int16_t j = 0; j < h; j++) drawHLine(x, y + j, w, white);
}

void fillCircleHelper(int16_t x0, int16_t y0, int16_t r, uint8_t corners, int16_t delta, bool white) {
  int16_t f = 1 - r;
  int16_t ddF_x = 1;
  int16_t ddF_y = -2 * r;
  int16_t x = 0;
  int16_t y = r;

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

void fillCircle(int16_t x0, int16_t y0, int16_t r, bool white) {
  drawVLine(x0, y0 - r, 2 * r + 1, white);
  fillCircleHelper(x0, y0, r, 3, 0, white);
}

void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, bool white) {
  fillRect(x + r, y, w - 2 * r, h, white);
  fillCircleHelper(x + w - r - 1, y + r, r, 1, h - 2 * r - 1, white);
  fillCircleHelper(x + r, y + r, r, 2, h - 2 * r - 1, white);
}

void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, bool white) {
  int16_t a, b, y, last;
  if (y0 > y1) { int16_t t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
  if (y1 > y2) { int16_t t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
  if (y0 > y1) { int16_t t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }

  if (y0 == y2) {
    a = b = x0;
    if (x1 < a) a = x1; else if (x1 > b) b = x1;
    if (x2 < a) a = x2; else if (x2 > b) b = x2;
    drawHLine(a, y0, b - a + 1, white);
    return;
  }

  int16_t dx01 = x1 - x0, dy01 = y1 - y0;
  int16_t dx02 = x2 - x0, dy02 = y2 - y0;
  int16_t dx12 = x2 - x1, dy12 = y2 - y1;
  int32_t sa = 0, sb = 0;

  last = (y1 == y2) ? y1 : y1 - 1;

  for (y = y0; y <= last; y++) {
    a = x0 + sa / dy01;
    b = x0 + sb / dy02;
    sa += dx01;
    sb += dx02;
    if (a > b) { int16_t t = a; a = b; b = t; }
    drawHLine(a, y, b - a + 1, white);
  }

  sa = (int32_t)dx12 * (y - y1);
  sb = (int32_t)dx02 * (y - y0);
  for (; y <= y2; y++) {
    a = x1 + sa / dy12;
    b = x0 + sb / dy02;
    sa += dx12;
    sb += dx02;
    if (a > b) { int16_t t = a; a = b; b = t; }
    drawHLine(a, y, b - a + 1, white);
  }
}

void drawZzz(int16_t x, int16_t y, bool big) {
  if (!big) {
    for (uint8_t r = 0; r < 5; r++)
      for (uint8_t c = 0; c < 5; c++)
        if (FONT_z[r] & (1 << (4 - c))) drawPixel(x + c, y + r, true);
  } else {
    for (uint8_t r = 0; r < 7; r++)
      for (uint8_t c = 0; c < 7; c++)
        if (FONT_Z[r] & (1 << (6 - c))) fillRect(x + c * 2, y + r * 2, 2, 2, true);
  }
}

void drawEye(int16_t x, int16_t top, int16_t w, int16_t h) {
  int16_t r = EYE_R;
  if (r > h / 2) r = h / 2;
  if (r > w / 2) r = w / 2;
  fillRoundRect(x, top, w, h, r, true);
}

void drawHeart(int16_t cx, int16_t cy, int16_t s) {
  int16_t r = s / 2;
  fillCircle(cx - r, cy - r / 2, r, true);
  fillCircle(cx + r, cy - r / 2, r, true);
  fillTriangle(cx - s, cy - r / 3, cx + s, cy - r / 3, cx, cy + s, true);
}

// ==========================================
// RENDER EKSPRESI OLED BERDASARKAN STATUS
// ==========================================
void renderOLED(uint32_t now) {
  Mood prevMood = currentMood;

  // 1. Tentukan prioritas ekspresi saat ini
  if (adaHalangan() || (jarakDepanCm > 0 && jarakDepanCm < JARAK_AMAN_CM)) {
    currentMood = MOOD_SAD; // Mau menabrak -> Sedih
  } else if (now < overrideMoodEnd) {
    currentMood = overrideMood; // Reaksi klik sensor (Happy / Love / Angry)
  } else if (!bleConnected) {
    currentMood = MOOD_WACKY; // Unconnect / Disconnect -> Wacky
  } else if (currentDir == 'S' && !autoLineMode && (now - lastActivityTime >= IDLE_SLEEP_MS)) {
    currentMood = MOOD_SLEEPY; // Connected tapi tidak ada aktivitas 15 detik -> Tidur
  } else {
    currentMood = MOOD_NORMAL; // Connected ke Bluetooth / Web Controller -> Normal
  }

  // Efek suara bangun tidur saat transisi dari SLEEPY ke NORMAL
  if (prevMood == MOOD_SLEEPY && currentMood == MOOD_NORMAL) {
    sfxWakeUp();
  }

  // Efek suara dengkuran halus tiap 4.5 detik saat tidur
  if (currentMood == MOOD_SLEEPY && now >= nextSnoreSfx) {
    nextSnoreSfx = now + 4500;
    queueTone(260, 80);
    queueTone(220, 110);
  }

  // 2. Logika lirikan & kedipan natural
  if (now >= nextLook) {
    tgtX = random(-10, 11);
    tgtY = random(-6, 7);
    if (random(0, 4) == 0) { tgtX = 0; tgtY = 0; }
    nextLook = now + random(1200, 3500);
  }
  lookX += (tgtX - lookX) * 0.25f;
  lookY += (tgtY - lookY) * 0.25f;

  int16_t h = EYE_H;
  if (!blinking && now >= nextBlink) {
    blinking = true;
    blinkStart = now;
  }
  if (blinking) {
    uint32_t t = now - blinkStart;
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

  // 3. Gambar mata sesuai Mood
  switch (currentMood) {
    case MOOD_NORMAL: {
      int16_t cy = EYE_CY + (int16_t)lookY;
      int16_t top = cy - h / 2;
      drawEye(EYE_LX + (int16_t)lookX, top, EYE_W, h);
      drawEye(EYE_RX + (int16_t)lookX, top, EYE_W, h);
      break;
    }

    case MOOD_WACKY: {
      bool swap = ((now / 450) % 2) == 0;
      int16_t wig = (int16_t)(2 * sin(now / 60.0f));
      int16_t lw = swap ? 36 : 24, lh = swap ? 40 : 20;
      int16_t rw = swap ? 24 : 36, rh = swap ? 20 : 40;
      drawEye(38 - lw / 2, EYE_CY - lh / 2 + wig, lw, lh);
      drawEye(90 - rw / 2, EYE_CY - rh / 2 - wig, rw, rh);
      break;
    }

    case MOOD_HAPPY: {
      int16_t cy = EYE_CY + (int16_t)(3 * sin(now / 120.0f));
      int16_t lcx = EYE_LX + EYE_W / 2;
      int16_t rcx = EYE_RX + EYE_W / 2;
      drawEye(EYE_LX, cy - 20, EYE_W, 40);
      drawEye(EYE_RX, cy - 20, EYE_W, 40);
      fillCircle(lcx, cy + 14, 15, false);
      fillCircle(rcx, cy + 14, 15, false);
      break;
    }

    case MOOD_LOVE: {
      int16_t s = (int16_t)(15 + 3 * sin(now / 120.0f));
      drawHeart(EYE_LX + EYE_W / 2, EYE_CY - 3, s);
      drawHeart(EYE_RX + EYE_W / 2, EYE_CY - 3, s);
      break;
    }

    case MOOD_ANGRY: {
      int16_t shake = random(-1, 2);
      int16_t cy = EYE_CY + 3;
      int16_t top = cy - h / 2;
      int16_t lx = EYE_LX + (int16_t)(lookX / 3) + shake;
      int16_t rx = EYE_RX + (int16_t)(lookX / 3) + shake;
      int16_t slant = (22 * h) / EYE_H;
      drawEye(lx, top, EYE_W, h);
      drawEye(rx, top, EYE_W, h);
      fillTriangle(lx - 1, top - 1, lx + EYE_W + 1, top - 1, lx + EYE_W + 1, top + slant, false);
      fillTriangle(rx - 1, top - 1, rx + EYE_W + 1, top - 1, rx - 1, top + slant, false);
      break;
    }

    case MOOD_SLEEPY: {
      int16_t eh = 30;
      int16_t cy = EYE_CY + 4;
      int16_t top = cy - eh / 2;
      int16_t droop = 12 + (int16_t)(10 * (0.5f + 0.5f * sin(now / 500.0f)));
      drawEye(EYE_LX, top, EYE_W, eh);
      drawEye(EYE_RX, top, EYE_W, eh);
      fillRect(EYE_LX - 1, top - 1, EYE_W + 2, droop + 1, false);
      fillRect(EYE_RX - 1, top - 1, EYE_W + 2, droop + 1, false);
      int16_t zp = (now / 60) % 40;
      drawZzz(100, 14 - zp / 4, false);
      drawZzz(110, 8 - zp / 5, true);
      break;
    }

    case MOOD_SAD: {
      int16_t cy = EYE_CY - 2;
      int16_t top = cy - h / 2;
      int16_t lx = EYE_LX + (int16_t)(lookX / 4);
      int16_t rx = EYE_RX + (int16_t)(lookX / 4);
      int16_t slant = (18 * h) / EYE_H;
      drawEye(lx, top, EYE_W, h);
      drawEye(rx, top, EYE_W, h);
      fillTriangle(lx - 1, top - 1, lx + EYE_W + 1, top - 1, lx - 1, top + slant, false);
      fillTriangle(rx - 1, top - 1, rx + EYE_W + 1, top - 1, rx + EYE_W + 1, top + slant, false);
      int16_t ty = (cy - EYE_H / 2) + EYE_H - 4 + (int16_t)((now / 60) % 40);
      if (ty < 62) {
        int16_t tx = lx + 8;
        fillCircle(tx, ty, 2, true);
        fillTriangle(tx - 2, ty, tx + 2, ty, tx, ty - 5, true);
      }
      break;
    }
  }

  oledDisplay();
}

// ==========================================
// FUNGSI SENSOR SENTUH LEANBOT (MULTI-CLICK)
// ==========================================
void cekSensorSentuh(uint32_t now) {
  bool isTouched = (LbTouch.readBits() != 0);

  if (isTouched && !lastTouchState && (now - lastTouchTime > 40)) {
    touchCount++;
    lastTouchTime = now;
    lastActivityTime = now; // Reset timer tidur 15 detik
    queueTone(1100 + (touchCount * 160), 35); // Nada naik tiap ketukan
  }
  lastTouchState = isTouched;

  if (touchCount > 0 && !isTouched && (now - lastTouchTime >= CLICK_WINDOW_MS)) {
    if (touchCount == 2) {
      overrideMood = MOOD_HAPPY;
      overrideMoodEnd = now + 3000;
      setLampu(CRGB::Green);
      sfxHappy();
    } else if (touchCount == 3) {
      overrideMood = MOOD_LOVE;
      overrideMoodEnd = now + 3000;
      setLampu(CRGB::DeepPink);
      sfxLove();
    } else if (touchCount > 4) {
      overrideMood = MOOD_ANGRY;
      overrideMoodEnd = now + 3000;
      setLampu(CRGB::Red);
      sfxAngry();
    }
    touchCount = 0;
  }
}

// ==========================================
// FUNGSI BANTU KONTROL LEANBOT
// ==========================================
inline bool adaHalangan() {
  return (antiCrashMode && crashHits >= 3);
}

void setLampu(CRGB warna) {
  LbRGB.fillColor(warna);
  LbRGB.show();
}

void kurasSerial() {
  while (Serial.available() > 0) Serial.read();
}

void animasiStandby() {
  static const uint8_t ledTengah[3] = {ledA, ledO, ledD};
  LbRGB.fillColor(CRGB::Black);

  for (uint8_t i = 0; i < 3; i++) {
    int16_t dist = abs(scanPos - (i * 100));
    if (dist < 115) {
      uint16_t lin = ((uint16_t)(115 - dist) * 568U) >> 8;
      if (lin > 255) lin = 255;
      uint8_t factor = (lin * lin) >> 8;
      LbRGB[ledTengah[i]] = CRGB((70U * factor) >> 8, factor, factor);
    }
  }
  LbRGB.show();

  scanPos += scanSpeed;
  if (scanPos >= 200) {
    scanPos   = 200;
    scanSpeed = -abs(scanSpeed);
  } else if (scanPos <= 0) {
    scanPos   = 0;
    scanSpeed = abs(scanSpeed);
  }
}

void berhentiStandby() {
  currentDir = 'S';
  LbMotion.runLR(0, 0);
  animasiStandby();
}

void berhentiAlert() {
  currentDir = 'S';
  LbMotion.runLR(0, 0);
  setLampu(CRGB::Red);
  if (!wasBlocked) {
    wasBlocked = true;
    sfxSad();
  }
}

void terapkanGerak() {
  if (currentDir == 'F' && adaHalangan()) {
    berhentiAlert();
    return;
  }

  fxToggle   = true;
  lastFxTime = millis();

  switch (currentDir) {
    case 'F':
      LbMotion.runLR(speedNormal, speedNormal);
      setLampu(CRGB::White);
      queueTone(880, 35);
      break;
    case 'B':
      LbMotion.runLR(-speedNormal, -speedNormal);
      setLampu(CRGB::Red);
      queueTone(520, 90);
      break;
    case 'L':
      LbMotion.runLR(-speedTurn, speedTurn);
      setLampu(CRGB::Yellow);
      queueTone(740, 35);
      break;
    case 'R':
      LbMotion.runLR(speedTurn, -speedTurn);
      setLampu(CRGB::Yellow);
      queueTone(784, 35);
      break;
    default:
      berhentiStandby();
      break;
  }
}

void putar180() {
  autoLineMode = false;
  LbMotion.setZeroOrigin();
  queueTone(660, 50);
  queueTone(990, 70);

  while (abs(LbMotion.getRotationDeg()) < 168) {
    while (Serial.available() > 0) {
      if (Serial.read() == 'S') {
        kurasSerial();
        berhentiStandby();
        return;
      }
    }
    LbMotion.runLR(1500, -1500);
    setLampu(((millis() / 90) & 1) ? CRGB::Yellow : CRGB::Black);
    delay(10);
  }

  LbMotion.runLR(-300, 300);
  delay(25);
  berhentiStandby();
}

void jalankanLineFollower() {
  if (adaHalangan()) {
    LbMotion.runLR(0, 0);
    setLampu(CRGB::Red);
    return;
  }

  int16_t base = (speedNormal * 7) / 10;
  int16_t s3   = (base * 3) / 10;
  int16_t s4   = (base * 4) / 10;

  switch (LbIRLine.read()) {
    case 0b0110:              LbMotion.runLR(base, base); break;
    case 0b0100: case 0b1100: LbMotion.runLR(s3, base);   break;
    case 0b1000:              LbMotion.runLR(-s4, base);  break;
    case 0b0010: case 0b0011: LbMotion.runLR(base, s3);   break;
    case 0b0001:              LbMotion.runLR(base, -s4);  break;
    case 0b1111:              LbMotion.runLR(0, 0);       break;
    default:                  LbMotion.runLR(s4, s4);     break;
  }
}

int16_t bacaAngkaSerial() {
  int16_t  val = 0;
  uint32_t t0  = millis();
  while (millis() - t0 < 15) {
    if (Serial.available() > 0) {
      char c = Serial.peek();
      if (c >= '0' && c <= '9') {
        val = (val * 10) + (Serial.read() - '0');
        t0  = millis();
      } else {
        if (c == '\n' || c == '\r') Serial.read();
        break;
      }
    }
  }
  return val;
}

// ==========================================
// SETUP & LOOP UTAMA
// ==========================================
void setup() {
  Leanbot.begin();
  LbGripper.open();
  kurasSerial();
  animasiStandby();

  Wire.begin();
  Wire.setClock(400000);
  oledInit();
  clearBuf();
  oledDisplay();

  randomSeed(analogRead(A0));
  uint32_t now = millis();
  nextBlink = now + 2000;
  nextLook  = now + 1000;
  lastActivityTime = now;

  sfxBoot();
}

void loop() {
  uint32_t now = millis();

  // 1. Proses Perintah Serial (BLE / Web Controller)
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    lastCmdTime = now;

    // Jika menerima perintah aktif dari web controller (selain 'X' & 'H'), pastikan status connected
    if (cmd != 'X' && cmd != 'H') {
      if (!bleConnected) {
        bleConnected = true;
        sfxConnect();
      }
      lastActivityTime = now; // Reset timer mengantuk 15 detik
    }

    switch (cmd) {
      case 'S':
        kurasSerial();
        autoLineMode = false;
        berhentiStandby();
        break;
      case 'F': case 'B': case 'L': case 'R':
        autoLineMode = false;
        currentDir   = cmd;
        terapkanGerak();
        break;
      case 'T':
        putar180();
        break;
      case 'O':
        LbGripper.open();
        sfxGripper(true);
        break;
      case 'C':
        LbGripper.close();
        sfxGripper(false);
        break;
      case 'K': // Koneksi BLE / Web Controller tersambung
        if (!bleConnected) {
          bleConnected = true;
          sfxConnect();
        }
        lastActivityTime = now;
        break;
      case 'X': // Koneksi BLE / Web Controller terputus secara eksplisit
        if (bleConnected) {
          bleConnected = false;
          sfxDisconnect();
        }
        kurasSerial();
        autoLineMode = false;
        berhentiStandby();
        break;
      case 'V': {
        int16_t v = bacaAngkaSerial();
        if (v >= 200 && v <= 2000) {
          speedNormal = v;
          speedTurn   = (v * 3) / 4;
          queueTone(400 + (v / 3), 30); // Nada berubah mengikuti slider kecepatan
          if (!autoLineMode && currentDir != 'S') terapkanGerak();
        }
        break;
      }
      case 'A':
        antiCrashMode = (bacaAngkaSerial() == 1);
        queueTone(antiCrashMode ? 1200 : 500, 50);
        if (!antiCrashMode) crashHits = 0;
        else if (currentDir == 'F' && adaHalangan()) berhentiAlert();
        break;
      case 'M':
        autoLineMode = (bacaAngkaSerial() == 1);
        currentDir   = 'S';
        LbMotion.runLR(0, 0);
        if (autoLineMode) {
          setLampu(CRGB::Purple);
          queueTone(784, 60); queueTone(1047, 80);
        } else {
          animasiStandby();
          queueTone(1047, 60); queueTone(784, 80);
        }
        break;
      case 'H': // Heartbeat keep-alive (menjaga status connected, tidak mereset timer tidur 15 detik)
        if (!bleConnected) {
          bleConnected = true;
          sfxConnect();
        }
        break;
    }
  }

  // 2. Cek Sensor Sentuh Multi-Click
  cekSensorSentuh(now);

  // 3. Efek Visual RGB & Audio Non-Blocking
  if (!autoLineMode && now >= overrideMoodEnd) {
    if (currentDir == 'S' && (now - lastNeonTime >= 20)) {
      lastNeonTime = now;
      animasiStandby();
    } else if (currentDir == 'B' && (now - lastFxTime >= 350)) {
      lastFxTime = now;
      fxToggle   = !fxToggle;
      setLampu(fxToggle ? CRGB::Red : CRGB::Black);
      if (fxToggle) queueTone(520, 90);
    } else if ((currentDir == 'L' || currentDir == 'R') && (now - lastFxTime >= 150)) {
      lastFxTime = now;
      fxToggle   = !fxToggle;
      setLampu(fxToggle ? CRGB::Yellow : CRGB::Black);
    }
  }

  // 4. Sensor Ultrasonik & Telemetri Jarak
  if (now - lastSonarTime >= 120) {
    lastSonarTime = now;
    jarakDepanCm  = Leanbot.pingCm();

    if (jarakDepanCm > 0 && jarakDepanCm < JARAK_AMAN_CM) {
      if (crashHits < 5) crashHits++;
      if (!wasBlocked) {
        wasBlocked = true;
        sfxSad(); // Bunyi sedih saat mendekati halangan
      }
    } else {
      crashHits = 0;
      wasBlocked = false;
    }

    Serial.print('D');
    Serial.println(jarakDepanCm);

    if (!autoLineMode && currentDir == 'F' && adaHalangan()) {
      berhentiAlert();
    }
  }

  // 5. Line Follower / Failsafe Motor (TIDAK memutus status bleConnected)
  if (autoLineMode) {
    jalankanLineFollower();
  } else if (currentDir != 'S' && (now - lastCmdTime > TIMEOUT_SIGNAL_MS)) {
    kurasSerial();
    berhentiStandby(); // Hanya menghentikan motor, bleConnected tetap true
  }

  // 6. Update Antrean Suara Interaktif & Layar OLED
  updateSound(now);

  if (now - lastFrame >= 33) {
    lastFrame = now;
    renderOLED(now);
  }
}
