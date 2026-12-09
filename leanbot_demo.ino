#include <Leanbot.h>
#include <Wire.h>
#include <avr/pgmspace.h>

// ==========================================
// LEANBOT DEMO & ARCADE v4.2 (ANTI-DISCONNECT + ULTRA-COMPACT FLASH)
// - Anti-Brownout: LED power cap 50% + Soft-Grip Anti-Stall (aman jepit balok besar!)
// - Reflex Score 1..100 (bukan ms!)
// - Intuitive 4-Pad Touch UX (1A=Sapa, 1B=Love, 2A=Suit, 2B=Reflex, 2x=Dance)
// - Tanpa Line Follower -> Flash ramping (<90%) & SRAM stabil!
// ==========================================
#define USE_SH1106_1_3_INCH true
#define OLED_ADDR           0x3C
#define SCREEN_W            128
#define SCREEN_H            64

const uint16_t TIMEOUT_SIGNAL_MS = 1600;
const uint32_t IDLE_SLEEP_MS     = 15000;
const uint8_t  JARAK_AMAN_CM     = 15;
const uint8_t  JARAK_LEPAS_CM    = 18;
const uint16_t TURN_TIMEOUT_MS   = 4000;

// ==========================================
// TABEL PROGMEM (HEMAT FLASH & SRAM)
// ==========================================
const uint8_t OLED_INIT_SEQ[] PROGMEM = {
  0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
  0x8D, 0x14, 0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12,
  0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
};

const uint8_t FONT_z[5] PROGMEM = { 0x22, 0x32, 0x2A, 0x26, 0x22 };

const int8_t SIN_LUT[32] PROGMEM = {
    0,  20,  38,  56,  71,  83,  92,  98,
  100,  98,  92,  83,  71,  56,  38,  20,
    0, -20, -38, -56, -71, -83, -92, -98,
 -100, -98, -92, -83, -71, -56, -38, -20
};

const uint16_t PIANO_FREQ[8]     PROGMEM = { 523, 587, 659, 698, 784, 880, 988, 1047 };
const uint16_t THEREMIN_SCALE[10] PROGMEM = { 523, 587, 659, 784, 880, 1047, 1175, 1319, 1568, 1760 };
const uint16_t SIMON_FREQ[4]     PROGMEM = { 523, 659, 784, 1047 };
const uint8_t  RING_LEDS[6]      PROGMEM = { ledA, ledB, ledC, ledD, ledE, ledF };

int8_t fastSin(uint32_t phase) {
  return (int8_t)pgm_read_byte(&SIN_LUT[phase & 31]);
}

// ==========================================
// NON-BLOCKING SFX & 6-SONG JUKEBOX (PROGMEM)
// ==========================================
const uint16_t SFX_CONNECT[] PROGMEM = { 523, 55, 659, 55, 784, 80, 0, 0 };
const uint16_t SFX_HAPPY[]   PROGMEM = { 880, 50, 1175, 50, 1397, 75, 0, 0 };
const uint16_t SFX_LOVE[]    PROGMEM = { 659, 70, 784, 70, 988, 110, 0, 0 };
const uint16_t SFX_ANGRY[]   PROGMEM = { 340, 65, 240, 65, 180, 110, 0, 0 };
const uint16_t SFX_ALERT[]   PROGMEM = { 1800, 65, 0, 35, 1500, 80, 0, 0 };
const uint16_t SFX_CHIRP[]   PROGMEM = { 1100, 30, 1450, 40, 0, 0 };
const uint16_t SFX_PARTY[]   PROGMEM = { 523, 65, 659, 65, 784, 65, 1047, 90, 784, 55, 1047, 100, 0, 0 };
const uint16_t SFX_SNORE[]   PROGMEM = { 300, 90, 245, 105, 200, 130, 0, 0 };
const uint16_t SFX_ALARM[]   PROGMEM = { 1600, 75, 900, 75, 1600, 75, 900, 75, 0, 0 };
const uint16_t SFX_WIN[]     PROGMEM = { 784, 55, 988, 55, 1175, 55, 1568, 130, 0, 0 };

const uint16_t SONG_MARIO[]   PROGMEM = { 659,90,659,90,0,90,659,90,0,90,523,90,659,120,784,160,0,140,392,160,0,0 };
const uint16_t SONG_VADER[]   PROGMEM = { 440,240,440,240,440,240,349,180,523,75,440,240,349,180,523,75,440,340,0,0 };
const uint16_t SONG_BDAY[]    PROGMEM = { 262,130,262,90,294,220,262,220,349,220,330,340,262,130,262,90,294,220,262,220,392,220,349,340,0,0 };
const uint16_t SONG_FANFARE[] PROGMEM = { 523,80,659,80,784,80,1047,160,0,55,784,80,1047,240,0,0 };
const uint16_t SONG_TETRIS[]  PROGMEM = { 659,170,494,90,523,90,587,170,523,90,494,90,440,170,440,90,523,90,659,170,587,90,523,90,494,240,0,0 };
const uint16_t SONG_COFFIN[]  PROGMEM = { 440,105,440,105,659,105,587,105,523,105,494,105,494,105,523,105,587,105,523,105,494,105,440,170,0,0 };

const uint16_t* const SONGS[6] PROGMEM = {
  SONG_MARIO, SONG_VADER, SONG_BDAY, SONG_FANFARE, SONG_TETRIS, SONG_COFFIN
};

const uint16_t* sfxPtr      = nullptr;
uint8_t         sfxIdx      = 0;
uint32_t        sfxNextMs   = 0;
bool            songPlaying = false;

void playSfx(const uint16_t* seq, bool isSong = false) {
  sfxPtr = seq; sfxIdx = 0; sfxNextMs = 0; songPlaying = isSong;
}

void updateSfx(uint32_t now) {
  if (!sfxPtr || now < sfxNextMs) return;
  uint16_t f = pgm_read_word(&sfxPtr[sfxIdx]);
  uint16_t d = pgm_read_word(&sfxPtr[sfxIdx + 1]);
  if (!f && !d) { sfxPtr = nullptr; songPlaying = false; return; }
  if (f) Leanbot.tone(f, d);
  sfxNextMs = now + d + 20;
  sfxIdx += 2;
}

// ==========================================
// STATE ROBOT, MODE & ANTI-STALL GRIPPER
// ==========================================
enum RobotMode : uint8_t {
  MODE_MANUAL = 0, MODE_PET, MODE_DEMO, MODE_DANCE, MODE_SUIT,
  MODE_REFLEX, MODE_GUARD, MODE_ROAM, MODE_SIMON, MODE_THEREMIN, MODE_SUMO
};

enum Mood : uint8_t {
  MOOD_NORMAL = 0, MOOD_WACKY, MOOD_HAPPY, MOOD_LOVE, MOOD_ANGRY,
  MOOD_SLEEPY, MOOD_SAD, MOOD_SURPRISED, MOOD_FOCUS
};

RobotMode activeMode     = MODE_MANUAL;
int16_t   speedNormal    = 1000;
int16_t   speedTurn      = 750;
char      currentDir     = 'S';
bool      antiCrashMode  = true;
bool      bleConnected   = false;

bool      turning180     = false;
uint32_t  turnStartMs    = 0;
uint32_t  turnBrakeUntil = 0;

uint8_t   waveStep       = 0;
uint32_t  waveNextMs     = 0;

// Anti-Stall Gripper: tutup lembut lalu kendurkan sedikit agar balok besar TIDAK bikin BLE brownout!
uint32_t  gripRelaxAtMs  = 0;
uint8_t   gripRelaxDeg   = 62;

uint8_t   modeStep       = 0;
uint32_t  modeTimerMs    = 0;
int8_t    modeDir        = 1;

uint8_t   ledFxMode      = 0;
bool      autoGreetMode  = true;
uint32_t  lastGreetMs    = 0;
uint32_t  lastSnoreMs    = 0;

int16_t   petBaseL       = 0;
int16_t   petBaseR       = 0;
int8_t    petLastSide    = 0;
bool      petHadTarget   = false;
uint8_t   petScanPhase   = 0;

uint8_t   suitPick       = 0;
uint8_t   suitDrumStep   = 0;
uint16_t  reflexWaitDur  = 0;
uint8_t   reflexScore    = 0; // 0=Curi Start, 1..100=Skor, 101=Timeout

