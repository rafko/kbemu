#include "pc_monitor.h"

#include <ArduinoJson.h>

#include <cstring>
#include <mutex>

#include "config.h"

#if !ARDUINO_USB_CDC_ON_BOOT
#include <USBCDC.h>
#endif

namespace pcmon {
namespace {

std::mutex g_mx;
Telemetry g_tel;
History g_hist;
DisplayMode g_mode = DisplayMode::Auto;
uint8_t g_page = 0;
bool g_mailAlert = true;

// Kolejka FIFO pełnoekranowych powiadomień o nowych mailach
MailItem g_alertQ[kAlertQueueMax];
uint8_t g_alertHead = 0;
uint8_t g_alertCount = 0;
uint32_t g_alertShownAtMs = 0;
uint32_t g_lastAlertId = 0;
uint32_t g_lastAlertRxMs = 0;

void advanceAlertsLocked(uint32_t now) {
  while (g_alertCount > 0 && (now - g_alertShownAtMs) >= kMailAlertDurationMs) {
    g_alertHead = (g_alertHead + 1) % kAlertQueueMax;
    --g_alertCount;
    g_alertShownAtMs += kMailAlertDurationMs;
  }
}

#if !ARDUINO_USB_CDC_ON_BOOT
USBCDC g_usbSerial;
#endif

// Kopiuje tekst z UTF-8 i zamienia polskie znaki na ASCII dla wbudowanej czcionki LCD.
void copyAscii(char* dst, size_t dstSize, const char* src) {
  if (!dstSize) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  size_t out = 0;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(src);
  while (*p && out + 1 < dstSize) {
    const uint8_t c = *p++;
    if (c < 0x80) {
      dst[out++] = (c >= 0x20 && c < 0x7F) ? static_cast<char>(c) : ' ';
      continue;
    }
    // 2-bajtowe UTF-8 (polskie litery)
    if ((c & 0xE0) == 0xC0 && *p) {
      const uint8_t c2 = *p++;
      const uint16_t cp = static_cast<uint16_t>(((c & 0x1F) << 6) | (c2 & 0x3F));
      char repl = '?';
      switch (cp) {
        case 0x0104: repl = 'A'; break;  // Ą
        case 0x0105: repl = 'a'; break;  // ą
        case 0x0106: repl = 'C'; break;  // Ć
        case 0x0107: repl = 'c'; break;  // ć
        case 0x0118: repl = 'E'; break;  // Ę
        case 0x0119: repl = 'e'; break;  // ę
        case 0x0141: repl = 'L'; break;  // Ł
        case 0x0142: repl = 'l'; break;  // ł
        case 0x0143: repl = 'N'; break;  // Ń
        case 0x0144: repl = 'n'; break;  // ń
        case 0x00D3: repl = 'O'; break;  // Ó
        case 0x00F3: repl = 'o'; break;  // ó
        case 0x015A: repl = 'S'; break;  // Ś
        case 0x015B: repl = 's'; break;  // ś
        case 0x0179: repl = 'Z'; break;  // Ź
        case 0x017A: repl = 'z'; break;  // ź
        case 0x017B: repl = 'Z'; break;  // Ż
        case 0x017C: repl = 'z'; break;  // ż
        case 0x00B0: repl = ' '; break;  // °
        default: repl = '?'; break;
      }
      dst[out++] = repl;
    } else if ((c & 0xF0) == 0xE0 && p[0] && p[1]) {
      // 3-bajtowe UTF-8 (np. półpauza, cudzysłowy)
      const uint16_t cp =
          static_cast<uint16_t>(((c & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F));
      p += 2;
      if (cp == 0x2013 || cp == 0x2014) dst[out++] = '-';
      else if (cp == 0x2018 || cp == 0x2019) dst[out++] = '\'';
      else if (cp == 0x201C || cp == 0x201D || cp == 0x201E) dst[out++] = '"';
      else if (cp == 0x2026) dst[out++] = '.';
    } else if ((c & 0xF8) == 0xF0 && p[0] && p[1] && p[2]) {
      p += 3;  // emoji itp. – pomiń
    }
  }
  dst[out] = '\0';
}

int16_t clampPct(int v) {
  if (v < 0) return 0;
  if (v > 100) return 100;
  return static_cast<int16_t>(v);
}

#if !ARDUINO_USB_CDC_ON_BOOT
void pollUsbCdc() {
  static String line;
  while (g_usbSerial.available()) {
    const char c = static_cast<char>(g_usbSerial.read());
    if (c == '\r') continue;
    if (c == '\n') {
      line.trim();
      if (line == "?" || line == "PING") {
        g_usbSerial.println("{\"kbemu\":\"monitor\",\"ver\":1}");
      } else if (line.startsWith("{")) {
        ingestJson(line);
      }
      line = "";
    } else if (line.length() < 2048) {
      line += c;
    }
  }
}
#endif

}  // namespace

void beginUsb() {
#if !ARDUINO_USB_CDC_ON_BOOT
  g_usbSerial.begin();
#endif
}

void loop() {
#if !ARDUINO_USB_CDC_ON_BOOT
  pollUsbCdc();
#endif
}

bool ingestJson(const char* json, size_t len) {
  if (!json || len == 0 || len > 2048) return false;
  JsonDocument d;
  if (deserializeJson(d, json, len) != DeserializationError::Ok) return false;
  if (!d.is<JsonObject>()) return false;

  std::lock_guard<std::mutex> lk(g_mx);
  g_tel.valid = true;
  g_tel.lastRxMs = millis();

  if (d["host"].is<const char*>()) copyAscii(g_tel.host, sizeof(g_tel.host), d["host"]);
  if (d["time"].is<const char*>()) copyAscii(g_tel.timeStr, sizeof(g_tel.timeStr), d["time"]);
  if (d["date"].is<const char*>()) copyAscii(g_tel.dateStr, sizeof(g_tel.dateStr), d["date"]);

  if (d["cpu"].is<JsonVariant>() && !d["cpu"].isNull()) g_tel.cpu = clampPct(d["cpu"].as<int>());
  if (d["cpuT"].is<JsonVariant>() && !d["cpuT"].isNull()) g_tel.cpuTemp = static_cast<int16_t>(d["cpuT"].as<int>());
  if (d["cpuW"].is<JsonVariant>() && !d["cpuW"].isNull()) g_tel.cpuW = static_cast<int16_t>(d["cpuW"].as<int>());
  if (d["cpuClk"].is<JsonVariant>() && !d["cpuClk"].isNull()) g_tel.cpuClk = static_cast<int16_t>(d["cpuClk"].as<int>());

  if (d["gpu"].is<JsonVariant>() && !d["gpu"].isNull()) g_tel.gpu = clampPct(d["gpu"].as<int>());
  if (d["gpuT"].is<JsonVariant>() && !d["gpuT"].isNull()) g_tel.gpuTemp = static_cast<int16_t>(d["gpuT"].as<int>());
  if (d["gpuW"].is<JsonVariant>() && !d["gpuW"].isNull()) g_tel.gpuW = static_cast<int16_t>(d["gpuW"].as<int>());
  if (d["vram"].is<JsonVariant>() && !d["vram"].isNull()) g_tel.vramUsed = d["vram"].as<int32_t>();
  if (d["vramT"].is<JsonVariant>() && !d["vramT"].isNull()) g_tel.vramTotal = d["vramT"].as<int32_t>();

  if (d["ram"].is<JsonVariant>() && !d["ram"].isNull()) g_tel.ram = clampPct(d["ram"].as<int>());
  if (d["ramU"].is<JsonVariant>() && !d["ramU"].isNull()) g_tel.ramUsedGb = d["ramU"].as<float>();
  if (d["ramT"].is<JsonVariant>() && !d["ramT"].isNull()) g_tel.ramTotalGb = d["ramT"].as<float>();

  if (d["netD"].is<JsonVariant>() && !d["netD"].isNull()) g_tel.netDownMb = d["netD"].as<float>();
  if (d["netU"].is<JsonVariant>() && !d["netU"].isNull()) g_tel.netUpMb = d["netU"].as<float>();

  if (d["disk"].is<JsonVariant>() && !d["disk"].isNull()) g_tel.disk = clampPct(d["disk"].as<int>());
  if (d["diskF"].is<JsonVariant>() && !d["diskF"].isNull()) g_tel.diskFreeGb = d["diskF"].as<int32_t>();
  if (d["diskT"].is<JsonVariant>() && !d["diskT"].isNull()) g_tel.diskTemp = static_cast<int16_t>(d["diskT"].as<int>());

  if (d["fan"].is<JsonVariant>() && !d["fan"].isNull()) g_tel.fanRpm = static_cast<int16_t>(d["fan"].as<int>());
  if (d["bat"].is<JsonVariant>() && !d["bat"].isNull()) g_tel.bat = static_cast<int16_t>(d["bat"].as<int>());
  if (d["chg"].is<bool>()) g_tel.charging = d["chg"].as<bool>();

  if (d["media"].is<const char*>()) copyAscii(g_tel.media, sizeof(g_tel.media), d["media"]);
  if (d["app"].is<const char*>()) copyAscii(g_tel.app, sizeof(g_tel.app), d["app"]);
  if (d["msg"].is<const char*>()) copyAscii(g_tel.msg, sizeof(g_tel.msg), d["msg"]);
  if (d["mail"].is<JsonVariant>() && !d["mail"].isNull()) {
    const int mv = d["mail"].as<int>();
    g_tel.mail = mv < 0 ? -1 : static_cast<int16_t>(mv > 9999 ? 9999 : mv);
  }
  if (d["mails"].is<JsonArray>()) {
    uint8_t idx = 0;
    for (JsonObject mo : d["mails"].as<JsonArray>()) {
      if (idx >= kMaxMailItems) break;
      copyAscii(g_tel.mailItems[idx].from, sizeof(g_tel.mailItems[idx].from), mo["f"] | "");
      copyAscii(g_tel.mailItems[idx].subj, sizeof(g_tel.mailItems[idx].subj), mo["s"] | "");
      ++idx;
    }
    g_tel.mailItemCount = idx;
  }
  if (d["newMails"].is<JsonArray>()) {
    const uint32_t now = millis();
    advanceAlertsLocked(now);
    for (JsonObject nm : d["newMails"].as<JsonArray>()) {
      const uint32_t id = nm["id"] | 0U;
      if (id == 0) continue;
      // Po restarcie agenta na PC id zaczyna się od 1
      if (id < g_lastAlertId && (now - g_lastAlertRxMs) > 10000UL) {
        g_lastAlertId = 0;
      }
      if (id <= g_lastAlertId) continue;
      g_lastAlertId = id;
      g_lastAlertRxMs = now;
      if (!g_mailAlert) continue;  // tryb DND – ignoruj powiadomienia
      if (g_alertCount < kAlertQueueMax) {
        const uint8_t slot = (g_alertHead + g_alertCount) % kAlertQueueMax;
        copyAscii(g_alertQ[slot].from, sizeof(g_alertQ[slot].from), nm["f"] | "");
        copyAscii(g_alertQ[slot].subj, sizeof(g_alertQ[slot].subj), nm["s"] | "");
        if (g_alertCount == 0) g_alertShownAtMs = now;
        ++g_alertCount;
      }
    }
  }

  // Historia do wykresów (tylko gdy przyszły dane CPU lub GPU)
  if (!d["cpu"].isNull() || !d["gpu"].isNull()) {
    g_hist.cpu[g_hist.head] = g_tel.cpu >= 0 ? static_cast<uint8_t>(g_tel.cpu) : 0;
    g_hist.gpu[g_hist.head] = g_tel.gpu >= 0 ? static_cast<uint8_t>(g_tel.gpu) : 0;
    g_hist.head = (g_hist.head + 1) % kHistoryLen;
    if (g_hist.count < kHistoryLen) ++g_hist.count;
  }
  return true;
}

Telemetry snapshot() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_tel;
}

History history() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_hist;
}

