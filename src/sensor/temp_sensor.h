#pragma once
// Nieblokująca obsługa czujnika temperatury DS18B20 (1-Wire) na pinie pins::DS18B20_DATA.
#include <cstdint>

namespace tempsensor {

struct Reading {
  bool present = false;       // czy czujnik odpowiedział na impuls reset 1-Wire
  bool valid = false;         // czy mamy poprawny odczyt (CRC OK)
  bool lineStuckLow = false;  // linia DATA cały czas w stanie niskim (zwarcie / zamienione piny)
  float tempC = 0.0f;         // ostatnia temperatura w °C
  uint32_t lastOkMs = 0;      // millis() ostatniego poprawnego odczytu
};

void begin(int pin);
void loop();
void requestNow();  // wymusza odczyt przy najbliższym wywołaniu loop()

Reading reading();

}  // namespace tempsensor
