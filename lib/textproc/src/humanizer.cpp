#include "humanizer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "hid_keys.h"

namespace human {
namespace {

int32_t randRange(RandFn rng, int32_t lo, int32_t hi) {
  if (hi <= lo) return lo;
  const uint32_t span = static_cast<uint32_t>(hi - lo) + 1u;
  return lo + static_cast<int32_t>(rng() % span);
}

uint32_t randPct(RandFn rng) { return rng() % 100u; }

float randUnit(RandFn rng) {
  return static_cast<float>(rng() & 0xFFFFu) / 65536.0f;
}

// Przybliżenie rozkładu dzwonowego w [-1, 1] (Irwin-Hall, 4 próbki – szybkie i bez trygonometrii).
float randBell(RandFn rng) {
  const float sum = randUnit(rng) + randUnit(rng) + randUnit(rng) + randUnit(rng);
  return (sum - 2.0f) * 0.5f;  // [-1.0 .. 1.0], skoncentrowane wokół 0
}

// Prawoskośny mnożnik (przybliżenie log-normalne): większość wokół 0.8..1.15, okazjonalny dłuższy ogon.
float randSkewed(RandFn rng, float sigma) {
  float z = randBell(rng) * 2.1f;  // przybliżone N(0, ~0.7)
  if (randPct(rng) < 7) {
    // Długi ogon – naturalne mikro-zawahanie
    z += 0.7f + randUnit(rng) * 1.1f;
  }
  const float v = std::exp(z * sigma);
  return std::max(0.45f, std::min(v, 2.8f));
}

bool isAsciiAlpha(uint32_t cp) {
  return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z');
}

bool isIdentChar(uint32_t cp) {
  return isAsciiAlpha(cp) || (cp >= '0' && cp <= '9') || cp == '_';
}

bool isSafeLineDraftChar(uint32_t cp) {
  return isIdentChar(cp) || cp == ' ';
}

char toLowerAscii(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

char toUpperAscii(char c) {
  return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

bool isWordBoundary(uint32_t cp) {
  return cp == ' ' || cp == '\t' || cp == '\n' || cp == '.' || cp == ',' ||
         cp == ';' || cp == ':' || cp == '(' || cp == ')' || cp == '{' ||
         cp == '}' || cp == '[' || cp == ']' || cp == '=' || cp == '/' ||
         cp == '_' || cp == '-';
}

bool isCodePunctSlow(uint32_t cp) {
  return cp == ',' || cp == ';' || cp == ':';
}

bool isCodeOpenDelim(uint32_t cp) {
  return cp == '.' || cp == '(' || cp == '{' || cp == '[';
}

bool isCodeCloseDelim(uint32_t cp) {
  return cp == ')' || cp == '}' || cp == ']';
}

bool isCodeOperator(uint32_t cp) {
  return cp == '=' || cp == '+' || cp == '-' || cp == '*' || cp == '/' ||
         cp == '<' || cp == '>' || cp == '&' || cp == '|' || cp == '!' ||
         cp == '?' || cp == '%';
}

int8_t clamp127(int32_t v) {
  if (v > 127) return 127;
  if (v < -127) return -127;
  return static_cast<int8_t>(v);
}

// Minimum-jerk easing: s(0)=0, s(1)=1, zerowa prędkość i przyspieszenie na końcach.
float minJerk(float u) {
  const float u2 = u * u;
  const float u3 = u2 * u;
  return u3 * (10.0f + u * (-15.0f + 6.0f * u));
}

void pushDeltaClamped(std::vector<MouseStep>& steps, int32_t dx, int32_t dy, uint16_t delayMs) {
  if (dx == 0 && dy == 0) return;
  while (dx != 0 || dy != 0) {
    const int8_t sx = clamp127(dx);
    const int8_t sy = clamp127(dy);
    steps.push_back({sx, sy, delayMs});
    dx -= sx;
    dy -= sy;
    delayMs = 4;
  }
}

}  // namespace

void TimingState::reset() {
  flowMul = 1.0f;
  burstCharsLeft = 0;
  prevCp = '\n';
  prevStroke = KeyStroke{};
  hasPrev = false;
  wordLen = 0;
  lineLen = 0;
  prevIndent = 0;
  curIndent = 0;
  prevLineBlank = false;
  charsSinceMicroPause = 0;
  typoCooldown = 0;
}

KeyInfo keyInfo(uint8_t k) {
  // Litery a..z (0x04..0x1D)
  if (k >= hk::A && k <= hk::A + 25) {
    static constexpr KeyInfo kLetters[26] = {
        {Hand::Left, 0, 2, false},   // a
        {Hand::Left, 3, 3, false},   // b
        {Hand::Left, 2, 3, false},   // c
        {Hand::Left, 2, 2, false},   // d
        {Hand::Left, 2, 1, false},   // e
        {Hand::Left, 3, 2, false},   // f
        {Hand::Left, 3, 2, false},   // g
        {Hand::Right, 5, 2, false},  // h
        {Hand::Right, 6, 1, false},  // i
        {Hand::Right, 5, 2, false},  // j
        {Hand::Right, 6, 2, false},  // k
        {Hand::Right, 7, 2, false},  // l
        {Hand::Right, 5, 3, false},  // m
        {Hand::Right, 5, 3, false},  // n
        {Hand::Right, 7, 1, false},  // o
        {Hand::Right, 8, 1, false},  // p
        {Hand::Left, 0, 1, false},   // q
        {Hand::Left, 3, 1, false},   // r
        {Hand::Left, 1, 2, false},   // s
        {Hand::Left, 3, 1, false},   // t
        {Hand::Right, 5, 1, false},  // u
        {Hand::Left, 3, 3, false},   // v
        {Hand::Left, 1, 1, false},   // w
        {Hand::Left, 1, 3, false},   // x
        {Hand::Right, 5, 1, false},  // y
        {Hand::Left, 0, 3, false},   // z
    };
    return kLetters[k - hk::A];
  }
  // Rząd cyfr 1..0 (0x1E..0x27)
  if (k >= hk::Num1 && k <= hk::Num0) {
    static constexpr KeyInfo kNums[10] = {
        {Hand::Left, 0, 0, true},   // 1
        {Hand::Left, 1, 0, true},   // 2
        {Hand::Left, 2, 0, true},   // 3
        {Hand::Left, 3, 0, true},   // 4
        {Hand::Left, 3, 0, true},   // 5
        {Hand::Right, 5, 0, true},  // 6
        {Hand::Right, 5, 0, true},  // 7
        {Hand::Right, 6, 0, true},  // 8
        {Hand::Right, 7, 0, true},  // 9
        {Hand::Right, 8, 0, true},  // 0
    };
    return kNums[k - hk::Num1];
  }
  switch (k) {
    case hk::Space:      return {Hand::Thumb, 4, 3, false};
    case hk::Enter:      return {Hand::Right, 8, 2, false};
    case hk::Backspace:  return {Hand::Right, 8, 0, false};
    case hk::Tab:        return {Hand::Left, 0, 1, false};
    case hk::Escape:     return {Hand::Left, 0, 0, false};
    case hk::Grave:      return {Hand::Left, 0, 0, true};
    case hk::Minus:      return {Hand::Right, 8, 0, true};
    case hk::Equal:      return {Hand::Right, 8, 0, true};
    case hk::LBracket:   return {Hand::Right, 8, 1, true};
    case hk::RBracket:   return {Hand::Right, 8, 1, true};
    case hk::Backslash:  return {Hand::Right, 8, 1, true};
    case hk::Semicolon:  return {Hand::Right, 8, 2, true};
    case hk::Apostrophe: return {Hand::Right, 8, 2, true};
    case hk::Comma:      return {Hand::Right, 6, 3, true};
    case hk::Period:     return {Hand::Right, 7, 3, true};
    case hk::Slash:      return {Hand::Right, 8, 3, true};
    default:             return {Hand::Unknown, 0, 2, true};
  }
}

char qwertyNeighbor(char c, RandFn rng) {
  static constexpr const char* kNeighbors[26] = {
      "qwsz", "vghn", "xdfv", "serfcx", "wsdr", "drtgvc", "ftyhbv", "gyujnb", "ujko",
      "huikmn", "jiolm", "kop", "njk", "bhjm", "iklp", "ol", "wa", "edft",
      "awedxz", "rfgy", "yhji", "cfgb", "qase", "zsdc", "tghu", "asx"};
  const bool upper = (c >= 'A' && c <= 'Z');
  const int idx = (upper ? c - 'A' : c - 'a');
  if (idx < 0 || idx >= 26) return c;
  const char* opts = kNeighbors[idx];
  const size_t len = std::strlen(opts);
  const char pick = opts[rng() % len];
  return upper ? toUpperAscii(pick) : pick;
}

bool isAlternatingHands(uint8_t k1, uint8_t k2) {
  const KeyInfo a = keyInfo(k1);
  const KeyInfo b = keyInfo(k2);
  return (a.hand == Hand::Left && b.hand == Hand::Right) ||
         (a.hand == Hand::Right && b.hand == Hand::Left);
}

bool canRollover(const KeyStroke& a, const KeyStroke& b) {
  if (a.deadKey || b.deadKey) return false;
  if (a.mod != 0 || b.mod != 0) return false;
  if (a.key == b.key) return false;
  if (a.key < hk::A || a.key > hk::A + 25) return false;
  if (b.key < hk::A || b.key > hk::A + 25) return false;
  return keyInfo(a.key).finger != keyInfo(b.key).finger;
}

uint16_t computeHoldMs(const KeyStroke& k, const TimingConfig& cfg, const TimingState& st, RandFn rng) {
  // Jeśli użytkownik zostawił historyczne 10 ms, tryb człowieka podnosi bazę dwell do naturalnych ~58 ms.
  const float base = cfg.holdMs <= 20 ? 58.0f : static_cast<float>(cfg.holdMs);
  float mul = 1.0f + randBell(rng) * 0.36f;
  // W szybkich seriach klawisze są trzymane nieco krócej, na wolniejszych nieco dłużej.
  mul *= 0.85f + 0.15f * st.flowMul;
  const bool special = (k.key == hk::Enter || k.key == hk::Backspace || k.key == hk::Escape ||
                        k.key == hk::Tab || k.key == 0x4A || k.key == 0x4D);
  if (k.key == hk::Space) mul *= 1.08f;
  else if (special) mul *= 1.15f;
  else if (k.mod != 0) mul *= 1.06f;

  int32_t ms = static_cast<int32_t>(std::lround(base * mul));
  const int32_t minHold = special ? 28 : 22;
  const int32_t maxHold = std::max<int32_t>(220, static_cast<int32_t>(cfg.holdMs) + 80);
  if (ms < minHold) ms = minHold;
  if (ms > maxHold) ms = maxHold;
  return static_cast<uint16_t>(ms);
}

uint16_t computeModLeadMs(const TimingConfig& cfg, RandFn rng) {
  (void)cfg;
  // Min. 12 ms gwarantuje pewność na Windows/RDP, środek ~26 ms z naturalnym rozrzutem.
  const float ms = 26.0f + randBell(rng) * 18.0f;
  return static_cast<uint16_t>(std::max(12, std::min(55, static_cast<int>(std::lround(ms)))));
}

uint16_t computeModTailMs(const TimingConfig& cfg, RandFn rng) {
  (void)cfg;
  const float ms = 20.0f + randBell(rng) * 14.0f;
  return static_cast<uint16_t>(std::max(8, std::min(42, static_cast<int>(std::lround(ms)))));
}

uint32_t applyJitter(uint32_t baseMs, uint8_t jitterPct, RandFn rng) {
  if (!jitterPct || !baseMs) return baseMs;
  const float span = static_cast<float>(baseMs) * (static_cast<float>(jitterPct) / 100.0f);
  // Lekko prawoskośny rozkład zamiast płaskiego prostokąta
  const float delta = (randBell(rng) * 0.85f + (randUnit(rng) - 0.45f) * 0.35f) * span;
  const int32_t res = static_cast<int32_t>(std::lround(static_cast<float>(baseMs) + delta));
  return res > 50 ? static_cast<uint32_t>(res) : 50u;
}

uint32_t computeCharGapMs(uint32_t cp, const KeyStroke& k, uint32_t nextCp,
                          const TimingConfig& cfg, TimingState& st, RandFn rng) {
  const float burstScale = static_cast<float>(cfg.burstPct) / 100.0f;

  // Aktualizacja falowania tempa (bursts / flow drift) na granicach słów lub co N znaków.
  if (st.burstCharsLeft == 0 || isWordBoundary(cp)) {
    const float target = 1.0f + randBell(rng) * (0.42f * burstScale);
    st.flowMul = 0.62f * st.flowMul + 0.38f * target;
    // Okazjonalny krótki zryw (fast burst) dla serii zwykłych liter lub lekkie zwolnienie na symbolach
    if (burstScale > 0.1f && randPct(rng) < static_cast<uint32_t>(18 + 20 * burstScale)) {
      if (isAsciiAlpha(nextCp) && st.flowMul > 0.88f && randPct(rng) < 60) {
        st.flowMul *= 0.84f;  // płynna seria
        st.burstCharsLeft = static_cast<uint16_t>(randRange(rng, 7, 18));
      } else {
        st.flowMul *= 1.12f;  // krótkie skupienie/zwolnienie
        st.burstCharsLeft = static_cast<uint16_t>(randRange(rng, 4, 10));
      }
    } else {
      st.burstCharsLeft = static_cast<uint16_t>(randRange(rng, 4, 12));
    }
    st.flowMul = std::max(0.68f, std::min(st.flowMul, 1.48f));
  } else {
    --st.burstCharsLeft;
  }

  // Bazowa przerwa z prawoskośnym rozkładem.
  const float baseDelay = std::max<float>(static_cast<float>(cfg.charDelayMs), 12.0f);
  const float jitRatio = baseDelay > 1.0f
      ? std::min(1.0f, static_cast<float>(cfg.jitterMs) / baseDelay)
      : 0.3f;
  const float sigma = 0.18f + 0.22f * jitRatio + 0.14f * (static_cast<float>(cfg.jitterPct) / 80.0f);
  float gap = baseDelay * randSkewed(rng, sigma) * st.flowMul;

  // Ergonomia QWERTY i digrafów.
  const KeyInfo curInfo = keyInfo(k.key);
  if (st.hasPrev) {
    const KeyInfo prevInfo = keyInfo(st.prevStroke.key);
    if (k.key == st.prevStroke.key && k.key != hk::Space) {
      gap *= 1.28f;  // ten sam klawisz (ll, ss, ==, ::)
    } else if (curInfo.hand != Hand::Unknown && prevInfo.hand != Hand::Unknown) {
      if ((curInfo.hand == Hand::Left && prevInfo.hand == Hand::Right) ||
          (curInfo.hand == Hand::Right && prevInfo.hand == Hand::Left)) {
        gap *= 0.82f;  // naprzemienne ręce – wyraźnie szybciej
      } else if (curInfo.hand == prevInfo.hand) {
        if (curInfo.finger == prevInfo.finger) {
          const int rowDiff = std::abs(static_cast<int>(curInfo.row) - static_cast<int>(prevInfo.row));
          gap *= (rowDiff >= 2) ? 1.38f : 1.22f;  // ten sam palec, skok między rzędami
        } else {
          gap *= 1.04f;  // ta sama ręka, inny palec
        }
      }
    }
    // Koszt zmiany modyfikatora (Shift / AltGr) vs ciągły Shift (np. HTTP_OK)
    if (k.mod != st.prevStroke.mod) {
      if (k.mod & hk::ModRAlt) gap *= 1.42f;       // AltGr (polskie znaki)
      else if (k.mod != 0) gap *= 1.24f;           // wejście w Shift
      else if (st.prevStroke.mod != 0) gap *= 1.08f;  // wyjście z modyfikatora
    } else if (k.mod == hk::ModLShift) {
      gap *= 0.90f;  // ciągłe wielkie litery – Shift już trzymany
    }
  } else if (k.mod != 0) {
    gap *= (k.mod & hk::ModRAlt) ? 1.35f : 1.18f;
  }

  // Rząd klawisza (home row szybciej, cyfry/symbole wolniej – typowe w kodzie).
  if (curInfo.isSymbolOrNum) {
    gap *= 1.20f + 0.15f * randUnit(rng);
  } else if (curInfo.row == 2 && k.mod == 0) {
    gap *= 0.93f;
  }

  // Mikro-pauzy kontekstowe pod pisanie kodu w IDE.
  float extraMs = 0.0f;
  const float ctxScale = 0.35f + 0.65f * burstScale;
  if (cp == ' ' && nextCp != ' ' && nextCp != '\n' && nextCp != 0) {
    // Naturalna mikro-pauza między słowami/tokenami przed rozpoczęciem nowego słowa
    extraMs += static_cast<float>(randRange(rng, 18, 95)) * ctxScale;
  } else if (isCodePunctSlow(cp)) {
    extraMs += static_cast<float>(randRange(rng, 45, 175)) * ctxScale;
  } else if (isCodeOpenDelim(cp)) {
    // Otwarcie wywołania / pola / bloku – programista myśli o argumencie/metodzie
    extraMs += static_cast<float>(randRange(rng, 25, 125)) * ctxScale;
  } else if (isCodeCloseDelim(cp)) {
    extraMs += static_cast<float>(randRange(rng, 25, 130)) * ctxScale;
  } else if (isCodeOperator(cp) && nextCp != cp) {
    extraMs += static_cast<float>(randRange(rng, 18, 85)) * ctxScale;
  }

  // Okazjonalne krótkie zawahanie w trakcie linii (np. spojrzenie na typ / dokumentację).
  ++st.charsSinceMicroPause;
  if (burstScale > 0.15f && st.charsSinceMicroPause >= 14 && cp != '\n' &&
      randPct(rng) < static_cast<uint32_t>(2 + 3 * burstScale)) {
    extraMs += static_cast<float>(randRange(rng, 130, 390)) * ctxScale;
    st.charsSinceMicroPause = 0;
  }

  // Aktualizacja liczników kontekstu słowa/linii.
  if (isIdentChar(cp)) {
    ++st.wordLen;
  } else {
    st.wordLen = 0;
  }
  if (cp == '\n') {
    st.prevLineBlank = (st.lineLen == 0);
    st.prevIndent = st.curIndent;
    st.curIndent = 0;
    st.lineLen = 0;
  } else if (st.lineLen == 0 && (cp == ' ' || cp == '\t')) {
    st.curIndent += (cp == '\t') ? 4 : 1;
  } else {
    ++st.lineLen;
  }

  st.prevCp = cp;
  st.prevStroke = k;
  st.hasPrev = true;

  uint32_t total = static_cast<uint32_t>(std::max(8.0f, std::round(gap + extraMs)));
  if (k.key == hk::Enter) {
    total = std::max<uint32_t>(total, cfg.enterDelayMs);
  }
  return total;
}

RolloverPlan computeRolloverPlan(const KeyStroke& cur, const KeyStroke& next,
                                 uint32_t gapMs, uint16_t curHoldMs,
                                 const TimingConfig& cfg, const TimingState& st, RandFn rng) {
  RolloverPlan plan{};
  if (!cfg.rollover || !canRollover(cur, next)) return plan;

  // Nie nakładamy klawiszy, jeśli między nimi wypadło dłuższe zawahanie.
  const uint32_t maxGapForRollover = std::max<uint32_t>(95, static_cast<uint32_t>(cfg.charDelayMs) * 12 / 10);
  if (gapMs > maxGapForRollover || curHoldMs < 32) return plan;

  const bool alt = isAlternatingHands(cur.key, next.key);
  uint32_t prob = alt ? (18u + cfg.burstPct / 4u) : (6u + cfg.burstPct / 10u);
  if (st.flowMul < 0.92f) prob += 12u;  // częstsze nachodzenie w szybkich seriach
  if (randPct(rng) >= prob) return plan;

  const uint16_t preMin = 18;
  const uint16_t preMax = static_cast<uint16_t>(std::max<int>(preMin, curHoldMs * 8 / 10));
  const uint16_t pre = static_cast<uint16_t>(randRange(rng, preMin, preMax));
  const uint16_t ov = static_cast<uint16_t>(randRange(rng, 12, 34));

  plan.overlap = true;
  plan.preOverlapMs = pre;
  plan.overlapMs = ov;
  return plan;
}

uint16_t computeBackspaceGapMs(uint16_t stepIndex, uint16_t totalSteps,
                               const TimingConfig& cfg, RandFn rng) {
  // Człowiek kasując serię przyspiesza w środku i lekko zwalnia na ostatnim znaku.
  float base = 62.0f;
  if (stepIndex == 0) {
    base = 95.0f;
  } else if (totalSteps >= 3 && stepIndex + 1 == totalSteps) {
    base = 92.0f;
  } else {
    // Im dalej w serii, tym szybsze stukanie (aż do ~48 ms)
    const float accel = std::max(0.72f, 1.0f - 0.06f * static_cast<float>(stepIndex));
    base = 66.0f * accel;
  }
  // Uwzględnij bazowe tempo użytkownika, ale nie każ kasować ślimaczo wolno.
  if (cfg.charDelayMs > 120) {
    base *= 1.15f;
  } else if (cfg.charDelayMs < 35) {
    base *= 0.85f;
  }
  const float ms = base * (1.0f + randBell(rng) * 0.28f);
  return static_cast<uint16_t>(std::max(34, std::min(190, static_cast<int>(std::lround(ms)))));
}

uint32_t computeLinePauseMs(bool blankLine, bool endedBlock, bool indentChanged,
                            uint16_t lineLen, const TimingConfig& cfg, RandFn rng) {
  if (cfg.pausePct == 0) return 0;

  // Dopasuj szansę pauzy do kontekstu IDE: po zakończeniu bloku / pustej linii częściej myślimy.
  uint32_t effPct = cfg.pausePct;
  if (blankLine || endedBlock) {
    effPct = std::min<uint32_t>(95, effPct + 20);
  } else if (indentChanged) {
    effPct = std::min<uint32_t>(90, effPct + 10);
  } else if (lineLen < 4) {
    effPct = effPct / 2;
  }
  if (randPct(rng) >= effPct) return 0;

  // Ciągły prawoskośny rozkład zamiast sztucznego podziału 1800 / 6000 ms.
  float base = 1100.0f;
  if (blankLine || endedBlock) {
    base = (randPct(rng) < 42) ? static_cast<float>(randRange(rng, 2600, 6200))
                               : static_cast<float>(randRange(rng, 950, 2400));
  } else if (indentChanged) {
    base = (randPct(rng) < 25) ? static_cast<float>(randRange(rng, 2200, 4800))
                               : static_cast<float>(randRange(rng, 650, 1900));
  } else {
    base = (randPct(rng) < 18) ? static_cast<float>(randRange(rng, 2000, 4600))
                               : static_cast<float>(randRange(rng, 420, 1500));
  }
  return applyJitter(static_cast<uint32_t>(std::lround(base)), cfg.jitterPct, rng);
}

TypoPlan planTypo(const uint32_t* lookahead, size_t count,
                  bool firstNonWsOnLine, bool afterSpace,
                  const TimingConfig& cfg, TimingState& st, RandFn rng) {
  TypoPlan p{};
  if (cfg.typoPct == 0 || count == 0 || !lookahead) return p;
  if (st.typoCooldown > 0) {
    --st.typoCooldown;
    return p;
  }

  const uint32_t cp0 = lookahead[0];
  if (!isAsciiAlpha(cp0)) return p;
  const char c0 = static_cast<char>(cp0);

  // Policz długość bezpiecznego bieżącego słowa (litery/cyfry/_ – bez nawiasów/cudzysłowów!).
  size_t wordChars = 0;
  while (wordChars < count && wordChars < 14 && isIdentChar(lookahead[wordChars])) {
    ++wordChars;
  }

  // 1) Kontekstowy falstart początku linii (z prawdziwego kodu, bez sztywnych pythonowych wstawek).
  if (firstNonWsOnLine && count >= 8) {
    size_t safeLineLen = 0;
    while (safeLineLen < count && safeLineLen < 12 && isSafeLineDraftChar(lookahead[safeLineLen])) {
      ++safeLineLen;
    }
    const uint32_t lineChance = std::min<uint32_t>(static_cast<uint32_t>(cfg.typoPct) * 2u, 14u);
    if (safeLineLen >= 6 && randPct(rng) < lineChance) {
      const size_t draftLen = static_cast<size_t>(randRange(rng, 4, static_cast<int32_t>(std::min<size_t>(safeLineLen, 10))));
      // Usuń końcową spację z draftu
      size_t actualLen = draftLen;
      while (actualLen > 3 && lookahead[actualLen - 1] == ' ') --actualLen;
      for (size_t i = 0; i < actualLen; ++i) {
        p.seq[i] = static_cast<char>(lookahead[i]);
      }
      // Lekka zmiana ostatniej litery, żeby wyglądało jak porzucona inna nazwa/podejście
      if (isAsciiAlpha(static_cast<uint32_t>(p.seq[actualLen - 1]))) {
        p.seq[actualLen - 1] = qwertyNeighbor(p.seq[actualLen - 1], rng);
      }
      p.kind = TypoKind::LineFalstart;
      p.seqLen = static_cast<uint8_t>(actualLen);
      p.backspaceCount = static_cast<uint8_t>(actualLen);
      p.consumedOrig = 0;
      p.noticePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 520, 1050)), cfg.jitterPct, rng));
      p.postErasePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 220, 460)), cfg.jitterPct, rng));
      st.typoCooldown = static_cast<uint8_t>(randRange(rng, 10, 18));
      return p;
    }
  }

  // 2) Kontekstowy falstart dłuższego identyfikatora po spacji (np. zawahanie przy nazwie zmiennej).
  if (afterSpace && wordChars >= 5) {
    const uint32_t wordChance = std::min<uint32_t>(static_cast<uint32_t>(cfg.typoPct) + 1u, 10u);
    if (randPct(rng) < wordChance) {
      const size_t preLen = static_cast<size_t>(randRange(rng, 2, static_cast<int32_t>(std::min<size_t>(wordChars - 1, 5))));
      for (size_t i = 0; i < preLen; ++i) {
        p.seq[i] = static_cast<char>(lookahead[i]);
      }
      // Mutuj ostatni znak draftu sąsiadem QWERTY
      if (isAsciiAlpha(static_cast<uint32_t>(p.seq[preLen - 1]))) {
        p.seq[preLen - 1] = qwertyNeighbor(p.seq[preLen - 1], rng);
      }
      p.kind = TypoKind::WordFalstart;
      p.seqLen = static_cast<uint8_t>(preLen);
      p.backspaceCount = static_cast<uint8_t>(preLen);
      p.consumedOrig = 0;
      p.noticePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 320, 680)), cfg.jitterPct, rng));
      p.postErasePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 160, 320)), cfg.jitterPct, rng));
      st.typoCooldown = static_cast<uint8_t>(randRange(rng, 8, 15));
      return p;
    }
  }

  // 3) Literówka na bieżącym znaku (szansa = cfg.typoPct %).
  if (randPct(rng) >= cfg.typoPct) return p;

  const bool hasC1Letter = (count >= 2 && isAsciiAlpha(lookahead[1]));
  const char c1 = hasC1Letter ? static_cast<char>(lookahead[1]) : 0;
  const bool hasC2Ident = (count >= 3 && isIdentChar(lookahead[2]));
  const uint32_t roll = randPct(rng);

  // 3a) Pomyłka Shiftu na wielkiej literze (np. zgubiony Shift albo przeciągnięty na 2. literę: "PRzypadek").
  if (c0 >= 'A' && c0 <= 'Z' && hasC1Letter && c1 >= 'a' && c1 <= 'z' && roll < 30) {
    if (randPct(rng) < 55) {
      // Przeciągnięty Shift na drugą literę -> zostawiamy c0, kasujemy tylko c1!
      p.kind = TypoKind::ShiftSlip;
      p.seq[0] = c0;
      p.seq[1] = toUpperAscii(c1);
      p.seqLen = 2;
      p.backspaceCount = 1;
      p.consumedOrig = 1;
      p.noticePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 210, 420)), cfg.jitterPct, rng));
      p.postErasePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 100, 210)), cfg.jitterPct, rng));
      st.typoCooldown = static_cast<uint8_t>(randRange(rng, 5, 11));
      return p;
    } else {
      // Zgubiony Shift na 1. literze
      p.kind = TypoKind::ShiftSlip;
      p.seq[0] = toLowerAscii(c0);
      p.seqLen = 1;
      p.backspaceCount = 1;
      p.consumedOrig = 0;
      p.noticePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 170, 340)), cfg.jitterPct, rng));
      p.postErasePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 100, 200)), cfg.jitterPct, rng));
      st.typoCooldown = static_cast<uint8_t>(randRange(rng, 5, 10));
      return p;
    }
  }

  // 3b) Transpozycja (zamiana kolejności dwóch kolejnych liter, np. "teh" / "nei").
  if (hasC1Letter && toLowerAscii(c0) != toLowerAscii(c1) && roll < 26) {
    p.kind = TypoKind::Transposition;
    p.seq[0] = c1;
    p.seq[1] = c0;
    p.seqLen = 2;
    if (hasC2Ident && randPct(rng) < 40) {
      p.seq[2] = static_cast<char>(lookahead[2]);
      p.seqLen = 3;
    }
    p.backspaceCount = p.seqLen;
    p.consumedOrig = 0;
    p.noticePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 230, 480)), cfg.jitterPct, rng));
    p.postErasePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 120, 240)), cfg.jitterPct, rng));
    st.typoCooldown = static_cast<uint8_t>(randRange(rng, 6, 12));
    return p;
  }

  // 3c) Podwójne wciśnięcie (double-tap): wpisujemy c0 c0, potem 1x Bksp (c0 zostaje!).
  if (roll >= 26 && roll < 38) {
    p.kind = TypoKind::DoubleTap;
    p.seq[0] = c0;
    p.seq[1] = c0;
    p.seqLen = 2;
    p.backspaceCount = 1;
    p.consumedOrig = 1;
    p.noticePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 170, 330)), cfg.jitterPct, rng));
    p.postErasePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 90, 190)), cfg.jitterPct, rng));
    st.typoCooldown = static_cast<uint8_t>(randRange(rng, 5, 10));
    return p;
  }

  const char wrong = qwertyNeighbor(c0, rng);
  if (wrong == c0) return p;

  // 3d) Opóźnione zauważenie literówki (pęd palców: zła litera + 1..3 kolejne prawdziwe znaki).
  if (roll >= 38 && roll < 74 && wordChars >= 2) {
    const uint8_t maxExtra = static_cast<uint8_t>(std::min<size_t>(wordChars - 1, 3));
    const uint8_t extra = static_cast<uint8_t>(randRange(rng, 1, maxExtra));
    p.kind = TypoKind::NeighborDelayed;
    p.seq[0] = wrong;
    for (uint8_t i = 0; i < extra; ++i) {
      p.seq[1 + i] = static_cast<char>(lookahead[1 + i]);
    }
    p.seqLen = static_cast<uint8_t>(1 + extra);
    p.backspaceCount = p.seqLen;
    p.consumedOrig = 0;
    p.noticePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 250, 560)), cfg.jitterPct, rng));
    p.postErasePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 130, 260)), cfg.jitterPct, rng));
    st.typoCooldown = static_cast<uint8_t>(randRange(rng, 6, 13));
    return p;
  }

  // 3e) Klasyczna natychmiastowa literówka z sąsiada QWERTY.
  p.kind = TypoKind::NeighborImmediate;
  p.seq[0] = wrong;
  p.seqLen = 1;
  p.backspaceCount = 1;
  p.consumedOrig = 0;
  p.noticePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 160, 320)), cfg.jitterPct, rng));
  p.postErasePauseMs = static_cast<uint16_t>(applyJitter(static_cast<uint32_t>(randRange(rng, 100, 210)), cfg.jitterPct, rng));
  st.typoCooldown = static_cast<uint8_t>(randRange(rng, 4, 9));
  return p;
}

