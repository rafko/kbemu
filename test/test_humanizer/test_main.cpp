#include <unity.h>

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "hid_keys.h"
#include "humanizer.h"
#include "keymap.h"

namespace {

uint32_t g_seed = 0x12345678u;
uint32_t detRand() {
  // xorshift32 – deterministyczny PRNG do testów
  uint32_t x = g_seed;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  g_seed = x;
  return x;
}

}  // namespace

void setUp() { g_seed = 0xC0FFEE42u; }
void tearDown() {}

void test_qwerty_hands_and_rollover() {
  // 'a' (lewa) i 'l' (prawa) – naprzemienne ręce
  TEST_ASSERT_TRUE(human::isAlternatingHands(hk::letter('a'), hk::letter('l')));
  TEST_ASSERT_FALSE(human::isAlternatingHands(hk::letter('a'), hk::letter('s')));
  TEST_ASSERT_FALSE(human::isAlternatingHands(hk::letter('j'), hk::letter('k')));

  KeyStroke ka, kl, kA, kSemi;
  TEST_ASSERT_TRUE(lookupKey('a', ka));
  TEST_ASSERT_TRUE(lookupKey('l', kl));
  TEST_ASSERT_TRUE(lookupKey('A', kA));
  TEST_ASSERT_TRUE(lookupKey(';', kSemi));

  TEST_ASSERT_TRUE(human::canRollover(ka, kl));
  TEST_ASSERT_FALSE(human::canRollover(ka, ka));     // ta sama litera
  TEST_ASSERT_FALSE(human::canRollover(kA, kl));     // modyfikator Shift
  TEST_ASSERT_FALSE(human::canRollover(ka, kSemi));  // interpunkcja
}

void test_hold_ms_lifts_legacy_default_and_varies() {
  human::TimingConfig cfg;
  cfg.holdMs = 10;  // stary domyślny czas 10 ms
  human::TimingState st;
  st.reset();
  KeyStroke ka;
  lookupKey('a', ka);

  uint16_t lo = 65535, hi = 0;
  uint32_t sum = 0;
  for (int i = 0; i < 200; ++i) {
    const uint16_t h = human::computeHoldMs(ka, cfg, st, detRand);
    if (h < lo) lo = h;
    if (h > hi) hi = h;
    sum += h;
  }
  const float avg = static_cast<float>(sum) / 200.0f;
  TEST_ASSERT_GREATER_OR_EQUAL_UINT16(22, lo);
  TEST_ASSERT_GREATER_THAN_FLOAT(45.0f, avg);
  TEST_ASSERT_LESS_THAN_FLOAT(80.0f, avg);
  TEST_ASSERT_GREATER_THAN_UINT16(15, hi - lo);  // wyraźny rozrzut zamiast stałej wartości
}

void test_alternating_hands_faster_than_same_key() {
  human::TimingConfig cfg;
  cfg.charDelayMs = 60;
  cfg.jitterMs = 20;
  cfg.burstPct = 0;  // izolujemy sam efekt ergonomii

  KeyStroke ka, kl;
  lookupKey('a', ka);
  lookupKey('l', kl);

  uint64_t altSum = 0;
  uint64_t sameSum = 0;
  for (int i = 0; i < 300; ++i) {
    human::TimingState s1;
    s1.reset();
    s1.hasPrev = true;
    s1.prevStroke = ka;
    altSum += human::computeCharGapMs('l', kl, 'a', cfg, s1, detRand);

    human::TimingState s2;
    s2.reset();
    s2.hasPrev = true;
    s2.prevStroke = kl;
    sameSum += human::computeCharGapMs('l', kl, 'a', cfg, s2, detRand);
  }
  TEST_ASSERT_TRUE(altSum < sameSum);
}

