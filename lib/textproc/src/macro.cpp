#include "macro.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "hid_keys.h"
#include "keymap.h"

namespace {

struct NamedKey {
  const char* name;
  uint8_t key;
};

constexpr NamedKey kKeys[] = {
    {"ENTER", hk::Enter},      {"RETURN", hk::Enter},     {"ESC", hk::Escape},
    {"ESCAPE", hk::Escape},    {"BACKSPACE", hk::Backspace}, {"BKSP", hk::Backspace},
    {"TAB", hk::Tab},          {"SPACE", hk::Space},      {"CAPSLOCK", hk::CapsLock},
    {"PRINTSCREEN", 0x46},     {"PRTSC", 0x46},           {"SCROLLLOCK", 0x47},
    {"PAUSE", 0x48},           {"INSERT", 0x49},          {"INS", 0x49},
    {"HOME", 0x4A},            {"PGUP", 0x4B},            {"PAGEUP", 0x4B},
    {"DELETE", 0x4C},          {"DEL", 0x4C},             {"END", 0x4D},
    {"PGDN", 0x4E},            {"PAGEDOWN", 0x4E},        {"RIGHT", 0x4F},
    {"LEFT", 0x50},            {"DOWN", 0x51},            {"UP", 0x52},
    {"NUMLOCK", 0x53},         {"MENU", 0x65},            {"APP", 0x65},
};

struct NamedMod {
  const char* name;
  uint8_t mod;
};

constexpr NamedMod kMods[] = {
    {"CTRL", hk::ModLCtrl}, {"CONTROL", hk::ModLCtrl}, {"SHIFT", hk::ModLShift},
    {"ALT", hk::ModLAlt},   {"ALTGR", hk::ModRAlt},    {"WIN", hk::ModLGui},
    {"GUI", hk::ModLGui},   {"CMD", hk::ModLGui},
};

bool namedKey(const std::string& s, uint8_t& key) {
  for (const auto& k : kKeys) {
    if (s == k.name) {
      key = k.key;
      return true;
    }
  }
  // F1..F12
  if (s.size() >= 2 && s.size() <= 3 && s[0] == 'F' && isdigit(static_cast<unsigned char>(s[1]))) {
    const int n = atoi(s.c_str() + 1);
    if (n >= 1 && n <= 12) {
      key = static_cast<uint8_t>(0x3A + n - 1);
      return true;
    }
  }
  return false;
}

bool namedMod(const std::string& s, uint8_t& mod) {
  for (const auto& m : kMods) {
    if (s == m.name) {
      mod = m.mod;
      return true;
    }
  }
  return false;
}

bool parseInt(const std::string& s, long lo, long hi, int32_t& out) {
  if (s.empty()) return false;
  char* end = nullptr;
  const long v = strtol(s.c_str(), &end, 10);
  if (*end != '\0' || v < lo || v > hi) return false;
  out = static_cast<int32_t>(v);
  return true;
}

std::vector<std::string> splitWords(const std::string& s) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && s[i] == ' ') ++i;
    const size_t start = i;
    while (i < s.size() && s[i] != ' ') ++i;
    if (i > start) out.push_back(s.substr(start, i - start));
  }
  return out;
}

bool parseButton(const std::vector<std::string>& w, size_t idx, uint8_t& button, size_t& next) {
  button = 1;
  next = idx;
  if (idx < w.size()) {
    if (w[idx] == "LEFT") { button = 1; next = idx + 1; }
    else if (w[idx] == "RIGHT") { button = 2; next = idx + 1; }
    else if (w[idx] == "MIDDLE") { button = 4; next = idx + 1; }
  }
  return true;
}

// "CTRL+SHIFT+ESC", "ALT+TAB", "WIN", "CTRL+C", "ENTER". Co najmniej klawisz nazwany
// albo jeden modyfikator – pojedynczy znak bez modyfikatora nie jest komendą.
bool parseCombo(const std::string& s, uint8_t& mod, uint8_t& key) {
  mod = 0;
  key = 0;
  std::vector<std::string> parts;
  size_t start = 0;
  for (size_t i = 0; i <= s.size(); ++i) {
    if (i == s.size() || (s[i] == '+' && i > start)) {
      parts.push_back(s.substr(start, i - start));
      start = i + 1;
    }
  }
  if (parts.empty()) return false;

  bool haveKey = false;
  for (size_t i = 0; i < parts.size(); ++i) {
    const std::string& p = parts[i];
    uint8_t m;
    if (namedMod(p, m)) {
      mod |= m;
      continue;
    }
    if (haveKey || i != parts.size() - 1) return false;  // klawisz tylko na końcu
    if (namedKey(p, key)) {
      haveKey = true;
      continue;
    }
    if (p.size() == 1 && mod != 0) {  // pojedynczy znak w kombinacji, np. CTRL+C (litera bez Shifta)
      const char c = static_cast<char>(tolower(static_cast<unsigned char>(p[0])));
      KeyStroke ks;
      if (!lookupKey(static_cast<uint8_t>(c), ks)) return false;
      key = ks.key;
      mod |= ks.mod;  // np. CTRL+? doda Shift
      haveKey = true;
      continue;
    }
    return false;
  }
  return haveKey || mod != 0;
}