std::vector<MouseStep> planSmoothMouseMove(int32_t dx, int32_t dy, RandFn rng, bool withOvershoot) {
  std::vector<MouseStep> steps;
  if (dx == 0 && dy == 0) return steps;

  const float fdx = static_cast<float>(dx);
  const float fdy = static_cast<float>(dy);
  const float dist = std::sqrt(fdx * fdx + fdy * fdy);

  // Bardzo małe ruchy: 1–2 kroki bez komplikacji.
  if (dist < 4.0f) {
    pushDeltaClamped(steps, dx, dy, static_cast<uint16_t>(randRange(rng, 9, 15)));
    return steps;
  }

  // Bardzo duże skoki (np. makro {MOUSE -5000 -5000} do rogu ekranu): szybki ruch liniowy.
  if (dist > 1200.0f) {
    pushDeltaClamped(steps, dx, dy, 2);
    return steps;
  }

  // Opcjonalny delikatny overshoot przy średnich/większych ruchach + korekta powrotna.
  float targetX = fdx;
  float targetY = fdy;
  bool doOvershoot = withOvershoot && dist >= 36.0f && randPct(rng) < 38;
  if (doOvershoot) {
    const float overPx = static_cast<float>(randRange(rng, 3, 8));
    targetX += (fdx / dist) * overPx;
    targetY += (fdy / dist) * overPx;
  }

  // Punkty kontrolne krzywej Béziera 3. stopnia – delikatny łuk prostopadły do kierunku ruchu.
  const float nx = -fdy / dist;
  const float ny = fdx / dist;
  const float sign = (randPct(rng) < 50) ? 1.0f : -1.0f;
  const float curveAmp = dist * (0.09f + 0.17f * randUnit(rng)) * sign;
  const float c1x = targetX * (0.25f + 0.12f * randUnit(rng)) + nx * curveAmp;
  const float c1y = targetY * (0.25f + 0.12f * randUnit(rng)) + ny * curveAmp;
  const float c2x = targetX * (0.68f + 0.12f * randUnit(rng)) + nx * curveAmp * (0.35f + 0.45f * randUnit(rng));
  const float c2y = targetY * (0.68f + 0.12f * randUnit(rng)) + ny * curveAmp * (0.35f + 0.45f * randUnit(rng));

  const int numSteps = std::max(12, std::min(68, static_cast<int>(std::lround(10.0f + std::sqrt(dist) * 2.3f))));
  steps.reserve(static_cast<size_t>(numSteps) + 6);

  int32_t accX = 0;
  int32_t accY = 0;

  for (int i = 1; i <= numSteps; ++i) {
    const float u = static_cast<float>(i) / static_cast<float>(numSteps);
    const float t = minJerk(u);
    const float mt = 1.0f - t;
    const float mt2 = mt * mt;
    const float t2 = t * t;

    float px = 3.0f * mt2 * t * c1x + 3.0f * mt * t2 * c2x + t2 * t * targetX;
    float py = 3.0f * mt2 * t * c1y + 3.0f * mt * t2 * c2y + t2 * t * targetY;

    // Minimalne organiczne drżenie dłoni w środkowej fazie ruchu.
    if (i > 1 && i < numSteps && dist >= 16.0f) {
      px += randBell(rng) * 0.7f;
      py += randBell(rng) * 0.7f;
    }

    const int32_t ix = (i == numSteps && !doOvershoot) ? dx : static_cast<int32_t>(std::lround(px));
    const int32_t iy = (i == numSteps && !doOvershoot) ? dy : static_cast<int32_t>(std::lround(py));
    const int32_t stepX = ix - accX;
    const int32_t stepY = iy - accY;
    accX = ix;
    accY = iy;

    // Interwał ~8–15 ms (wolniej na starcie i finiszu, płynniej w środku).
    const float edgeSlow = 1.0f + 0.35f * (1.0f - 4.0f * u * (1.0f - u));
    const uint16_t dms = static_cast<uint16_t>(std::max(7, std::min(18,
        static_cast<int>(std::lround(9.5f * edgeSlow + randBell(rng) * 2.5f)))));

    if (stepX != 0 || stepY != 0) {
      pushDeltaClamped(steps, stepX, stepY, dms);
    } else if (!steps.empty()) {
      steps.back().delayMs = static_cast<uint16_t>(std::min<uint32_t>(40, steps.back().delayMs + dms));
    }
  }

  // Jeśli był overshoot, płynnie korygujemy dokładnie na (dx, dy).
  if (doOvershoot) {
    const int32_t remX = dx - accX;
    const int32_t remY = dy - accY;
    if (remX != 0 || remY != 0) {
      const int corrSteps = std::max(2, std::min(5, static_cast<int>(std::max(std::abs(remX), std::abs(remY)))));
      const int32_t startX = accX;
      const int32_t startY = accY;
      for (int i = 1; i <= corrSteps; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(corrSteps);
        const int32_t ix = (i == corrSteps) ? dx : startX + static_cast<int32_t>(std::lround(static_cast<float>(remX) * u));
        const int32_t iy = (i == corrSteps) ? dy : startY + static_cast<int32_t>(std::lround(static_cast<float>(remY) * u));
        pushDeltaClamped(steps, ix - accX, iy - accY, static_cast<uint16_t>(randRange(rng, 10, 18)));
        accX = ix;
        accY = iy;
      }
    }
  }

  // Ostateczna gwarancja dokładnej sumy dx/dy.
  if (accX != dx || accY != dy) {
    pushDeltaClamped(steps, dx - accX, dy - accY, 10);
  }
  return steps;
}

