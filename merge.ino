#include <Leanbot.h>
#include <Wire.h>
#include <avr/pgmspace.h>
#include <EEPROM.h>

// ==========================================
// KONFIGURASI LAYAR OLED & ROBOT (LEANBOT v2)
// ==========================================
#define USE_SH1106_1_3_INCH true   // Set true untuk OLED 1.3" (SH1106)
#define OLED_ADDR           0x3C
#define SCREEN_W            128
#define SCREEN_H            64

const uint16_t TIMEOUT_SIGNAL_MS = 1500;
const uint32_t IDLE_SLEEP_MS     = 15000; // 15 detik tanpa aktivitas -> tidur
const uint8_t  JARAK_AMAN_CM     = 15;
const uint8_t  JARAK_LEPAS_CM    = 18;    // Hysteresis anti-kedip
const uint16_t TURN_TIMEOUT_MS   = 4000;  // Failsafe putar 180 derajat

// ==========================================
// TABEL PROGMEM (HEMAT SRAM ATMEGA328P)
// ==========================================
const uint8_t OLED_INIT_SEQ[] PROGMEM = {
  0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
  0x8D, 0x14, 0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12,
  0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
};

const uint8_t FONT_z[5] PROGMEM = { 0x22, 0x32, 0x2A, 0x26, 0x22 };
const uint8_t FONT_Z[7] PROGMEM = { 0x7F, 0x40, 0x20, 0x10, 0x08, 0x04, 0x7F };

// 32-step sine table (-100 .. +100) menggantikan float sin()
const int8_t SIN_LUT[32] PROGMEM = {
    0,  20,  38,  56,  71,  83,  92,  98,
  100,  98,  92,  83,  71,  56,  38,  20,
    0, -20, -38, -56, -71, -83, -92, -98,
 -100, -98, -92, -83, -71, -56, -38, -20
};

inline int8_t fastSin(uint32_t phase) {
  return (int8_t)pgm_read_byte(&SIN_LUT[phase & 31]);
}

// ==========================================
// NON-BLOCKING SFX ENGINE (ALA WALL-E / R2-D2)
// ==========================================
// Format pasangan {freq, dur, ..., 0, 0} agar aman dari auto-prototype Arduino IDE
const uint16_t SFX_CONNECT[] PROGMEM = { 523, 60, 659, 60, 784, 90, 0, 0 };
const uint16_t SFX_HAPPY[]   PROGMEM = { 880, 55, 1175, 55, 1397, 80, 0, 0 };
const uint16_t SFX_LOVE[]    PROGMEM = { 659, 80, 784, 80, 988, 120, 0, 0 };
const uint16_t SFX_ANGRY[]   PROGMEM = { 340, 70, 240, 70, 180, 120, 0, 0 };
const uint16_t SFX_ALERT[]   PROGMEM = { 1800, 70, 0, 35, 1500, 90, 0, 0 };
const uint16_t SFX_CHIRP[]   PROGMEM = { 1100, 35, 1450, 45, 0, 0 };
const uint16_t SFX_GREET[]   PROGMEM = { 784, 50, 1047, 55, 1319, 80, 0, 0 };
const uint16_t SFX_PARTY[]   PROGMEM = { 523, 70, 659, 70, 784, 70, 1047, 90, 784, 60, 1047, 110, 0, 0 };
const uint16_t SFX_SNORE[]   PROGMEM = { 300, 95, 255, 110, 210, 140, 0, 0 };

const uint16_t* sfxPtr    = nullptr;
uint8_t         sfxIdx    = 0;
uint32_t        sfxNextMs = 0;

void playSfx(const uint16_t* seq) {
  sfxPtr    = seq;
  sfxIdx    = 0;
  sfxNextMs = 0;
}

void updateSfx(uint32_t now) {
  if (!sfxPtr || now < sfxNextMs) return;
  uint16_t f = pgm_read_word(&sfxPtr[sfxIdx]);
  uint16_t d = pgm_read_word(&sfxPtr[sfxIdx + 1]);
  if (f == 0 && d == 0) {
    sfxPtr = nullptr;
    return;
  }
  if (f > 0) Leanbot.tone(f, d);
  sfxNextMs = now + d + 20;
  sfxIdx += 2;
}

// ==========================================
// STATE ROBOT, MODE & KOMUNIKASI
// ==========================================
enum RobotMode : uint8_t {
  MODE_MANUAL = 0,
  MODE_LINE,
  MODE_PET,
  MODE_DEMO,
  MODE_DANCE,
  MODE_SUIT
};

enum Mood : uint8_t {
  MOOD_NORMAL = 0,
  MOOD_WACKY,     // Belum connect BLE
  MOOD_HAPPY,     // Klik 2x / E1 / Wave
  MOOD_LOVE,      // Klik 3x / E2 / Pet sweet-spot
  MOOD_ANGRY,     // Klik >5x / E3
  MOOD_SLEEPY,    // Idle 15 detik / E5
  MOOD_SAD,       // Halangan dekat
  MOOD_SURPRISED, // Kaget / E6
  MOOD_FOCUS      // Line follower aktif
};

RobotMode activeMode     = MODE_MANUAL;
int16_t   speedNormal    = 1000;
int16_t   speedTurn      = 750;
char      currentDir     = 'S';
bool      antiCrashMode  = true;
bool      bleConnected   = false;

// State Non-Blocking U-Turn 180
bool      turning180     = false;
uint32_t  turnStartMs    = 0;

// State Non-Blocking Gripper Wave
uint8_t   waveStep       = 0;
uint32_t  waveNextMs     = 0;

// State Non-Blocking 1-Click Demo Showcase & Party Dance
uint8_t   demoStep       = 0;
uint32_t  demoStepStart  = 0;
uint8_t   danceStep      = 0;
uint32_t  danceStepStart = 0;

// LED VFX Mode: 0=Auto Reactive, 1=Rainbow Vortex, 2=Cyber Siren, 3=Arc Reactor, 4=Party Disco
uint8_t   ledFxMode      = 0;
bool      autoGreetMode  = true;
uint32_t  lastGreetMs    = 0;
uint32_t  lastSnoreMs    = 0;

// Pet Mode 2D Hand-Tracking (Ultrasonik + Sensor Samping ir6L/ir7R + Peek Scan)
int16_t   petBaseL       = 0;
int16_t   petBaseR       = 0;
int8_t    petLastSide    = 0;     // -1 kiri, +1 kanan
bool      petHadTarget   = false;
uint8_t   petScanPhase   = 0;
uint32_t  petScanStartMs = 0;

// Mini-Game SUIT (Batu-Gunting-Kertas)
uint8_t   suitState      = 0; // 0=off, 1=wait hand, 2=rolling, 3=reveal
uint8_t   suitPick       = 0; // 0=BATU, 1=GUNTING, 2=KERTAS
uint32_t  suitTimerMs    = 0;
uint8_t   suitDrumStep   = 0;

// Line Follower PRO (Analog Centroid PID + EEPROM + Dynamic Speed)
const uint16_t EEPROM_MAGIC = 0x4C42; // 'LB'

int8_t    lastLineDir      = 0;     // -1 kiri, +1 kanan
int16_t   lastLineErr      = 0;
int32_t   lineIntegral     = 0;
int16_t   straightTicks    = 0;
uint32_t  lastLineTickMs   = 0;
uint32_t  lineLostSinceMs  = 0;
uint32_t  allBlackSinceMs  = 0;
uint32_t  lastLineTelMs    = 0;
uint32_t  lastLineRgbMs    = 0;
bool      oledFocusDrawn   = false;

// Preset Lomba: 0=SAFE, 1=RACE (default), 2=TURBO
uint8_t   lfPreset         = 1;

bool      irCalibrated       = false;
bool      irBlackIsHigher    = true;
bool      manualCalMode      = false;
uint32_t  lastManualCalTelMs = 0;
uint8_t   calStep            = 0;
uint32_t  calStepStart     = 0;
int16_t   calMin[4]        = {180, 180, 180, 180}; // urut: ir2L, ir0L, ir1R, ir3R
int16_t   calMax[4]        = {820, 820, 820, 820};
int16_t   calStartCenter   = 0;
int16_t   calStartOuter    = 0;

// Timers & Sensor
uint32_t  lastCmdTime      = 0;
uint32_t  lastActivityTime = 0;
uint32_t  lastSonarTime    = 0;
uint32_t  lastFxTime       = 0;
uint32_t  lastNeonTime     = 0;
bool      fxToggle         = false;

int16_t   scanPos          = 0;
int8_t    scanSpeed        = 7;
uint16_t  jarakDepanCm     = 999;
uint8_t   crashHits        = 0;
bool      halanganAktif    = false;

// ==========================================
// STATE SENSOR SENTUH (4 ZONA + MULTI-CLICK)
// ==========================================
uint8_t  touchCount      = 0;
uint8_t  lastTouchMask   = 0;
uint8_t  firstTouchMask  = 0;
uint32_t lastTouchTime   = 0;
const uint16_t CLICK_WINDOW_MS = 550;

// Double-click TB2A + TB2B untuk kalibrasi IR langsung di robot
uint8_t  rearComboCount  = 0;
bool     lastRearCombo   = false;
uint32_t lastRearComboMs = 0;
const uint16_t REAR_DBLCLICK_MS = 700;
uint32_t lastCalRgbMs    = 0;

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

int16_t  lookX = 0, lookY = 0; // Fixed-point x16 untuk interpolasi halus tanpa float
int16_t  tgtX  = 0, tgtY  = 0;
uint32_t gazeOverrideEnd  = 0;
int8_t   gazeOverrideX    = 0;

uint32_t nextLook         = 0;
uint32_t nextBlink        = 0;
uint32_t blinkStart       = 0;
bool     blinking         = false;
uint32_t lastFrame        = 0;

