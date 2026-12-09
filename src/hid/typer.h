#pragma once
// Silnik pisania: osobne zadanie FreeRTOS sterowane kolejką poleceń.
// Wszystkie funkcje są bezpieczne do wołania z dowolnego zadania (loop, WWW, przycisk).
#include <stdint.h>

#include <memory>
#include <string>

#include "text_source.h"

namespace typer {

enum class RepeatMode : uint8_t { Once, Count, Infinite, Duration };

struct Settings {
  uint16_t charDelayMs;
  uint16_t jitterMs;
  uint16_t holdMs;
  uint16_t enterDelayMs;
  uint32_t startDelayMs;
  bool tildeDeadKey;
  bool macros;  // {ENTER}, {DELAY 500}, {MOUSE 10 0}... (wyłączone = tekst dosłownie)
  // Powtarzanie całego tekstu
  RepeatMode repeatMode;
  uint16_t repeatCount;      // dla Count
  uint32_t repeatDurationS;  // dla Duration: jak długo pisać (czas pauzy się nie liczy)
  uint32_t repeatGapMs;      // przerwa między powtórzeniami
  // Tryb człowieka w locie i konwersja wcięć
  bool humanize;
  uint8_t humanTypoPct;      // 0..15 % szans na literówkę + Backspace
  uint8_t humanPausePct;     // 0..100 % szans na dłuższy przestój na końcu linii/bloku
  uint8_t humanJitterPct;    // 0..80 % losowość +/- dla przestojów i przerw
  uint8_t humanBurstPct;     // 0..100 % siła falowania tempa (bursts) i mikro-pauz kontekstowych
  bool humanRollover;        // 2-key rollover (lekkie nachodzenie klawiszy) i płynny Shift
  bool humanMouse;           // płynne ruchy myszą (krzywa Béziera) i scroll podczas przestojów
  uint8_t spacesToTab;       // 0 = wył., 2 lub 4 = zamień wiodące spacje na Tab
  bool resetIndent;          // po Enter zeruj auto-wcięcie IDE (0 + 2x Home + Shift+End + Bksp)
};

enum class State : uint8_t { Idle, Countdown, Typing, Paused };

struct Status {
  State state;
  uint32_t position;     // bajty przeczytane ze źródła
  uint32_t total;        // rozmiar źródła
  uint32_t typed;        // wysłane znaki
  uint32_t skipped;      // znaki bez mapowania (pominięte)
  uint32_t countdownMs;  // pozostały czas odliczania
  char source[40];       // nazwa źródła (plik / "WWW" / "test")
  uint32_t pass;         // bieżące przejście tekstu (od 1)
  uint32_t passes;       // ile przejść łącznie; 0 = bez limitu (bez końca / czas)
  uint32_t timeLeftMs;   // tryb "przez czas": pozostały czas
};

void begin();

// false, jeśli coś jest już w toku (źródło zostaje wtedy zwolnione).
bool start(std::unique_ptr<TextSource> src);
void pause();
void resume();
void togglePause();
void stop();

Settings settings();
void setSettings(const Settings& s);  // działa także w trakcie pisania

Status status();
const char* stateName(State s);
const char* repeatModeId(RepeatMode m);              // "once" / "count" / "infinite" / "duration"
bool parseRepeatMode(const char* id, RepeatMode& out);
uint8_t progressPercent(const Status& s);

// Diagnostyka: znaki ostatniego tekstu (max 128) i wysłane dla nich raporty HID.
std::string traceText();

}  // namespace typer
