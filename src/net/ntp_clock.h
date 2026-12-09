#pragma once
// Zegar lokalny ESP32 synchronizowany przez NTP po WiFi (strefa czasowa PL z config.h).
#include <cstdint>

namespace ntpclock {

struct LocalTime {
  bool valid = false;
  char timeStr[12] = "";   // "HH:MM:SS"
  char dateStr[20] = "";   // "Sr 09.12.2026"
};

void begin();
void loop();  // po połączeniu WiFi STA wymusza szybką synchronizację NTP

bool synced();
LocalTime now();

}  // namespace ntpclock