Mood     currentMood      = MOOD_WACKY;
Mood     lastSentMood     = MOOD_WACKY;
RobotMode lastSentMode    = MODE_MANUAL;
Mood     overrideMood     = MOOD_NORMAL;
uint32_t overrideMoodEnd  = 0;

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
  for (uint8_t i = 0; i < sizeof(OLED_INIT_SEQ); i++) {
    oledCmd(pgm_read_byte(&OLED_INIT_SEQ[i]));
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
    for (uint8_t r = 0; r < 5; r++) {
      uint8_t row = pgm_read_byte(&FONT_z[r]);
      for (uint8_t c = 0; c < 5; c++)
        if (row & (1 << (4 - c))) drawPixel(x + c, y + r, true);
    }
  } else {
    for (uint8_t r = 0; r < 7; r++) {
      uint8_t row = pgm_read_byte(&FONT_Z[r]);
      for (uint8_t c = 0; c < 7; c++)
        if (row & (1 << (6 - c))) fillRect(x + c * 2, y + r * 2, 2, 2, true);
    }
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

void drawSuitIcon(uint8_t pick, int16_t cx, int16_t cy) {
  if (pick == 0) {
    // BATU (Kepalan / Batu solid membulat)
    fillRoundRect(cx - 22, cy - 16, 44, 34, 12, true);
    fillCircle(cx - 12, cy - 15, 7, true);
    fillCircle(cx,      cy - 17, 7, true);
    fillCircle(cx + 12, cy - 15, 7, true);
    // Garis ruas jari (hitam)
    drawVLine(cx - 6, cy - 20, 14, false);
    drawVLine(cx + 6, cy - 20, 14, false);
    drawHLine(cx - 12, cy + 4, 24, false);
  } else if (pick == 1) {
    // GUNTING (2 cincin bawah + 2 bilah V di atas)
    fillCircle(cx - 11, cy + 12, 9, true);
    fillCircle(cx - 11, cy + 12, 4, false);
    fillCircle(cx + 11, cy + 12, 9, true);
    fillCircle(cx + 11, cy + 12, 4, false);
    // Bilah silang kiri & kanan
    fillTriangle(cx - 6, cy + 6, cx + 2, cy + 6, cx - 18, cy - 22, true);
    fillTriangle(cx - 2, cy + 6, cx + 6, cy + 6, cx + 18, cy - 22, true);
    fillCircle(cx, cy + 2, 3, false); // Poros gunting
  } else {
    // KERTAS (Lembaran kertas dengan sudut terlipat & garis)
    fillRoundRect(cx - 18, cy - 22, 36, 44, 3, true);
    // Sudut kanan atas terlipat
    fillTriangle(cx + 6, cy - 22, cx + 18, cy - 22, cx + 18, cy - 10, false);
    drawHLine(cx + 6, cy - 10, 12, false);
    drawVLine(cx + 6, cy - 22, 12, false);
    // 3 garis isi kertas
    fillRect(cx - 11, cy - 6,  22, 3, false);
    fillRect(cx - 11, cy + 3,  22, 3, false);
    fillRect(cx - 11, cy + 12, 15, 3, false);
  }
}

// ==========================================
// FUNGSI BANTU RGB, GRIPPER & TELEMETRI
// ==========================================
inline bool adaHalangan() {
  return (antiCrashMode && halanganAktif);
}

void setLampu(CRGB warna) {
  LbRGB.fillColor(warna);
  LbRGB.show();
}

void setSein(bool kiri, bool nyala) {
  LbRGB.fillColor(CRGB::Black);
  if (nyala) {
    if (kiri) {
      LbRGB[ledA] = CRGB::Yellow;
      LbRGB[ledB] = CRGB::Yellow;
      LbRGB[ledC] = CRGB::Yellow;
      LbRGB[ledO] = CRGB(120, 80, 0);
    } else {
      LbRGB[ledD] = CRGB::Yellow;
      LbRGB[ledE] = CRGB::Yellow;
      LbRGB[ledF] = CRGB::Yellow;
      LbRGB[ledO] = CRGB(120, 80, 0);
    }
  }
  LbRGB.show();
}

void animasiStandby(uint32_t now) {
  if (currentMood == MOOD_SLEEPY) {
    // Breathing biru redup saat tidur
    int8_t s = fastSin(now / 120);
    uint8_t br = (uint8_t)((s + 100) / 4); // 0..50
    LbRGB.fillColor(CRGB::Black);
    LbRGB[ledO] = CRGB(0, br / 2, br);
    LbRGB.show();
    return;
  }

  static const uint8_t ledTengah[3] PROGMEM = {ledA, ledO, ledD};
  LbRGB.fillColor(CRGB::Black);

  for (uint8_t i = 0; i < 3; i++) {
    int16_t dist = abs(scanPos - (i * 100));
    if (dist < 115) {
      uint16_t lin = ((uint16_t)(115 - dist) * 568U) >> 8;
      if (lin > 255) lin = 255;
      uint8_t factor = (lin * lin) >> 8;
      uint8_t ledIdx = pgm_read_byte(&ledTengah[i]);
      LbRGB[ledIdx] = CRGB((70U * factor) >> 8, factor, factor);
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

// ==========================================
// 7-LED RGB VFX ENGINE (NON-BLOCKING)
// ==========================================
const uint8_t RING_LEDS[6] PROGMEM = { ledA, ledB, ledC, ledD, ledE, ledF };

CRGB wheelColor(uint8_t pos) {
  if (pos < 85) {
    return CRGB(255 - pos * 3, pos * 3, 0);
  } else if (pos < 170) {
    pos -= 85;
    return CRGB(0, 255 - pos * 3, pos * 3);
  } else {
    pos -= 170;
    return CRGB(pos * 3, 0, 255 - pos * 3);
  }
}

void renderLedVfx(uint32_t now) {
  // 1. Jika user memilih efek LED khusus (U1..U4) atau sedang Party Dance
  uint8_t fx = (activeMode == MODE_DANCE) ? 4 : ledFxMode;

  if (fx == 1) { // Rainbow Vortex 360
    uint8_t baseHue = (uint8_t)(now / 12);
    for (uint8_t i = 0; i < 6; i++) {
      uint8_t idx = pgm_read_byte(&RING_LEDS[i]);
      LbRGB[idx] = wheelColor(baseHue + i * 42);
    }
    LbRGB[ledO] = wheelColor(baseHue + 128);
    LbRGB.show();
    return;
  }

  if (fx == 2) { // Cyber Police Siren (Kiri Merah vs Kanan Biru)
    uint8_t phase = (now / 85) & 3;
    LbRGB.fillColor(CRGB::Black);
    if (phase == 0 || phase == 2) {
      bool leftRed = (phase == 0);
      CRGB c = leftRed ? CRGB::Red : CRGB::Blue;
      LbRGB[leftRed ? ledA : ledD] = c;
      LbRGB[leftRed ? ledB : ledE] = c;
      LbRGB[leftRed ? ledC : ledF] = c;
      LbRGB[ledO] = CRGB::White;
    }
    LbRGB.show();
    return;
  }

  if (fx == 3) { // Plasma / Arc Reactor Pulse
    int8_t s1 = fastSin(now / 35);
    int8_t s2 = fastSin((now / 35) + 10);
    uint8_t vCenter = (uint8_t)(120 + s1);       // 20..220
    uint8_t vRing   = (uint8_t)(100 + s2);       // 0..200
    for (uint8_t i = 0; i < 6; i++) {
      uint8_t idx = pgm_read_byte(&RING_LEDS[i]);
      LbRGB[idx] = CRGB(0, vRing / 2, vRing);
    }
    LbRGB[ledO] = CRGB(vCenter / 3, vCenter, 255);
    LbRGB.show();
    return;
  }

  if (fx == 4) { // Party Disco Strobe
    uint8_t step = (now / 110) % 6;
    uint8_t hue  = (uint8_t)(now / 6);
    LbRGB.fillColor(CRGB::Black);
    uint8_t i1 = pgm_read_byte(&RING_LEDS[step]);
    uint8_t i2 = pgm_read_byte(&RING_LEDS[(step + 3) % 6]);
    LbRGB[i1]   = wheelColor(hue);
    LbRGB[i2]   = wheelColor(hue + 128);
    LbRGB[ledO] = ((now / 110) & 1) ? CRGB::White : wheelColor(hue + 64);
    LbRGB.show();
    return;
  }

  // 2. Mode AUTO (U0): Reaktif terhadap Mood OLED saat ini!
  if (now < overrideMoodEnd) {
    if (currentMood == MOOD_HAPPY) {
      // Rainbow Orbit ceria
      uint8_t h = (uint8_t)(now / 10);
      for (uint8_t i = 0; i < 6; i++) {
        LbRGB[pgm_read_byte(&RING_LEDS[i])] = wheelColor(h + i * 42);
      }
      LbRGB[ledO] = CRGB::Green;
      LbRGB.show();
      return;
    }
    if (currentMood == MOOD_LOVE) {
      // Heartbeat lub-dub ganda
      uint16_t p = now % 900;
      uint8_t br = (p < 110 || (p >= 200 && p < 310)) ? 240 : 45;
      LbRGB.fillColor(CRGB(br, br / 8, br / 2));
      LbRGB[ledO] = CRGB(br, 0, br / 3);
      LbRGB.show();
      return;
    }
    if (currentMood == MOOD_ANGRY) {
      // Rage Fire Spin
      uint8_t pos = (now / 55) % 6;
      LbRGB.fillColor(CRGB(50, 0, 0));
      LbRGB[pgm_read_byte(&RING_LEDS[pos])] = CRGB::OrangeRed;
      LbRGB[pgm_read_byte(&RING_LEDS[(pos + 3) % 6])] = CRGB::Red;
      LbRGB[ledO] = CRGB::Red;
      LbRGB.show();
      return;
    }
    if (currentMood == MOOD_SURPRISED) {
      // Shockwave Burst
      bool inner = ((now / 90) & 1) == 0;
      LbRGB.fillColor(inner ? CRGB::Black : CRGB::Orange);
      LbRGB[ledO] = inner ? CRGB::White : CRGB::Black;
      LbRGB.show();
      return;
    }
    if (currentMood == MOOD_WACKY) {
      // Cyber Glitch Sparkle
      LbRGB.fillColor(CRGB::Black);
      uint8_t r1 = pgm_read_byte(&RING_LEDS[(now / 70) % 6]);
      uint8_t r2 = pgm_read_byte(&RING_LEDS[((now / 110) * 5) % 6]);
      LbRGB[r1]   = CRGB::Yellow;
      LbRGB[r2]   = CRGB::Cyan;
      LbRGB[ledO] = CRGB::Magenta;
      LbRGB.show();
      return;
    }
  }

  // Default Standby Scanner (Knight Rider Cyan / Sleepy Breathing)
  animasiStandby(now);
}

void startWave() {
  waveStep   = 1;
  waveNextMs = 0;
}

void updateWave(uint32_t now) {
  if (waveStep == 0 || now < waveNextMs) return;
  switch (waveStep) {
    case 1: LbGripper.moveToLR(20, 80, 180); waveNextMs = now + 220; waveStep = 2; break;
    case 2: LbGripper.moveToLR(80, 20, 180); waveNextMs = now + 220; waveStep = 3; break;
    case 3: LbGripper.moveToLR(20, 80, 180); waveNextMs = now + 220; waveStep = 4; break;
    case 4: LbGripper.open();                waveStep = 0; break;
  }
}

void triggerMood(uint8_t m, uint16_t durMs) {
  overrideMood    = (Mood)m;
  overrideMoodEnd = millis() + durMs;
}

void kirimStatusJikaBerubah() {
  if (currentMood == lastSentMood && activeMode == lastSentMode) return;
  lastSentMood = currentMood;
  lastSentMode = activeMode;
  char modeChar = 'N';
  if (activeMode == MODE_LINE)      modeChar = 'M';
  else if (activeMode == MODE_PET)  modeChar = 'P';
  else if (activeMode == MODE_DEMO) modeChar = 'D';
  else if (activeMode == MODE_DANCE) modeChar = 'Y';
  else if (activeMode == MODE_SUIT) modeChar = 'g';

  Serial.print('S');
  Serial.print((uint8_t)currentMood);
  Serial.print(',');
  Serial.println(modeChar);
}

void kurasSerial() {
  while (Serial.available() > 0) Serial.read();
}

void berhentiStandby() {
  turning180 = false;
  currentDir = 'S';
  LbMotion.runLR(0, 0);
  animasiStandby(millis());
}

void berhentiAlert() {
  turning180 = false;
  currentDir = 'S';
  LbMotion.runLR(0, 0);
  setLampu(CRGB::Red);
  playSfx(SFX_ALERT);
}

// ==========================================
// RENDER EKSPRESI OLED BERDASARKAN STATUS
// ==========================================
void renderOLED(uint32_t now) {
  // Mode khusus Mini-Game SUIT (Batu-Gunting-Kertas) di layar OLED
  if (activeMode == MODE_SUIT) {
    clearBuf();
    if (suitState == 1) {
      // Bergantian ikon pelan menunggu tangan penonton
      uint8_t preview = (now / 650) % 3;
      drawSuitIcon(preview, 64, 32);
      // Indikator bar kecil di bawah (berkedip mengajak main)
      if ((now / 300) & 1) fillRect(34, 59, 60, 3, true);
    } else if (suitState == 2) {
      // Kocok cepat (drumroll)
      uint8_t spin = (now / 85) % 3;
      int16_t jiggle = ((now / 50) & 1) ? -3 : 3;
      drawSuitIcon(spin, 64 + jiggle, 32);
    } else {
      // Reveal hasil akhir besar + bingkai berkedip
      drawSuitIcon(suitPick, 64, 32);
      if ((now / 220) & 1) {
        drawHLine(16, 2, 96, true);
        drawHLine(16, 61, 96, true);
      }
    }
    oledDisplay();
    kirimStatusJikaBerubah();
    return;
  }

  // 1. Prioritas ekspresi (Bug MOOD_SAD sudah diperbaiki: cek adaHalangan())
  if (activeMode == MODE_MANUAL && adaHalangan()) {
    currentMood = MOOD_SAD;
  } else if (now < overrideMoodEnd) {
    currentMood = overrideMood;
  } else if (activeMode == MODE_LINE) {
    currentMood = MOOD_FOCUS;
  } else if (activeMode == MODE_PET) {
    if (jarakDepanCm > 0 && jarakDepanCm < 12)       currentMood = MOOD_SURPRISED;
    else if (jarakDepanCm >= 12 && jarakDepanCm <= 18) currentMood = MOOD_LOVE;
    else if (jarakDepanCm > 18 && jarakDepanCm <= 32)  currentMood = MOOD_HAPPY;
    else                                               currentMood = MOOD_NORMAL;
  } else if (!bleConnected && activeMode != MODE_DEMO) {
    currentMood = MOOD_WACKY;
  } else if (currentDir == 'S' && !turning180 && activeMode == MODE_MANUAL && (now - lastActivityTime >= IDLE_SLEEP_MS)) {
    currentMood = MOOD_SLEEPY;
  } else {
    currentMood = MOOD_NORMAL;
  }

  kirimStatusJikaBerubah();

  // Suara bobok halus berkala saat MOOD_SLEEPY (tiap 4.5 detik)
  if (currentMood == MOOD_SLEEPY && (now - lastSnoreMs >= 4500)) {
    lastSnoreMs = now;
    playSfx(SFX_SNORE);
  }

  // 2. Dynamic Gaze: mata melirik mengikuti arah gerak (termasuk diagonal & Pet tracking)
  if (currentDir == 'L' || currentDir == 'J' || currentDir == 'j' || turning180) {
    tgtX = -10 * 16; tgtY = (currentDir == 'J') ? -2 * 16 : 0;
  } else if (currentDir == 'R' || currentDir == 'N' || currentDir == 'n') {
    tgtX = 10 * 16;  tgtY = (currentDir == 'N') ? -2 * 16 : 0;
  } else if (currentDir == 'F') {
    tgtX = 0;        tgtY = -2 * 16;
  } else if (currentDir == 'B') {
    tgtX = ((now / 180) & 1) ? -8 * 16 : 8 * 16;
    tgtY = 3 * 16;
  } else if (activeMode == MODE_PET && petLastSide != 0) {
    tgtX = (petLastSide < 0) ? -10 * 16 : 10 * 16;
    tgtY = 0;
  } else if (now < gazeOverrideEnd) {
    tgtX = gazeOverrideX * 16;
    tgtY = 0;
  } else if (now >= nextLook) {
    tgtX = random(-10, 11) * 16;
    tgtY = random(-6, 7) * 16;
    if (random(0, 4) == 0) { tgtX = 0; tgtY = 0; }
    nextLook = now + random(1200, 3500);
  }

  lookX += (tgtX - lookX) >> 2;
  lookY += (tgtY - lookY) >> 2;
  int16_t lxOff = lookX >> 4;
  int16_t lyOff = lookY >> 4;

  // Kedipan natural
  int16_t h = EYE_H;
  if (!blinking && now >= nextBlink) {
    blinking   = true;
    blinkStart = now;
  }
  if (blinking) {
    uint32_t t = now - blinkStart;
    if (t < 80)       h = EYE_H - (36 * t) / 80;
    else if (t < 160) h = 4 + (36 * (t - 80)) / 80;
    else {
      blinking  = false;
      nextBlink = now + random(2000, 5500);
      if (random(0, 5) == 0) nextBlink = now + 250;
    }
  }
  if (h < 4) h = 4;

  clearBuf();

  // 3. Gambar mata sesuai Mood
  switch (currentMood) {
    case MOOD_NORMAL: {
      int16_t cy  = EYE_CY + lyOff;
      int16_t top = cy - h / 2;
      drawEye(EYE_LX + lxOff, top, EYE_W, h);
      drawEye(EYE_RX + lxOff, top, EYE_W, h);
      break;
    }

    case MOOD_WACKY: {
      bool swap = ((now / 450) & 1) == 0;
      int16_t wig = (fastSin(now / 30) * 2) / 100;
      int16_t lw = swap ? 36 : 24, lh = swap ? 40 : 20;
      int16_t rw = swap ? 24 : 36, rh = swap ? 20 : 40;
      drawEye(38 - lw / 2, EYE_CY - lh / 2 + wig, lw, lh);
      drawEye(90 - rw / 2, EYE_CY - rh / 2 - wig, rw, rh);
      break;
    }

    case MOOD_HAPPY: {
      int16_t cy  = EYE_CY + (fastSin(now / 45) * 3) / 100;
      int16_t lcx = EYE_LX + EYE_W / 2;
      int16_t rcx = EYE_RX + EYE_W / 2;
      drawEye(EYE_LX, cy - 20, EYE_W, 40);
      drawEye(EYE_RX, cy - 20, EYE_W, 40);
      fillCircle(lcx, cy + 14, 15, false);
      fillCircle(rcx, cy + 14, 15, false);
      break;
    }

    case MOOD_LOVE: {
      int16_t s = 15 + (fastSin(now / 45) * 3) / 100;
      drawHeart(EYE_LX + EYE_W / 2, EYE_CY - 3, s);
      drawHeart(EYE_RX + EYE_W / 2, EYE_CY - 3, s);
      break;
    }

    case MOOD_ANGRY: {
      int16_t shake = random(-1, 2);
      int16_t cy    = EYE_CY + 3;
      int16_t top   = cy - h / 2;
      int16_t lx    = EYE_LX + (lxOff / 3) + shake;
      int16_t rx    = EYE_RX + (lxOff / 3) + shake;
      int16_t slant = (22 * h) / EYE_H;
      drawEye(lx, top, EYE_W, h);
      drawEye(rx, top, EYE_W, h);
      fillTriangle(lx - 1, top - 1, lx + EYE_W + 1, top - 1, lx + EYE_W + 1, top + slant, false);
      fillTriangle(rx - 1, top - 1, rx + EYE_W + 1, top - 1, rx - 1, top + slant, false);
      break;
    }

    case MOOD_SLEEPY: {
      int16_t eh    = 30;
      int16_t cy    = EYE_CY + 4;
      int16_t top   = cy - eh / 2;
      int16_t droop = 12 + ((fastSin(now / 150) + 100) * 10) / 200;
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
      int16_t cy    = EYE_CY - 2;
      int16_t top   = cy - h / 2;
      int16_t lx    = EYE_LX + (lxOff / 4);
      int16_t rx    = EYE_RX + (lxOff / 4);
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

    case MOOD_SURPRISED: {
      // Mata bulat membesar dengan pupil kecil (kaget)
      int16_t r = 20 + (fastSin(now / 25) / 50);
      fillCircle(EYE_LX + EYE_W / 2, EYE_CY, r, true);
      fillCircle(EYE_RX + EYE_W / 2, EYE_CY, r, true);
      fillCircle(EYE_LX + EYE_W / 2, EYE_CY, 6, false);
      fillCircle(EYE_RX + EYE_W / 2, EYE_CY, 6, false);
      break;
    }

    case MOOD_FOCUS: {
      // Mata menyipit fokus ke bawah mengikuti garis
      int16_t fh = 22;
      int16_t fx = lastLineDir * 6;
      drawEye(EYE_LX + fx, EYE_CY - fh / 2 + 4, EYE_W, fh);
      drawEye(EYE_RX + fx, EYE_CY - fh / 2 + 4, EYE_W, fh);
      break;
    }
  }

  oledDisplay();
}

// ==========================================
// 1-CLICK AUTONOMOUS DEMO SHOWCASE (NON-BLOCKING)
// ==========================================
void startDemoShow() {
  turning180    = false;
  activeMode    = MODE_DEMO;
  currentDir    = 'S';
  demoStep      = 0;
  demoStepStart = millis();
  lastActivityTime = demoStepStart;
  LbMotion.runLR(0, 0);
}

void updateDemoShow(uint32_t now) {
  uint32_t elapsed = now - demoStepStart;
  switch (demoStep) {
    case 0: // Sapa penonton + lambaikan gripper
      triggerMood(MOOD_HAPPY, 2200);
      setLampu(CRGB::Green);
      playSfx(SFX_HAPPY);
      startWave();
      demoStep = 1;
      demoStepStart = now;
      break;

    case 1: // Tunggu lambaian selesai (1.8 detik)
      if (elapsed >= 1800) {
        LbMotion.runLR(800, 800);
        setLampu(CRGB::White);
        demoStep = 2;
        demoStepStart = now;
      }
      break;

    case 2: // Maju sampai ada halangan atau 2.2 detik
      if ((jarakDepanCm > 0 && jarakDepanCm < 18) || elapsed >= 2200) {
        LbMotion.runLR(0, 0);
        triggerMood(MOOD_SURPRISED, 1200);
        setLampu(CRGB::Red);
        playSfx(SFX_ALERT);
        demoStep = 3;
        demoStepStart = now;
      }
      break;

    case 3: // Kaget lalu mundur sedikit
      if (elapsed >= 700) {
        LbMotion.runLR(-700, -700);
        demoStep = 4;
        demoStepStart = now;
      }
      break;

    case 4: // Berhenti mundur -> mulai putar 180
      if (elapsed >= 800) {
        LbMotion.runLR(0, 0);
        LbMotion.setZeroOrigin();
        turning180  = true;
        turnStartMs = now;
        demoStep    = 5;
        demoStepStart = now;
      }
      break;

    case 5: // Tunggu putar 180 selesai
      if (!turning180) {
        triggerMood(MOOD_LOVE, 3000);
        setLampu(CRGB::DeepPink);
        playSfx(SFX_LOVE);
        LbGripper.moveToLR(75, 75, 300); // Gestur peluk
        demoStep = 6;
        demoStepStart = now;
      }
      break;

    case 6: // Selesai demo, kembali standby
      if (elapsed >= 2800) {
        LbGripper.open();
        activeMode = MODE_MANUAL;
        berhentiStandby();
      }
      break;
  }
}

// ==========================================
// PARTY DANCE CHOREOGRAPHY (NON-BLOCKING)
// ==========================================
void startPartyDance() {
  turning180       = false;
  calStep          = 0;
  manualCalMode    = false;
  activeMode       = MODE_DANCE;
  currentDir       = 'S';
  danceStep        = 0;
  danceStepStart   = millis();
  lastActivityTime = danceStepStart;
  triggerMood(MOOD_HAPPY, 6500);
  playSfx(SFX_PARTY);
  startWave();
}

void updatePartyDance(uint32_t now) {
  uint32_t el = now - danceStepStart;
  switch (danceStep) {
    case 0: // Goyang kiri
      LbMotion.runLR(-750, 750);
      if (el >= 380) { danceStep = 1; danceStepStart = now; }
      break;
    case 1: // Goyang kanan
      LbMotion.runLR(750, -750);
      if (el >= 760) { danceStep = 2; danceStepStart = now; startWave(); }
      break;
    case 2: // Goyang kiri cepat
      LbMotion.runLR(-850, 850);
      if (el >= 420) { danceStep = 3; danceStepStart = now; }
      break;
    case 3: // Maju-mundur funky
      LbMotion.runLR(650, 650);
      if (el >= 350) { danceStep = 4; danceStepStart = now; triggerMood(MOOD_WACKY, 2200); }
      break;
    case 4:
      LbMotion.runLR(-650, -650);
      if (el >= 350) { danceStep = 5; danceStepStart = now; playSfx(SFX_HAPPY); }
      break;
    case 5: // Spin 360 meriah!
      LbMotion.runLR(1200, -1200);
      if (el >= 1300) {
        LbMotion.runLR(0, 0);
        triggerMood(MOOD_LOVE, 2200);
        LbGripper.moveToLR(75, 75, 250);
        playSfx(SFX_LOVE);
        danceStep = 6;
        danceStepStart = now;
      }
      break;
    case 6: // Pose akhir
      if (el >= 1600) {
        LbGripper.open();
        activeMode = MODE_MANUAL;
        berhentiStandby();
      }
      break;
  }
}

// ==========================================
// MINI-GAME SUIT (BATU - GUNTING - KERTAS)
// ==========================================
void startSuitMode(bool rollNow) {
  turning180       = false;
  calStep          = 0;
  manualCalMode    = false;
  activeMode       = MODE_SUIT;
  currentDir       = 'S';
  LbMotion.runLR(0, 0);
  lastActivityTime = millis();
  if (rollNow) {
    suitState    = 2;
    suitTimerMs  = millis();
    suitDrumStep = 0;
    startWave();
  } else {
    suitState   = 1;
    suitTimerMs = millis();
    LbGripper.open();
    playSfx(SFX_CHIRP);
  }
}

void updateSuitGame(uint32_t now) {
  if (activeMode != MODE_SUIT) return;
  uint32_t el = now - suitTimerMs;

  if (suitState == 1) {
    // Tunggu penonton melambaikan tangan di depan sensor ultrasonik (<= 22 cm)
    if (now - lastNeonTime >= 45) {
      lastNeonTime = now;
      uint8_t idx = (now / 120) % 6;
      LbRGB.fillColor(CRGB::Black);
      LbRGB[pgm_read_byte(&RING_LEDS[idx])] = CRGB::Cyan;
      LbRGB[pgm_read_byte(&RING_LEDS[(idx + 3) % 6])] = CRGB::Yellow;
      LbRGB[ledO] = CRGB(0, 60, 120);
      LbRGB.show();
    }
    if (jarakDepanCm > 0 && jarakDepanCm <= 22 && el >= 500) {
      suitState    = 2;
      suitTimerMs  = now;
      suitDrumStep = 0;
      startWave();
    }
  } else if (suitState == 2) {
    // Kocok cepat (drumroll 1.35 detik)
    if (now - lastNeonTime >= 35) {
      lastNeonTime = now;
      uint8_t h = (uint8_t)(now / 5);
      for (uint8_t i = 0; i < 6; i++) {
        LbRGB[pgm_read_byte(&RING_LEDS[i])] = wheelColor(h + i * 42);
      }
      LbRGB[ledO] = CRGB::White;
      LbRGB.show();
    }
    if (suitDrumStep < 5 && el >= (uint32_t)suitDrumStep * 240UL) {
      Leanbot.tone(420 + suitDrumStep * 130, 55);
      suitDrumStep++;
    }
    if (el >= 1350) {
      // Pilih hasil acak + pose gripper fisik sesuai Batu/Gunting/Kertas!
      suitPick = (uint8_t)((random(0, 99) + (micros() & 0x0F)) % 3);
      waveStep = 0;
      if (suitPick == 0) {
        LbGripper.close();                // BATU -> capit mengepal
        setLampu(CRGB::OrangeRed);
      } else if (suitPick == 1) {
        LbGripper.moveToLR(15, 85, 180);  // GUNTING -> capit asimetris
        setLampu(CRGB::Cyan);
      } else {
        LbGripper.open();                 // KERTAS -> capit terbuka lebar
        setLampu(CRGB::Green);
      }
      playSfx(SFX_HAPPY);
      // Kirim hasil Suit ke Web Controller (G0=BATU, G1=GUNTING, G2=KERTAS)
      Serial.print('G');
      Serial.println(suitPick);

      suitState   = 3;
      suitTimerMs = now;
    }
  } else if (suitState == 3) {
    // Tampilkan hasil selama 3.4 detik, lalu siap main ronde berikutnya!
    if (el >= 3400) {
      suitState   = 1;
      suitTimerMs = now;
      LbGripper.open();
    }
  }
}

// ==========================================
// MODE PET / FOLLOW HAND (INTERAKSI PENONTON)
// ==========================================
void initPetBaseline() {
  // Ambil nilai dasar cahaya sekitar sensor samping ir6L & ir7R
  int32_t sumL = 0, sumR = 0;
  for (uint8_t i = 0; i < 4; i++) {
    sumL += LbIRArray.read(ir6L);
    sumR += LbIRArray.read(ir7R);
  }
  petBaseL     = (int16_t)(sumL / 4);
  petBaseR     = (int16_t)(sumR / 4);
  petLastSide  = 0;
  petHadTarget = false;
  petScanPhase = 0;
}

void jalankanPetMode(uint32_t now) {
  // 1. Baca sensor IR samping kiri (ir6L) & kanan (ir7R) untuk deteksi tangan geser kiri/kanan
  int16_t rawL  = LbIRArray.read(ir6L);
  int16_t rawR  = LbIRArray.read(ir7R);
  int16_t diffL = abs(rawL - petBaseL);
  int16_t diffR = abs(rawR - petBaseR);

  // Adaptasi baseline sangat pelan saat tidak ada objek agar tahan perubahan cahaya ruangan
  if (diffL < 35) petBaseL = (petBaseL * 15 + rawL) / 16;
  if (diffR < 35) petBaseR = (petBaseR * 15 + rawR) / 16;

  const int16_t SIDE_TRIG = 55;
  bool handLeft  = (diffL > SIDE_TRIG && diffL > diffR + 18);
  bool handRight = (diffR > SIDE_TRIG && diffR > diffL + 18);

  // 2. Ultrasonic Radar LED Ring (plus indikator arah kiri/kanan saat tangan geser)
  uint8_t bars = 0;
  if (jarakDepanCm > 0 && jarakDepanCm <= 40) {
    bars = (uint8_t)constrain(map(jarakDepanCm, 40, 8, 1, 6), 1, 6);
  }
  CRGB radarCol = (jarakDepanCm > 0 && jarakDepanCm < 12) ? CRGB::Red
                : (jarakDepanCm <= 18) ? CRGB::DeepPink : CRGB::Green;
  LbRGB.fillColor(CRGB::Black);
  if (handLeft) {
    LbRGB[ledA] = CRGB::Cyan; LbRGB[ledB] = CRGB::Cyan; LbRGB[ledC] = CRGB::Cyan;
  } else if (handRight) {
    LbRGB[ledD] = CRGB::Cyan; LbRGB[ledE] = CRGB::Cyan; LbRGB[ledF] = CRGB::Cyan;
  } else {
    for (uint8_t i = 0; i < bars; i++) {
      LbRGB[pgm_read_byte(&RING_LEDS[i])] = radarCol;
    }
  }
  LbRGB[ledO] = (bars > 0 || handLeft || handRight) ? radarCol : CRGB::Black;
  LbRGB.show();

  // 3. Prioritas A: Tangan terdeteksi di samping kiri/kanan via ir6L / ir7R -> ikuti belok halus!
  if (handLeft) {
    petLastSide  = -1;
    petHadTarget = true;
    petScanPhase = 0;
    if (jarakDepanCm > 16 && jarakDepanCm <= 36) LbMotion.runLR(200, 720); // Maju sambil belok kiri
    else                                         LbMotion.runLR(-540, 540); // Putar kiri mengikuti tangan
    return;
  }
  if (handRight) {
    petLastSide  = 1;
    petHadTarget = true;
    petScanPhase = 0;
    if (jarakDepanCm > 16 && jarakDepanCm <= 36) LbMotion.runLR(720, 200); // Maju sambil belok kanan
    else                                         LbMotion.runLR(540, -540); // Putar kanan mengikuti tangan
    return;
  }

  // 4. Prioritas B: Tangan di depan (Ultrasonik)
  if (jarakDepanCm > 0 && jarakDepanCm <= 36) {
    petHadTarget = true;
    petScanPhase = 0;
    petLastSide  = 0;
    if (jarakDepanCm < 12) {
      LbMotion.runLR(-620, -620); // Terlalu dekat -> mundur malu
    } else if (jarakDepanCm <= 18) {
      LbMotion.runLR(0, 0);       // Zona nyaman -> diam senang
    } else {
      LbMotion.runLR(720, 720);   // Maju mendekati tangan
    }
    return;
  }

  // 5. Prioritas C: Tangan baru saja geser keluar dari jangkauan depan -> Peek-Scan kiri/kanan pelan untuk mencari!
  if (petHadTarget) {
    if (petScanPhase == 0) {
      petScanPhase   = 1;
      petScanStartMs = now;
    }
    uint32_t el = now - petScanStartMs;
    int8_t firstDir = (petLastSide != 0) ? petLastSide : -1;

    if (petScanPhase == 1) {
      // Intip arah terakhir (420ms)
      LbMotion.runLR(firstDir * 460, -firstDir * 460);
      if (el >= 420) { petScanPhase = 2; petScanStartMs = now; }
    } else if (petScanPhase == 2) {
      // Intip arah sebaliknya (840ms)
      LbMotion.runLR(-firstDir * 460, firstDir * 460);
      if (el >= 840) { petScanPhase = 3; petScanStartMs = now; }
    } else if (petScanPhase == 3) {
      // Kembali menghadap tengah (420ms) lalu berhenti menunggu tangan lagi
      LbMotion.runLR(firstDir * 460, -firstDir * 460);
      if (el >= 420) {
        LbMotion.runLR(0, 0);
        petHadTarget = false;
        petScanPhase = 0;
        petLastSide  = 0;
      }
    }
    return;
  }

  LbMotion.runLR(0, 0);
}

// ==========================================
// EEPROM & LINE FOLLOWER PRO LOMBA (200Hz)
// ==========================================
void bacaSensorIR4(int16_t out[4]) {
  out[0] = LbIRArray.read(ir2L); // Kiri luar  (0)
  out[1] = LbIRArray.read(ir0L); // Kiri dalam (1000)
  out[2] = LbIRArray.read(ir1R); // Kanan dalam (2000)
  out[3] = LbIRArray.read(ir3R); // Kanan luar (3000)
}

void saveCalToEEPROM() {
  int addr = 0;
  EEPROM.put(addr, EEPROM_MAGIC);    addr += sizeof(EEPROM_MAGIC);
  EEPROM.put(addr, irBlackIsHigher); addr += sizeof(irBlackIsHigher);
  for (uint8_t i = 0; i < 4; i++) {
    EEPROM.put(addr, calMin[i]);     addr += sizeof(int16_t);
    EEPROM.put(addr, calMax[i]);     addr += sizeof(int16_t);
  }
}

void loadCalFromEEPROM() {
  int addr = 0;
  uint16_t magic = 0;
  EEPROM.get(addr, magic); addr += sizeof(magic);
  if (magic != EEPROM_MAGIC) return;

  EEPROM.get(addr, irBlackIsHigher); addr += sizeof(irBlackIsHigher);
  for (uint8_t i = 0; i < 4; i++) {
    EEPROM.get(addr, calMin[i]); addr += sizeof(int16_t);
    EEPROM.get(addr, calMax[i]); addr += sizeof(int16_t);
  }
  irCalibrated = true;
}

void startKalibrasiIR() {
  activeMode   = MODE_MANUAL;
  turning180   = false;
  currentDir   = 'S';
  calStep      = 1;
  calStepStart = millis();
  int16_t raw[4];
  bacaSensorIR4(raw);
  calStartCenter = (raw[1] + raw[2]) / 2;
  calStartOuter  = (raw[0] + raw[3]) / 2;
  for (uint8_t i = 0; i < 4; i++) {
    calMin[i] = raw[i];
    calMax[i] = raw[i];
  }
  setLampu(CRGB::Yellow);
  playSfx(SFX_CHIRP);
}

void tampilkanStatusKalibrasiLED(uint32_t now, bool selesai) {
  // Pemetaan 4 LED untuk 4 sensor garis: ir2L->ledA, ir0L->ledB, ir1R->ledE, ir3R->ledD
  static const uint8_t calLeds[4] PROGMEM = { ledA, ledB, ledE, ledD };
  LbRGB.fillColor(CRGB::Black);

  uint8_t okCount = 0;
  for (uint8_t i = 0; i < 4; i++) {
    uint8_t ledIdx = pgm_read_byte(&calLeds[i]);
    int16_t span   = calMax[i] - calMin[i];
    if (span >= 160) {
      LbRGB[ledIdx] = CRGB::Green;  // Kontras tajam -> OK
      okCount++;
    } else if (span >= 80) {
      LbRGB[ledIdx] = CRGB::Yellow; // Kontras sedang
      okCount++;
    } else {
      LbRGB[ledIdx] = CRGB::Red;    // Belum kena garis/putih
    }
  }

  if (selesai) {
    LbRGB[ledO] = (okCount == 4) ? CRGB::Green : CRGB::Orange;
  } else {
    LbRGB[ledO] = ((now / 120) & 1) ? CRGB::Yellow : CRGB::Black;
  }
  LbRGB.show();
}

void updateKalibrasiIR(uint32_t now) {
  if (calStep == 0) return;

  if (calStep <= 3) {
    int16_t raw[4];
    bacaSensorIR4(raw);
    for (uint8_t i = 0; i < 4; i++) {
      if (raw[i] < calMin[i]) calMin[i] = raw[i];
      if (raw[i] > calMax[i]) calMax[i] = raw[i];
    }

    // Update indikator LED per sensor secara real-time selama sapuan
    if (now - lastCalRgbMs >= 50) {
      lastCalRgbMs = now;
      tampilkanStatusKalibrasiLED(now, false);
    }
  }

  uint32_t el = now - calStepStart;
  if (calStep == 1) {
    LbMotion.runLR(-520, 520); // Sapu kiri
    if (el >= 480) { calStep = 2; calStepStart = now; }
  } else if (calStep == 2) {
    LbMotion.runLR(520, -520); // Sapu kanan melewati garis
    if (el >= 960) { calStep = 3; calStepStart = now; }
  } else if (calStep == 3) {
    LbMotion.runLR(-520, 520); // Kembali ke tengah garis
    if (el >= 480) {
      LbMotion.runLR(0, 0);
      irBlackIsHigher = (calStartCenter >= calStartOuter);
      tampilkanStatusKalibrasiLED(now, true); // Tahan hasil LED per sensor 1.2 detik
      for (uint8_t i = 0; i < 4; i++) {
        if (calMax[i] - calMin[i] < 60) {
          calMin[i] = 180;
          calMax[i] = 820;
        }
      }
      irCalibrated = true;
      saveCalToEEPROM();
      triggerMood(MOOD_HAPPY, 2200);
      playSfx(SFX_CONNECT);
      calStep      = 4;
      calStepStart = now;
    }
  } else if (calStep == 4) {
    // Tahan tampilan indikator LED hasil per sensor selama 1.2 detik sebelum kembali standby
    if (el >= 1200) {
      calStep = 0;
      animasiStandby(now);
    }
  }
}

void resetManualCal() {
  int16_t raw[4];
  bacaSensorIR4(raw);
  for (uint8_t i = 0; i < 4; i++) {
    calMin[i] = raw[i];
    calMax[i] = raw[i];
  }
  playSfx(SFX_CHIRP);
}

void startManualCal() {
  activeMode    = MODE_MANUAL;
  turning180    = false;
  calStep       = 0;
  currentDir    = 'S';
  manualCalMode = true;
  LbMotion.runLR(0, 0);
  resetManualCal();
  triggerMood(MOOD_FOCUS, 60000);
}

void finishManualCal() {
  manualCalMode = false;
  for (uint8_t i = 0; i < 4; i++) {
    if (calMax[i] - calMin[i] < 60) {
      calMin[i] = 180;
      calMax[i] = 820;
    }
  }
  irCalibrated = true;
  saveCalToEEPROM();
  triggerMood(MOOD_HAPPY, 2200);
  setLampu(CRGB::Green);
  playSfx(SFX_CONNECT);
}

void updateManualCal(uint32_t now) {
  if (!manualCalMode) return;

  int16_t raw[4];
  bacaSensorIR4(raw);

  static const uint8_t calLeds[4] PROGMEM = { ledA, ledB, ledE, ledD };
  uint8_t det[4];

  for (uint8_t i = 0; i < 4; i++) {
    if (raw[i] < calMin[i]) calMin[i] = raw[i];
    if (raw[i] > calMax[i]) calMax[i] = raw[i];
    int16_t span = calMax[i] - calMin[i];
    int16_t thr  = (calMin[i] + calMax[i]) / 2;
    if (span < 40) {
      det[i] = 0;
    } else {
      det[i] = irBlackIsHigher ? (raw[i] > thr ? 1 : 0) : (raw[i] < thr ? 1 : 0);
    }
  }

  // Update LED per sensor tiap 50ms: Ungu=baca garis, Hijau=kontras OK (putih), Merah=belum kena kontras
  if (now - lastCalRgbMs >= 50) {
    lastCalRgbMs = now;
    LbRGB.fillColor(CRGB::Black);
    for (uint8_t i = 0; i < 4; i++) {
      uint8_t ledIdx = pgm_read_byte(&calLeds[i]);
      int16_t span   = calMax[i] - calMin[i];
      if (det[i])            LbRGB[ledIdx] = CRGB::Magenta; // Sedang membaca GARIS
      else if (span >= 80)   LbRGB[ledIdx] = CRGB::Green;   // Kontras OK (di lantai putih)
      else                   LbRGB[ledIdx] = CRGB::Red;     // Geser sensor ke garis & putih
    }
    LbRGB[ledO] = ((now / 250) & 1) ? CRGB::Cyan : CRGB::Black;
    LbRGB.show();
  }

  // Kirim output detail masing-masing sensor (ir2L, ir0L, ir1R, ir3R) ke Web Controller tiap 120ms
  if (now - lastManualCalTelMs >= 120) {
    lastManualCalTelMs = now;
    Serial.print('R');
    for (uint8_t i = 0; i < 4; i++) {
      Serial.print(raw[i]); Serial.print(',');
      Serial.print(calMin[i]); Serial.print(',');
      Serial.print(calMax[i]); Serial.print(',');
      Serial.print(det[i]);
      if (i < 3) Serial.print(';');
    }
    Serial.println();
  }
}

void tampilkanGarisDiRGB(uint8_t mask) {
  LbRGB.fillColor(CRGB::Black);
  if (mask & 0b1000) LbRGB[ledA] = CRGB::Purple;
  if (mask & 0b0100) LbRGB[ledB] = CRGB::Magenta;
  if (mask & 0b0010) LbRGB[ledE] = CRGB::Magenta;
  if (mask & 0b0001) LbRGB[ledD] = CRGB::Purple;
  LbRGB[ledO] = (mask == 0) ? CRGB::Orange : CRGB(40, 0, 80);
  LbRGB.show();
}

void jalankanLineFollower(uint32_t now) {
  if (now - lastLineTickMs < 5) return; // Kontrol 200 Hz (super responsif!)
  lastLineTickMs = now;

  if (adaHalangan()) {
    LbMotion.runLR(0, 0);
    setLampu(CRGB::Red);
    return;
  }

  // 1. Baca & Normalisasi Analog 4 Sensor (0 = putih, 1000 = hitam pekat)
  int16_t raw[4];
  int16_t norm[4];
  bacaSensorIR4(raw);

  uint8_t mask = 0;
  int32_t weightedSum = 0;
  int32_t totalWeight = 0;
  uint8_t activeCount = 0;

  for (uint8_t i = 0; i < 4; i++) {
    int16_t span = calMax[i] - calMin[i];
    if (span < 40) span = 40;
    int32_t v = ((int32_t)(raw[i] - calMin[i]) * 1000L) / span;
    if (v < 0)    v = 0;
    if (v > 1000) v = 1000;
    if (!irBlackIsHigher) v = 1000 - v;

    // Noise floor cut (<12% dianggap putih bersih)
    norm[i] = (v < 120) ? 0 : (int16_t)v;
    if (norm[i] > 450) {
      mask |= (1 << (3 - i));
      activeCount++;
    }
    weightedSum += (int32_t)norm[i] * ((int32_t)i * 1000L);
    totalWeight += norm[i];
  }

  // Update LED & Telemetri secara periodik agar tidak mengganggu loop 200 Hz
  if (now - lastLineRgbMs >= 110) {
    lastLineRgbMs = now;
    tampilkanGarisDiRGB(mask);
  }
  if (now - lastLineTelMs >= 140) {
    lastLineTelMs = now;
    Serial.print('L');
    Serial.println(mask);
  }

  // Parameter Preset Lomba: 0=SAFE, 1=RACE, 2=TURBO
  int16_t baseCruise, maxSpd, kpX100, kiX100, kdX100;
  if (lfPreset == 0) {
    baseCruise = 680;  maxSpd = 950;  kpX100 = 52; kiX100 = 1; kdX100 = 140;
  } else if (lfPreset == 2) {
    baseCruise = 1180; maxSpd = 1650; kpX100 = 78; kiX100 = 2; kdX100 = 240;
  } else {
    baseCruise = 920;  maxSpd = 1350; kpX100 = 65; kiX100 = 2; kdX100 = 190;
  }
  // Ikut skala speedNormal jika user geser slider kecepatan di bawah 1000
  if (speedNormal < 900) {
    baseCruise = (baseCruise * speedNormal) / 1000;
    if (baseCruise < 420) baseCruise = 420;
  }

  // 2. Finish Box vs Perempatan (+ / T): semua sensor gelap
  if (activeCount >= 4 || totalWeight > 3100) {
    lineLostSinceMs = 0;
    if (allBlackSinceMs == 0) allBlackSinceMs = now;
    if (now - allBlackSinceMs >= 240) {
      // Finish Box -> Berhenti & Selebrasi
      LbMotion.runLR(0, 0);
      activeMode = MODE_MANUAL;
      triggerMood(MOOD_HAPPY, 3000);
      setLampu(CRGB::Green);
      playSfx(SFX_HAPPY);
      return;
    }
    // Di bawah 240ms -> anggap perempatan (+), teruskan lurus!
    LbMotion.runLR(baseCruise, baseCruise);
    return;
  }
  allBlackSinceMs = 0;

  // 3. Tikungan 90 Derajat Tajam (Pola L: kiri luar+dalam pekat, kanan putih bersih)
  if (norm[0] > 650 && norm[1] > 550 && norm[3] < 200) {
    lineLostSinceMs = 0;
    lastLineDir     = -1;
    lastLineErr     = -1500;
    straightTicks   = 0;
    LbMotion.runLR(-(baseCruise * 6) / 10, baseCruise);
    return;
  }
  if (norm[3] > 650 && norm[2] > 550 && norm[0] < 200) {
    lineLostSinceMs = 0;
    lastLineDir     = 1;
    lastLineErr     = 1500;
    straightTicks   = 0;
    LbMotion.runLR(baseCruise, -(baseCruise * 6) / 10);
    return;
  }

  // 4. Garis Hilang (Celah Putus-Putus vs Keluar Jalur)
  if (totalWeight < 200) {
    straightTicks = 0;
    if (lineLostSinceMs == 0) lineLostSinceMs = now;
    uint32_t lostDur = now - lineLostSinceMs;

    if (lostDur >= 2200) {
      LbMotion.runLR(0, 0);
      activeMode = MODE_MANUAL;
      triggerMood(MOOD_SAD, 2500);
      setLampu(CRGB::Red);
      playSfx(SFX_ALERT);
      return;
    }

    // Jika baru hilang sebentar dan sebelumnya lurus -> terobos celah garis putus-putus!
    if (lostDur < 220 && abs(lastLineErr) < 400) {
      LbMotion.runLR(baseCruise, baseCruise);
    } else {
      int16_t spin = (baseCruise * 75) / 100;
      if (lastLineDir <= 0) LbMotion.runLR(-spin, spin);
      else                  LbMotion.runLR(spin, -spin);
    }
    return;
  }
  lineLostSinceMs = 0;

  // 5. Hitung Posisi Kontinu (0..3000), Tengah = 1500 -> err = -1500..+1500
  int16_t pos = (int16_t)(weightedSum / totalWeight);
  int16_t err = pos - 1500;

  if (err < -200)      lastLineDir = -1;
  else if (err > 200)  lastLineDir = 1;

  // Integral dengan anti-windup (reset saat melewati garis tengah)
  if ((err > 0 && lastLineErr < 0) || (err < 0 && lastLineErr > 0) || abs(err) < 80) {
    lineIntegral = 0;
  } else {
    lineIntegral += err;
    if (lineIntegral >  12000) lineIntegral =  12000;
    if (lineIntegral < -12000) lineIntegral = -12000;
  }

  int16_t deriv = err - lastLineErr;
  lastLineErr   = err;

  // Hitung koreksi PID
  int32_t pid = ((int32_t)err * kpX100) / 100
              + ((int32_t)lineIntegral * kiX100) / 100
              + ((int32_t)deriv * kdX100) / 100;

  // Dynamic Speed Profiling: Ngebut di trek lurus, mengerem otomatis di tikungan tajam
  int16_t dynBase = baseCruise;
  if (abs(err) < 220) {
    if (straightTicks < 60) straightTicks++;
    if (straightTicks > 18) {
      dynBase = baseCruise + ((maxSpd - baseCruise) * (straightTicks - 18)) / 42;
    }
  } else {
    straightTicks = 0;
    // Cornering brake proporsional terhadap besarnya error
    int16_t brake = (int16_t)(((int32_t)abs(err) * baseCruise) / 3600L);
    dynBase = baseCruise - brake;
  }

  int16_t leftSpd  = dynBase + (int16_t)pid;
  int16_t rightSpd = dynBase - (int16_t)pid;

  if (leftSpd  >  maxSpd) leftSpd  =  maxSpd;
  if (leftSpd  < -950)    leftSpd  = -950;
  if (rightSpd >  maxSpd) rightSpd =  maxSpd;
  if (rightSpd < -950)    rightSpd = -950;

  LbMotion.runLR(leftSpd, rightSpd);
}

// ==========================================
// SENSOR SENTUH 4 ZONA + MULTI-CLICK
// ==========================================
void cekSensorSentuh(uint32_t now) {
  uint8_t mask = LbTouch.readBits();
  bool isTouched = (mask != 0);

  // Kombinasi 2 tombol depan (TB1A + TB1B) -> 1-Click Demo
  if ((mask & (TB1A | TB1B)) == (TB1A | TB1B) && lastTouchMask != mask) {
    lastTouchMask = mask;
    touchCount = 0;
    startDemoShow();
    return;
  }
  // Double-click 2 tombol belakang bersamaan (TB2A + TB2B 2x) -> Auto-Kalibrasi IR
  bool rearBoth = ((mask & (TB2A | TB2B)) == (TB2A | TB2B));
  if (rearBoth && !lastRearCombo && (now - lastRearComboMs > 50)) {
    lastRearCombo = true;
    touchCount    = 0;
    lastTouchMask = mask;
    if (rearComboCount == 1 && (now - lastRearComboMs <= REAR_DBLCLICK_MS)) {
      rearComboCount = 0;
      if (manualCalMode) finishManualCal();
      else               startManualCal();
    } else {
      rearComboCount  = 1;
      lastRearComboMs = now;
      Leanbot.tone(950, 45); // Beep konfirmasi klik ke-1 (tunggu klik ke-2)
    }
    return;
  }
  if (!rearBoth) {
    lastRearCombo = false;
    if (rearComboCount > 0 && (now - lastRearComboMs > REAR_DBLCLICK_MS)) {
      rearComboCount = 0;
    }
  }
  if (rearBoth) {
    lastTouchMask = mask;
    return;
  }

  if (isTouched && (lastTouchMask == 0) && (now - lastTouchTime > 40)) {
    if (touchCount == 0) firstTouchMask = mask;
    touchCount++;
    lastTouchTime    = now;
    lastActivityTime = now;
    Leanbot.tone(1100 + (touchCount * 140), 35);
  }
  lastTouchMask = mask;

  if (touchCount > 0 && !isTouched && (now - lastTouchTime >= CLICK_WINDOW_MS)) {
    if (touchCount == 1) {
      // Reaksi zona sentuh kiri vs kanan
      if (firstTouchMask & (TB1A | TB2A)) gazeOverrideX = -10;
      else                                gazeOverrideX = 10;
      gazeOverrideEnd = now + 1500;
      playSfx(SFX_CHIRP);
    } else if (touchCount == 2) {
      triggerMood(MOOD_HAPPY, 3000);
      setLampu(CRGB::Green);
      playSfx(SFX_HAPPY);
      startWave();
    } else if (touchCount == 3) {
      triggerMood(MOOD_LOVE, 3200);
      setLampu(CRGB::DeepPink);
      playSfx(SFX_LOVE);
      LbGripper.moveToLR(75, 75, 250);
    } else if (touchCount == 4) {
      // Toggle Pet / Follow Hand Mode
      activeMode = (activeMode == MODE_PET) ? MODE_MANUAL : MODE_PET;
      if (activeMode == MODE_PET) initPetBaseline();
      berhentiStandby();
      playSfx(SFX_CONNECT);
    } else if (touchCount >= 5) {
      triggerMood(MOOD_ANGRY, 3000);
      setLampu(CRGB::Red);
      playSfx(SFX_ANGRY);
      LbGripper.moveToLR(90, 90, 120);
    }
    touchCount = 0;
  }
}

// ==========================================
// KONTROL GERAK & PARSER SERIAL
// ==========================================
void terapkanGerak() {
  bool goingForward = (currentDir == 'F' || currentDir == 'J' || currentDir == 'N');
  if (goingForward && adaHalangan()) {
    berhentiAlert();
    return;
  }

  turning180 = false;
  fxToggle   = true;
  lastFxTime = millis();

  int16_t innerSpd = (speedNormal * 35) / 100; // Roda dalam 35% agar belok sambil maju/mundur mulus!

  switch (currentDir) {
    case 'F':
      LbMotion.runLR(speedNormal, speedNormal);
      setLampu(CRGB::White);
      break;
    case 'J': // Maju + Belok Kiri
      LbMotion.runLR(innerSpd, speedNormal);
      setSein(true, true);
      break;
    case 'N': // Maju + Belok Kanan
      LbMotion.runLR(speedNormal, innerSpd);
      setSein(false, true);
      break;
    case 'B':
      LbMotion.runLR(-speedNormal, -speedNormal);
      setLampu(CRGB::Red);
      Leanbot.tone(1000, 120);
      break;
    case 'j': // Mundur + Belok Kiri
      LbMotion.runLR(-innerSpd, -speedNormal);
      setLampu(CRGB::Red);
      Leanbot.tone(1000, 120);
      break;
    case 'n': // Mundur + Belok Kanan
      LbMotion.runLR(-speedNormal, -innerSpd);
      setLampu(CRGB::Red);
      Leanbot.tone(1000, 120);
      break;
    case 'L':
      LbMotion.runLR(-speedTurn, speedTurn);
      setSein(true, true);
      break;
    case 'R':
      LbMotion.runLR(speedTurn, -speedTurn);
      setSein(false, true);
      break;
    default:
      berhentiStandby();
      break;
  }
}

void startPutar180(uint32_t now) {
  activeMode  = MODE_MANUAL;
  currentDir  = 'S';
  turning180  = true;
  turnStartMs = now;
  LbMotion.setZeroOrigin();
}

void updatePutar180(uint32_t now) {
  if (!turning180) return;

  if (abs(LbMotion.getRotationDeg()) >= 168 || (now - turnStartMs >= TURN_TIMEOUT_MS)) {
    LbMotion.runLR(-300, 300);
    delay(20);
    turning180 = false;
    if (activeMode == MODE_MANUAL) berhentiStandby();
    else LbMotion.runLR(0, 0);
    return;
  }

  LbMotion.runLR(1500, -1500);
  setSein(false, ((now / 90) & 1));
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
  loadCalFromEEPROM();
  LbGripper.open();
  kurasSerial();

  Wire.begin();
  Wire.setClock(400000);
  oledInit();
  clearBuf();
  oledDisplay();

  randomSeed(analogRead(A0));
  uint32_t now     = millis();
  nextBlink        = now + 2000;
  nextLook         = now + 1000;
  lastActivityTime = now;

  animasiStandby(now);
  playSfx(SFX_CONNECT);
}

void loop() {
  uint32_t now = millis();

  // 1. Proses Perintah Serial (PYSHIS Web Bluetooth Controller)
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    lastCmdTime = now;

    if (cmd != 'H' && cmd != 'X' && cmd != '\n' && cmd != '\r') {
      bleConnected     = true;
      lastActivityTime = now;
    }

    switch (cmd) {
      case 'S':
        kurasSerial();
        calStep       = 0;
        manualCalMode = false;
        activeMode    = MODE_MANUAL;
        berhentiStandby();
        break;

      case 'F': case 'B': case 'L': case 'R': case 'J': case 'N': case 'j': case 'n':
        activeMode = MODE_MANUAL;
        currentDir = cmd;
        terapkanGerak();
        break;

      case 'T':
        startPutar180(now);
        break;

      case 'O':
        waveStep = 0;
        LbGripper.open();
        break;

      case 'C':
        waveStep = 0;
        LbGripper.close();
        break;

      case 'W': // Wave / Sapa penonton
        triggerMood(MOOD_HAPPY, 2500);
        setLampu(CRGB::Green);
        playSfx(SFX_HAPPY);
        startWave();
        break;

      case 'D': // 1-Click Autonomous Demo Showcase
        startDemoShow();
        break;

      case 'Y': // Party Dance Choreography!
        startPartyDance();
        break;

      case 'U': { // LED VFX Mode (U0=Auto, U1=Rainbow, U2=Siren, U3=Reactor, U4=Disco)
        int16_t u = bacaAngkaSerial();
        if (u >= 0 && u <= 4) {
          ledFxMode = (uint8_t)u;
          playSfx(SFX_CHIRP);
        }
        break;
      }

      case 'Z': // Toggle Auto-Greet penonton saat mendekat (Z1=ON, Z0=OFF)
        autoGreetMode = (bacaAngkaSerial() == 1);
        playSfx(SFX_CHIRP);
        break;

      case 'g': { // Mini-Game Suit (g1=Siap, g2=Langsung Kocok, g0=Keluar)
        int16_t gm = bacaAngkaSerial();
        if (gm == 1)      startSuitMode(false);
        else if (gm == 2) startSuitMode(true);
        else {
          activeMode = MODE_MANUAL;
          suitState  = 0;
          berhentiStandby();
        }
        break;
      }

      case 'K': // BLE Connected
        bleConnected     = true;
        lastActivityTime = now;
        triggerMood(MOOD_HAPPY, 1800);
        playSfx(SFX_CONNECT);
        break;

      case 'X': // BLE Disconnected
        bleConnected = false;
        kurasSerial();
        activeMode   = MODE_MANUAL;
        berhentiStandby();
        break;

      case 'V': {
        int16_t v = bacaAngkaSerial();
        if (v >= 200 && v <= 2000) {
          speedNormal = v;
          speedTurn   = (v * 3) / 4;
          if (activeMode == MODE_MANUAL && currentDir != 'S') terapkanGerak();
        }
        break;
      }

      case 'A':
        antiCrashMode = (bacaAngkaSerial() == 1);
        if (!antiCrashMode) {
          crashHits     = 0;
          halanganAktif = false;
        } else if (activeMode == MODE_MANUAL && (currentDir == 'F' || currentDir == 'J' || currentDir == 'N') && adaHalangan()) {
          berhentiAlert();
        }
        break;

      case 'I': // Auto-Kalibrasi sapu otomatis
        manualCalMode = false;
        startKalibrasiIR();
        break;

      case 'Q': { // Kalibrasi Manual + Live Output per Sensor (Q1=Start, Q0=Save, Q2=Reset, Q3=Flip)
        int16_t q = bacaAngkaSerial();
        if (q == 1)      startManualCal();
        else if (q == 0) finishManualCal();
        else if (q == 2) resetManualCal();
        else if (q == 3) { irBlackIsHigher = !irBlackIsHigher; playSfx(SFX_CHIRP); }
        break;
      }

      case 'G': { // Preset Line Follower Lomba: G0=SAFE, G1=RACE, G2=TURBO
        int16_t g = bacaAngkaSerial();
        if (g >= 0 && g <= 2) {
          lfPreset = (uint8_t)g;
          playSfx(SFX_CHIRP);
        }
        break;
      }

      case 'M': {
        bool on = (bacaAngkaSerial() == 1);
        activeMode      = on ? MODE_LINE : MODE_MANUAL;
        turning180      = false;
        calStep         = 0;
        manualCalMode   = false;
        currentDir      = 'S';
        lastLineErr     = 0;
        lineIntegral    = 0;
        straightTicks   = 0;
        lineLostSinceMs = 0;
        allBlackSinceMs = 0;
        oledFocusDrawn  = false;
        LbMotion.runLR(0, 0);
        if (on) setLampu(CRGB::Purple);
        else    animasiStandby(now);
        break;
      }

      case 'P': { // Pet / Follow Hand Mode
        bool on = (bacaAngkaSerial() == 1);
        activeMode = on ? MODE_PET : MODE_MANUAL;
        turning180 = false;
        currentDir = 'S';
        LbMotion.runLR(0, 0);
        if (on) {
          initPetBaseline();
          playSfx(SFX_HAPPY);
          setLampu(CRGB::Green);
        } else {
          animasiStandby(now);
        }
        break;
      }

      case 'E': { // Manual Emotion Trigger dari Web Controller (E0..E6)
        int16_t e = bacaAngkaSerial();
        if (e == 1)      { triggerMood(MOOD_HAPPY, 3500);     setLampu(CRGB::Green);    playSfx(SFX_HAPPY); }
        else if (e == 2) { triggerMood(MOOD_LOVE, 3500);      setLampu(CRGB::DeepPink); playSfx(SFX_LOVE); }
        else if (e == 3) { triggerMood(MOOD_ANGRY, 3500);     setLampu(CRGB::Red);      playSfx(SFX_ANGRY); }
        else if (e == 4) { triggerMood(MOOD_WACKY, 3500);     setLampu(CRGB::Yellow);   playSfx(SFX_CHIRP); }
        else if (e == 5) { triggerMood(MOOD_SLEEPY, 4000); }
        else if (e == 6) { triggerMood(MOOD_SURPRISED, 2500); setLampu(CRGB::Orange);   playSfx(SFX_ALERT); }
        else             { overrideMoodEnd = 0; }
        break;
      }

      case 'H': // Heartbeat keep-alive
        bleConnected = true;
        break;
    }
  }

  // 2. Update Sub-sistem Non-Blocking
  updateSfx(now);
  updateWave(now);
  updatePutar180(now);
  updateKalibrasiIR(now);
  updateManualCal(now);
  cekSensorSentuh(now);

  // 3. Efek Visual RGB VFX & Audio Non-Blocking
  if ((activeMode == MODE_MANUAL || activeMode == MODE_DANCE) && !turning180 && calStep == 0 && !manualCalMode) {
    if ((currentDir == 'S' || activeMode == MODE_DANCE) && (now - lastNeonTime >= 28)) {
      lastNeonTime = now;
      renderLedVfx(now);
    } else if ((currentDir == 'B' || currentDir == 'j' || currentDir == 'n') && (now - lastFxTime >= 320)) {
      lastFxTime = now;
      fxToggle   = !fxToggle;
      setLampu(fxToggle ? CRGB::Red : CRGB::Black);
      if (fxToggle) Leanbot.tone(1000, 120);
    } else if ((currentDir == 'L' || currentDir == 'R' || currentDir == 'J' || currentDir == 'N') && (now - lastFxTime >= 150)) {
      lastFxTime = now;
      fxToggle   = !fxToggle;
      setSein(currentDir == 'L' || currentDir == 'J', fxToggle);
    }
  }

  // 4. Sensor Ultrasonik & Telemetri Jarak (Di-throttle saat Line Follow agar respon 100Hz!)
  uint16_t sonarInterval = (activeMode == MODE_LINE) ? 250 : 120;
  bool skipSonar = (activeMode == MODE_LINE && !antiCrashMode) || (calStep > 0) || manualCalMode;
  if (!skipSonar && (now - lastSonarTime >= sonarInterval)) {
    lastSonarTime = now;
    jarakDepanCm  = Leanbot.pingCm();

    if (jarakDepanCm > 0 && jarakDepanCm < JARAK_AMAN_CM) {
      if (crashHits < 5) crashHits++;
      if (crashHits >= 3) halanganAktif = true;
    } else if (jarakDepanCm == 0 || jarakDepanCm >= JARAK_LEPAS_CM) {
      crashHits     = 0;
      halanganAktif = false;
    }

    Serial.print('D');
    Serial.println(jarakDepanCm);

    if (activeMode == MODE_MANUAL && currentDir == 'F' && adaHalangan()) {
      berhentiAlert();
    } else if (autoGreetMode && activeMode == MODE_MANUAL && currentDir == 'S' && !turning180 &&
               jarakDepanCm >= 12 && jarakDepanCm <= 26 && (now - lastGreetMs >= 8000)) {
      // Sapa penonton otomatis saat tangan/orang mendekat di depan robot!
      lastGreetMs      = now;
      lastActivityTime = now;
      triggerMood(MOOD_HAPPY, 2600);
      playSfx(SFX_GREET);
      startWave();
    }
  }

  // 5. Jalankan Mode Aktif / Failsafe Timeout
  if (calStep == 0 && !manualCalMode) {
    if (activeMode == MODE_LINE) {
      jalankanLineFollower(now);
    } else if (activeMode == MODE_PET) {
      jalankanPetMode(now);
    } else if (activeMode == MODE_DEMO) {
      updateDemoShow(now);
    } else if (activeMode == MODE_DANCE) {
      updatePartyDance(now);
    } else if (activeMode == MODE_SUIT) {
      updateSuitGame(now);
    } else if (currentDir != 'S' && (now - lastCmdTime > TIMEOUT_SIGNAL_MS)) {
      kurasSerial();
      berhentiStandby();
    }
  }

  // 6. Update Animasi Layar OLED (Pause refresh I2C saat Line Follow agar loop 200Hz tanpa lag!)
  if (activeMode == MODE_LINE) {
    if (!oledFocusDrawn) {
      oledFocusDrawn = true;
      renderOLED(now);
    }
  } else {
    oledFocusDrawn = false;
    if (now - lastFrame >= 33) {
      lastFrame = now;
      renderOLED(now);
    }
  }
}