bool online() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_tel.valid && (millis() - g_tel.lastRxMs) < kStaleMs;
}

uint32_t lastRxAgeMs() {
  std::lock_guard<std::mutex> lk(g_mx);
  if (!g_tel.valid) return UINT32_MAX;
  return millis() - g_tel.lastRxMs;
}

DisplayMode mode() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_mode;
}

void setMode(DisplayMode m) {
  std::lock_guard<std::mutex> lk(g_mx);
  g_mode = m;
}

uint8_t page() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_page;
}

void setPage(uint8_t p) {
  std::lock_guard<std::mutex> lk(g_mx);
  g_page = p % kPageCount;
}

void nextPage() {
  std::lock_guard<std::mutex> lk(g_mx);
  g_page = (g_page + 1) % kPageCount;
}

bool shouldShowMonitor() {
  std::lock_guard<std::mutex> lk(g_mx);
  if (g_mode == DisplayMode::KbEmu || g_mode == DisplayMode::Clock) return false;
  if (g_mode == DisplayMode::Monitor) return true;
  // Auto: pokaż monitor, gdy są świeże dane z PC
  return g_tel.valid && (millis() - g_tel.lastRxMs) < kStaleMs;
}

bool shouldShowClock() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_mode == DisplayMode::Clock;
}

