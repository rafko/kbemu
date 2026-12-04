#pragma once
// Mapowanie znaków Unicode na naciśnięcia klawiszy dla układu hosta
// "Polski (programisty)" = układ US + AltGr dla polskich liter.
// Czysty C++ (bez Arduino), testowany w env:native.
#include <stdint.h>

struct KeyStroke {
  uint8_t mod = 0;        // bity modyfikatorów hk::Mod*
  uint8_t key = 0;        // kod HID
  bool deadKey = false;   // klawisz martwy: po nim trzeba wysłać spację
};

struct KeymapOptions {
  // W Windows "Polski (programisty)" Shift+` (tylda) jest klawiszem martwym:
  // aby dostać "~", trzeba po nim nacisnąć spację.
  bool tildeIsDeadKey = true;
};

// true, jeśli znak da się wpisać jednym naciśnięciem (ew. + spacja dla klawisza martwego).
// Obsługuje: ASCII 0x20–0x7E, '\n' (Enter), '\t' (Tab), ąćęłńóśźż/ĄĆĘŁŃÓŚŹŻ, €.
bool lookupKey(uint32_t cp, KeyStroke& out, const KeymapOptions& opt = KeymapOptions{});

// Zamiennik ASCII dla typowych znaków typograficznych (cudzysłowy „”, półpauza,
// wielokropek, twarda spacja...). "" = pomiń bez liczenia jako błąd,
// nullptr = brak zamiennika.
const char* asciiFallback(uint32_t cp);
