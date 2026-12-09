#pragma once
// WiFi: punkt dostępowy (zawsze włączony) + automatyczne łączenie z najsilniejszą
// znaną siecią z listy (roaming między miejscami bez rekonfiguracji).
#include <Arduino.h>

#include <vector>

#include "settings/app_settings.h"

namespace wifimgr {

constexpr const char* kHostname = "keychron-v3-max";  // http://keychron-v3-max.local w sieci domowej

struct ScanResult {
  String ssid;
  int32_t rssi;
  bool open;
  bool known;
};

void begin(const WifiConfig& cfg, const String& hostname = String());
void loop();  // maszyna stanów – woła się z loop(), nie blokuje

// Podmiana listy znanych sieci w locie (np. z WWW). Wymusza ponowny wybór sieci,
// jeśli bieżąca zniknęła z listy.
void setNetworks(const std::vector<StaNetwork>& nets);

void requestScan();                 // skan na żądanie (np. przycisk na stronie)
std::vector<ScanResult> lastScan(); // wyniki ostatniego skanu, od najsilniejszej
uint32_t lastScanAgeMs();           // UINT32_MAX = jeszcze nie było skanu
bool scanning();

String apSsid();
String apIp();
String hostname();      // bieżąca nazwa mDNS / DHCP (bez .local)
String staSsid();       // sieć połączona albo ta, z którą trwa łączenie
bool staConnected();
String staIp();
String staStateText();  // opis po polsku do WWW
size_t networkCount();

}  // namespace wifimgr
