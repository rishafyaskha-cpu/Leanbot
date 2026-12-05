#include <Leanbot.h>

int16_t speedNormal = 1000;
int16_t speedTurn   = 750;
char    currentDir  = 'S';

bool    autoLineMode  = false;
bool    antiCrashMode = true;

const uint16_t TIMEOUT_SIGNAL_MS = 1500;
const uint8_t  JARAK_AMAN_CM     = 15;

uint32_t lastCmdTime   = 0;
uint32_t lastSonarTime = 0;
uint32_t lastFxTime    = 0;
uint32_t lastNeonTime  = 0;
bool     fxToggle      = false;

// Posisi animasi pakai integer skala 0..200 (bebas float agar hemat Flash)
int16_t  scanPos       = 0;
int8_t   scanSpeed     = 7;

uint16_t jarakDepanCm  = 999;
uint8_t  crashHits     = 0;

bool adaHalanganDepan() {
  return (antiCrashMode && crashHits >= 3);
}

void setLampu(CRGB warna) {
  LbRGB.fillColor(warna);
  LbRGB.show();
}

// Kuras semua antrean di buffer Serial saat tombol Stop ditekan
void kurasAntreanSerial() {
  while (Serial.available() > 0) {
    Serial.read();
  }
}

// Efek Standby: 3 lampu tengah sejajar meluncur halus (integer math)
void jalankanRunningNeon() {
  const uint8_t ledTengah[3] = {ledA, ledO, ledD};

  LbRGB.fillColor(CRGB::Black);

  for (uint8_t i = 0; i < 3; i++) {
    int16_t dist = abs(scanPos - (i * 100));

    if (dist < 115) {
      uint16_t lin    = ((115 - dist) * 255UL) / 115;
      uint8_t  factor = (lin * lin) >> 8;

      LbRGB[ledTengah[i]] = CRGB(
        (70UL * factor) >> 8,
        factor,
        factor
      );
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
  jalankanRunningNeon();
}

void berhentiDenganWarna(CRGB warna) {
  currentDir = 'S';
  LbMotion.runLR(0, 0);
  setLampu(warna);
}

void terapkanGerak() {
  if (currentDir == 'F' && adaHalanganDepan()) {
    berhentiDenganWarna(CRGB::Red);
    Leanbot.tone(1800, 120);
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
    case 'S':
      LbMotion.runLR(0, 0);
      jalankanRunningNeon();
      break;
  }
}

// Putar 180 derajat presisi (deg < 168) yang tetap bisa dipotong tombol Stop ('S')
void putar180() {
  autoLineMode = false;
  LbMotion.setZeroOrigin();

  // 1. Putar cepat di awal, lalu pelankan saat mendekati 180 derajat (deselerasi)
  int16_t deg = 0;
  while (deg < 168) { // Berhenti 4 derajat lebih awal untuk kompensasi momentum
    deg = abs(LbMotion.getRotationDeg());
    int16_t spd = (deg < 168) ? 1500 : 450;
    LbMotion.runLR(spd, -spd);

    setLampu(((millis() / 90) % 2) ? CRGB::Yellow : CRGB::Black);
    delay(10);
  }

  // 2. Rem aktif (hentakan balik singkat) biar langsung berhenti tanpa bablas
  LbMotion.runLR(-300, 300);
  delay(25);

  berhentiStandby();
}

void jalankanLineFollower() {
  if (adaHalanganDepan()) {
    LbMotion.runLR(0, 0);
    setLampu(CRGB::Red);
    return;
  }

  uint8_t lineVal   = LbIRLine.read();
  int16_t baseSpeed = (speedNormal * 7) / 10;

  switch (lineVal) {
    case 0b0110:
      LbMotion.runLR(baseSpeed, baseSpeed);
      break;
    case 0b0100:
    case 0b1100:
      LbMotion.runLR((baseSpeed * 3) / 10, baseSpeed);
      break;
    case 0b1000:
      LbMotion.runLR(-(baseSpeed * 4) / 10, baseSpeed);
      break;
    case 0b0010:
    case 0b0011:
      LbMotion.runLR(baseSpeed, (baseSpeed * 3) / 10);
      break;
    case 0b0001:
      LbMotion.runLR(baseSpeed, -(baseSpeed * 4) / 10);
      break;
    case 0b1111:
      LbMotion.runLR(0, 0);
      break;
    default:
      LbMotion.runLR((baseSpeed * 4) / 10, (baseSpeed * 4) / 10);
      break;
  }
}

int16_t bacaAngkaSerial() {
  int16_t val = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < 15) {
    if (Serial.available() > 0) {
      char c = Serial.peek();
      if (c >= '0' && c <= '9') {
        val = (val * 10) + (Serial.read() - '0');
        t0 = millis();
      } else {
        if (c == '\n' || c == '\r') Serial.read();
        break;
      }
    }
  }
  return val;
}

void setup() {
  Leanbot.begin();
  LbGripper.open();
  kurasAntreanSerial();
  jalankanRunningNeon();
}

void loop() {
  uint32_t now = millis();

  // 1. Baca perintah Web Bluetooth
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    lastCmdTime = now;

    if (cmd == 'V') {
      int16_t newSpeed = bacaAngkaSerial();
      if (newSpeed >= 200 && newSpeed <= 2000) {
        speedNormal = newSpeed;
        speedTurn   = (newSpeed * 3) / 4;
        if (!autoLineMode && currentDir != 'S') terapkanGerak();
      }
      return;
    }

    if (cmd == 'A') {
      antiCrashMode = (bacaAngkaSerial() == 1);
      if (!antiCrashMode) crashHits = 0;
      if (antiCrashMode && currentDir == 'F' && adaHalanganDepan()) {
        berhentiDenganWarna(CRGB::Red);
      }
      return;
    }

    if (cmd == 'M') {
      autoLineMode = (bacaAngkaSerial() == 1);
      currentDir   = 'S';
      LbMotion.runLR(0, 0);
      if (autoLineMode) setLampu(CRGB::Purple);
      else jalankanRunningNeon();
      return;
    }

    if (cmd == 'H') return;

    switch (cmd) {
      case 'S':
        kurasAntreanSerial(); // Tombol Stop langsung bersihkan semua sisa antrean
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
    }
  }

  // 2. Animasi Lampu & Suara Truk Mundur
  if (!autoLineMode) {
    if (currentDir == 'S' && (now - lastNeonTime >= 20)) {
      lastNeonTime = now;
      jalankanRunningNeon();
    } else if (currentDir == 'B' && (now - lastFxTime >= 320)) {
      lastFxTime = now;
      fxToggle   = !fxToggle;
      if (fxToggle) {
        setLampu(CRGB::Red);
        Leanbot.tone(1000, 140);
      } else {
        setLampu(CRGB::Black);
      }
    } else if ((currentDir == 'L' || currentDir == 'R') && (now - lastFxTime >= 150)) {
      lastFxTime = now;
      fxToggle   = !fxToggle;
      setLampu(fxToggle ? CRGB::Yellow : CRGB::Black);
    }
  }

  // 3. Pembacaan Ultrasonik & Telemetri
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

    if (!autoLineMode && currentDir == 'F' && adaHalanganDepan()) {
      berhentiDenganWarna(CRGB::Red);
      Leanbot.tone(1800, 120);
    }
  }

  // 4. Line Follower / Failsafe Timeout
  if (autoLineMode) {
    jalankanLineFollower();
  } else if (currentDir != 'S' && (now - lastCmdTime > TIMEOUT_SIGNAL_MS)) {
    kurasAntreanSerial();
    berhentiStandby();
  }
}
