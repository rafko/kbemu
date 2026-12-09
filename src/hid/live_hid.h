#pragma once
// Obsługa klawiatury i myszy na żywo (Live HID) przez WebSocket /ws/live.
// Wszystkie funkcje kolejkujące są nieblokujące i bezpieczne z zadania AsyncTCP.
#include <stddef.h>
#include <stdint.h>

namespace livehid {

void begin();

// Pełny raport klawiatury (6-key rollover + maska modyfikatorów hk::Mod*).
void keyReport(uint8_t mod, const uint8_t* keys, uint8_t count);

// Pojedyncze naciśnięcie klawisza / skrótu (np. Ctrl+Alt+Del, Alt+Tab, Esc);
// po puszczeniu przywraca aktualnie przytrzymane klawisze/modyfikatory.
void keyTap(uint8_t mod, uint8_t key);

// Wpisanie krótkiego fragmentu UTF-8 (klawiatury mobilne, polskie znaki).
void typeText(const char* utf8, size_t len, uint8_t extraMod = 0);

// Sterowanie myszą.
void mouseMove(int16_t dx, int16_t dy);
void mouseButton(uint8_t button, bool down);
void mouseClick(uint8_t button, uint8_t count = 1);
void mouseScroll(int16_t wheel, int16_t pan = 0);

// Natychmiastowe zwolnienie wszystkich klawiszy i przycisków myszy.
void releaseAll();      // nieblokujące (np. rozłączenie klienta WebSocket)
void releaseAllSync();  // synchroniczne (np. przed startem statycznego typera)

}  // namespace livehid
