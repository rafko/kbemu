#include "ntp_clock.h"

#include <Arduino.h>

#include <cstdlib>
#include <ctime>

#include "config.h"
#include "net/wifi_mgr.h"

namespace ntpclock {
namespace {

constexpr time_t kMinValidEpoch = 1700000000;  // 2023-11-14
constexpr const char* kWeekdays[7] = {"Nd", "Pn", "Wt", "Sr", "Cz", "Pt", "So"};

bool g_wasConnected = false;

void startSync() {
  configTzTime(cfg::NTP_TZ, cfg::NTP_SERVER1, cfg::NTP_SERVER2, cfg::NTP_SERVER3);
}

}  // namespace

void begin() {
  setenv("TZ", cfg::NTP_TZ, 1);
  tzset();
  startSync();
}

void loop() {
  const bool conn = wifimgr::staConnected();
  if (conn && !g_wasConnected) {
    // Świeże połączenie z WiFi STA – uruchom od razu zapytanie SNTP
    startSync();
    LOG("NTP: synchronizacja czasu (%s)", cfg::NTP_SERVER1);
  }
  g_wasConnected = conn;
}

bool synced() {
  return time(nullptr) >= kMinValidEpoch;
}

LocalTime now() {
  LocalTime out;
  const time_t t = time(nullptr);
  if (t < kMinValidEpoch) return out;
  struct tm lt;
  if (!localtime_r(&t, &lt)) return out;
  out.valid = true;
  snprintf(out.timeStr, sizeof(out.timeStr), "%02d:%02d:%02d", lt.tm_hour, lt.tm_min, lt.tm_sec);
  const char* wd = (lt.tm_wday >= 0 && lt.tm_wday < 7) ? kWeekdays[lt.tm_wday] : "";
  snprintf(out.dateStr, sizeof(out.dateStr), "%s %02d.%02d.%04d",
           wd, lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900);
  return out;
}

}  // namespace ntpclock
