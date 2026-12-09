#include <Leanbot.h>

// Kecepatan motor stepper Leanbot (rentang: -2000 s/d +2000)
const int SPEED_MAJU   = 600;
const int SPEED_BELOK  = 450;
const int SPEED_TAJAM  = 350;

// Menyimpan arah belok terakhir: -1 = kiri, 1 = kanan, 0 = lurus
int lastDirection = 0;

void setup() {
  Leanbot.begin();
  Serial.begin(9600);

  // 1. Kalibrasi sensor garis (3 langkah) menggunakan tombol sentuh TB1A
  //    Penting agar sensor akurat membaca garis hitam vs lantai putih di ruanganmu
  LbIRLine.doManualCalibration(TB1A);

  // 2. Tunggu sentuhan TB1A + TB1B bersamaan (hitung mundur 3-2-1) sebelum jalan
  LbMission.begin();
}

void loop() {
  // Baca status 4 sensor garis (0 = putih, 1 = hitam)
  byte line = LbIRLine.read();

  // Tampilkan posisi garis di LED RGB (opsional, membantu debugging)
  LbIRLine.displayOnRGB(CRGB::Blue);

  // Debug di Serial Monitor (bisa dihapus jika sudah lancar)
  LbIRLine.print();

  switch (line) {
    // --- LURUS (sensor tengah di atas garis hitam) ---
    case 0b0110:
    case 0b1111:  // Perempatan / garis start-finish
      LbMotion.runLR(SPEED_MAJU, SPEED_MAJU);
      lastDirection = 0;
      break;

    // --- MELENCENG SEDIKIT KE KANAN -> KOREKSI KE KIRI ---
    case 0b0100:
    case 0b1100:
      LbMotion.runLR(SPEED_BELOK / 3, SPEED_BELOK);
      lastDirection = -1;
      break;

    // --- MELENCENG JAUH KE KANAN -> BELOK TAJAM KE KIRI ---
    case 0b1000:
    case 0b1110:
      LbMotion.runLR(-SPEED_TAJAM, SPEED_TAJAM);
      lastDirection = -1;
      break;

    // --- MELENCENG SEDIKIT KE KIRI -> KOREKSI KE KANAN ---
    case 0b0010:
    case 0b0011:
      LbMotion.runLR(SPEED_BELOK, SPEED_BELOK / 3);
      lastDirection = 1;
      break;

    // --- MELENCENG JAUH KE KIRI -> BELOK TAJAM KE KANAN ---
    case 0b0001:
    case 0b0111:
      LbMotion.runLR(SPEED_TAJAM, -SPEED_TAJAM);
      lastDirection = 1;
      break;

    // --- KELUAR GARIS (semua sensor di putih: 0b0000) ---
    case 0b0000:
      if (lastDirection == -1) {
        LbMotion.runLR(-SPEED_TAJAM, SPEED_TAJAM); // Cari ke kiri
      } else if (lastDirection == 1) {
        LbMotion.runLR(SPEED_TAJAM, -SPEED_TAJAM); // Cari ke kanan
      } else {
        LbMotion.runLR(SPEED_MAJU / 2, SPEED_MAJU / 2); // Pelan maju
      }
      break;

    default:
      LbMotion.runLR(SPEED_MAJU / 2, SPEED_MAJU / 2);
      break;
  }
}
