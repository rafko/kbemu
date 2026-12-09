#include "typer.h"

#include <Arduino.h>

#include <algorithm>
#include <deque>
#include <vector>

#include "config.h"
#include "hid_keys.h"
#include "humanizer.h"
#include "keymap.h"
#include "live_hid.h"
#include "macro.h"
#include "usb_hid.h"
#include "utf8.h"

namespace typer {
namespace {

enum class CmdType : uint8_t { Start, Pause, Resume, TogglePause, Stop };

struct Cmd {
  CmdType type;
  TextSource* src;  // tylko dla Start; własność przechodzi na zadanie
};

enum class Flow { Continue, Abort };

// Diagnostyka: co dokładnie wysłano dla ostatnich znaków (GET /api/trace).
struct TraceEntry {
  MacroAction::Type kind;  // Char = zwykły znak, reszta = komenda makra
  uint32_t cp;
  uint8_t n;        // liczba wysłanych naciśnięć
  bool fallback;    // użyto zamiennika ASCII
  uint8_t mod[4];
  uint8_t key[4];
  int32_t a, b;     // parametry komendy
  uint16_t repeat;
};
constexpr size_t kTraceLen = 128;
TraceEntry g_trace[kTraceLen];
size_t g_traceCount = 0;

QueueHandle_t g_queue = nullptr;
portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;

Status g_status{};
Settings g_settings{cfg::DEFAULT_CHAR_DELAY_MS, cfg::DEFAULT_JITTER_MS, cfg::DEFAULT_HOLD_MS,
                    cfg::DEFAULT_ENTER_DELAY_MS, cfg::DEFAULT_START_DELAY_MS, true, true,
                    RepeatMode::Once, 1, 60, 1000,
                    false, 3, 35, 45, 40, true, true, 0, false};

// Powtarzanie bieżącego zadania: na start z ustawień, {REPEAT ...} w tekście je nadpisuje.
uint32_t g_passes = 1;       // 0 = bez limitu przejść
uint32_t g_durationMs = 0;   // 0 = bez limitu czasu
int32_t g_gapOverrideMs = -1;  // -1 = przerwa z ustawień

uint32_t g_pausedMsAcc = 0;  // suma pauz w bieżącym zadaniu (patrz typingElapsed)
bool g_heldShift = false;    // czy LShift pozostał przytrzymany dla kolejnej wielkiej litery
human::TimingState g_hState{};
human::MouseDriftState g_mouseDrift{};

uint32_t espRand() { return esp_random(); }

human::TimingConfig makeHumanCfg(const Settings& s) {
  human::TimingConfig c;
  c.charDelayMs = s.charDelayMs;
  c.jitterMs = s.jitterMs;
  c.holdMs = s.holdMs;
  c.enterDelayMs = s.enterDelayMs;
  c.typoPct = s.humanTypoPct;
  c.pausePct = s.humanPausePct;
  c.jitterPct = s.humanJitterPct;
  c.burstPct = s.humanBurstPct;
  c.rollover = s.humanRollover;
  return c;
}

template <typename F>
void updateStatus(F f) {
  portENTER_CRITICAL(&g_mux);
  f(g_status);
  portEXIT_CRITICAL(&g_mux);
}

void setState(State s) {
  updateStatus([s](Status& st) { st.state = s; });
}

// --- wysyłanie raportów -----------------------------------------------------

void sendReport(uint8_t mod, uint8_t key) {
  KeyReport r{};
  r.modifiers = mod;
  r.keys[0] = key;
  usbhid::keyboard().sendReport(&r);
}

void sendReport2(uint8_t mod, uint8_t k0, uint8_t k1) {
  KeyReport r{};
  r.modifiers = mod;
  r.keys[0] = k0;
  r.keys[1] = k1;
  usbhid::keyboard().sendReport(&r);
}

void releaseAll() {
  g_heldShift = false;
  sendReport(0, 0);
  usbhid::mouse().release(MOUSE_ALL);  // np. po {MOUSEDOWN} przerwanym pauzą/stopem
}

void releaseHeldShift(const human::TimingConfig& cfg) {
  if (!g_heldShift) return;
  vTaskDelay(pdMS_TO_TICKS(human::computeModTailMs(cfg, espRand)));
  sendReport(0, 0);
  g_heldShift = false;
}

void releaseHeldShiftImmediate() {
  if (!g_heldShift) return;
  sendReport(0, 0);
  g_heldShift = false;
}

void tap(const KeyStroke& k, uint16_t holdMs) {
  releaseHeldShiftImmediate();
  // Najpierw sam modyfikator: część hostów (Windows/RDP/VM) ma polling HID 8–10 ms
  // i przy zbyt krótkim czasie gubi Shift/AltGr przed klawiszem (np. Shift+Home/End).
  if (k.mod) {
    sendReport(k.mod, 0);
    vTaskDelay(pdMS_TO_TICKS(8));
  }
  sendReport(k.mod, k.key);
  vTaskDelay(pdMS_TO_TICKS(holdMs ? holdMs : 1));
  sendReport(0, 0);
}

void tapHuman(const KeyStroke& k, uint16_t holdMs, bool keepShiftNext, const human::TimingConfig& cfg) {
  const bool continueShift = (k.mod == hk::ModLShift && g_heldShift);
  if (k.mod != 0) {
    if (!continueShift) {
      if (g_heldShift) {
        sendReport(0, 0);
        g_heldShift = false;
        vTaskDelay(pdMS_TO_TICKS(8));
      }
      sendReport(k.mod, 0);
      vTaskDelay(pdMS_TO_TICKS(human::computeModLeadMs(cfg, espRand)));
    }
    sendReport(k.mod, k.key);
  } else {
    if (g_heldShift) {
      sendReport(0, 0);
      g_heldShift = false;
    }
    sendReport(0, k.key);
  }

  vTaskDelay(pdMS_TO_TICKS(holdMs ? holdMs : 1));

  if (k.mod == hk::ModLShift && keepShiftNext && !k.deadKey && cfg.rollover) {
    sendReport(hk::ModLShift, 0);
    g_heldShift = true;
  } else if (k.mod != 0) {
    sendReport(k.mod, 0);
    vTaskDelay(pdMS_TO_TICKS(human::computeModTailMs(cfg, espRand)));
    sendReport(0, 0);
    g_heldShift = false;
  } else {
    sendReport(0, 0);
  }
}

// --- przerywalne czekanie -----------------------------------------------------

Flow waitMs(uint32_t ms, State runningState);

// Stan pauzy: klawisze puszczone, czekamy na wznowienie albo stop.
Flow pausedLoop(State resumeState) {
  releaseAll();
  setState(State::Paused);
  LOG("pauza");
  const uint32_t pausedAt = millis();
  struct AddPause {  // czas pauzy nie liczy się do limitu "przez czas"
    uint32_t t0;
    ~AddPause() { g_pausedMsAcc += millis() - t0; }
  } addPause{pausedAt};
  Cmd c;
  for (;;) {
    if (xQueueReceive(g_queue, &c, portMAX_DELAY) != pdTRUE) continue;
    switch (c.type) {
      case CmdType::Start: delete c.src; break;  // zajęty
      case CmdType::Resume:
      case CmdType::TogglePause:
        setState(resumeState);
        LOG("wznowiono");
        return Flow::Continue;
      case CmdType::Stop: return Flow::Abort;
      case CmdType::Pause: break;
    }
  }
}

// Czekanie, które reaguje od razu na pauzę/stop. Czas pauzy nie jest wliczany.
Flow waitMs(uint32_t ms, State runningState) {
  uint32_t remaining = ms;
  Cmd c;
  while (remaining > 0) {
    const uint32_t t0 = millis();
    if (xQueueReceive(g_queue, &c, pdMS_TO_TICKS(remaining)) != pdTRUE) return Flow::Continue;
    const uint32_t elapsed = millis() - t0;
    remaining = elapsed >= remaining ? 0 : remaining - elapsed;
    switch (c.type) {
      case CmdType::Start: delete c.src; break;
      case CmdType::Stop: return Flow::Abort;
      case CmdType::Pause:
      case CmdType::TogglePause:
        if (pausedLoop(runningState) == Flow::Abort) return Flow::Abort;
        break;
      case CmdType::Resume: break;
    }
  }
  // Polecenie mogło przyjść tuż przed końcem czasu – sprawdź bez czekania.
  if (xQueueReceive(g_queue, &c, 0) == pdTRUE) {
    switch (c.type) {
      case CmdType::Start: delete c.src; break;
      case CmdType::Stop: return Flow::Abort;
      case CmdType::Pause:
      case CmdType::TogglePause: return pausedLoop(runningState);
      case CmdType::Resume: break;
    }
  }
  return Flow::Continue;
}

uint32_t charGapMs(const Settings& s) {
  int32_t d = s.charDelayMs;
  if (s.jitterMs) {
    d += static_cast<int32_t>(esp_random() % (2u * s.jitterMs + 1)) - s.jitterMs;
  }
  return d > 0 ? static_cast<uint32_t>(d) : 0;
}

// --- pisanie ------------------------------------------------------------------

void traceAdd(TraceEntry& e, const KeyStroke& k) {
  if (e.n < 4) {
    e.mod[e.n] = k.mod;
    e.key[e.n] = k.key;
    ++e.n;
  }
}

void traceCommit(const TraceEntry& e) {
  portENTER_CRITICAL(&g_mux);
  g_trace[g_traceCount % kTraceLen] = e;
  ++g_traceCount;
  portEXIT_CRITICAL(&g_mux);
}

uint16_t keyHoldMs(const KeyStroke& k, const Settings& s) {
  if (k.key == hk::Enter || k.key == hk::Backspace || k.key == hk::Escape ||
      k.key == hk::Tab || k.key == 0x4A || k.key == 0x4D) {
    return std::max<uint16_t>(s.holdMs, 20);
  }
  return s.holdMs;
}

uint32_t postKeyGapMs(const KeyStroke& k, const Settings& s) {
  const uint32_t gap = charGapMs(s);
  return k.key == hk::Enter ? std::max<uint32_t>(gap, s.enterDelayMs) : gap;
}

Flow typeStrokeRaw(const KeyStroke& k, const Settings& s, TraceEntry& e) {
  traceAdd(e, k);
  tap(k, keyHoldMs(k, s));
  if (k.deadKey) {
    KeyStroke space;
    space.key = hk::Space;
    traceAdd(e, space);
    vTaskDelay(pdMS_TO_TICKS(s.holdMs ? s.holdMs : 1));
    tap(space, s.holdMs);
  }
  return waitMs(postKeyGapMs(k, s), State::Typing);
}

Flow typeStrokeHuman(const KeyStroke& k, uint32_t cp, uint32_t nextCp, bool keepShiftNext,
                     const Settings& s, TraceEntry& e) {
  const human::TimingConfig cfg = makeHumanCfg(s);
  const uint16_t hold = human::computeHoldMs(k, cfg, g_hState, espRand);
  traceAdd(e, k);
  tapHuman(k, hold, keepShiftNext, cfg);
  if (k.deadKey) {
    releaseHeldShift(cfg);
    KeyStroke space;
    space.key = hk::Space;
    traceAdd(e, space);
    const uint16_t spHold = human::computeHoldMs(space, cfg, g_hState, espRand);
    vTaskDelay(pdMS_TO_TICKS(18 + (esp_random() % 28)));
    tapHuman(space, spHold, false, cfg);
  }
  const uint32_t gap = human::computeCharGapMs(cp, k, nextCp, cfg, g_hState, espRand);
  if (gap >= 220) releaseHeldShift(cfg);
  return waitMs(gap, State::Typing);
}

Flow typeCodepointImpl(uint32_t cp, uint32_t nextCp, bool useHuman, bool keepShiftNext, TraceEntry& e) {
  const Settings s = settings();  // co znak – zmiana prędkości działa w trakcie
  KeymapOptions opt;
  opt.tildeIsDeadKey = s.tildeDeadKey;

  KeyStroke k;
  if (lookupKey(cp, k, opt)) {
    updateStatus([](Status& st) { st.typed++; });
    return useHuman ? typeStrokeHuman(k, cp, nextCp, keepShiftNext, s, e) : typeStrokeRaw(k, s, e);
  }
  if (const char* fb = asciiFallback(cp)) {
    e.fallback = true;
    for (; *fb; ++fb) {
      if (!lookupKey(static_cast<uint8_t>(*fb), k, opt)) continue;
      updateStatus([](Status& st) { st.typed++; });
      const uint32_t fbNext = fb[1] ? static_cast<uint8_t>(fb[1]) : nextCp;
      const Flow fl = useHuman ? typeStrokeHuman(k, static_cast<uint8_t>(*fb), fbNext, false, s, e)
                               : typeStrokeRaw(k, s, e);
      if (fl == Flow::Abort) return Flow::Abort;
    }
    return Flow::Continue;
  }
  updateStatus([](Status& st) { st.skipped++; });
  LOG("pominięto U+%04lX", static_cast<unsigned long>(cp));
  return Flow::Continue;
}

Flow typeCodepoint(uint32_t cp, uint32_t nextCp = 0, bool useHuman = false, bool keepShiftNext = false) {
  TraceEntry e{};
  e.cp = cp;
  const Flow f = typeCodepointImpl(cp, nextCp, useHuman, keepShiftNext, e);
  traceCommit(e);
  return f;
}

// Próba wykonania pary liter z 2-key rollover (nakładanie klawiszy jak na fizycznej klawiaturze 6KRO).
// Zwraca true, jeśli obsłużono parę (cp1, cp2); false = należy wysłać cp1 standardowo.
bool tryTypeRolloverPair(uint32_t cp1, uint32_t cp2, uint32_t nextAfterCp2,
                         const Settings& s, Flow& outFlow) {
  outFlow = Flow::Continue;
  if (!s.humanize || !s.humanRollover) return false;
  KeymapOptions opt;
  opt.tildeIsDeadKey = s.tildeDeadKey;
  KeyStroke k1, k2;
  if (!lookupKey(cp1, k1, opt) || !lookupKey(cp2, k2, opt)) return false;
  if (!human::canRollover(k1, k2)) return false;

  const human::TimingConfig cfg = makeHumanCfg(s);
  const uint16_t hold1 = human::computeHoldMs(k1, cfg, g_hState, espRand);
  const human::TimingState savedState = g_hState;
  const uint32_t gap1 = human::computeCharGapMs(cp1, k1, cp2, cfg, g_hState, espRand);
  const human::RolloverPlan plan = human::computeRolloverPlan(k1, k2, gap1, hold1, cfg, savedState, espRand);
  if (!plan.overlap) {
    // Nie nakładamy – przywróć stan, żeby standardowe typeCodepoint wyliczyło raz.
    g_hState = savedState;
    return false;
  }

  releaseHeldShift(cfg);

  TraceEntry e1{};
  e1.cp = cp1;
  traceAdd(e1, k1);
  TraceEntry e2{};
  e2.cp = cp2;
  traceAdd(e2, k2);

  // Atomowa sekwencja 2KRO (krótkie vTaskDelay podczas fizycznego przytrzymania zapobiega „wiszącym” klawiszom).
  sendReport(0, k1.key);
  vTaskDelay(pdMS_TO_TICKS(plan.preOverlapMs));
  sendReport2(0, k1.key, k2.key);
  vTaskDelay(pdMS_TO_TICKS(plan.overlapMs));
  sendReport(0, k2.key);
  const uint16_t hold2 = human::computeHoldMs(k2, cfg, g_hState, espRand);
  const uint16_t remHold2 = hold2 > plan.overlapMs ? static_cast<uint16_t>(hold2 - plan.overlapMs) : 14u;
  vTaskDelay(pdMS_TO_TICKS(remHold2));
  sendReport(0, 0);

  updateStatus([](Status& st) { st.typed += 2; });
  traceCommit(e1);
  traceCommit(e2);

  const uint32_t gap2 = human::computeCharGapMs(cp2, k2, nextAfterCp2, cfg, g_hState, espRand);
  outFlow = waitMs(gap2, State::Typing);
  return true;
}

// --- makra -------------------------------------------------------------------

int8_t clamp127(int32_t v) { return static_cast<int8_t>(v > 127 ? 127 : (v < -127 ? -127 : v)); }

Flow mouseMove(int32_t dx, int32_t dy, bool smooth) {
  if (!dx && !dy) return Flow::Continue;
  if (smooth) {
    const std::vector<human::MouseStep> steps = human::planSmoothMouseMove(dx, dy, espRand, true);
    for (const human::MouseStep& st : steps) {
      usbhid::mouse().move(st.dx, st.dy);
      if (waitMs(st.delayMs, State::Typing) == Flow::Abort) return Flow::Abort;
    }
    return Flow::Continue;
  }
  while (dx || dy) {  // raport HID przenosi max ±127 na oś
    const int8_t sx = clamp127(dx), sy = clamp127(dy);
    usbhid::mouse().move(sx, sy);
    dx -= sx;
    dy -= sy;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
  return Flow::Continue;
}

Flow scrollMouse(int32_t ticks, bool smooth) {
  if (!ticks) return Flow::Continue;
  const int32_t absTicks = ticks < 0 ? -ticks : ticks;
  if (smooth && absTicks <= 12) {
    const int8_t dir = ticks > 0 ? 1 : -1;
    const std::vector<uint16_t> delays = human::planScrollDelays(static_cast<uint8_t>(absTicks), espRand);
    for (size_t i = 0; i < delays.size(); ++i) {
      usbhid::mouse().move(0, 0, dir);
      if (i + 1 < delays.size()) {
        if (waitMs(delays[i], State::Typing) == Flow::Abort) return Flow::Abort;
      }
    }
    return Flow::Continue;
  }
  int32_t left = ticks;
  while (left) {
    const int8_t step = clamp127(left);
    usbhid::mouse().move(0, 0, step);
    left -= step;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
  return Flow::Continue;
}

Flow eraseBackspaces(uint16_t count, const Settings& s) {
  if (count == 0) return Flow::Continue;
  const human::TimingConfig cfg = makeHumanCfg(s);
  releaseHeldShift(cfg);
  KeyStroke bksp;
  bksp.key = hk::Backspace;

  TraceEntry e{};
  e.kind = MacroAction::Type::Key;
  e.repeat = count;
  traceAdd(e, bksp);

  for (uint16_t i = 0; i < count; ++i) {
    if (s.humanize) {
      const uint16_t hold = human::computeHoldMs(bksp, cfg, g_hState, espRand);
      tapHuman(bksp, hold, false, cfg);
      updateStatus([](Status& st) { st.typed++; });
      const uint16_t gap = human::computeBackspaceGapMs(i, count, cfg, espRand);
      if (waitMs(gap, State::Typing) == Flow::Abort) {
        traceCommit(e);
        return Flow::Abort;
      }
    } else {
      tap(bksp, keyHoldMs(bksp, s));
      updateStatus([](Status& st) { st.typed++; });
      if (waitMs(postKeyGapMs(bksp, s), State::Typing) == Flow::Abort) {
        traceCommit(e);
        return Flow::Abort;
      }
    }
  }
  traceCommit(e);
  return Flow::Continue;
}

Flow runActionImpl(const MacroAction& a, TraceEntry& e) {
  const Settings s = settings();
  const human::TimingConfig cfg = makeHumanCfg(s);
  releaseHeldShift(cfg);
  switch (a.type) {
    case MacroAction::Type::Char:
      return Flow::Continue;  // obsługiwane przez typeCodepoint

    case MacroAction::Type::Key: {
      KeyStroke k;
      k.mod = a.mod;
      k.key = a.key;
      traceAdd(e, k);
      for (uint16_t i = 0; i < a.repeat; ++i) {
        if (s.humanize && k.mod == 0 && k.key == hk::Backspace) {
          const uint16_t hold = human::computeHoldMs(k, cfg, g_hState, espRand);
          tapHuman(k, hold, false, cfg);
          updateStatus([](Status& st) { st.typed++; });
          const uint16_t gap = human::computeBackspaceGapMs(i, a.repeat, cfg, espRand);
          if (waitMs(gap, State::Typing) == Flow::Abort) return Flow::Abort;
        } else if (s.humanize) {
          const uint16_t hold = human::computeHoldMs(k, cfg, g_hState, espRand);
          tapHuman(k, hold, false, cfg);
          updateStatus([](Status& st) { st.typed++; });
          const uint32_t gap = human::computeCharGapMs(0, k, 0, cfg, g_hState, espRand);
          if (waitMs(gap, State::Typing) == Flow::Abort) return Flow::Abort;
        } else {
          tap(k, keyHoldMs(k, s));
          updateStatus([](Status& st) { st.typed++; });
          if (waitMs(postKeyGapMs(k, s), State::Typing) == Flow::Abort) return Flow::Abort;
        }
      }
      return Flow::Continue;
    }

    case MacroAction::Type::Repeat:  // wykonywane w każdym przejściu z tym samym skutkiem
      g_passes = a.repeatKind == MacroAction::RepeatKind::Count ? static_cast<uint32_t>(a.a) : 0;
      g_durationMs = a.repeatKind == MacroAction::RepeatKind::Duration ? static_cast<uint32_t>(a.a) * 1000 : 0;
      g_gapOverrideMs = a.b;
      updateStatus([](Status& st) {
        st.passes = g_passes;
        st.timeLeftMs = g_durationMs;
      });
      return Flow::Continue;

    case MacroAction::Type::Delay:
      return waitMs(static_cast<uint32_t>(a.a), State::Typing);

    case MacroAction::Type::MouseMove:
      if (mouseMove(a.a, a.b, s.humanize) == Flow::Abort) return Flow::Abort;
      return waitMs(s.humanize ? human::applyJitter(90, s.humanJitterPct, espRand) : charGapMs(s), State::Typing);

    case MacroAction::Type::Click:
      for (uint16_t i = 0; i < a.repeat; ++i) {
        usbhid::mouse().press(a.button);
        const uint16_t clickHold = s.humanize ? static_cast<uint16_t>(45 + (esp_random() % 45))
                                              : (s.holdMs ? s.holdMs : 1);
        vTaskDelay(pdMS_TO_TICKS(clickHold));
        usbhid::mouse().release(a.button);
        if (i + 1 < a.repeat) vTaskDelay(pdMS_TO_TICKS(55 + (esp_random() % 30)));  // w czasie dwukliku systemu
      }
      return waitMs(charGapMs(s), State::Typing);

    case MacroAction::Type::MouseDown:
      usbhid::mouse().press(a.button);
      return waitMs(charGapMs(s), State::Typing);

    case MacroAction::Type::MouseUp:
      usbhid::mouse().release(a.button);
      return waitMs(charGapMs(s), State::Typing);

    case MacroAction::Type::Scroll:
      if (scrollMouse(a.a, s.humanize) == Flow::Abort) return Flow::Abort;
      return waitMs(s.humanize ? human::applyJitter(110, s.humanJitterPct, espRand) : charGapMs(s), State::Typing);
  }
  return Flow::Continue;
}

Flow runAction(const MacroAction& a) {
  if (a.type == MacroAction::Type::Char) return typeCodepoint(a.cp);
  TraceEntry e{};
  e.kind = a.type;
  e.a = a.type == MacroAction::Type::Click || a.type == MacroAction::Type::MouseDown ||
                a.type == MacroAction::Type::MouseUp
            ? a.button
            : a.a;
  e.b = a.b;
  e.repeat = a.repeat;
  const Flow f = runActionImpl(a, e);
  traceCommit(e);
  return f;
}

Flow countdown() {
  uint32_t left = settings().startDelayMs;
  setState(State::Countdown);
  while (left > 0) {
    updateStatus([left](Status& st) { st.countdownMs = left; });
    const uint32_t step = left < 100 ? left : 100;
    if (waitMs(step, State::Countdown) == Flow::Abort) return Flow::Abort;
    left -= step;
  }
  updateStatus([](Status& st) { st.countdownMs = 0; });
  return Flow::Continue;
}

// --- powtarzanie / limit czasu ------------------------------------------------

// Tryb "przez czas": czas liczony od startu pisania, bez pauz.
uint32_t g_typingStart = 0;
uint32_t typingElapsed() { return millis() - g_typingStart - g_pausedMsAcc; }
bool timeUp() { return g_durationMs && typingElapsed() >= g_durationMs; }

void updateTimeLeft() {
  if (!g_durationMs) return;
  const uint32_t el = typingElapsed();
  const uint32_t left = el >= g_durationMs ? 0 : g_durationMs - el;
  updateStatus([left](Status& st) { st.timeLeftMs = left; });
}

enum class PassEnd { Finished, Abort, TimeUp, Unplugged };

// --- tryb człowieka w locie (IDE) ---------------------------------------------

constexpr uint8_t kKeyHome = 0x4A;
constexpr uint8_t kKeyEnd  = 0x4D;

bool isHumanMacroAction(const MacroAction& a) {
  if (a.type == MacroAction::Type::Delay || a.type == MacroAction::Type::MouseMove ||
      a.type == MacroAction::Type::Scroll) {
    return true;
  }
  if (a.type == MacroAction::Type::Key && a.mod == 0 && a.key == hk::Backspace) return true;
  return a.type == MacroAction::Type::Key && a.mod == hk::ModLShift &&
         (a.key == kKeyHome || a.key == kKeyEnd);
}

// Szybkie, surowe naciśnięcie pomocnicze (do resetu wcięcia IDE bez zbędnych opóźnień).
Flow tapRawKeyAction(uint8_t key, uint8_t mod, uint16_t repeat, const Settings& s) {
  releaseHeldShiftImmediate();
  KeyStroke k;
  k.mod = mod;
  k.key = key;
  TraceEntry e{};
  e.kind = MacroAction::Type::Key;
  e.repeat = repeat;
  traceAdd(e, k);
  const uint16_t hold = std::max<uint16_t>(std::min<uint16_t>(s.holdMs, 30), 20);
  const uint32_t gap = std::min<uint32_t>(std::max<uint32_t>(s.charDelayMs, 20), 45);
  for (uint16_t i = 0; i < repeat; ++i) {
    tap(k, hold);
    updateStatus([](Status& st) { st.typed++; });
    if (waitMs(gap, State::Typing) == Flow::Abort) {
      traceCommit(e);
      return Flow::Abort;
    }
  }
  traceCommit(e);
  return Flow::Continue;
}

// Po Enterze zeruje auto-wcięcie IDE bez ryzyka usunięcia nowej linii:
// wpisuje '0', idzie do kolumny 0 (2x Home działa z i bez Smart Home),
// zaznacza do końca linii (Shift+End) i kasuje Backspace.
Flow resetIdeIndent(const Settings& s) {
  releaseHeldShiftImmediate();
  if (waitMs(std::max<uint16_t>(std::min<uint16_t>(s.holdMs, 35), 20), State::Typing) == Flow::Abort) {
    return Flow::Abort;
  }
  if (typeCodepoint('0', 0, false, false) == Flow::Abort) return Flow::Abort;
  if (tapRawKeyAction(kKeyHome, 0, 2, s) == Flow::Abort) return Flow::Abort;
  if (tapRawKeyAction(kKeyEnd, hk::ModLShift, 1, s) == Flow::Abort) return Flow::Abort;
  return tapRawKeyAction(hk::Backspace, 0, 1, s);
}

Flow executeTypoPlan(const human::TypoPlan& tp, const Settings& s) {
  const human::TimingConfig cfg = makeHumanCfg(s);
  releaseHeldShift(cfg);

  for (uint8_t i = 0; i < tp.seqLen; ++i) {
    const uint32_t cp = static_cast<uint8_t>(tp.seq[i]);
    const uint32_t nextCp = (i + 1 < tp.seqLen) ? static_cast<uint8_t>(tp.seq[i + 1]) : 0;
    if (tp.kind == human::TypoKind::DoubleTap && i == 0) {
      // Podwójne wciśnięcie: drugi klawisz wpada bardzo szybko (45–105 ms)
      KeymapOptions opt;
      opt.tildeIsDeadKey = s.tildeDeadKey;
      KeyStroke k;
      if (lookupKey(cp, k, opt)) {
        TraceEntry e{};
        e.cp = cp;
        traceAdd(e, k);
        tapHuman(k, human::computeHoldMs(k, cfg, g_hState, espRand), false, cfg);
        updateStatus([](Status& st) { st.typed++; });
        traceCommit(e);
        if (waitMs(45 + (esp_random() % 60), State::Typing) == Flow::Abort) return Flow::Abort;
        continue;
      }
    }
    if (typeCodepoint(cp, nextCp, true, false) == Flow::Abort) return Flow::Abort;
  }

  releaseHeldShift(cfg);
  if (waitMs(tp.noticePauseMs, State::Typing) == Flow::Abort) return Flow::Abort;
  if (eraseBackspaces(tp.backspaceCount, s) == Flow::Abort) return Flow::Abort;
  return waitMs(tp.postErasePauseMs, State::Typing);
}

Flow humanPauseWithMouse(uint32_t totalMs, const Settings& s) {
  if (!s.humanMouse || totalMs < 1400) {
    return waitMs(totalMs, State::Typing);
  }

  const uint32_t tStart = millis();
  auto timeRemaining = [&]() -> uint32_t {
    const uint32_t el = millis() - tStart;
    return el >= totalMs ? 0 : totalMs - el;
  };

  // Chwila bezruchu zanim ręka zejdzie z klawiatury na mysz (15–35% pauzy).
  const uint32_t prePct = 15 + (esp_random() % 21);
  if (waitMs(totalMs * prePct / 100, State::Typing) == Flow::Abort) return Flow::Abort;

  // Płynny ruch po krzywej Béziera w miękkich granicach okna edytora (bez symetrycznego teleportu).
  int32_t dx = 0, dy = 0;
  human::pickIdleMouseTarget(g_mouseDrift, dx, dy, espRand);
  if (mouseMove(dx, dy, true) == Flow::Abort) return Flow::Abort;

  // Przy dłuższych pauzach (czytanie kodu wyżej/niżej w IDE): pojedyncze tiki scrolla i powrót.
  const bool doScroll = (totalMs >= 2600) && ((esp_random() % 100) < 42);
  if (doScroll && timeRemaining() > 900) {
    const uint8_t ticks = static_cast<uint8_t>(1 + (esp_random() % 3));  // 1..3 tiki
    const int32_t dir = (esp_random() % 100 < 65) ? 1 : -1;             // częściej w górę (czytanie napisanego kodu)
    if (scrollMouse(dir * ticks, true) == Flow::Abort) return Flow::Abort;

    const uint32_t rem = timeRemaining();
    const uint32_t readWait = rem > 600 ? (rem * (45 + (esp_random() % 20)) / 100) : rem / 2;
    if (waitMs(readWait, State::Typing) == Flow::Abort) return Flow::Abort;

    if (scrollMouse(-dir * ticks, true) == Flow::Abort) return Flow::Abort;
  }

  // Przy bardzo długich pauzach (> 4 s) opcjonalny drugi ruch kursorem (spójny ze stanem driftu).
  if (totalMs >= 4200 && timeRemaining() > 900 && (esp_random() % 100) < 40) {
    if (waitMs(timeRemaining() / 2, State::Typing) == Flow::Abort) return Flow::Abort;
    int32_t dx2 = 0, dy2 = 0;
    human::pickIdleMouseTarget(g_mouseDrift, dx2, dy2, espRand);
    if (mouseMove(dx2, dy2, true) == Flow::Abort) return Flow::Abort;
  }

  const uint32_t tail = timeRemaining();
  return tail > 0 ? waitMs(tail, State::Typing) : Flow::Continue;
}

bool nextCharWantsShift(const std::deque<MacroAction>& q, const Settings& s) {
  if (q.empty() || q.front().type != MacroAction::Type::Char) return false;
  const uint32_t ncp = q.front().cp;
  if (ncp == '\n' || ncp == ' ' || ncp == '\t') return false;
  KeymapOptions opt;
  opt.tildeIsDeadKey = s.tildeDeadKey;
  KeyStroke nk;
  return lookupKey(ncp, nk, opt) && !nk.deadKey && nk.mod == hk::ModLShift;
}

// Jedno przejście przez tekst (od bieżącej pozycji źródła do końca).
PassEnd typePass(TextSource& src) {
  MacroParser parser;
  std::vector<MacroAction> tmpActions;
  std::deque<MacroAction> q;
  Utf8Decoder dec;
  bool srcEof = false;
  bool lastCR = false;
  bool atLineStart = true;
  uint8_t leadingSpaces = 0;
  bool passHasHumanMacros = false;
  uint32_t prevCp = '\n';
  uint32_t lineLastNonWs = 0;
  uint16_t lineNonWsCount = 0;
  uint16_t curLineIndent = 0;
  uint16_t prevLineIndent = 0;
  uint32_t cps[2];

  g_hState.reset();
  g_mouseDrift.reset();

  auto fillQueue = [&](size_t minCount) {
    while (!srcEof && q.size() < minCount) {
      const int b = src.read();
      const int n = b >= 0 ? dec.feed(static_cast<uint8_t>(b), cps) : dec.finish(cps);
      tmpActions.clear();
      const bool macrosOn = settings().macros;
      for (int i = 0; i < n; ++i) {
        uint32_t cp = cps[i];
        // CR, LF i CRLF -> jeden Enter
        if (cp == '\r') {
          cp = '\n';
          lastCR = true;
        } else if (cp == '\n' && lastCR) {
          lastCR = false;
          continue;
        } else {
          lastCR = false;
        }
        if (macrosOn) parser.feed(cp, tmpActions);
        else tmpActions.push_back(MacroAction::chr(cp));
      }
      if (b < 0) {
        if (macrosOn) parser.finish(tmpActions);  // niedomknięte "{..." wpisz dosłownie
        srcEof = true;
      }
      for (const MacroAction& ma : tmpActions) {
        if (macrosOn && isHumanMacroAction(ma)) passHasHumanMacros = true;
        q.push_back(ma);
      }
      updateStatus([&](Status& st) { st.position = src.position(); });
    }
  };

  auto flushSpaces = [&](uint8_t& cnt, const Settings& s) -> Flow {
    while (cnt > 0) {
      --cnt;
      if (typeCodepoint(' ', cnt > 0 ? ' ' : 0, s.humanize, false) == Flow::Abort) return Flow::Abort;
    }
    return Flow::Continue;
  };

  for (;;) {
    fillQueue(20);
    if (q.empty()) {
      if (leadingSpaces > 0) {
        if (flushSpaces(leadingSpaces, settings()) == Flow::Abort) return PassEnd::Abort;
      }
      releaseHeldShift(makeHumanCfg(settings()));
      return PassEnd::Finished;
    }

    if (!usbhid::ready()) return PassEnd::Unplugged;
    if (timeUp()) return PassEnd::TimeUp;

    const MacroAction a = q.front();
    q.pop_front();
    const Settings s = settings();
    const bool microHuman = s.humanize;
    const bool macroHuman = s.humanize && !passHasHumanMacros;

    if (a.type == MacroAction::Type::Char) {
      if (atLineStart && a.cp == ' ' && s.spacesToTab > 0) {
        ++leadingSpaces;
        ++curLineIndent;
        if (leadingSpaces >= s.spacesToTab) {
          leadingSpaces = 0;
          MacroAction tabAct{};
          tabAct.type = MacroAction::Type::Key;
          tabAct.key = hk::Tab;
          tabAct.repeat = 1;
          if (runAction(tabAct) == Flow::Abort) return PassEnd::Abort;
        }
        updateTimeLeft();
        continue;
      }
      if (leadingSpaces > 0) {
        if (flushSpaces(leadingSpaces, s) == Flow::Abort) return PassEnd::Abort;
      }

      const bool wasAtLineStart = atLineStart;
      if (a.cp == '\n') {
        atLineStart = true;
      } else if (a.cp == ' ' || a.cp == '\t') {
        if (atLineStart) curLineIndent += (a.cp == '\t') ? 4 : 1;
      } else {
        atLineStart = false;
        lineLastNonWs = a.cp;
        ++lineNonWsCount;
      }

      // 1) Makro-humanizacja: naturalne błędy IDE (opóźnione wykrycie, transpozycja, double-tap,
      //    Shift slip, kontekstowe falstarty na bazie prawdziwego kodu) – tylko gdy tekst nie ma już makr.
      if (macroHuman && !atLineStart && s.humanTypoPct > 0) {
        const bool firstNonWs = wasAtLineStart && a.cp != '\n' && a.cp != ' ' && a.cp != '\t';
        const bool afterSpace = !wasAtLineStart && prevCp == ' ';
        uint32_t lookahead[16];
        size_t lookCount = 0;
        lookahead[lookCount++] = a.cp;
        for (size_t i = 0; i < q.size() && lookCount < 16; ++i) {
          if (q[i].type != MacroAction::Type::Char) break;
          lookahead[lookCount++] = q[i].cp;
        }
        const human::TimingConfig cfg = makeHumanCfg(s);
        const human::TypoPlan tp = human::planTypo(lookahead, lookCount, firstNonWs, afterSpace,
                                                   cfg, g_hState, espRand);
        if (tp.kind != human::TypoKind::None) {
          if (executeTypoPlan(tp, s) == Flow::Abort) return PassEnd::Abort;
          if (tp.consumedOrig > 0) {
            // Pierwszy znak (np. przy double-tap / Shift-slip) został już poprawnie wpisany na ekran.
            prevCp = a.cp;
            updateTimeLeft();
            continue;
          }
        }
      }

      // 2) Zamykanie popupu IntelliSense przed Enterem (gdy włączony reset auto-wcięcia IDE).
      if (a.cp == '\n' && s.resetIndent && !passHasHumanMacros) {
        if (tapRawKeyAction(hk::Escape, 0, 1, s) == Flow::Abort) return PassEnd::Abort;
      }

      // 3) Mikro-humanizacja: 2-key rollover dla pary zwykłych liter (gdy brak kolejnego błędu/pauzy).
      bool handledRollover = false;
      if (microHuman && s.humanRollover && !atLineStart && a.cp != '\n' && !q.empty() &&
          q.front().type == MacroAction::Type::Char) {
        const uint32_t cp2 = q.front().cp;
        const uint32_t nextAfter2 = (q.size() >= 2 && q[1].type == MacroAction::Type::Char) ? q[1].cp : 0;
        Flow rFlow = Flow::Continue;
        if (tryTypeRolloverPair(a.cp, cp2, nextAfter2, s, rFlow)) {
          if (rFlow == Flow::Abort) return PassEnd::Abort;
          q.pop_front();
          lineLastNonWs = cp2;
          ++lineNonWsCount;
          prevCp = cp2;
          handledRollover = true;
        }
      }

      // 4) Wpisanie pojedynczego znaku (z pełną mikro-humanizacją: bursty, digrafy, zmienny hold, płynny Shift).
      if (!handledRollover) {
        const uint32_t nextCp = (!q.empty() && q.front().type == MacroAction::Type::Char) ? q.front().cp : 0;
        const bool keepShift = microHuman && nextCharWantsShift(q, s);
        if (typeCodepoint(a.cp, nextCp, microHuman, keepShift) == Flow::Abort) return PassEnd::Abort;
        prevCp = a.cp;
      }

      // 5) Reset auto-wcięcia IDE po Enterze + naturalne pauzy na końcu linii / bloku.
      if (a.cp == '\n') {
        const bool blankLine = (lineNonWsCount == 0);
        const bool endedBlock = (lineLastNonWs == '}' || lineLastNonWs == ']' || lineLastNonWs == ')');
        const bool indentChanged = (!blankLine && curLineIndent != prevLineIndent);
        const uint16_t finishedLen = lineNonWsCount;

        lineLastNonWs = 0;
        lineNonWsCount = 0;
        prevLineIndent = curLineIndent;
        curLineIndent = 0;

        if (s.resetIndent && !passHasHumanMacros) {
          if (resetIdeIndent(s) == Flow::Abort) return PassEnd::Abort;
        }
        if (macroHuman && s.humanPausePct > 0) {
          const human::TimingConfig cfg = makeHumanCfg(s);
          const uint32_t pauseMs = human::computeLinePauseMs(blankLine, endedBlock, indentChanged,
                                                             finishedLen, cfg, espRand);
          if (pauseMs > 0) {
            releaseHeldShift(cfg);
            if (humanPauseWithMouse(pauseMs, s) == Flow::Abort) return PassEnd::Abort;
          }
        }
      }
    } else {
      if (leadingSpaces > 0) {
        if (flushSpaces(leadingSpaces, s) == Flow::Abort) return PassEnd::Abort;
      }
      if (runAction(a) == Flow::Abort) return PassEnd::Abort;
    }
    updateTimeLeft();
  }
}

// Przerwa między powtórzeniami – w kawałkach, żeby odświeżać pozostały czas.
Flow gapWait(uint32_t ms) {
  while (ms > 0 && !timeUp()) {
    const uint32_t step = ms < 100 ? ms : 100;
    if (waitMs(step, State::Typing) == Flow::Abort) return Flow::Abort;
    ms -= step;
    updateTimeLeft();
  }
  return Flow::Continue;
}

void runJob(TextSource* raw) {
  std::unique_ptr<TextSource> src(raw);
  const Settings s0 = settings();  // tryb powtarzania ustalony na start zadania
  switch (s0.repeatMode) {
    case RepeatMode::Once: g_passes = 1; break;
    case RepeatMode::Count: g_passes = s0.repeatCount ? s0.repeatCount : 1; break;
    case RepeatMode::Infinite:
    case RepeatMode::Duration: g_passes = 0; break;
  }
  g_gapOverrideMs = -1;
  g_durationMs = s0.repeatMode == RepeatMode::Duration ? s0.repeatDurationS * 1000 : 0;

  updateStatus([&](Status& st) {
    st = Status{};
    st.state = State::Countdown;
    st.total = src->size();
    st.pass = 1;
    st.passes = g_passes;
    st.timeLeftMs = g_durationMs;
    strlcpy(st.source, src->name(), sizeof(st.source));
  });
  livehid::releaseAllSync();  // puść ewentualne klawisze/przyciski z trybu Live przed pisaniem
  portENTER_CRITICAL(&g_mux);
  g_traceCount = 0;
  portEXIT_CRITICAL(&g_mux);
  LOG("start: %s (%lu B), tryb %s", src->name(), static_cast<unsigned long>(src->size()),
      repeatModeId(s0.repeatMode));

  if (countdown() == Flow::Abort) goto done;

  // Włączony Caps Lock odwróciłby wielkość liter – wyłącz go.
  if (usbhid::capsLock()) {
    KeyStroke caps;
    caps.key = hk::CapsLock;
    tap(caps, settings().holdMs);
    vTaskDelay(pdMS_TO_TICKS(50));
    LOG("wyłączono Caps Lock");
  }

  setState(State::Typing);
  g_typingStart = millis();
  g_pausedMsAcc = 0;

  for (uint32_t pass = 1;; ++pass) {
    updateStatus([pass](Status& st) {
      st.pass = pass;
      st.position = 0;
    });
    const PassEnd end = typePass(*src);
    if (end == PassEnd::Abort) goto done;
    if (end == PassEnd::Unplugged) {
      LOG("host odłączony/uśpiony – przerwano");
      goto done;
    }
    if (end == PassEnd::TimeUp) {
      LOG("koniec czasu");
      break;
    }
    if (g_passes && pass >= g_passes) break;
    if (src->size() == 0) break;  // pusty tekst – nie ma czego powtarzać
    // Min. 10 ms: tekst bez wpisywalnych znaków nie może zakręcić pętlą bez oddania CPU.
    const uint32_t gap = g_gapOverrideMs >= 0 ? static_cast<uint32_t>(g_gapOverrideMs) : settings().repeatGapMs;
    if (gapWait(std::max<uint32_t>(gap, 10)) == Flow::Abort) goto done;
    if (timeUp()) break;
    if (!src->rewind()) {
      LOG("nie można przewinąć źródła");
      break;
    }
  }

done:
  releaseAll();
  g_durationMs = 0;
  updateStatus([](Status& st) {
    st.state = State::Idle;
    st.countdownMs = 0;
    st.timeLeftMs = 0;
  });
  const Status st = status();
  LOG("koniec: wpisano %lu, pominięto %lu, przejść %lu", static_cast<unsigned long>(st.typed),
      static_cast<unsigned long>(st.skipped), static_cast<unsigned long>(st.pass));
}

void typerTask(void*) {
  Cmd c;
  for (;;) {
    if (xQueueReceive(g_queue, &c, portMAX_DELAY) != pdTRUE) continue;
    if (c.type == CmdType::Start) runJob(c.src);  // pozostałe polecenia w stanie Idle nic nie robią
  }
}

void post(CmdType type, TextSource* src = nullptr) {
  Cmd c{type, src};
  if (xQueueSend(g_queue, &c, pdMS_TO_TICKS(50)) != pdTRUE) delete src;
}

}  // namespace

void begin() {
  g_queue = xQueueCreate(8, sizeof(Cmd));
  // Rdzeń 1 (jak loop), wyższy priorytet – równe tempo pisania niezależnie od WWW.
  xTaskCreatePinnedToCore(typerTask, "typer", 8192, nullptr, 3, nullptr, 1);
}

bool start(std::unique_ptr<TextSource> src) {
  if (!src || status().state != State::Idle) return false;
  post(CmdType::Start, src.release());
  return true;
}

void pause() { post(CmdType::Pause); }
void resume() { post(CmdType::Resume); }
void togglePause() { post(CmdType::TogglePause); }
void stop() { post(CmdType::Stop); }

Settings settings() {
  portENTER_CRITICAL(&g_mux);
  Settings s = g_settings;
  portEXIT_CRITICAL(&g_mux);
  return s;
}

void setSettings(const Settings& s) {
  portENTER_CRITICAL(&g_mux);
  g_settings = s;
  portEXIT_CRITICAL(&g_mux);
}

Status status() {
  portENTER_CRITICAL(&g_mux);
  Status s = g_status;
  portEXIT_CRITICAL(&g_mux);
  return s;
}

const char* repeatModeId(RepeatMode m) {
  switch (m) {
    case RepeatMode::Once: return "once";
    case RepeatMode::Count: return "count";
    case RepeatMode::Infinite: return "infinite";
    case RepeatMode::Duration: return "duration";
  }
  return "once";
}

bool parseRepeatMode(const char* id, RepeatMode& out) {
  for (RepeatMode m : {RepeatMode::Once, RepeatMode::Count, RepeatMode::Infinite, RepeatMode::Duration}) {
    if (strcmp(id, repeatModeId(m)) == 0) {
      out = m;
      return true;
    }
  }
  return false;
}

const char* stateName(State s) {
  switch (s) {
    case State::Idle: return "gotowy";
    case State::Countdown: return "odliczanie";
    case State::Typing: return "piszę";
    case State::Paused: return "pauza";
  }
  return "?";
}

std::string traceText() {
  static TraceEntry copy[kTraceLen];  // tylko z jednego zadania (serwer WWW)
  portENTER_CRITICAL(&g_mux);
  const size_t count = g_traceCount;
  memcpy(copy, g_trace, sizeof(copy));
  portEXIT_CRITICAL(&g_mux);

  std::string out = "znak -> raporty HID [modyfikatory klawisz] (hex)\n";
  char line[96];
  for (size_t i = count > kTraceLen ? count - kTraceLen : 0; i < count; ++i) {
    const TraceEntry& e = copy[i % kTraceLen];
    if (e.kind != MacroAction::Type::Char) {
      static const char* const kBtn[] = {"", "LEFT", "RIGHT", "", "MIDDLE"};
      const char* btn = e.a >= 0 && e.a <= 4 ? kBtn[e.a] : "?";
      switch (e.kind) {
        case MacroAction::Type::Key:
          snprintf(line, sizeof(line), "{klawisz x%u}  -> [%02X %02X]", e.repeat, e.mod[0], e.key[0]);
          break;
        case MacroAction::Type::Delay: snprintf(line, sizeof(line), "{DELAY %ld}", static_cast<long>(e.a)); break;
        case MacroAction::Type::MouseMove:
          snprintf(line, sizeof(line), "{MOUSE %ld %ld}", static_cast<long>(e.a), static_cast<long>(e.b));
          break;
        case MacroAction::Type::Click: snprintf(line, sizeof(line), "{CLICK %s x%u}", btn, e.repeat); break;
        case MacroAction::Type::MouseDown: snprintf(line, sizeof(line), "{MOUSEDOWN %s}", btn); break;
        case MacroAction::Type::MouseUp: snprintf(line, sizeof(line), "{MOUSEUP %s}", btn); break;
        case MacroAction::Type::Repeat: snprintf(line, sizeof(line), "{REPEAT}"); break;
        case MacroAction::Type::Scroll: snprintf(line, sizeof(line), "{SCROLL %ld}", static_cast<long>(e.a)); break;
        default: line[0] = 0; break;
      }
      out += line;
      out += '\n';
      continue;
    }
    char shown[8] = "";
    if (e.cp == '\n') snprintf(shown, sizeof(shown), "\\n");
    else if (e.cp == '\t') snprintf(shown, sizeof(shown), "\\t");
    else if (e.cp >= 0x20 && e.cp < 0x7F) snprintf(shown, sizeof(shown), "'%c'", static_cast<char>(e.cp));
    snprintf(line, sizeof(line), "U+%04lX %-4s ->", static_cast<unsigned long>(e.cp), shown);
    out += line;
    for (uint8_t j = 0; j < e.n; ++j) {
      snprintf(line, sizeof(line), " [%02X %02X]", e.mod[j], e.key[j]);
      out += line;
    }
    if (e.fallback) out += "  (zamiennik)";
    if (e.n == 0) out += "  POMINIĘTO";
    out += '\n';
  }
  return out;
}

uint8_t progressPercent(const Status& s) {
  if (s.total == 0) return 0;
  return static_cast<uint8_t>((static_cast<uint64_t>(s.position) * 100) / s.total);
}

}  // namespace typer