bool mailAlertEnabled() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_mailAlert;
}

void setMailAlertEnabled(bool enabled) {
  std::lock_guard<std::mutex> lk(g_mx);
  g_mailAlert = enabled;
  if (!enabled) {
    g_alertCount = 0;
  }
}

MailAlertView activeMailAlert() {
  std::lock_guard<std::mutex> lk(g_mx);
  MailAlertView v;
  if (!g_mailAlert || g_alertCount == 0) return v;
  const uint32_t now = millis();
  advanceAlertsLocked(now);
  if (g_alertCount == 0) return v;
  v.active = true;
  std::strncpy(v.from, g_alertQ[g_alertHead].from, sizeof(v.from) - 1);
  std::strncpy(v.subj, g_alertQ[g_alertHead].subj, sizeof(v.subj) - 1);
  v.remaining = g_alertCount;
  const uint32_t elapsed = now - g_alertShownAtMs;
  v.timeLeftMs = elapsed < kMailAlertDurationMs ? (kMailAlertDurationMs - elapsed) : 0;
  return v;
}

bool dismissMailAlert() {
  std::lock_guard<std::mutex> lk(g_mx);
  const uint32_t now = millis();
  advanceAlertsLocked(now);
  if (g_alertCount == 0) return false;
  g_alertHead = (g_alertHead + 1) % kAlertQueueMax;
  --g_alertCount;
  g_alertShownAtMs = now;
  return true;
}

const char* modeId(DisplayMode m) {
  switch (m) {
    case DisplayMode::Auto: return "auto";
    case DisplayMode::KbEmu: return "kbemu";
    case DisplayMode::Monitor: return "monitor";
    case DisplayMode::Clock: return "clock";
  }
  return "auto";
}

bool parseMode(const char* id, DisplayMode& out) {
  if (!id) return false;
  if (strcmp(id, "auto") == 0) { out = DisplayMode::Auto; return true; }
  if (strcmp(id, "kbemu") == 0) { out = DisplayMode::KbEmu; return true; }
  if (strcmp(id, "monitor") == 0) { out = DisplayMode::Monitor; return true; }
  if (strcmp(id, "clock") == 0) { out = DisplayMode::Clock; return true; }
  return false;
}

const char* pageName(uint8_t p) {
  switch (p % kPageCount) {
    case 0: return "Kokpit";
    case 1: return "Wykresy";
    case 2: return "Temp & IO";
    case 3: return "Zegar & Media";
    case 4: return "Poczta";
  }
  return "Kokpit";
}

}  // namespace pcmon