void test_typo_plan_lossless_invariant() {
  // Symulujemy pisanie realistycznego kodu z dużą szansą literówek i weryfikujemy,
  // że po zastosowaniu TypoPlan (wpisanie seq + Backspace) końcowy bufor == dokładnie wejście!
  const std::string code =
      "def calculateTotal(items, multiplier):\n"
      "    total_sum = 0\n"
      "    for CurrentItem in items:\n"
      "        total_sum += CurrentItem.price * multiplier\n"
      "    return total_sum\n";

  human::TimingConfig cfg;
  cfg.typoPct = 15;  // maksymalna intensywność, żeby uruchomić wszystkie rodzaje błędów
  cfg.jitterPct = 40;
  human::TimingState st;
  st.reset();

  std::string screen;
  uint32_t typoCounts[8] = {};
  bool atLineStart = true;
  char prev = '\n';

  for (size_t i = 0; i < code.size(); ++i) {
    const char ch = code[i];
    const bool wasAtLineStart = atLineStart;
    if (ch == '\n') atLineStart = true;
    else if (ch != ' ' && ch != '\t') atLineStart = false;

    if (!atLineStart) {
      uint32_t la[16];
      size_t n = 0;
      for (size_t j = i; j < code.size() && n < 16; ++j) {
        la[n++] = static_cast<uint8_t>(code[j]);
      }
      const bool firstNonWs = wasAtLineStart && ch != '\n' && ch != ' ' && ch != '\t';
      const bool afterSpace = !wasAtLineStart && prev == ' ';
      const human::TypoPlan tp = human::planTypo(la, n, firstNonWs, afterSpace, cfg, st, detRand);
      if (tp.kind != human::TypoKind::None) {
        typoCounts[static_cast<size_t>(tp.kind)]++;
        // Weryfikacja: brak niebezpiecznych znaków IDE (nawiasy, cudzysłowy, newline)
        for (uint8_t k = 0; k < tp.seqLen; ++k) {
          const char c = tp.seq[k];
          const bool safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                            (c >= '0' && c <= '9') || c == '_' || c == ' ';
          TEST_ASSERT_TRUE(safe);
          screen.push_back(c);
        }
        TEST_ASSERT_LESS_OR_EQUAL_UINT8(screen.size(), tp.backspaceCount);
        for (uint8_t k = 0; k < tp.backspaceCount; ++k) {
          screen.pop_back();
        }
        if (tp.consumedOrig > 0) {
          prev = ch;
          continue;
        }
      }
    }
    screen.push_back(ch);
    prev = ch;
  }

  TEST_ASSERT_EQUAL_STRING(code.c_str(), screen.c_str());
  // Powinno pojawić się co najmniej kilka różnych błędów
  uint32_t totalTypos = 0;
  for (size_t k = 1; k < 8; ++k) totalTypos += typoCounts[k];
  TEST_ASSERT_GREATER_THAN_UINT32(5, totalTypos);
}

void test_smooth_mouse_exact_displacement() {
  const int32_t cases[][2] = {
      {45, -30}, {-80, 55}, {120, 0}, {0, -90}, {3, -2}, {-5000, -5000}, {310, -215}
  };
  for (const auto& tc : cases) {
    const auto steps = human::planSmoothMouseMove(tc[0], tc[1], detRand, true);
    int32_t sumX = 0, sumY = 0;
    for (const auto& s : steps) {
      sumX += s.dx;
      sumY += s.dy;
      TEST_ASSERT_GREATER_OR_EQUAL_UINT16(2, s.delayMs);
    }
    TEST_ASSERT_EQUAL_INT32(tc[0], sumX);
    TEST_ASSERT_EQUAL_INT32(tc[1], sumY);
    if (std::abs(tc[0]) >= 20 && std::abs(tc[0]) < 1000) {
      // Średnie ruchy muszą być rozbite na wiele płynnych kroków (nie teleport w 1 kroku)
      TEST_ASSERT_GREATER_THAN_UINT32(8, static_cast<uint32_t>(steps.size()));
    }
  }
}

void test_idle_mouse_stays_bounded_and_asymmetric() {
  human::MouseDriftState drift;
  drift.reset();
  uint32_t largeMoves = 0;
  for (int i = 0; i < 100; ++i) {
    int32_t dx = 0, dy = 0;
    human::pickIdleMouseTarget(drift, dx, dy, detRand);
    TEST_ASSERT_TRUE(dx != 0 || dy != 0);
    if (std::hypot(static_cast<double>(dx), static_cast<double>(dy)) >= 50.0) ++largeMoves;
    TEST_ASSERT_LESS_OR_EQUAL_INT32(340, std::abs(drift.offsetX));
    TEST_ASSERT_LESS_OR_EQUAL_INT32(220, std::abs(drift.offsetY));
  }
  TEST_ASSERT_GREATER_THAN_UINT32(70, largeMoves);
}

void test_backspace_accelerates_in_middle() {
  human::TimingConfig cfg;
  cfg.charDelayMs = 60;
  uint32_t firstSum = 0, midSum = 0;
  for (int i = 0; i < 100; ++i) {
    firstSum += human::computeBackspaceGapMs(0, 8, cfg, detRand);
    midSum += human::computeBackspaceGapMs(4, 8, cfg, detRand);
  }
  TEST_ASSERT_TRUE(midSum < firstSum);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_qwerty_hands_and_rollover);
  RUN_TEST(test_hold_ms_lifts_legacy_default_and_varies);
  RUN_TEST(test_alternating_hands_faster_than_same_key);
  RUN_TEST(test_typo_plan_lossless_invariant);
  RUN_TEST(test_smooth_mouse_exact_displacement);
  RUN_TEST(test_idle_mouse_stays_bounded_and_asymmetric);
  RUN_TEST(test_backspace_accelerates_in_middle);
  return UNITY_END();
}