// "5", "INF", "30S", "10M", "2H"
bool parseRepeat(std::string s, MacroAction& out) {
  for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
  if (s == "INF" || s == "INFINITE") {
    out.repeatKind = MacroAction::RepeatKind::Infinite;
    return true;
  }
  const char unit = s.empty() ? '\0' : s.back();
  const int32_t mul = unit == 'S' ? 1 : unit == 'M' ? 60 : unit == 'H' ? 3600 : 0;
  if (!mul) {
    out.repeatKind = MacroAction::RepeatKind::Count;
    return parseInt(s, 1, 10000, out.a);
  }
  constexpr int32_t kMaxSeconds = 7 * 24 * 3600;
  s.pop_back();
  if (!parseInt(s, 1, kMaxSeconds / mul, out.a)) return false;
  out.a *= mul;
  out.repeatKind = MacroAction::RepeatKind::Duration;
  return true;
}

bool isCommandName(const std::string& w) {
  // Nazwy komend: wielkie litery, cyfry, '+', '_' – inaczej to zwykły tekst w nawiasach.
  if (w.empty() || !isupper(static_cast<unsigned char>(w[0]))) return false;
  for (char c : w) {
    if (!(isupper(static_cast<unsigned char>(c)) || isdigit(static_cast<unsigned char>(c)) || c == '+' ||
          c == '_' || (ispunct(static_cast<unsigned char>(c)) && c != '{' && c != '}'))) {
      return false;
    }
  }
  return true;
}

}  // namespace

bool MacroParser::parseCommand(const std::string& body, MacroAction& out) {
  const std::vector<std::string> w = splitWords(body);
  if (w.empty() || !isCommandName(w[0])) return false;
  const std::string& name = w[0];
  out = MacroAction{};

  if (name == "DELAY" || name == "SLEEP" || name == "WAIT") {
    if (w.size() != 2 || !parseInt(w[1], 0, 600000, out.a)) return false;
    out.type = MacroAction::Type::Delay;
    return true;
  }
  if (name == "MOUSE" || name == "MOVE") {
    if (w.size() != 3 || !parseInt(w[1], -32767, 32767, out.a) || !parseInt(w[2], -32767, 32767, out.b)) return false;
    out.type = MacroAction::Type::MouseMove;
    return true;
  }
  if (name == "REPEAT") {
    out.b = -1;
    if (w.size() < 2 || w.size() > 3 || !parseRepeat(w[1], out)) return false;
    if (w.size() == 3 && !parseInt(w[2], 0, 3600000, out.b)) return false;
    out.type = MacroAction::Type::Repeat;
    return true;
  }
  if (name == "SCROLL") {
    if (w.size() != 2 || !parseInt(w[1], -1000, 1000, out.a)) return false;
    out.type = MacroAction::Type::Scroll;
    return true;
  }
  if (name == "CLICK" || name == "DBLCLICK" || name == "DOUBLECLICK") {
    size_t next;
    parseButton(w, 1, out.button, next);
    int32_t rep = name == "CLICK" ? 1 : 2;
    if (next < w.size() && (name != "CLICK" || !parseInt(w[next++], 1, 100, rep))) return false;
    if (next != w.size()) return false;
    out.type = MacroAction::Type::Click;
    out.repeat = static_cast<uint16_t>(rep);
    return true;
  }
  if (name == "MOUSEDOWN" || name == "MOUSEUP") {
    size_t next;
    parseButton(w, 1, out.button, next);
    if (next != w.size()) return false;
    out.type = name == "MOUSEDOWN" ? MacroAction::Type::MouseDown : MacroAction::Type::MouseUp;
    return true;
  }

  // Klawisz / kombinacja, opcjonalnie z liczbą powtórzeń
  if (w.size() > 2) return false;
  int32_t rep = 1;
  if (w.size() == 2 && !parseInt(w[1], 1, 500, rep)) return false;
  if (!parseCombo(name, out.mod, out.key)) return false;
  out.type = MacroAction::Type::Key;
  out.repeat = static_cast<uint16_t>(rep);
  return true;
}

void MacroParser::flushLiteral(std::vector<MacroAction>& out) {
  out.push_back(MacroAction::chr('{'));
  for (uint32_t c : buf_) out.push_back(MacroAction::chr(c));
  reset();
}

void MacroParser::feed(uint32_t cp, std::vector<MacroAction>& out) {
  if (skipNewline_) {
    skipNewline_ = false;
    if (cp == '\n') return;
  }
  if (!inBrace_) {
    if (cp == '{') {
      inBrace_ = true;
      buf_.clear();
    } else {
      out.push_back(MacroAction::chr(cp));
    }
    return;
  }

  if (cp == '{' && buf_.empty()) {  // "{{" -> dosłowne "{"
    reset();
    out.push_back(MacroAction::chr('{'));
    return;
  }
  if (cp == '}') {
    std::string body;
    bool ascii = true;
    for (uint32_t c : buf_) {
      if (c >= 0x80) ascii = false;
      body += static_cast<char>(c);
    }
    MacroAction a;
    if (ascii && parseCommand(body, a)) {
      reset();
      skipNewline_ = a.type == MacroAction::Type::Repeat;
      out.push_back(a);
    } else {
      flushLiteral(out);
      out.push_back(MacroAction::chr('}'));
    }
    return;
  }
  if (cp == '\n' || cp == '{' || buf_.size() >= kMaxBody) {  // to nie komenda
    flushLiteral(out);
    feed(cp, out);
    return;
  }
  buf_.push_back(cp);
}

void MacroParser::finish(std::vector<MacroAction>& out) {
  if (inBrace_) flushLiteral(out);
}
