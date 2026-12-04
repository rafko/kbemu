#include "keymap.h"

#include <string.h>

#include "hid_keys.h"

namespace {

// Interpunkcja na klawiszach poza cyframi: ten sam indeks = ten sam klawisz.
constexpr char kPunctPlain[]   = "-=[]\\;'`,./";
constexpr char kPunctShifted[] = "_+{}|:\"~<>?";
constexpr uint8_t kPunctKeys[] = {hk::Minus,     hk::Equal,      hk::LBracket, hk::RBracket,
                                  hk::Backslash, hk::Semicolon,  hk::Apostrophe, hk::Grave,
                                  hk::Comma,     hk::Period,     hk::Slash};
static_assert(sizeof(kPunctPlain) - 1 == sizeof(kPunctKeys), "punct table size");
static_assert(sizeof(kPunctShifted) - 1 == sizeof(kPunctKeys), "punct table size");

// Shift + cyfra, indeks = cyfra
constexpr char kDigitShifted[] = ")!@#$%^&*(";

uint8_t digitKey(int d) { return d == 0 ? hk::Num0 : static_cast<uint8_t>(hk::Num1 + d - 1); }

struct PlLetter {
  uint32_t lower;
  uint32_t upper;
  char base;  // litera naciskana z AltGr
};

constexpr PlLetter kPolish[] = {
    {0x0105, 0x0104, 'a'},  // ą Ą
    {0x0107, 0x0106, 'c'},  // ć Ć
    {0x0119, 0x0118, 'e'},  // ę Ę
    {0x0142, 0x0141, 'l'},  // ł Ł
    {0x0144, 0x0143, 'n'},  // ń Ń
    {0x00F3, 0x00D3, 'o'},  // ó Ó
    {0x015B, 0x015A, 's'},  // ś Ś
    {0x017A, 0x0179, 'x'},  // ź Ź  (AltGr+X!)
    {0x017C, 0x017B, 'z'},  // ż Ż
};

KeyStroke make(uint8_t mod, uint8_t key, bool dead = false) {
  KeyStroke k;
  k.mod = mod;
  k.key = key;
  k.deadKey = dead;
  return k;
}

}  // namespace

bool lookupKey(uint32_t cp, KeyStroke& out, const KeymapOptions& opt) {
  if (cp == '\n') { out = make(0, hk::Enter); return true; }
  if (cp == '\t') { out = make(0, hk::Tab); return true; }
  if (cp == ' ')  { out = make(0, hk::Space); return true; }

  if (cp >= 'a' && cp <= 'z') { out = make(0, hk::letter(static_cast<char>(cp))); return true; }
  if (cp >= 'A' && cp <= 'Z') {
    out = make(hk::ModLShift, hk::letter(static_cast<char>(cp - 'A' + 'a')));
    return true;
  }
  if (cp >= '0' && cp <= '9') { out = make(0, digitKey(static_cast<int>(cp - '0'))); return true; }

  if (cp > 0x20 && cp < 0x7F) {
    const char c = static_cast<char>(cp);
    if (const char* p = strchr(kDigitShifted, c)) {
      out = make(hk::ModLShift, digitKey(static_cast<int>(p - kDigitShifted)));
      return true;
    }
    if (const char* p = strchr(kPunctPlain, c)) {
      out = make(0, kPunctKeys[p - kPunctPlain]);
      return true;
    }
    if (const char* p = strchr(kPunctShifted, c)) {
      out = make(hk::ModLShift, kPunctKeys[p - kPunctShifted], c == '~' && opt.tildeIsDeadKey);
      return true;
    }
    return false;
  }

  for (const auto& pl : kPolish) {
    if (cp == pl.lower) { out = make(hk::ModRAlt, hk::letter(pl.base)); return true; }
    if (cp == pl.upper) { out = make(hk::ModRAlt | hk::ModLShift, hk::letter(pl.base)); return true; }
  }
  if (cp == 0x20AC) { out = make(hk::ModRAlt, hk::letter('u')); return true; }  // €

  return false;
}

const char* asciiFallback(uint32_t cp) {
  switch (cp) {
    case 0xFEFF:                                      // BOM
    case 0x200B:                                      // zero-width space
      return "";
    case 0x00A0: case 0x2007: case 0x202F:            // twarde spacje
      return " ";
    case 0x2018: case 0x2019: case 0x201A: case 0x2032:
      return "'";
    case 0x201C: case 0x201D: case 0x201E: case 0x2033: case 0x00AB: case 0x00BB:
      return "\"";
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212:
      return "-";
    case 0x2026:
      return "...";
    case 0x2022: case 0x00B7:
      return "*";
    case 0x00D7:
      return "x";
    default:
      return nullptr;
  }
}
