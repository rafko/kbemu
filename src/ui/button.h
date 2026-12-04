#pragma once
// Przycisk aktywny stanem niskim: debouncing, krótkie i długie naciśnięcie.
// Długie zgłaszane już w trakcie trzymania (nie dopiero po puszczeniu).
#include <Arduino.h>

class Button {
 public:
  enum class Event { None, Short, Long };

  Button(int pin, uint32_t debounceMs, uint32_t longMs)
      : pin_(pin), debounceMs_(debounceMs), longMs_(longMs) {}

  void begin() { pinMode(pin_, INPUT_PULLUP); }

  Event poll() {
    const uint32_t now = millis();
    const bool raw = digitalRead(pin_) == LOW;
    if (raw != lastRaw_) { lastRaw_ = raw; changedAt_ = now; }

    if (now - changedAt_ >= debounceMs_ && raw != pressed_) {
      pressed_ = raw;
      if (pressed_) {
        pressedAt_ = now;
        longFired_ = false;
      } else if (!longFired_) {
        return Event::Short;
      }
    }
    if (pressed_ && !longFired_ && now - pressedAt_ >= longMs_) {
      longFired_ = true;
      return Event::Long;
    }
    return Event::None;
  }

 private:
  int pin_;
  uint32_t debounceMs_, longMs_;
  bool lastRaw_ = false, pressed_ = false, longFired_ = false;
  uint32_t changedAt_ = 0, pressedAt_ = 0;
};
