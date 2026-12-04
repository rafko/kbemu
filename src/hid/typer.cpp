#include "typer.h"

#include <Arduino.h>

#include <algorithm>

#include "config.h"
#include "hid_keys.h"
#include "keymap.h"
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
                    cfg::DEFAULT_START_DELAY_MS, true, true, RepeatMode::Once, 1, 60, 1000};

// Powtarzanie bieżącego zadania: na start z ustawień, {REPEAT ...} w tekście je nadpisuje.
uint32_t g_passes = 1;       // 0 = bez limitu przejść
uint32_t g_durationMs = 0;   // 0 = bez limitu czasu
int32_t g_gapOverrideMs = -1;  // -1 = przerwa z ustawień

uint32_t g_pausedMsAcc = 0;  // suma pauz w bieżącym zadaniu (patrz typingElapsed)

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

void releaseAll() {
  sendReport(0, 0);
  usbhid::mouse().release(MOUSE_ALL);  // np. po {MOUSEDOWN} przerwanym pauzą/stopem
}

void tap(const KeyStroke& k, uint16_t holdMs) {
  // Najpierw sam modyfikator: część hostów (RDP, maszyny wirtualne) gubi AltGr/Shift,
  // gdy przychodzi w tym samym raporcie co klawisz.
  if (k.mod) sendReport(k.mod, 0);
  sendReport(k.mod, k.key);
  vTaskDelay(pdMS_TO_TICKS(holdMs ? holdMs : 1));
  releaseAll();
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

Flow typeStroke(const KeyStroke& k, const Settings& s, TraceEntry& e) {
  traceAdd(e, k);
  tap(k, s.holdMs);
  if (k.deadKey) {
    KeyStroke space;
    space.key = hk::Space;
    traceAdd(e, space);
    vTaskDelay(pdMS_TO_TICKS(s.holdMs ? s.holdMs : 1));
    tap(space, s.holdMs);
  }
  return waitMs(charGapMs(s), State::Typing);
}

Flow typeCodepointImpl(uint32_t cp, TraceEntry& e) {
  const Settings s = settings();  // co znak – zmiana prędkości działa w trakcie
  KeymapOptions opt;
  opt.tildeIsDeadKey = s.tildeDeadKey;

  KeyStroke k;
  if (lookupKey(cp, k, opt)) {
    updateStatus([](Status& st) { st.typed++; });
    return typeStroke(k, s, e);
  }
  if (const char* fb = asciiFallback(cp)) {
    e.fallback = true;
    for (; *fb; ++fb) {
      if (!lookupKey(static_cast<uint8_t>(*fb), k, opt)) continue;
      updateStatus([](Status& st) { st.typed++; });
      if (typeStroke(k, s, e) == Flow::Abort) return Flow::Abort;
    }
    return Flow::Continue;
  }
  updateStatus([](Status& st) { st.skipped++; });
  LOG("pominięto U+%04lX", static_cast<unsigned long>(cp));
  return Flow::Continue;
}

Flow typeCodepoint(uint32_t cp) {
  TraceEntry e{};
  e.cp = cp;
  const Flow f = typeCodepointImpl(cp, e);
  traceCommit(e);
  return f;
}

// --- makra -------------------------------------------------------------------

int8_t clamp127(int32_t v) { return static_cast<int8_t>(v > 127 ? 127 : (v < -127 ? -127 : v)); }

void mouseMove(int32_t dx, int32_t dy) {
  while (dx || dy) {  // raport HID przenosi max ±127 na oś
    const int8_t sx = clamp127(dx), sy = clamp127(dy);
    usbhid::mouse().move(sx, sy);
    dx -= sx;
    dy -= sy;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

Flow runActionImpl(const MacroAction& a, TraceEntry& e) {
  const Settings s = settings();
  switch (a.type) {
    case MacroAction::Type::Char:
      return Flow::Continue;  // obsługiwane przez typeCodepoint

    case MacroAction::Type::Key: {
      KeyStroke k;
      k.mod = a.mod;
      k.key = a.key;
      traceAdd(e, k);
      for (uint16_t i = 0; i < a.repeat; ++i) {
        tap(k, s.holdMs);
        updateStatus([](Status& st) { st.typed++; });
        if (waitMs(charGapMs(s), State::Typing) == Flow::Abort) return Flow::Abort;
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
      mouseMove(a.a, a.b);
      return waitMs(charGapMs(s), State::Typing);

    case MacroAction::Type::Click:
      for (uint16_t i = 0; i < a.repeat; ++i) {
        usbhid::mouse().press(a.button);
        vTaskDelay(pdMS_TO_TICKS(s.holdMs ? s.holdMs : 1));
        usbhid::mouse().release(a.button);
        if (i + 1 < a.repeat) vTaskDelay(pdMS_TO_TICKS(60));  // w czasie dwukliku systemu
      }
      return waitMs(charGapMs(s), State::Typing);

    case MacroAction::Type::MouseDown:
      usbhid::mouse().press(a.button);
      return waitMs(charGapMs(s), State::Typing);

    case MacroAction::Type::MouseUp:
      usbhid::mouse().release(a.button);
      return waitMs(charGapMs(s), State::Typing);

    case MacroAction::Type::Scroll: {
      int32_t left = a.a;
      while (left) {
        const int8_t step = clamp127(left);
        usbhid::mouse().move(0, 0, step);
        left -= step;
        vTaskDelay(pdMS_TO_TICKS(2));
      }
      return waitMs(charGapMs(s), State::Typing);
    }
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

// Jedno przejście przez tekst (od bieżącej pozycji źródła do końca).
PassEnd typePass(TextSource& src) {
  MacroParser parser;
  std::vector<MacroAction> actions;
  Utf8Decoder dec;
  bool lastCR = false;
  uint32_t cps[2];
  for (;;) {
    const int b = src.read();
    const int n = b >= 0 ? dec.feed(static_cast<uint8_t>(b), cps) : dec.finish(cps);
    actions.clear();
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
      if (settings().macros) parser.feed(cp, actions);
      else actions.push_back(MacroAction::chr(cp));
    }
    if (b < 0) parser.finish(actions);  // niedomknięte "{..." wpisz dosłownie

    for (const MacroAction& a : actions) {
      if (!usbhid::ready()) return PassEnd::Unplugged;
      if (timeUp()) return PassEnd::TimeUp;
      if (runAction(a) == Flow::Abort) return PassEnd::Abort;
      updateTimeLeft();
    }
    updateStatus([&](Status& st) { st.position = src.position(); });
    if (b < 0) return PassEnd::Finished;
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
  xTaskCreatePinnedToCore(typerTask, "typer", 4096, nullptr, 3, nullptr, 1);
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