const uint8_t SIMON_MAX  = 12;
uint8_t   simonSeq[SIMON_MAX];
uint8_t   simonLen       = 0;
uint8_t   simonStep      = 0;
int8_t    simonLitPad    = -1;
uint8_t   simonPrevTouch = 0;

int8_t    thereminNote   = -1;

uint32_t  lastCmdTime      = 0;
uint32_t  lastActivityTime = 0;
uint32_t  lastSonarTime    = 0;
uint32_t  lastAllSensorMs  = 0;
uint32_t  lastFxTime       = 0;
uint32_t  lastNeonTime     = 0;
bool      fxToggle         = false;

int16_t   scanPos          = 0;
int8_t    scanSpeed        = 7;
uint16_t  jarakDepanCm     = 999;
uint8_t   crashHits        = 0;
bool      halanganAktif    = false;

uint8_t   touchCount       = 0;
uint8_t   lastTouchMask    = 0;
uint8_t   firstTouchMask   = 0;
uint32_t  lastTouchTime    = 0;
const uint16_t CLICK_WINDOW_MS = 380;

// ==========================================
// DRIVER I2C OLED COMPACT
// ==========================================
uint8_t buf[1024];

const int8_t EYE_W  = 36;
const int8_t EYE_H  = 40;
const int8_t EYE_LX = 20;
const int8_t EYE_RX = 72;
const int8_t EYE_CY = 30;

int16_t  lookX = 0, lookY = 0;
int16_t  tgtX  = 0, tgtY  = 0;
uint32_t nextLook = 0, nextBlink = 0, blinkStart = 0, lastFrame = 0;
bool     blinking = false;

Mood      currentMood     = MOOD_WACKY;
Mood      lastSentMood    = MOOD_WACKY;
RobotMode lastSentMode    = MODE_MANUAL;
Mood      overrideMood    = MOOD_NORMAL;
uint32_t  overrideMoodEnd = 0;

void oledCmd(uint8_t cmd) {
  Wire.beginTransmission(OLED_ADDR);
  Wire.write(0x00);
  Wire.write(cmd);
  Wire.endTransmission();
}

void oledInit() {
  for (uint8_t i = 0; i < sizeof(OLED_INIT_SEQ); i++) oledCmd(pgm_read_byte(&OLED_INIT_SEQ[i]));
}

void oledDisplay() {
  uint8_t colOffset = USE_SH1106_1_3_INCH ? 2 : 0;
  for (uint8_t page = 0; page < 8; page++) {
    oledCmd(0xB0 + page);
    oledCmd(colOffset & 0x0F);
    oledCmd(0x10 + (colOffset >> 4));
    uint16_t idx = (uint16_t)page << 7;
    for (uint8_t chunk = 0; chunk < 8; chunk++) {
      Wire.beginTransmission(OLED_ADDR);
      Wire.write(0x40);
      for (uint8_t b = 0; b < 16; b++) Wire.write(buf[idx++]);
      Wire.endTransmission();
    }
  }
}

