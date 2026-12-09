#pragma once
// Silnik humanizacji pisania i ruchu myszy (układ QWERTY, rytm IDE, fizyka HID).
// Czysty C++ (bez Arduino), testowany w env:native.
#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "keymap.h"

namespace human {

using RandFn = uint32_t (*)();

enum class Hand : uint8_t { Left, Right, Thumb, Unknown };

struct KeyInfo {
  Hand hand = Hand::Unknown;
  uint8_t finger = 0;  // 0..3 lewa (mały..wskaz.), 4 kciuk, 5..8 prawa (wskaz..mały)
  uint8_t row = 2;     // 0 cyfry, 1 QWERTY, 2 home, 3 dolny
  bool isSymbolOrNum = false;
};

struct TimingConfig {
  uint16_t charDelayMs = 55;
  uint16_t jitterMs = 25;
  uint16_t holdMs = 65;
  uint16_t enterDelayMs = 140;
  uint8_t typoPct = 3;      // 0..15 %
  uint8_t pausePct = 35;    // 0..100 %
  uint8_t jitterPct = 45;   // 0..80 %
  uint8_t burstPct = 40;    // 0..100 % siła falowania tempa i mikro-pauz
  bool rollover = true;     // 2-key rollover + płynny Shift
};

struct TimingState {
  float flowMul = 1.0f;
  uint16_t burstCharsLeft = 0;
  uint32_t prevCp = '\n';
  KeyStroke prevStroke{};
  bool hasPrev = false;
  uint16_t wordLen = 0;
  uint16_t lineLen = 0;
  uint16_t prevIndent = 0;
  uint16_t curIndent = 0;
  bool prevLineBlank = false;
  uint32_t charsSinceMicroPause = 0;
  uint8_t typoCooldown = 0;

  void reset();
};

struct RolloverPlan {
  bool overlap = false;
  uint16_t preOverlapMs = 0;  // czas samego 1. klawisza przed wciśnięciem 2.
  uint16_t overlapMs = 0;     // czas wspólnego przytrzymania obu klawiszy
};

enum class TypoKind : uint8_t {
  None,
  NeighborImmediate,
  NeighborDelayed,
  Transposition,
  DoubleTap,
  ShiftSlip,
  WordFalstart,
  LineFalstart,
};

struct TypoPlan {
  TypoKind kind = TypoKind::None;
  char seq[16] = {};
  uint8_t seqLen = 0;
  uint8_t backspaceCount = 0;
  uint8_t consumedOrig = 0;     // ile znaków wejścia zostało poprawnie na ekranie po poprawce
  uint16_t noticePauseMs = 0;   // pauza przed zauważeniem błędu
  uint16_t postErasePauseMs = 0;
};

struct MouseStep {
  int8_t dx = 0;
  int8_t dy = 0;
  uint16_t delayMs = 10;
};

struct MouseDriftState {
  int32_t offsetX = 0;
  int32_t offsetY = 0;
  void reset() {
    offsetX = 0;
    offsetY = 0;
  }
};

// Ergonomia klawisza QWERTY (wg kodu HID ze strony 0x07).
KeyInfo keyInfo(uint8_t hidKey);
char qwertyNeighbor(char c, RandFn rng);
bool isAlternatingHands(uint8_t k1, uint8_t k2);
bool canRollover(const KeyStroke& a, const KeyStroke& b);

// Czas wciśnięcia (dwell) i modyfikatorów.
uint16_t computeHoldMs(const KeyStroke& k, const TimingConfig& cfg, const TimingState& st, RandFn rng);
uint16_t computeModLeadMs(const TimingConfig& cfg, RandFn rng);
uint16_t computeModTailMs(const TimingConfig& cfg, RandFn rng);

// Czas przerwy po znaku (flight time) z aktualizacją stanu przepływu (flow/bursts/digrafy/IDE).
uint32_t computeCharGapMs(uint32_t cp, const KeyStroke& k, uint32_t nextCp,
                          const TimingConfig& cfg, TimingState& st, RandFn rng);

// Plan 2-key rollover dla pary zwykłych liter.
RolloverPlan computeRolloverPlan(const KeyStroke& cur, const KeyStroke& next,
                                 uint32_t gapMs, uint16_t curHoldMs,
                                 const TimingConfig& cfg, const TimingState& st, RandFn rng);

// Przyspieszający rytm serii Backspace (0..totalSteps-1).
uint16_t computeBackspaceGapMs(uint16_t stepIndex, uint16_t totalSteps,
                               const TimingConfig& cfg, RandFn rng);

// Losowa pauza z jitterem (dla opóźnień myślowych).
uint32_t applyJitter(uint32_t baseMs, uint8_t jitterPct, RandFn rng);

// Pauza po zakończeniu linii / bloku w IDE (0 = brak dłuższej pauzy).
uint32_t computeLinePauseMs(bool blankLine, bool endedBlock, bool indentChanged,
                            uint16_t lineLen, const TimingConfig& cfg, RandFn rng);

// Plan naturalnego błędu na podstawie podglądu kolejnych znaków (lookahead ASCII).
TypoPlan planTypo(const uint32_t* lookahead, size_t count,
                  bool firstNonWsOnLine, bool afterSpace,
                  const TimingConfig& cfg, TimingState& st, RandFn rng);

// Płynny ruch myszą po krzywej Béziera (suma dx/dy == dokładny cel).
std::vector<MouseStep> planSmoothMouseMove(int32_t dx, int32_t dy, RandFn rng, bool withOvershoot = true);

// Wybór kolejnego celu myszy podczas pauzy w IDE (bez symetrycznego teleportu, w miękkich granicach).
void pickIdleMouseTarget(MouseDriftState& drift, int32_t& outDx, int32_t& outDy, RandFn rng);

// Nieregularne opóźnienia między pojedynczymi tikami scrolla.
std::vector<uint16_t> planScrollDelays(uint8_t ticks, RandFn rng);

}  // namespace human
