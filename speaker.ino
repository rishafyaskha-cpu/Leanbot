#include <Leanbot.h>

const uint8_t PIN_SPEAKER = A0;

void setup() {
  Leanbot.begin();
  pinMode(PIN_SPEAKER, OUTPUT);

  // Bunyi test saat nyala (2 nada)
  tone(PIN_SPEAKER, 1000, 150);
  delay(200);
  tone(PIN_SPEAKER, 1500, 200);
}

void loop() {
  // Contoh bunyi klakson mundur atau efek suara lainnya:
  // tone(PIN_SPEAKER, 1000, 140);
}
