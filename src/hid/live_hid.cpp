#include "live_hid.h"

#include <Arduino.h>

#include <algorithm>
#include <atomic>
#include <cstring>

#include "hid_keys.h"
#include "keymap.h"
#include "typer.h"
#include "usb_hid.h"
#include "utf8.h"

namespace livehid {
namespace {

constexpr uint8_t kValidMouseButtons = MOUSE_LEFT | MOUSE_RIGHT | MOUSE_MIDDLE;
constexpr size_t kMaxLiveText = 64;

enum class EventType : uint8_t {
  KeyReport,
  KeyTap,
  Text,
  MouseMove,
  MouseButton,
  MouseClick,
  MouseScroll,
  ReleaseAll,
};

struct Event {
  EventType type;
  uint8_t mod;
  uint8_t key;
  uint8_t count;
  int16_t a;
  int16_t b;
  uint8_t keys[6];
  char text[kMaxLiveText];
};

QueueHandle_t g_queue = nullptr;
SemaphoreHandle_t g_mutex = nullptr;
std::atomic<bool> g_releasePending{false};

KeyReport g_heldReport{};
uint8_t g_heldMouse = 0;

int8_t clamp127(int32_t v) {
  return static_cast<int8_t>(v > 127 ? 127 : (v < -127 ? -127 : v));
}

uint16_t liveHoldMs() {
  const uint16_t h = typer::settings().holdMs;
  if (h < 6) return 6;
  if (h > 30) return 30;
  return h;
}

bool canSend() {
  return usbhid::ready() && typer::status().state == typer::State::Idle;
}

void doReleaseLocked() {
  g_heldReport = KeyReport{};
  g_heldMouse = 0;
  if (usbhid::ready()) {
    usbhid::keyboard().sendReport(&g_heldReport);
    usbhid::mouse().release(MOUSE_ALL);
  }
}

void tapStrokeLocked(const KeyStroke& k, uint16_t holdMs) {
  if (!canSend()) return;
  KeyReport rep = g_heldReport;
  rep.modifiers |= k.mod;
  if (k.mod && k.key) {
    usbhid::keyboard().sendReport(&rep);
    vTaskDelay(pdMS_TO_TICKS(4));
  }
  if (k.key) {
    bool present = false;
    for (uint8_t i = 0; i < 6; ++i) {
      if (rep.keys[i] == k.key) {
        present = true;
        break;
      }
    }
    if (!present) {
      for (uint8_t i = 0; i < 6; ++i) {
        if (rep.keys[i] == 0) {
          rep.keys[i] = k.key;
          break;
        }
      }
    }
  }
  usbhid::keyboard().sendReport(&rep);
  vTaskDelay(pdMS_TO_TICKS(holdMs));
  usbhid::keyboard().sendReport(&g_heldReport);
}

void handleTextLocked(const Event& e) {
  const typer::Settings s = typer::settings();
  const uint16_t hold = liveHoldMs();
  KeymapOptions opt;
  opt.tildeIsDeadKey = s.tildeDeadKey;

  Utf8Decoder dec;
  uint32_t cps[2];
  const size_t len = std::min<size_t>(e.count, kMaxLiveText);

  auto emitCp = [&](uint32_t cp) {
    if (!canSend()) return;
    if (cp == '\r') cp = '\n';
    KeyStroke k;
    if (lookupKey(cp, k, opt)) {
      k.mod |= e.mod;
      tapStrokeLocked(k, hold);
      if (k.deadKey && canSend()) {
        vTaskDelay(pdMS_TO_TICKS(hold));
        KeyStroke sp{};
        sp.key = hk::Space;
        tapStrokeLocked(sp, hold);
      }
      vTaskDelay(pdMS_TO_TICKS(4));
      return;
    }
    if (const char* fb = asciiFallback(cp)) {
      for (; *fb && canSend(); ++fb) {
        if (lookupKey(static_cast<uint8_t>(*fb), k, opt)) {
          k.mod |= e.mod;
          tapStrokeLocked(k, hold);
          vTaskDelay(pdMS_TO_TICKS(4));
        }
      }
    }
  };

  for (size_t i = 0; i < len && canSend(); ++i) {
    const int n = dec.feed(static_cast<uint8_t>(e.text[i]), cps);
    for (int j = 0; j < n; ++j) emitCp(cps[j]);
  }
  const int n = dec.finish(cps);
  for (int j = 0; j < n && canSend(); ++j) emitCp(cps[j]);
}

void handleEvent(const Event& e) {
  if (xSemaphoreTake(g_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return;

  if (g_releasePending.exchange(false) || e.type == EventType::ReleaseAll) {
    doReleaseLocked();
    if (e.type == EventType::ReleaseAll) {
      xSemaphoreGive(g_mutex);
      return;
    }
  }

  if (!canSend()) {
    xSemaphoreGive(g_mutex);
    return;
  }

  switch (e.type) {
    case EventType::KeyReport: {
      g_heldReport = KeyReport{};
      g_heldReport.modifiers = e.mod;
      const uint8_t cnt = std::min<uint8_t>(e.count, 6);
      for (uint8_t i = 0; i < cnt; ++i) g_heldReport.keys[i] = e.keys[i];
      usbhid::keyboard().sendReport(&g_heldReport);
      break;
    }

    case EventType::KeyTap: {
      KeyStroke k{};
      k.mod = e.mod;
      k.key = e.key;
      tapStrokeLocked(k, liveHoldMs());
      break;
    }

    case EventType::Text:
      handleTextLocked(e);
      break;

    case EventType::MouseMove: {
      int32_t dx = e.a;
      int32_t dy = e.b;
      // Scal kolejne zaległe ruchy myszy z kolejki dla płynnego kursora bez opóźnień.
      Event next;
      while (xQueuePeek(g_queue, &next, 0) == pdTRUE && next.type == EventType::MouseMove) {
        if (xQueueReceive(g_queue, &next, 0) == pdTRUE) {
          dx += next.a;
          dy += next.b;
        }
      }
      while ((dx || dy) && canSend()) {
        const int8_t sx = clamp127(dx);
        const int8_t sy = clamp127(dy);
        usbhid::mouse().move(sx, sy);
        dx -= sx;
        dy -= sy;
        if (dx || dy) vTaskDelay(pdMS_TO_TICKS(2));
      }
      break;
    }

    case EventType::MouseButton: {
      const uint8_t btn = e.key & kValidMouseButtons;
      if (!btn) break;
      if (e.count) {
        g_heldMouse |= btn;
        usbhid::mouse().press(btn);
      } else {
        g_heldMouse &= static_cast<uint8_t>(~btn);
        usbhid::mouse().release(btn);
      }
      break;
    }

    case EventType::MouseClick: {
      const uint8_t btn = e.key & kValidMouseButtons;
      if (!btn) break;
      const uint8_t reps = e.count >= 2 ? 2 : 1;
      for (uint8_t i = 0; i < reps && canSend(); ++i) {
        usbhid::mouse().press(btn);
        vTaskDelay(pdMS_TO_TICKS(14));
        if (!(g_heldMouse & btn)) usbhid::mouse().release(btn);
        if (i + 1 < reps) vTaskDelay(pdMS_TO_TICKS(45));
      }
      break;
    }

    case EventType::MouseScroll: {
      int32_t wheel = e.a;
      int32_t pan = e.b;
      while ((wheel || pan) && canSend()) {
        const int8_t sw = clamp127(wheel);
        const int8_t sp = clamp127(pan);
        usbhid::mouse().move(0, 0, sw, sp);
        wheel -= sw;
        pan -= sp;
        if (wheel || pan) vTaskDelay(pdMS_TO_TICKS(2));
      }
      break;
    }

    case EventType::ReleaseAll:
      break;
  }

  xSemaphoreGive(g_mutex);
}

void liveTask(void*) {
  Event e;
  for (;;) {
    if (xQueueReceive(g_queue, &e, pdMS_TO_TICKS(200)) == pdTRUE) {
      handleEvent(e);
    } else if (g_releasePending.exchange(false)) {
      if (xSemaphoreTake(g_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        doReleaseLocked();
        xSemaphoreGive(g_mutex);
      }
    }
  }
}

void enqueue(const Event& e) {
  if (!g_queue) return;
  xQueueSend(g_queue, &e, 0);
}

}  // namespace

void begin() {
  if (g_queue) return;
  g_mutex = xSemaphoreCreateMutex();
  g_queue = xQueueCreate(24, sizeof(Event));
  xTaskCreatePinnedToCore(liveTask, "livehid", 3072, nullptr, 3, nullptr, 1);
}

void keyReport(uint8_t mod, const uint8_t* keys, uint8_t count) {
  Event e{};
  e.type = EventType::KeyReport;
  e.mod = mod;
  e.count = std::min<uint8_t>(count, 6);
  if (keys && e.count) memcpy(e.keys, keys, e.count);
  enqueue(e);
}

void keyTap(uint8_t mod, uint8_t key) {
  if (!mod && !key) return;
  Event e{};
  e.type = EventType::KeyTap;
  e.mod = mod;
  e.key = key;
  enqueue(e);
}

void typeText(const char* utf8, size_t len, uint8_t extraMod) {
  if (!utf8 || len == 0) return;
  Event e{};
  e.type = EventType::Text;
  e.mod = extraMod;
  const size_t n = std::min<size_t>(len, kMaxLiveText);
  memcpy(e.text, utf8, n);
  e.count = static_cast<uint8_t>(n);
  enqueue(e);
}

void mouseMove(int16_t dx, int16_t dy) {
  if (!dx && !dy) return;
  Event e{};
  e.type = EventType::MouseMove;
  e.a = dx;
  e.b = dy;
  enqueue(e);
}

void mouseButton(uint8_t button, bool down) {
  const uint8_t btn = button & kValidMouseButtons;
  if (!btn) return;
  Event e{};
  e.type = EventType::MouseButton;
  e.key = btn;
  e.count = down ? 1 : 0;
  enqueue(e);
}

void mouseClick(uint8_t button, uint8_t count) {
  const uint8_t btn = button & kValidMouseButtons;
  if (!btn) return;
  Event e{};
  e.type = EventType::MouseClick;
  e.key = btn;
  e.count = count >= 2 ? 2 : 1;
  enqueue(e);
}

void mouseScroll(int16_t wheel, int16_t pan) {
  if (!wheel && !pan) return;
  Event e{};
  e.type = EventType::MouseScroll;
  e.a = wheel;
  e.b = pan;
  enqueue(e);
}

void releaseAll() {
  g_releasePending.store(true);
  Event e{};
  e.type = EventType::ReleaseAll;
  enqueue(e);
}

void releaseAllSync() {
  g_releasePending.store(false);
  if (!g_mutex) return;
  if (xSemaphoreTake(g_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
    if (g_queue) xQueueReset(g_queue);
    doReleaseLocked();
    xSemaphoreGive(g_mutex);
  }
}

}  // namespace livehid