void drawPixel(int16_t x, int16_t y, bool white) {
  if ((uint16_t)x >= SCREEN_W || (uint16_t)y >= SCREEN_H) return;
  uint16_t idx = x + ((y >> 3) << 7);
  uint8_t m = 1 << (y & 7);
  if (white) buf[idx] |= m; else buf[idx] &= ~m;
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
  int16_t f = 1 - r, ddF_x = 1, ddF_y = -2 * r, x = 0, y = r;
  while (x < y) {
    if (f >= 0) { y--; ddF_y += 2; f += ddF_y; }
    x++; ddF_x += 2; f += ddF_x;
    if (corners & 1) { drawVLine(x0 + x, y0 - y, 2 * y + 1 + delta, white); drawVLine(x0 + y, y0 - x, 2 * x + 1 + delta, white); }
    if (corners & 2) { drawVLine(x0 - x, y0 - y, 2 * y + 1 + delta, white); drawVLine(x0 - y, y0 - x, 2 * x + 1 + delta, white); }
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

void drawEye(int16_t x, int16_t top, int16_t w, int16_t h) {
  int16_t r = 10;
  if (r > h / 2) r = h / 2;
  if (r > w / 2) r = w / 2;
  fillRoundRect(x, top, w, h, r, true);
}

void drawEyePair(int16_t xOff, int16_t top, int16_t h) {
  drawEye(EYE_LX + xOff, top, EYE_W, h);
  drawEye(EYE_RX + xOff, top, EYE_W, h);
}

void drawHeart(int16_t cx, int16_t cy, int16_t s) {
  int16_t r = s / 2;
  fillCircle(cx - r, cy - r / 2, r, true);
  fillCircle(cx + r, cy - r / 2, r, true);
  for (int16_t i = 0; i <= s; i++) drawHLine(cx - s + i, cy + i, (s - i) * 2 + 1, true);
}

void drawSlantCut(int16_t x, int16_t top, int16_t w, int16_t h, bool rightDown) {
  for (int16_t i = 0; i < h; i++) {
    int16_t cutW = (w * (h - i)) / h;
    drawHLine(rightDown ? (x + w - cutW) : x, top + i, cutW, false);
  }
}

void drawSuitIcon(uint8_t pick, int16_t cx, int16_t cy) {
  if (pick == 0) {
    fillRoundRect(cx - 20, cy - 15, 40, 32, 10, true);
    drawVLine(cx - 6, cy - 16, 12, false); drawVLine(cx + 6, cy - 16, 12, false);
    drawHLine(cx - 10, cy + 4, 20, false);
  } else if (pick == 1) {
    fillCircle(cx - 11, cy + 12, 8, true); fillCircle(cx - 11, cy + 12, 3, false);
    fillCircle(cx + 11, cy + 12, 8, true); fillCircle(cx + 11, cy + 12, 3, false);
    for (int8_t i = 0; i < 24; i++) {
      fillRect(cx - 2 - (i / 2), cy + 5 - i, 5, 2, true);
      fillRect(cx - 2 + (i / 2), cy + 5 - i, 5, 2, true);
    }
    fillCircle(cx, cy + 2, 2, false);
  } else {
    fillRoundRect(cx - 17, cy - 21, 34, 42, 3, true);
    drawSlantCut(cx + 5, cy - 21, 12, 12, true);
    fillRect(cx - 10, cy - 5, 20, 3, false);
    fillRect(cx - 10, cy + 4, 20, 3, false);
    fillRect(cx - 10, cy + 12, 13, 3, false);
  }
}

// ==========================================
// ANTI-BROWNOUT RGB (POWER CAP 50%) & SOFT-GRIP ANTI-STALL
// ==========================================
void rgbShow() {
  // Pangkas kecerahan ~50% (>> 1) -> arus puncak LED turun >55%, cegah BLE disconnect!
  for (uint8_t i = 0; i < 6; i++) {
    uint8_t idx = pgm_read_byte(&RING_LEDS[i]);
    LbRGB[idx].r >>= 1; LbRGB[idx].g >>= 1; LbRGB[idx].b >>= 1;
  }
  LbRGB[ledO].r >>= 1; LbRGB[ledO].g >>= 1; LbRGB[ledO].b >>= 1;
  LbRGB.show();
}

void setLampu(CRGB c) { LbRGB.fillColor(c); rgbShow(); }

void safeGripOpen() {
  waveStep = 0; gripRelaxAtMs = 0;
  LbGripper.moveToLR(10, 10, 220);
}

// Tutup capit aman anti-stall: gerak halus ke targetDeg (default 72°), lalu kendurkan sedikit ke relaxDeg
// agar jika balok kegedean servo TIDAK menarik arus stall 1.5A yang bikin BLE disconnect!
void safeGripClose(uint8_t targetDeg = 72, uint8_t relaxDeg = 60) {
  waveStep      = 0;
  gripRelaxDeg  = relaxDeg;
  gripRelaxAtMs = millis() + 380;
  LbGripper.moveToLR(targetDeg, targetDeg, 260);
}

void updateGripRelax(uint32_t now) {
  if (gripRelaxAtMs && now >= gripRelaxAtMs) {
    gripRelaxAtMs = 0;
    LbGripper.moveToLR(gripRelaxDeg, gripRelaxDeg, 120);
  }
}

void setSein(bool kiri, bool nyala) {
  LbRGB.fillColor(CRGB::Black);
  if (nyala) {
    uint8_t off = kiri ? 0 : 3;
    for (uint8_t i = 0; i < 3; i++) LbRGB[pgm_read_byte(&RING_LEDS[off + i])] = CRGB::Yellow;
    LbRGB[ledO] = CRGB(120, 80, 0);
  }
  rgbShow();
}

CRGB wheelColor(uint8_t pos) {
  if (pos < 85)       return CRGB(255 - pos * 3, pos * 3, 0);
  else if (pos < 170) { pos -= 85;  return CRGB(0, 255 - pos * 3, pos * 3); }
  else                { pos -= 170; return CRGB(pos * 3, 0, 255 - pos * 3); }
}

void animasiStandby(uint32_t now) {
  LbRGB.fillColor(CRGB::Black);
  if (currentMood == MOOD_SLEEPY) {
    uint8_t br = (uint8_t)((fastSin(now / 120) + 100) / 4);
    LbRGB[ledO] = CRGB(0, br / 2, br);
    rgbShow(); return;
  }
  static const uint8_t ledTengah[3] PROGMEM = {ledA, ledO, ledD};
  for (uint8_t i = 0; i < 3; i++) {
    int16_t dist = abs(scanPos - (i * 100));
    if (dist < 115) {
      uint8_t f = (uint8_t)((115 - dist) * 2);
      LbRGB[pgm_read_byte(&ledTengah[i])] = CRGB(f / 4, f, f);
    }
  }
  rgbShow();
  scanPos += scanSpeed;
  if (scanPos >= 200)    { scanPos = 200; scanSpeed = -7; }
  else if (scanPos <= 0) { scanPos = 0;   scanSpeed =  7; }
}

void renderLedVfx(uint32_t now) {
  uint8_t fx = (activeMode == MODE_DANCE || songPlaying) ? 4 : ledFxMode;
  if (fx == 1) {
    uint8_t h = (uint8_t)(now / 12);
    for (uint8_t i = 0; i < 6; i++) LbRGB[pgm_read_byte(&RING_LEDS[i])] = wheelColor(h + i * 42);
    LbRGB[ledO] = wheelColor(h + 128); rgbShow(); return;
  }
  if (fx == 2) {
    uint8_t p = (now / 85) & 3;
    LbRGB.fillColor(CRGB::Black);
    if (p == 0 || p == 2) {
      uint8_t off = (p == 0) ? 0 : 3;
      CRGB c = (p == 0) ? CRGB::Red : CRGB::Blue;
      for (uint8_t i = 0; i < 3; i++) LbRGB[pgm_read_byte(&RING_LEDS[off + i])] = c;
      LbRGB[ledO] = CRGB::White;
    }
    rgbShow(); return;
  }
  if (fx == 3) {
    uint8_t v = (uint8_t)(110 + fastSin(now / 35));
    for (uint8_t i = 0; i < 6; i++) LbRGB[pgm_read_byte(&RING_LEDS[i])] = CRGB(0, v / 2, v);
    LbRGB[ledO] = CRGB(v / 3, v, 255); rgbShow(); return;
  }
  if (fx == 4) {
    uint8_t st = (now / 110) % 6, h = (uint8_t)(now / 6);
    LbRGB.fillColor(CRGB::Black);
    LbRGB[pgm_read_byte(&RING_LEDS[st])]           = wheelColor(h);
    LbRGB[pgm_read_byte(&RING_LEDS[(st + 3) % 6])] = wheelColor(h + 128);
    LbRGB[ledO] = ((now / 110) & 1) ? CRGB::White : wheelColor(h + 64);
    rgbShow(); return;
  }
  if (now < overrideMoodEnd) {
    if (currentMood == MOOD_HAPPY) {
      uint8_t h = (uint8_t)(now / 10);
      for (uint8_t i = 0; i < 6; i++) LbRGB[pgm_read_byte(&RING_LEDS[i])] = wheelColor(h + i * 42);
      LbRGB[ledO] = CRGB::Green; rgbShow(); return;
    }
    if (currentMood == MOOD_LOVE) {
      uint16_t p = now % 900;
      uint8_t br = (p < 110 || (p >= 200 && p < 310)) ? 240 : 45;
      setLampu(CRGB(br, br / 8, br / 2)); return;
    }
    if (currentMood == MOOD_ANGRY) {
      LbRGB.fillColor(CRGB(50, 0, 0));
      LbRGB[pgm_read_byte(&RING_LEDS[(now / 55) % 6])] = CRGB::OrangeRed;
      LbRGB[ledO] = CRGB::Red; rgbShow(); return;
    }
    if (currentMood == MOOD_SURPRISED) {
      setLampu(((now / 90) & 1) ? CRGB::Orange : CRGB::White); return;
    }
  }
  animasiStandby(now);
}

void startWave() { gripRelaxAtMs = 0; waveStep = 1; waveNextMs = 0; }

void updateWave(uint32_t now) {
  if (!waveStep || now < waveNextMs) return;
  if (waveStep == 4) { safeGripOpen(); return; }
  if (waveStep & 1) LbGripper.moveToLR(20, 68, 210);
  else              LbGripper.moveToLR(68, 20, 210);
  waveNextMs = now + 240;
  waveStep++;
}

void triggerMood(uint8_t m, uint16_t durMs) {
  overrideMood = (Mood)m; overrideMoodEnd = millis() + durMs;
}

void kirimStatusJikaBerubah() {
  if (currentMood == lastSentMood && activeMode == lastSentMode) return;
  lastSentMood = currentMood; lastSentMode = activeMode;
  static const char MODE_CHARS[] PROGMEM = "NPDYgfbrshu";
  Serial.print('S');
  Serial.print((uint8_t)currentMood);
  Serial.print(',');
  Serial.println((char)pgm_read_byte(&MODE_CHARS[(uint8_t)activeMode]));
}

void kirimTelemetriSensor(uint32_t now) {
  if (gripRelaxAtMs || now - lastAllSensorMs < 260) return;
  lastAllSensorMs = now;
  Serial.print('T');
  Serial.print(jarakDepanCm); Serial.print(F(",0,0,0,0,"));
  Serial.print(LbIRArray.read(ir6L)); Serial.print(',');
  Serial.print(LbIRArray.read(ir7R)); Serial.print(',');
  Serial.print(LbTouch.readBits());   Serial.println(F(",0,0"));
}

inline bool adaHalangan() { return (antiCrashMode && halanganAktif); }

void berhentiStandby() {
  turning180 = false; turnBrakeUntil = 0; currentDir = 'S';
  LbMotion.runLR(0, 0); animasiStandby(millis());
}

void berhentiAlert() {
  turning180 = false; turnBrakeUntil = 0; currentDir = 'S';
  LbMotion.runLR(0, 0); setLampu(CRGB::Red); playSfx(SFX_ALERT);
}

// ==========================================
// RENDER OLED
// ==========================================
void renderOLED(uint32_t now) {
  memset(buf, 0, sizeof(buf));

  if (activeMode == MODE_SUIT) {
    if (modeStep == 1) {
      drawSuitIcon((now / 650) % 3, 64, 32);
      if ((now / 300) & 1) fillRect(34, 59, 60, 3, true);
    } else if (modeStep == 2) {
      drawSuitIcon((now / 85) % 3, 64 + (((now / 50) & 1) ? -3 : 3), 32);
    } else {
      drawSuitIcon(suitPick, 64, 32);
      if ((now / 220) & 1) { drawHLine(16, 2, 96, true); drawHLine(16, 61, 96, true); }
    }
    oledDisplay(); kirimStatusJikaBerubah(); return;
  }

  if (activeMode == MODE_REFLEX) {
    if (modeStep == 1) {
      int16_t p = 14 + (fastSin(now / 60) / 30);
      drawEyePair(0, EYE_CY - p / 2, p);
      uint16_t pr = (uint16_t)(((now - modeTimerMs) * 100UL) / (reflexWaitDur ? reflexWaitDur : 1000));
      if (pr > 100) pr = 100;
      fillRect(14, 56, pr, 4, true);
    } else if (modeStep == 2) {
      fillCircle(64, 28, 18, true); fillCircle(64, 28, 9, false); fillCircle(64, 28, 4, true);
      if ((now / 80) & 1) { fillRect(8, 6, 12, 52, true); fillRect(108, 6, 12, 52, true); }
    } else if (reflexScore == 0 || reflexScore > 100) {
      for (int8_t i = -16; i <= 16; i++) { fillRect(62 + i, 30 + i, 4, 4, true); fillRect(62 + i, 30 - i, 4, 4, true); }
    } else {
      // Bar skor 1..100 + mata senang!
      drawHeart(EYE_LX + 18, 22, 13); drawHeart(EYE_RX + 18, 22, 13);
      drawHLine(13, 51, 102, true); drawHLine(13, 60, 102, true);
      fillRect(14, 53, reflexScore, 6, true);
    }
    oledDisplay(); kirimStatusJikaBerubah(); return;
  }

  if (activeMode == MODE_SIMON) {
    static const uint8_t qx[4] PROGMEM = { 16, 68, 16, 68 };
    static const uint8_t qy[4] PROGMEM = {  4,  4, 34, 34 };
    for (uint8_t i = 0; i < 4; i++) {
      uint8_t x = pgm_read_byte(&qx[i]), y = pgm_read_byte(&qy[i]);
      if (simonLitPad == (int8_t)i) fillRoundRect(x, y, 44, 24, 4, true);
      else {
        drawHLine(x, y, 44, true); drawHLine(x, y + 23, 44, true);
        drawVLine(x, y, 24, true); drawVLine(x + 43, y, 24, true);
      }
    }
    for (uint8_t lv = 0; lv < simonLen && lv < 10; lv++) fillRect(3, 58 - lv * 6, 6, 4, true);
    oledDisplay(); kirimStatusJikaBerubah(); return;
  }

  if (activeMode == MODE_THEREMIN) {
    for (uint8_t b = 0; b < 10; b++) {
      int16_t hb = (thereminNote >= 0) ? (54 - abs((int8_t)b - thereminNote) * 8) : (6 + (fastSin((now / 90) + b * 3) + 100) / 25);
      if (hb < 6) hb = 6; if (hb > 58) hb = 58;
      fillRect(4 + b * 12, 62 - hb, 9, hb, true);
    }
    oledDisplay(); kirimStatusJikaBerubah(); return;
  }

  if (activeMode == MODE_MANUAL && adaHalangan()) currentMood = MOOD_SAD;
  else if (now < overrideMoodEnd) currentMood = overrideMood;
  else if (activeMode == MODE_GUARD) currentMood = (modeStep == 1 || modeStep == 2) ? MOOD_ANGRY : MOOD_FOCUS;
  else if (activeMode == MODE_SUMO)  currentMood = (modeStep == 1) ? MOOD_ANGRY : MOOD_FOCUS;
  else if (activeMode == MODE_ROAM)  currentMood = (modeStep == 0) ? MOOD_HAPPY : MOOD_SURPRISED;
  else if (activeMode == MODE_PET) {
    currentMood = (jarakDepanCm > 0 && jarakDepanCm < 12) ? MOOD_SURPRISED
                : (jarakDepanCm <= 18) ? MOOD_LOVE
                : (jarakDepanCm <= 32) ? MOOD_HAPPY : MOOD_NORMAL;
  } else if (!bleConnected && activeMode != MODE_DEMO && activeMode != MODE_DANCE) currentMood = MOOD_WACKY;
  else if (currentDir == 'S' && !turning180 && activeMode == MODE_MANUAL && (now - lastActivityTime >= IDLE_SLEEP_MS)) currentMood = MOOD_SLEEPY;
  else currentMood = MOOD_NORMAL;

  kirimStatusJikaBerubah();
  if (currentMood == MOOD_SLEEPY && (now - lastSnoreMs >= 4500)) { lastSnoreMs = now; playSfx(SFX_SNORE); }

  if (currentDir == 'L' || currentDir == 'J' || currentDir == 'j' || turning180) { tgtX = -160; tgtY = 0; }
  else if (currentDir == 'R' || currentDir == 'N' || currentDir == 'n')          { tgtX =  160; tgtY = 0; }
  else if (currentDir == 'F')                                                    { tgtX = 0; tgtY = -32; }
  else if (currentDir == 'B')                                                    { tgtX = ((now / 180) & 1) ? -128 : 128; tgtY = 48; }
  else if (activeMode == MODE_PET && petLastSide)                                { tgtX = (petLastSide < 0) ? -160 : 160; tgtY = 0; }
  else if ((activeMode == MODE_GUARD || activeMode == MODE_SUMO) && !modeStep)   { tgtX = fastSin(now / 80) * 16 / 10; tgtY = 0; }
  else if (now >= nextLook) { tgtX = random(-10, 11) * 16; tgtY = random(-6, 7) * 16; nextLook = now + random(1200, 3500); }

  lookX += (tgtX - lookX) >> 2; lookY += (tgtY - lookY) >> 2;
  int16_t lxOff = lookX >> 4, lyOff = lookY >> 4, h = EYE_H;

  if (!blinking && now >= nextBlink) { blinking = true; blinkStart = now; }
  if (blinking) {
    uint32_t t = now - blinkStart;
    if (t < 80)       h = EYE_H - (36 * t) / 80;
    else if (t < 160) h = 4 + (36 * (t - 80)) / 80;
    else              { blinking = false; nextBlink = now + random(2000, 5200); }
  }
  if (h < 4) h = 4;

  switch (currentMood) {
    case MOOD_NORMAL: drawEyePair(lxOff, EYE_CY + lyOff - h / 2, h); break;
    case MOOD_WACKY: {
      bool sw = ((now / 450) & 1) == 0;
      int8_t w = (fastSin(now / 30) * 2) / 100;
      drawEye(sw ? 20 : 26, sw ? 10 + w : 20 + w, sw ? 36 : 24, sw ? 40 : 20);
      drawEye(sw ? 78 : 72, sw ? 20 - w : 10 - w, sw ? 24 : 36, sw ? 20 : 40);
      break;
    }
    case MOOD_HAPPY: {
      int16_t cy = EYE_CY + (fastSin(now / 45) * 3) / 100;
      drawEyePair(0, cy - 20, 40);
      fillCircle(EYE_LX + 18, cy + 14, 15, false); fillCircle(EYE_RX + 18, cy + 14, 15, false);
      break;
    }
    case MOOD_LOVE: {
      int16_t s = 15 + (fastSin(now / 45) * 3) / 100;
      drawHeart(EYE_LX + 18, EYE_CY - 3, s); drawHeart(EYE_RX + 18, EYE_CY - 3, s);
      break;
    }
    case MOOD_ANGRY: {
      int8_t sh = random(-1, 2);
      int16_t top = EYE_CY + 3 - h / 2, sl = (20 * h) / EYE_H;
      drawEyePair(sh, top, h);
      drawSlantCut(EYE_LX + sh, top, EYE_W, sl, true);
      drawSlantCut(EYE_RX + sh, top, EYE_W, sl, false);
      break;
    }
    case MOOD_SLEEPY: {
      int16_t droop = 12 + ((fastSin(now / 150) + 100) * 10) / 200;
      drawEyePair(0, 19, 30);
      fillRect(EYE_LX - 1, 18, EYE_W + 2, droop + 1, false);
      fillRect(EYE_RX - 1, 18, EYE_W + 2, droop + 1, false);
      int16_t zp = (now / 60) % 36;
      for (uint8_t r = 0; r < 5; r++) {
        uint8_t row = pgm_read_byte(&FONT_z[r]);
        for (uint8_t c = 0; c < 5; c++)
          if (row & (1 << (4 - c))) {
            drawPixel(100 + c, 14 - zp / 4 + r, true);
            fillRect(112 + c * 2, 8 - zp / 5 + r * 2, 2, 2, true);
          }
      }
      break;
    }
    case MOOD_SAD: {
      int16_t top = EYE_CY - 2 - h / 2, sl = (16 * h) / EYE_H;
      drawEyePair(0, top, h);
      drawSlantCut(EYE_LX, top, EYE_W, sl, false);
      drawSlantCut(EYE_RX, top, EYE_W, sl, true);
      fillCircle(EYE_LX + 8, 44 + (int16_t)((now / 60) % 18), 2, true);
      break;
    }
    case MOOD_SURPRISED: {
      int16_t r = 20 + (fastSin(now / 25) / 50);
      fillCircle(EYE_LX + 18, EYE_CY, r, true); fillCircle(EYE_RX + 18, EYE_CY, r, true);
      fillCircle(EYE_LX + 18, EYE_CY, 6, false); fillCircle(EYE_RX + 18, EYE_CY, 6, false);
      break;
    }
    case MOOD_FOCUS: drawEyePair(lxOff, 22, 20); break;
  }
  oledDisplay();
}

// ==========================================
// HELPERS & UPDATE MODE AKTIF
// ==========================================
void initSideBaseline() {
  petBaseL = LbIRArray.read(ir6L); petBaseR = LbIRArray.read(ir7R);
  petLastSide = 0; petHadTarget = false; petScanPhase = 0;
}

void enterMode(RobotMode m, uint8_t initStep = 0) {
  turning180 = false; activeMode = m; currentDir = 'S';
  modeStep = initStep; modeTimerMs = millis(); lastActivityTime = modeTimerMs;
  LbMotion.runLR(0, 0);
}

void startReflexMode() {
  enterMode(MODE_REFLEX, 1); safeGripOpen();
  reflexWaitDur = (uint16_t)random(1300, 3200); reflexScore = 0;
  setLampu(CRGB::Orange); playSfx(SFX_CHIRP);
}

void lightSimonPad(int8_t pad) {
  simonLitPad = pad;
  LbRGB.fillColor(CRGB::Black);
  if (pad == 0)      { LbRGB[ledA] = CRGB::Red;    LbRGB[ledB] = CRGB::Red;    }
  else if (pad == 1) { LbRGB[ledD] = CRGB::Blue;   LbRGB[ledE] = CRGB::Blue;   }
  else if (pad == 2) { LbRGB[ledC] = CRGB::Green;  LbRGB[ledB] = CRGB::Green;  }
  else if (pad == 3) { LbRGB[ledF] = CRGB::Yellow; LbRGB[ledE] = CRGB::Yellow; }
  if (pad >= 0 && pad <= 3) { LbRGB[ledO] = CRGB::White; Leanbot.tone(pgm_read_word(&SIMON_FREQ[pad]), 220); }
  rgbShow();
}

void updateActiveMode(uint32_t now) {
  uint32_t el = now - modeTimerMs;

  if (activeMode == MODE_DEMO) {
    if (modeStep == 0) { triggerMood(MOOD_HAPPY, 2200); setLampu(CRGB::Green); playSfx(SFX_HAPPY); startWave(); modeStep = 1; modeTimerMs = now; }
    else if (modeStep == 1 && el >= 1800) { LbMotion.runLR(800, 800); setLampu(CRGB::White); modeStep = 2; modeTimerMs = now; }
    else if (modeStep == 2 && ((jarakDepanCm > 0 && jarakDepanCm < 18) || el >= 2200)) {
      LbMotion.runLR(0, 0); triggerMood(MOOD_SURPRISED, 1200); setLampu(CRGB::Red); playSfx(SFX_ALERT); modeStep = 3; modeTimerMs = now;
    } else if (modeStep == 3 && el >= 700) { LbMotion.runLR(-700, -700); modeStep = 4; modeTimerMs = now; }
    else if (modeStep == 4 && el >= 800) {
      LbMotion.runLR(0, 0); LbMotion.setZeroOrigin(); turning180 = true; turnStartMs = now; turnBrakeUntil = 0; modeStep = 5; modeTimerMs = now;
    } else if (modeStep == 5 && !turning180) {
      triggerMood(MOOD_LOVE, 3000); setLampu(CRGB::DeepPink); playSfx(SFX_LOVE); safeGripClose(68, 60); modeStep = 6; modeTimerMs = now;
    } else if (modeStep == 6 && el >= 2800) { safeGripOpen(); activeMode = MODE_MANUAL; berhentiStandby(); }
    return;
  }

  if (activeMode == MODE_DANCE) {
    if (modeStep == 0)      { LbMotion.runLR(-750, 750);  if (el >= 380) { modeStep = 1; modeTimerMs = now; } }
    else if (modeStep == 1) { LbMotion.runLR(750, -750);  if (el >= 760) { modeStep = 2; modeTimerMs = now; startWave(); } }
    else if (modeStep == 2) { LbMotion.runLR(-850, 850);  if (el >= 420) { modeStep = 3; modeTimerMs = now; } }
    else if (modeStep == 3) { LbMotion.runLR(650, 650);   if (el >= 350) { modeStep = 4; modeTimerMs = now; triggerMood(MOOD_WACKY, 2200); } }
    else if (modeStep == 4) { LbMotion.runLR(-650, -650); if (el >= 350) { modeStep = 5; modeTimerMs = now; playSfx(SFX_HAPPY); } }
    else if (modeStep == 5) {
      LbMotion.runLR(1100, -1100);
      if (el >= 1300) { LbMotion.runLR(0, 0); triggerMood(MOOD_LOVE, 2200); safeGripClose(68, 60); playSfx(SFX_LOVE); modeStep = 6; modeTimerMs = now; }
    } else if (el >= 1600) { safeGripOpen(); activeMode = MODE_MANUAL; berhentiStandby(); }
    return;
  }

  if (activeMode == MODE_SUIT) {
    if (modeStep == 1) {
      if (now - lastNeonTime >= 55) {
        lastNeonTime = now; uint8_t idx = (now / 120) % 6;
        LbRGB.fillColor(CRGB::Black);
        LbRGB[pgm_read_byte(&RING_LEDS[idx])] = CRGB::Cyan;
        LbRGB[pgm_read_byte(&RING_LEDS[(idx + 3) % 6])] = CRGB::Yellow;
        rgbShow();
      }
      if (jarakDepanCm > 0 && jarakDepanCm <= 22 && el >= 500) { modeStep = 2; modeTimerMs = now; suitDrumStep = 0; startWave(); }
    } else if (modeStep == 2) {
      if (now - lastNeonTime >= 50) {
        lastNeonTime = now; uint8_t h = (uint8_t)(now / 5);
        for (uint8_t i = 0; i < 6; i++) LbRGB[pgm_read_byte(&RING_LEDS[i])] = wheelColor(h + i * 42);
        LbRGB[ledO] = CRGB::White; rgbShow();
      }
      if (suitDrumStep < 5 && el >= (uint32_t)suitDrumStep * 240UL) { Leanbot.tone(420 + suitDrumStep * 130, 50); suitDrumStep++; }
      if (el >= 1350) {
        suitPick = (uint8_t)((random(0, 99) + (micros() & 15)) % 3); waveStep = 0;
        // Anti-Brownout Suit: pakai soft-grip 68° (BUKAN stall 90°) + LED capped 50%!
        if (suitPick == 0)      { safeGripClose(68, 58); setLampu(CRGB::OrangeRed); }
        else if (suitPick == 1) { LbGripper.moveToLR(20, 72, 240); setLampu(CRGB::Cyan); }
        else                    { safeGripOpen(); setLampu(CRGB::Green); }
        playSfx(SFX_HAPPY); Serial.print('G'); Serial.println(suitPick);
        modeStep = 3; modeTimerMs = now;
      }
    } else if (el >= 3200) { modeStep = 1; modeTimerMs = now; safeGripOpen(); }
    return;
  }

  if (activeMode == MODE_REFLEX) {
    if (modeStep == 1) {
      if (el > 350 && jarakDepanCm > 0 && jarakDepanCm <= 20) {
        reflexScore = 0; modeStep = 3; modeTimerMs = now; setLampu(CRGB::Red); playSfx(SFX_ANGRY); Serial.println(F("F0"));
      } else if (el >= reflexWaitDur) {
        modeStep = 2; modeTimerMs = now; setLampu(CRGB::Green); Leanbot.tone(1650, 100); Serial.println(F("FGO"));
      }
    } else if (modeStep == 2) {
      uint16_t cm = Leanbot.pingCm();
      if (cm > 0) jarakDepanCm = cm;
      if (cm > 0 && cm <= 24) {
        // Konversi waktu reaksi ke SKOR 1..100 (<=160ms = 100, >=1500ms = 1)
        uint32_t dt = now - modeTimerMs;
        if (dt <= 160)       reflexScore = 100;
        else if (dt >= 1500) reflexScore = 1;
        else                 reflexScore = (uint8_t)(100 - ((dt - 160UL) * 99UL) / 1340UL);
        modeStep = 3; modeTimerMs = now;
        safeGripClose(68, 58); setLampu(CRGB::Cyan); playSfx(SFX_WIN);
        Serial.print('F'); Serial.println(reflexScore);
      } else if (el >= 2600) {
        reflexScore = 101; modeStep = 3; modeTimerMs = now; setLampu(CRGB::Red); playSfx(SFX_ALERT); Serial.println(F("F101"));
      }
    } else if (el >= 2600) { safeGripOpen(); activeMode = MODE_MANUAL; berhentiStandby(); }
    return;
  }

  if (activeMode == MODE_SIMON) {
    if (modeStep == 2 && el >= 260) {
      if (simonStep < simonLen) {
        uint8_t pad = simonSeq[simonStep]; lightSimonPad(pad);
        Serial.print('M'); Serial.print(simonLen); Serial.print(','); Serial.println(pad + 1);
        modeStep = 1; modeTimerMs = now;
      } else {
        lightSimonPad(-1); Serial.print('M'); Serial.print(simonLen); Serial.println(F(",0"));
        simonStep = 0; modeStep = 3; modeTimerMs = now; simonPrevTouch = LbTouch.readBits();
      }
    } else if (modeStep == 1 && el >= 380) {
      lightSimonPad(-1); simonStep++; modeStep = 2; modeTimerMs = now;
    } else if (modeStep == 3) {
      uint8_t mask = LbTouch.readBits();
      if (simonLitPad >= 0 && el >= 180) lightSimonPad(-1);
      if (mask && !simonPrevTouch) {
        int8_t hit = (mask & TB1A) ? 0 : (mask & TB1B) ? 1 : (mask & TB2A) ? 2 : (mask & TB2B) ? 3 : -1;
        if (hit >= 0) {
          lightSimonPad(hit); modeTimerMs = now; lastActivityTime = now;
          if ((uint8_t)hit == simonSeq[simonStep]) {
            if (++simonStep >= simonLen) { modeStep = 4; modeTimerMs = now; playSfx(SFX_WIN); }
          } else {
            modeStep = 5; modeTimerMs = now; setLampu(CRGB::Red); playSfx(SFX_ANGRY);
            Serial.print(F("M0,")); Serial.println(simonLen - 1);
          }
        }
      }
      simonPrevTouch = mask;
      if (el >= 6500) {
        modeStep = 5; modeTimerMs = now; setLampu(CRGB::Red); playSfx(SFX_ALERT);
        Serial.print(F("M0,")); Serial.println(simonLen - 1);
      }
    } else if (modeStep == 4 && el >= 700) {
      if (simonLen < SIMON_MAX) simonSeq[simonLen++] = (uint8_t)random(0, 4);
      simonStep = 0; modeStep = 2; modeTimerMs = now;
    } else if (modeStep == 5 && el >= 2200) { activeMode = MODE_MANUAL; berhentiStandby(); }
    return;
  }

  if (activeMode == MODE_THEREMIN) {
    if (el < 85) return;
    modeTimerMs = now;
    uint16_t cm = Leanbot.pingCm();
    if (cm > 0) jarakDepanCm = cm;
    if (cm >= 5 && cm <= 44) {
      int8_t idx = (int8_t)((44 - (int16_t)cm) * 9 / 39);
      if (idx < 0) idx = 0; if (idx > 9) idx = 9;
      thereminNote = idx;
      Leanbot.tone(pgm_read_word(&THEREMIN_SCALE[idx]), 95);
      LbRGB.fillColor(CRGB::Black);
      uint8_t hue = (uint8_t)(idx * 25), lit = (uint8_t)(idx * 6 / 10 + 1);
      for (uint8_t i = 0; i < lit && i < 6; i++) LbRGB[pgm_read_byte(&RING_LEDS[i])] = wheelColor(hue + i * 20);
      LbRGB[ledO] = wheelColor(hue); rgbShow();
      Serial.print('N'); Serial.println(idx);
    } else { thereminNote = -1; setLampu(CRGB(0, 20, 40)); }
    return;
  }

  if (activeMode == MODE_GUARD) {
    if (modeStep == 0) {
      int16_t rL = LbIRArray.read(ir6L), rR = LbIRArray.read(ir7R);
      int16_t dL = abs(rL - petBaseL), dR = abs(rR - petBaseR);
      if (dL < 35) petBaseL = (petBaseL * 15 + rL) / 16;
      if (dR < 35) petBaseR = (petBaseR * 15 + rR) / 16;
      if (((jarakDepanCm > 0 && jarakDepanCm <= 25) || dL > 65 || dR > 65) && el >= 500) {
        modeStep = 1; modeTimerMs = now; safeGripClose(66, 58); playSfx(SFX_ALARM); LbMotion.runLR(760, 760);
      }
    } else if (modeStep == 1) {
      if (now - lastNeonTime >= 75) { lastNeonTime = now; setLampu(((now / 75) & 1) ? CRGB::Blue : CRGB::Red); }
      if (el >= 260) { modeStep = 2; modeTimerMs = now; LbMotion.runLR(-760, -760); }
    } else if (modeStep == 2) {
      if (now - lastNeonTime >= 75) { lastNeonTime = now; setLampu(((now / 75) & 1) ? CRGB::Blue : CRGB::Red); }
      if (el >= 280) { LbMotion.runLR(0, 0); safeGripOpen(); modeStep = 3; modeTimerMs = now; }
    } else if (el >= 1200) { modeStep = 0; modeTimerMs = now; }
    return;
  }

  if (activeMode == MODE_SUMO) {
    if (modeStep == 0) {
      LbMotion.runLR(modeDir * 560, -modeDir * 560);
      if (jarakDepanCm > 0 && jarakDepanCm <= 34) {
        modeStep = 1; modeTimerMs = now; setLampu(CRGB::Red); Leanbot.tone(900, 90); LbMotion.runLR(1000, 1000);
      } else if (el >= 2800) { modeDir = -modeDir; modeTimerMs = now; }
    } else if (modeStep == 1) {
      LbMotion.runLR(1000, 1000);
      if (el >= 1100 || !jarakDepanCm || jarakDepanCm > 42) {
        modeStep = 2; modeTimerMs = now; setLampu(CRGB::Yellow); LbMotion.runLR(-650, -650);
      }
    } else if (el >= 420) { modeStep = 0; modeTimerMs = now; modeDir = -modeDir; }
    return;
  }

  if (activeMode == MODE_ROAM) {
    if (modeStep == 0) {
      int16_t sp = constrain(speedNormal, 500, 1100);
      LbMotion.runLR(sp, sp);
      int16_t dL = abs(LbIRArray.read(ir6L) - petBaseL), dR = abs(LbIRArray.read(ir7R) - petBaseR);
      if ((jarakDepanCm > 0 && jarakDepanCm <= 22) || dL > 75 || dR > 75) {
        modeDir = (dL > dR) ? 1 : -1;
        modeStep = 1; modeTimerMs = now; setLampu(CRGB::Orange); playSfx(SFX_CHIRP); LbMotion.runLR(-620, -620);
      }
    } else if (modeStep == 1 && el >= 320) { modeStep = 2; modeTimerMs = now; LbMotion.runLR(modeDir * 700, -modeDir * 700); }
    else if (modeStep == 2 && el >= 480)   { modeStep = 0; modeTimerMs = now; }
    return;
  }

  if (activeMode == MODE_PET) {
    int16_t rL = LbIRArray.read(ir6L), rR = LbIRArray.read(ir7R);
    int16_t dL = abs(rL - petBaseL), dR = abs(rR - petBaseR);
    if (dL < 35) petBaseL = (petBaseL * 15 + rL) / 16;
    if (dR < 35) petBaseR = (petBaseR * 15 + rR) / 16;
    bool hL = (dL > 55 && dL > dR + 18), hR = (dR > 55 && dR > dL + 18);

    uint8_t bars = (jarakDepanCm > 0 && jarakDepanCm <= 40) ? (uint8_t)constrain((40 - (int16_t)jarakDepanCm) * 6 / 32 + 1, 1, 6) : 0;
    CRGB rc = (jarakDepanCm > 0 && jarakDepanCm < 12) ? CRGB::Red : (jarakDepanCm <= 18) ? CRGB::DeepPink : CRGB::Green;
    LbRGB.fillColor(CRGB::Black);
    if (hL || hR) { uint8_t off = hL ? 0 : 3; for (uint8_t i = 0; i < 3; i++) LbRGB[pgm_read_byte(&RING_LEDS[off + i])] = CRGB::Cyan; }
    else          { for (uint8_t i = 0; i < bars; i++) LbRGB[pgm_read_byte(&RING_LEDS[i])] = rc; }
    LbRGB[ledO] = (bars || hL || hR) ? rc : CRGB::Black; rgbShow();

    if (hL || hR) {
      petLastSide = hL ? -1 : 1; petHadTarget = true; petScanPhase = 0;
      if (jarakDepanCm > 16 && jarakDepanCm <= 36) LbMotion.runLR(hL ? 200 : 720, hL ? 720 : 200);
      else                                         LbMotion.runLR(hL ? -540 : 540, hL ? 540 : -540);
    } else if (jarakDepanCm > 0 && jarakDepanCm <= 36) {
      petHadTarget = true; petScanPhase = 0; petLastSide = 0;
      if (jarakDepanCm < 12)       LbMotion.runLR(-620, -620);
      else if (jarakDepanCm <= 18) LbMotion.runLR(0, 0);
      else                         LbMotion.runLR(720, 720);
    } else if (petHadTarget) {
      if (!petScanPhase) { petScanPhase = 1; modeTimerMs = now; el = 0; }
      int8_t fd = petLastSide ? petLastSide : -1;
      if (petScanPhase == 1)      { LbMotion.runLR(fd * 460, -fd * 460); if (el >= 420) { petScanPhase = 2; modeTimerMs = now; } }
      else if (petScanPhase == 2) { LbMotion.runLR(-fd * 460, fd * 460); if (el >= 840) { petScanPhase = 3; modeTimerMs = now; } }
      else                        { LbMotion.runLR(fd * 460, -fd * 460); if (el >= 420) { LbMotion.runLR(0, 0); petHadTarget = false; petScanPhase = 0; petLastSide = 0; } }
    } else { LbMotion.runLR(0, 0); }
    return;
  }

  if (currentDir != 'S' && (now - lastCmdTime > TIMEOUT_SIGNAL_MS)) berhentiStandby();
}

// ==========================================
// INTUITIVE 4-ZONE TOUCH UX (MUDAH DIPAHAMI PENONTON!)
// 1A = Sapa (Happy+Wave) | 1B = Cinta (Love+Peluk)
// 2A = Main Suit         | 2B = Main Reflex (Skor 1-100)
// 2x Tap = Party Dance   | 1A+1B = Demo | 2A+2B = Toggle Pet
// ==========================================
void cekSensorSentuh(uint32_t now) {
  if (activeMode == MODE_SIMON) return;
  uint8_t mask = LbTouch.readBits();

  if ((mask & (TB1A | TB1B)) == (TB1A | TB1B) && lastTouchMask != mask) {
    lastTouchMask = mask; touchCount = 0; enterMode(MODE_DEMO, 0); return;
  }
  if ((mask & (TB2A | TB2B)) == (TB2A | TB2B) && lastTouchMask != mask) {
    lastTouchMask = mask; touchCount = 0;
    if (activeMode == MODE_PET) { activeMode = MODE_MANUAL; berhentiStandby(); }
    else { enterMode(MODE_PET, 0); initSideBaseline(); setLampu(CRGB::Green); }
    playSfx(SFX_CONNECT); return;
  }

  if (mask && !lastTouchMask && (now - lastTouchTime > 45)) {
    if (!touchCount) firstTouchMask = mask;
    touchCount++; lastTouchTime = now; lastActivityTime = now;
    Leanbot.tone(1150 + touchCount * 160, 35);
  }
  lastTouchMask = mask;

  if (touchCount && !mask && (now - lastTouchTime >= CLICK_WINDOW_MS)) {
    if (touchCount >= 2) {
      enterMode(MODE_DANCE, 0); triggerMood(MOOD_HAPPY, 6500); playSfx(SFX_PARTY); startWave();
    } else if (firstTouchMask & TB1A) {
      triggerMood(MOOD_HAPPY, 3000); setLampu(CRGB::Green); playSfx(SFX_HAPPY); startWave();
    } else if (firstTouchMask & TB1B) {
      triggerMood(MOOD_LOVE, 3200); setLampu(CRGB::DeepPink); playSfx(SFX_LOVE); safeGripClose(66, 58);
    } else if (firstTouchMask & TB2A) {
      enterMode(MODE_SUIT, 1); safeGripOpen(); playSfx(SFX_CHIRP);
    } else if (firstTouchMask & TB2B) {
      startReflexMode();
    }
    touchCount = 0;
  }
}

void terapkanGerak() {
  if ((currentDir == 'F' || currentDir == 'J' || currentDir == 'N') && adaHalangan()) { berhentiAlert(); return; }
  turning180 = false; fxToggle = true; lastFxTime = millis();
  int16_t inSpd = (speedNormal * 35) / 100;
  switch (currentDir) {
    case 'F': LbMotion.runLR(speedNormal, speedNormal);   setLampu(CRGB::White); break;
    case 'J': LbMotion.runLR(inSpd, speedNormal);         setSein(true, true);   break;
    case 'N': LbMotion.runLR(speedNormal, inSpd);         setSein(false, true);  break;
    case 'B': LbMotion.runLR(-speedNormal, -speedNormal); setLampu(CRGB::Red); Leanbot.tone(1000, 110); break;
    case 'j': LbMotion.runLR(-inSpd, -speedNormal);       setLampu(CRGB::Red); Leanbot.tone(1000, 110); break;
    case 'n': LbMotion.runLR(-speedNormal, -inSpd);       setLampu(CRGB::Red); Leanbot.tone(1000, 110); break;
    case 'L': LbMotion.runLR(-speedTurn, speedTurn);      setSein(true, true);   break;
    case 'R': LbMotion.runLR(speedTurn, -speedTurn);      setSein(false, true);  break;
    default:  berhentiStandby(); break;
  }
}

void updatePutar180(uint32_t now) {
  if (!turning180) return;
  if (turnBrakeUntil) {
    if (now >= turnBrakeUntil) {
      turnBrakeUntil = 0; turning180 = false;
      if (activeMode == MODE_MANUAL) berhentiStandby(); else LbMotion.runLR(0, 0);
    }
    return;
  }
  if (abs(LbMotion.getRotationDeg()) >= 168 || (now - turnStartMs >= TURN_TIMEOUT_MS)) {
    LbMotion.runLR(-300, 300); turnBrakeUntil = now + 20; return;
  }
  LbMotion.runLR(1400, -1400);
  setSein(false, ((now / 90) & 1));
}

int16_t bacaAngkaSerial() {
  int16_t val = 0; uint32_t t0 = millis();
  while (millis() - t0 < 15) {
    if (Serial.available() > 0) {
      char c = Serial.peek();
      if (c >= '0' && c <= '9') { val = val * 10 + (Serial.read() - '0'); t0 = millis(); }
      else { if (c == '\n' || c == '\r') Serial.read(); break; }
    }
  }
  return val;
}

void setup() {
  Leanbot.begin();
  safeGripOpen();
  while (Serial.available() > 0) Serial.read();

  Wire.begin();
  Wire.setClock(400000);
  Wire.setWireTimeout(3000, true);
  oledInit(); memset(buf, 0, sizeof(buf)); oledDisplay();

  randomSeed(analogRead(A0));
  uint32_t now = millis();
  nextBlink = now + 2000; nextLook = now + 1000; lastActivityTime = now;
  animasiStandby(now); playSfx(SFX_CONNECT);
}

void loop() {
  uint32_t now = millis();

  if (Serial.available() > 0) {
    char cmd = Serial.read();
    lastCmdTime = now;
    if (cmd != 'H' && cmd != 'X' && cmd != '\n' && cmd != '\r') { bleConnected = true; lastActivityTime = now; }

    switch (cmd) {
      case 'S': activeMode = MODE_MANUAL; songPlaying = false; sfxPtr = nullptr; gripRelaxAtMs = 0; berhentiStandby(); break;
      case 'F': case 'B': case 'L': case 'R': case 'J': case 'N': case 'j': case 'n':
        activeMode = MODE_MANUAL; currentDir = cmd; terapkanGerak(); break;
      case 'T': activeMode = MODE_MANUAL; currentDir = 'S'; turning180 = true; turnStartMs = now; turnBrakeUntil = 0; LbMotion.setZeroOrigin(); break;
      case 'O': safeGripOpen(); break;
      case 'C': safeGripClose(72, 60); break;
      case 'W': triggerMood(MOOD_HAPPY, 2500); setLampu(CRGB::Green); playSfx(SFX_HAPPY); startWave(); break;
      case 'D': enterMode(MODE_DEMO, 0); break;
      case 'Y': enterMode(MODE_DANCE, 0); triggerMood(MOOD_HAPPY, 6500); playSfx(SFX_PARTY); startWave(); break;
      case 'U': { int16_t u = bacaAngkaSerial(); if (u >= 0 && u <= 4) { ledFxMode = (uint8_t)u; playSfx(SFX_CHIRP); } break; }
      case 'Z': autoGreetMode = (bacaAngkaSerial() == 1); playSfx(SFX_CHIRP); break;
      case 'g': {
        int16_t gm = bacaAngkaSerial();
        if (gm == 1)      { enterMode(MODE_SUIT, 1); safeGripOpen(); playSfx(SFX_CHIRP); }
        else if (gm == 2) { enterMode(MODE_SUIT, 2); suitDrumStep = 0; startWave(); }
        else              { activeMode = MODE_MANUAL; berhentiStandby(); }
        break;
      }
      case 'f':
        if (bacaAngkaSerial() == 1) startReflexMode();
        else { activeMode = MODE_MANUAL; berhentiStandby(); }
        break;
      case 's':
        if (bacaAngkaSerial() == 1) {
          enterMode(MODE_SIMON, 2); simonLen = 1; simonSeq[0] = (uint8_t)random(0, 4);
          simonStep = 0; simonLitPad = -1; simonPrevTouch = LbTouch.readBits(); Serial.println(F("M1,0"));
        } else { activeMode = MODE_MANUAL; berhentiStandby(); }
        break;
      case 'h':
        if (bacaAngkaSerial() == 1) { enterMode(MODE_THEREMIN, 0); thereminNote = -1; playSfx(SFX_CHIRP); }
        else { activeMode = MODE_MANUAL; berhentiStandby(); }
        break;
      case 'u':
        if (bacaAngkaSerial() == 1) { enterMode(MODE_SUMO, 0); modeDir = 1; safeGripClose(66, 58); initSideBaseline(); playSfx(SFX_ANGRY); }
        else { activeMode = MODE_MANUAL; berhentiStandby(); }
        break;
      case 'b':
        if (bacaAngkaSerial() == 1) { enterMode(MODE_GUARD, 0); safeGripOpen(); initSideBaseline(); playSfx(SFX_CHIRP); }
        else { activeMode = MODE_MANUAL; berhentiStandby(); }
        break;
      case 'r':
        if (bacaAngkaSerial() == 1) { enterMode(MODE_ROAM, 0); modeDir = 1; initSideBaseline(); playSfx(SFX_HAPPY); }
        else { activeMode = MODE_MANUAL; berhentiStandby(); }
        break;
      case 'k': {
        int16_t n = bacaAngkaSerial();
        if (n >= 0 && n <= 7) { Leanbot.tone(pgm_read_word(&PIANO_FREQ[n]), 170); setLampu(wheelColor((uint8_t)(n * 32))); triggerMood(MOOD_HAPPY, 600); }
        break;
      }
      case 'm': {
        int16_t s = bacaAngkaSerial();
        if (s >= 1 && s <= 6) {
          playSfx((const uint16_t*)pgm_read_word(&SONGS[s - 1]), true);
          triggerMood(s == 2 ? MOOD_ANGRY : (s == 3 ? MOOD_LOVE : MOOD_HAPPY), 3500);
        } else { sfxPtr = nullptr; songPlaying = false; }
        break;
      }
      case 'K': bleConnected = true; lastActivityTime = now; triggerMood(MOOD_HAPPY, 1800); playSfx(SFX_CONNECT); break;
      case 'X': bleConnected = false; activeMode = MODE_MANUAL; berhentiStandby(); break;
      case 'V': {
        int16_t v = bacaAngkaSerial();
        if (v >= 200 && v <= 2000) { speedNormal = v; speedTurn = (v * 3) / 4; if (activeMode == MODE_MANUAL && currentDir != 'S') terapkanGerak(); }
        break;
      }
      case 'A':
        antiCrashMode = (bacaAngkaSerial() == 1);
        if (!antiCrashMode) { crashHits = 0; halanganAktif = false; }
        else if (activeMode == MODE_MANUAL && (currentDir == 'F' || currentDir == 'J' || currentDir == 'N') && adaHalangan()) berhentiAlert();
        break;
      case 'P':
        if (bacaAngkaSerial() == 1) { enterMode(MODE_PET, 0); initSideBaseline(); playSfx(SFX_HAPPY); setLampu(CRGB::Green); }
        else { activeMode = MODE_MANUAL; berhentiStandby(); }
        break;
      case 'E': {
        int16_t e = bacaAngkaSerial();
        if (e == 1)      { triggerMood(MOOD_HAPPY, 3500); setLampu(CRGB::Green); playSfx(SFX_HAPPY); }
        else if (e == 2) { triggerMood(MOOD_LOVE, 3500);  setLampu(CRGB::DeepPink); playSfx(SFX_LOVE); }
        else if (e == 3) { triggerMood(MOOD_ANGRY, 3500); setLampu(CRGB::Red); playSfx(SFX_ANGRY); }
        else if (e == 4) { triggerMood(MOOD_WACKY, 3500); setLampu(CRGB::Yellow); playSfx(SFX_CHIRP); }
        else if (e == 5) { triggerMood(MOOD_SLEEPY, 4000); }
        else if (e == 6) { triggerMood(MOOD_SURPRISED, 2500); setLampu(CRGB::Orange); playSfx(SFX_ALERT); }
        else             { overrideMoodEnd = 0; }
        break;
      }
      case 'H': bleConnected = true; break;
    }
  }

  updateSfx(now);
  updateWave(now);
  updateGripRelax(now);
  updatePutar180(now);
  cekSensorSentuh(now);

  if ((activeMode == MODE_MANUAL || activeMode == MODE_DANCE) && !turning180) {
    if ((currentDir == 'S' || activeMode == MODE_DANCE) && (now - lastNeonTime >= 32)) {
      lastNeonTime = now; renderLedVfx(now);
    } else if ((currentDir == 'B' || currentDir == 'j' || currentDir == 'n') && (now - lastFxTime >= 320)) {
      lastFxTime = now; fxToggle = !fxToggle; setLampu(fxToggle ? CRGB::Red : CRGB::Black);
      if (fxToggle) Leanbot.tone(1000, 110);
    } else if ((currentDir == 'L' || currentDir == 'R' || currentDir == 'J' || currentDir == 'N') && (now - lastFxTime >= 150)) {
      lastFxTime = now; fxToggle = !fxToggle; setSein(currentDir == 'L' || currentDir == 'J', fxToggle);
    }
  }

  bool sonarOwned = (activeMode == MODE_REFLEX && modeStep == 2) || (activeMode == MODE_THEREMIN);
  if (!sonarOwned && (now - lastSonarTime >= 130)) {
    lastSonarTime = now;
    jarakDepanCm  = Leanbot.pingCm();
    if (jarakDepanCm > 0 && jarakDepanCm < JARAK_AMAN_CM) { if (crashHits < 5) crashHits++; if (crashHits >= 3) halanganAktif = true; }
    else if (jarakDepanCm == 0 || jarakDepanCm >= JARAK_LEPAS_CM) { crashHits = 0; halanganAktif = false; }

    if (activeMode == MODE_MANUAL && (currentDir == 'F' || currentDir == 'J' || currentDir == 'N') && adaHalangan()) berhentiAlert();
    else if (autoGreetMode && activeMode == MODE_MANUAL && currentDir == 'S' && !turning180 &&
             jarakDepanCm >= 12 && jarakDepanCm <= 26 && (now - lastGreetMs >= 8000)) {
      lastGreetMs = now; lastActivityTime = now; triggerMood(MOOD_HAPPY, 2600); playSfx(SFX_HAPPY); startWave();
    }
  }

  if (!sonarOwned) kirimTelemetriSensor(now);

  updateActiveMode(now);

  if (now - lastFrame >= 36) {
    lastFrame = now;
    renderOLED(now);
  }
}