void pickIdleMouseTarget(MouseDriftState& drift, int32_t& outDx, int32_t& outDy, RandFn rng) {
  constexpr int32_t kBoundX = 240;
  constexpr int32_t kBoundY = 150;

  // Wybierz losowy punkt wewnątrz obszaru roboczego IDE (±240×150 px), wyraźnie oddalony od bieżącego,
  // bez symetrycznego powrotu dokładnie na (0, 0).
  int32_t targetX = 0;
  int32_t targetY = 0;
  for (int attempt = 0; attempt < 8; ++attempt) {
    targetX = randRange(rng, -kBoundX, kBoundX);
    targetY = randRange(rng, -kBoundY, kBoundY);
    // Delikatne przyciąganie do środka, żeby nie wisieć ciągle na krawędziach
    targetX = static_cast<int32_t>(std::lround(static_cast<float>(targetX) * 0.85f));
    targetY = static_cast<int32_t>(std::lround(static_cast<float>(targetY) * 0.85f));
    const int32_t dx = targetX - drift.offsetX;
    const int32_t dy = targetY - drift.offsetY;
    const int32_t distSq = dx * dx + dy * dy;
    if (distSq >= 50 * 50 && distSq <= 240 * 240) break;
  }

  outDx = targetX - drift.offsetX;
  outDy = targetY - drift.offsetY;
  if (std::abs(outDx) < 25 && std::abs(outDy) < 20) {
    const int32_t signX = drift.offsetX > 0 ? -1 : 1;
    const int32_t signY = drift.offsetY > 0 ? -1 : 1;
    outDx = signX * randRange(rng, 55, 130);
    outDy = signY * randRange(rng, 25, 75);
  }
  drift.offsetX += outDx;
  drift.offsetY += outDy;
}

std::vector<uint16_t> planScrollDelays(uint8_t ticks, RandFn rng) {
  std::vector<uint16_t> delays;
  delays.reserve(ticks);
  for (uint8_t i = 0; i < ticks; ++i) {
    delays.push_back(static_cast<uint16_t>(randRange(rng, 105, 255)));
  }
  return delays;
}

}  // namespace human
