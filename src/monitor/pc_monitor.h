#pragma once
// Monitor PC: odbiór telemetrii z komputera (USB CDC i HTTP POST /api/monitor)
// oraz przełączanie trybu ekranu (Auto / KB-Emu / Monitor) i kart dashboardu.
#include <Arduino.h>

#include <cstdint>

namespace pcmon {

constexpr uint8_t kPageCount = 5;
constexpr uint8_t kMaxMailItems = 4;
constexpr uint8_t kAlertQueueMax = 8;
constexpr uint32_t kMailAlertDurationMs = 10000;
constexpr size_t kHistoryLen = 60;
constexpr uint32_t kStaleMs = 10000;  // brak danych przez 10 s -> offline

enum class DisplayMode : uint8_t {
  Auto = 0,     // pokazuje Monitor gdy są świeże dane i KB-Emu jest Idle
  KbEmu = 1,    // zawsze ekran KB-Emu
  Monitor = 2,  // zawsze Monitor (poza aktywnym pisaniem); bez PC -> Zegar + Temp
  Clock = 3,    // zawsze Zegar + Temp z DS18B20 (niezależnie od PC)
};

struct MailItem {
  char from[36] = "";
  char subj[96] = "";
};

struct MailAlertView {
  bool active = false;
  char from[36] = "";
  char subj[96] = "";
  uint8_t remaining = 0;  // liczba maili w kolejce (łącznie z aktualnym)
  uint32_t timeLeftMs = 0;
};

struct Telemetry {
  bool valid = false;
  uint32_t lastRxMs = 0;

  char host[24] = "";
  char timeStr[12] = "";   // np. "19:35:04"
  char dateStr[16] = "";   // np. "Pt 04.12"

  int16_t cpu = -1;        // % (0..100, -1 = brak)
  int16_t cpuTemp = -1;    // °C
  int16_t cpuW = -1;       // W
  int16_t cpuClk = -1;     // MHz

  int16_t gpu = -1;        // %
  int16_t gpuTemp = -1;    // °C
  int16_t gpuW = -1;       // W
  int32_t vramUsed = -1;   // MB
  int32_t vramTotal = -1;  // MB

  int16_t ram = -1;        // %
  float ramUsedGb = -1.0f;
  float ramTotalGb = -1.0f;

  float netDownMb = -1.0f;  // MB/s
  float netUpMb = -1.0f;    // MB/s

  int16_t disk = -1;       // % zajętości
  int32_t diskFreeGb = -1; // GB wolne
  int16_t diskTemp = -1;   // °C (NVMe/SSD)

  int16_t fanRpm = -1;     // RPM
  int16_t bat = -1;        // % baterii (-1 = brak / desktop)
  bool charging = false;

  char media[64] = "";     // Now Playing (np. Spotify)
  char app[32] = "";       // aktywne okno lub tytuł
  char msg[64] = "";       // własna wiadomość (np. przez POST API)
  int16_t mail = -1;       // nieprzeczytane maile (Thunderbird / NTFNTF, -1 = brak)
  uint8_t mailItemCount = 0;
  MailItem mailItems[kMaxMailItems];
};

struct History {
  uint8_t cpu[kHistoryLen] = {};
  uint8_t gpu[kHistoryLen] = {};
  size_t count = 0;  // liczba wpisanych próbek (0..kHistoryLen)
  size_t head = 0;   // indeks kolejnego zapisu
};

// Rejestracja USB CDC (w env:prod przed USB.begin(); w env:dev używa Serial).
void beginUsb();

// Odczyt linii JSON z portu USB CDC (wywoływać w loop()).
void loop();

// Parsuje JSON (z USB CDC lub HTTP POST /api/monitor). Zwraca true gdy poprawny.
bool ingestJson(const char* json, size_t len);
inline bool ingestJson(const String& s) { return ingestJson(s.c_str(), s.length()); }

// Migawki danych (bezpieczne wątkowo).
Telemetry snapshot();
History history();

// Czy dane są świeże (< kStaleMs).
bool online();
uint32_t lastRxAgeMs();

// Tryb ekranu i aktywna strona (0..kPageCount-1).
DisplayMode mode();
void setMode(DisplayMode m);
uint8_t page();
void setPage(uint8_t p);
void nextPage();

// Czy w tej chwili ekran powinien pokazywać dashboard PC (przy założeniu KB-Emu Idle).
bool shouldShowMonitor();
// Czy w tej chwili ekran powinien pokazywać tryb Zegar + DS18B20 (przy założeniu KB-Emu Idle).
bool shouldShowClock();

// Powiadomienia o nieprzeczytanych mailach na pozostałych ekranach (false = tryb gry / DND).
bool mailAlertEnabled();
void setMailAlertEnabled(bool enabled);

// Kolejka pełnoekranowych powiadomień o nowych mailach (po 10 s każde).
MailAlertView activeMailAlert();
bool dismissMailAlert();  // usuwa bieżące powiadomienie z kolejki (BOOT krótko)

const char* modeId(DisplayMode m);
bool parseMode(const char* id, DisplayMode& out);
const char* pageName(uint8_t p);

}  // namespace pcmon
