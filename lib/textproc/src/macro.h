#pragma once
// Strumieniowy parser makr w tekście. Czysty C++ (bez Arduino), testowany w env:native.
//
// Składnia (nazwy komend WIELKIMI literami – zwykły tekst typu "{x}" czy "{left}"
// zostaje wpisany dosłownie; nieznana komenda też):
//   {{                      dosłowne "{"
//   {ENTER} {TAB} {ESC} {BACKSPACE} {DELETE} {SPACE} {INSERT}
//   {UP} {DOWN} {LEFT} {RIGHT} {HOME} {END} {PGUP} {PGDN}
//   {F1}..{F12} {CAPSLOCK} {PRINTSCREEN} {MENU}
//   {TAB 3}                 powtórz klawisz 3 razy
//   {CTRL+C} {ALT+TAB} {CTRL+SHIFT+ESC} {WIN+R} {WIN}   kombinacje (CTRL SHIFT ALT ALTGR WIN/GUI)
//   {DELAY 500}             pauza w ms
//   {MOUSE 100 -50}         przesuń kursor o dx dy
//   {CLICK} {CLICK RIGHT} {CLICK MIDDLE 2} {DBLCLICK}
//   {MOUSEDOWN} {MOUSEUP RIGHT}                         przytrzymaj / puść przycisk
//   {SCROLL 3} {SCROLL -3}  kółko (dodatnie = w górę)
//   {REPEAT 5}              powtórz cały tekst 5 razy (zamiast ustawienia z WWW)
//   {REPEAT INF}            bez końca
//   {REPEAT 30S} {REPEAT 10M} {REPEAT 2H}   przez określony czas
//   {REPEAT 5 2000}         drugi parametr: przerwa między powtórzeniami w ms
//                           (Enter bezpośrednio po {REPEAT ...} jest pomijany)
#include <stdint.h>

#include <string>
#include <vector>

struct MacroAction {
  enum class Type : uint8_t { Char, Key, Delay, MouseMove, Click, MouseDown, MouseUp, Scroll, Repeat };
  enum class RepeatKind : uint8_t { Count, Infinite, Duration };

  Type type = Type::Char;
  uint32_t cp = 0;       // Char
  uint8_t mod = 0;       // Key
  uint8_t key = 0;       // Key (0 = same modyfikatory, np. {WIN})
  uint8_t button = 0;    // Click/MouseDown/MouseUp: 1 lewy, 2 prawy, 4 środkowy
  uint16_t repeat = 1;   // Key/Click
  int32_t a = 0;         // Delay: ms; MouseMove: dx; Scroll: ilość; Repeat: liczba razy / sekundy
  int32_t b = 0;         // MouseMove: dy; Repeat: przerwa w ms (-1 = z ustawień)
  RepeatKind repeatKind = RepeatKind::Count;  // Repeat

  static MacroAction chr(uint32_t c) {
    MacroAction m;
    m.cp = c;
    return m;
  }
};

class MacroParser {
 public:
  // Przetwarza jeden znak; gotowe akcje dopisuje do out.
  void feed(uint32_t cp, std::vector<MacroAction>& out);
  // Koniec tekstu: niedomknięte "{..." trafia do out jako zwykły tekst.
  void finish(std::vector<MacroAction>& out);
  void reset() { inBrace_ = false; buf_.clear(); }

  // Parsuje zawartość nawiasów (bez "{" "}"). false = to nie jest komenda.
  static bool parseCommand(const std::string& body, MacroAction& out);

 private:
  void flushLiteral(std::vector<MacroAction>& out);

  static constexpr size_t kMaxBody = 48;
  bool inBrace_ = false;
  bool skipNewline_ = false;   // pomiń Enter bezpośrednio po {REPEAT ...}
  std::vector<uint32_t> buf_;  // zawartość nawiasów (znaki)
};
