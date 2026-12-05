#include <Leanbot.h>

// ==========================================
// KONFIGURASI UTAMA
// ==========================================
const uint16_t TIMEOUT_SIGNAL_MS = 1500;
const uint8_t  JARAK_AMAN_CM     = 15;

// ==========================================
// STATE ROBOT & KOMUNIKASI
// ==========================================
int16_t  speedNormal   = 1000;
int16_t  speedTurn     = 750;
char     currentDir    = 'S';
bool     autoLineMode  = false;
bool     antiCrashMode = true;
bool     bleConnected  = false; // Hook status koneksi untuk OLED temanmu

uint32_t lastCmdTime   = 0;
uint32_t lastSonarTime = 0;
uint32_t lastFxTime    = 0;
uint32_t lastNeonTime  = 0;
bool     fxToggle      = false;

int16_t  scanPos       = 0;
int8_t   scanSpeed     = 7;
uint16_t jarakDepanCm  = 999;
uint8_t  crashHits     = 0;

// ==========================================
// FUNGSI BANTU RINGAN (HEMAT FLASH & SRAM)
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

// Standby: 3 lampu tengah (#46FFFF) meluncur halus tanpa pembagian 32-bit
void animasiStandby() {
  static const uint8_t ledTengah[3] = {ledA, ledO, ledD};
  LbRGB.fillColor(CRGB::Black);

  for (uint8_t i = 0; i < 3; i++) {
    int16_t dist = abs(scanPos - (i * 100));
    if (dist < 115) {
      // Aproksimasi (115 - dist) * 255 / 115 menggunakan perkalian & bit-shift
      uint16_t lin    = ((uint16_t)(115 - dist) * 568U) >> 8;
      if (lin > 255) lin = 255;
      uint8_t  factor = (lin * lin) >> 8;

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
  Leanbot.tone(1800, 120);
}

// ==========================================
// KONTROL GERAK & PUTAR 180 PRESISI
// ==========================================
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
      break;
    case 'B':
      LbMotion.runLR(-speedNormal, -speedNormal);
      setLampu(CRGB::Red);
      Leanbot.tone(1000, 140);
      break;
    case 'L':
      LbMotion.runLR(-speedTurn, speedTurn);
      setLampu(CRGB::Yellow);
      break;
    case 'R':
      LbMotion.runLR(speedTurn, -speedTurn);
      setLampu(CRGB::Yellow);
      break;
    default:
      berhentiStandby();
      break;
  }
}

void putar180() {
  autoLineMode = false;
  LbMotion.setZeroOrigin();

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

  // [HOOK OLED] Inisialisasi OLED temanmu di sini
}

void loop() {
  uint32_t now = millis();

  // 1. Proses Perintah Serial (BLE / Wi-Fi)
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    lastCmdTime = now;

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
        break;
      case 'C':
        LbGripper.close();
        break;
      case 'K': // Koneksi BLE/Wi-Fi tersambung
        bleConnected = true;
        break;
      case 'X': // Koneksi BLE/Wi-Fi terputus
        bleConnected = false;
        kurasSerial();
        autoLineMode = false;
        berhentiStandby();
        break;
      case 'V': {
        int16_t v = bacaAngkaSerial();
        if (v >= 200 && v <= 2000) {
          speedNormal = v;
          speedTurn   = (v * 3) / 4;
          if (!autoLineMode && currentDir != 'S') terapkanGerak();
        }
        break;
      }
      case 'A':
        antiCrashMode = (bacaAngkaSerial() == 1);
        if (!antiCrashMode) crashHits = 0;
        else if (currentDir == 'F' && adaHalangan()) berhentiAlert();
        break;
      case 'M':
        autoLineMode = (bacaAngkaSerial() == 1);
        currentDir   = 'S';
        LbMotion.runLR(0, 0);
        if (autoLineMode) setLampu(CRGB::Purple);
        else animasiStandby();
        break;
      case 'H': // Heartbeat keep-alive
        break;
    }
  }

  // 2. Efek Visual & Audio Non-Blocking
  if (!autoLineMode) {
    if (currentDir == 'S' && (now - lastNeonTime >= 20)) {
      lastNeonTime = now;
      animasiStandby();
    } else if (currentDir == 'B' && (now - lastFxTime >= 320)) {
      lastFxTime = now;
      fxToggle   = !fxToggle;
      setLampu(fxToggle ? CRGB::Red : CRGB::Black);
      if (fxToggle) Leanbot.tone(1000, 140);
    } else if ((currentDir == 'L' || currentDir == 'R') && (now - lastFxTime >= 150)) {
      lastFxTime = now;
      fxToggle   = !fxToggle;
      setLampu(fxToggle ? CRGB::Yellow : CRGB::Black);
    }
  }

  // 3. Sensor Ultrasonik & Telemetri Jarak
  if (now - lastSonarTime >= 120) {
    lastSonarTime = now;
    jarakDepanCm  = Leanbot.pingCm();

    if (jarakDepanCm > 0 && jarakDepanCm < JARAK_AMAN_CM) {
      if (crashHits < 5) crashHits++;
    } else {
      crashHits = 0;
    }

    Serial.print('D');
    Serial.println(jarakDepanCm);

    if (!autoLineMode && currentDir == 'F' && adaHalangan()) {
      berhentiAlert();
    }
  }

  // 4. Line Follower / Failsafe Timeout
  if (autoLineMode) {
    jalankanLineFollower();
  } else if (currentDir != 'S' && (now - lastCmdTime > TIMEOUT_SIGNAL_MS)) {
    kurasSerial();
    berhentiStandby();
  }

  // [HOOK OLED] Panggil update frame OLED temanmu di sini (gunakan variabel bleConnected / currentDir)
}
