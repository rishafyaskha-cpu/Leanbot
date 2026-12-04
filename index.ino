#include <Leanbot.h>

int speedNormal = 1000;
int speedTurn   = 750;
char currentDir = 'S';

bool autoLineMode  = false;
bool antiCrashMode = true;

const unsigned long DURASI_360_MS = 1450;
const unsigned int JARAK_AMAN_CM  = 15; // Berhenti jika halangan < 15 cm

unsigned long lastCmdTime   = 0;
unsigned long lastSonarTime = 0;
unsigned int jarakDepanCm   = 999;

bool adaHalanganDepan() {
  return (antiCrashMode && jarakDepanCm > 0 && jarakDepanCm < JARAK_AMAN_CM);
}

void terapkanGerak() {
  // Cek langsung pembacaan ultrasonik terbaru sebelum maju
  if (currentDir == 'F') {
    jarakDepanCm = Leanbot.pingCm();
    if (adaHalanganDepan()) {
      currentDir = 'S';
      LbMotion.runLR(0, 0);
      LbRGB.fillColor(CRGB::Red);
      LbRGB.show();
      return;
    }
  }

  switch (currentDir) {
    case 'F':
      LbMotion.runLR(speedNormal, speedNormal);
      LbRGB.fillColor(CRGB::Blue);
      break;
    case 'B':
      LbMotion.runLR(-speedNormal, -speedNormal);
      LbRGB.fillColor(CRGB::Yellow);
      break;
    case 'L':
      LbMotion.runLR(-speedTurn, speedTurn);
      LbRGB.fillColor(CRGB::Cyan);
      break;
    case 'R':
      LbMotion.runLR(speedTurn, -speedTurn);
      LbRGB.fillColor(CRGB::Cyan);
      break;
    case 'S':
      LbMotion.runLR(0, 0);
      LbRGB.fillColor(CRGB::Green);
      break;
  }
  LbRGB.show();
}

void putar360() {
  autoLineMode = false;
  LbRGB.fillColor(CRGB::White);
  LbRGB.show();
  LbMotion.runLR(900, -900);
  delay(DURASI_360_MS);
  currentDir = 'S';
  terapkanGerak();
}

void jalankanLineFollower() {
  // Jika Anti-Tabrak ON dan ada objek di garis, tahan robot
  if (adaHalanganDepan()) {
    LbMotion.runLR(0, 0);
    LbRGB.fillColor(CRGB::Red);
    LbRGB.show();
    return;
  }

  byte lineVal = LbIRLine.read();
  int baseSpeed = speedNormal * 0.7;

  switch (lineVal) {
    case 0b0110:
      LbMotion.runLR(baseSpeed, baseSpeed);
      break;
    case 0b0100:
    case 0b1100:
      LbMotion.runLR(baseSpeed * 0.3, baseSpeed);
      break;
    case 0b1000:
      LbMotion.runLR(-baseSpeed * 0.4, baseSpeed);
      break;
    case 0b0010:
    case 0b0011:
      LbMotion.runLR(baseSpeed, baseSpeed * 0.3);
      break;
    case 0b0001:
      LbMotion.runLR(baseSpeed, -baseSpeed * 0.4);
      break;
    case 0b1111:
      LbMotion.runLR(0, 0);
      break;
    default:
      LbMotion.runLR(baseSpeed * 0.4, baseSpeed * 0.4);
      break;
  }
}

void setup() {
  Leanbot.begin();
  LbGripper.open();
  LbRGB.fillColor(CRGB::Green);
  LbRGB.show();
}

void loop() {
  unsigned long now = millis();

  // 1. Baca perintah masuk dari Web Controller (BLE)
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    lastCmdTime = now;

    // Ubah kecepatan custom: "V1200\n"
    if (cmd == 'V') {
      int newSpeed = Serial.parseInt();
      if (newSpeed >= 200 && newSpeed <= 2000) {
        speedNormal = newSpeed;
        speedTurn   = (newSpeed * 3) / 4;
        if (!autoLineMode && currentDir != 'S') terapkanGerak();
      }
      return;
    }

    // Toggle Anti-Tabrak: "A1\n" (ON) / "A0\n" (OFF)
    if (cmd == 'A') {
      int ac = Serial.parseInt();
      antiCrashMode = (ac == 1);
      // Jika baru dinyalakan saat sedang maju & ada halangan, langsung rem
      if (antiCrashMode && currentDir == 'F' && adaHalanganDepan()) {
        currentDir = 'S';
        LbMotion.runLR(0, 0);
        LbRGB.fillColor(CRGB::Red);
        LbRGB.show();
      }
      return;
    }

    // Toggle Mode Line Follower: "M1\n" (ON) / "M0\n" (OFF)
    if (cmd == 'M') {
      int mode = Serial.parseInt();
      autoLineMode = (mode == 1);
      currentDir = 'S';
      LbMotion.runLR(0, 0);
      LbRGB.fillColor(autoLineMode ? CRGB::Purple : CRGB::Green);
      LbRGB.show();
      return;
    }

    // Heartbeat ('H')
    if (cmd == 'H') {
      return;
    }

    switch (cmd) {
      case 'F':
      case 'B':
      case 'L':
      case 'R':
      case 'S':
        autoLineMode = false;
        currentDir = cmd;
        terapkanGerak();
        break;

      case 'T':
        putar360();
        break;

      case 'O':
        LbGripper.open();
        LbRGB.fillColor(CRGB::Magenta);
        LbRGB.show();
        break;

      case 'C':
        LbGripper.close();
        LbRGB.fillColor(CRGB::Orange);
        LbRGB.show();
        break;
    }
  }

  // 2. Cek sensor ultrasonik setiap 80 ms & kirim telemetri ke Top Bar UI
  if (now - lastSonarTime >= 80) {
    lastSonarTime = now;
    jarakDepanCm = Leanbot.pingCm();

    Serial.print('D');
    Serial.println(jarakDepanCm);

    // Pengereman otomatis real-time saat melaju maju mendekati objek (< 15 cm)
    if (!autoLineMode && currentDir == 'F' && adaHalanganDepan()) {
      currentDir = 'S';
      LbMotion.runLR(0, 0);
      LbRGB.fillColor(CRGB::Red);
      LbRGB.show();
    }
  }

  // 3. Jalankan Line Follower jika aktif
  if (autoLineMode) {
    jalankanLineFollower();
  }
  // 4. Failsafe Auto-Stop jika sinyal BLE terputus (> 700 ms tanpa heartbeat)
  else if (currentDir != 'S' && (now - lastCmdTime > 700)) {
    currentDir = 'S';
    LbMotion.runLR(0, 0);
    LbRGB.fillColor(CRGB::Red);
    LbRGB.show();
  }
}
