#include <unity.h>

#include <string>
#include <vector>

#include "hid_keys.h"
#include "macro.h"
#include "utf8.h"

void setUp() {}
void tearDown() {}

using T = MacroAction::Type;

static std::vector<MacroAction> run(const std::string& s) {
  Utf8Decoder d;
  MacroParser p;
  std::vector<MacroAction> out;
  uint32_t cps[2];
  for (unsigned char c : s) {
    const int n = d.feed(c, cps);
    for (int i = 0; i < n; ++i) p.feed(cps[i], out);
  }
  p.finish(out);
  return out;
}

static std::string text(const std::vector<MacroAction>& v) {
  std::string s;
  for (const auto& a : v) {
    if (a.type != T::Char) { s += '#'; continue; }
    s += a.cp < 0x80 ? static_cast<char>(a.cp) : '?';
  }
  return s;
}

void test_plain_text() { TEST_ASSERT_EQUAL_STRING("abc", text(run("abc")).c_str()); }

void test_enter_tab() {
  auto v = run("a{ENTER}b{TAB 3}");
  TEST_ASSERT_EQUAL_STRING("a#b#", text(v).c_str());
  TEST_ASSERT_EQUAL_HEX8(hk::Enter, v[1].key);
  TEST_ASSERT_EQUAL_HEX8(hk::Tab, v[3].key);
  TEST_ASSERT_EQUAL(3, v[3].repeat);
}

void test_combos() {
  MacroAction a;
  TEST_ASSERT_TRUE(MacroParser::parseCommand("CTRL+C", a));
  TEST_ASSERT_EQUAL_HEX8(hk::ModLCtrl, a.mod);
  TEST_ASSERT_EQUAL_HEX8(hk::letter('c'), a.key);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("CTRL+SHIFT+ESC", a));
  TEST_ASSERT_EQUAL_HEX8(hk::ModLCtrl | hk::ModLShift, a.mod);
  TEST_ASSERT_EQUAL_HEX8(hk::Escape, a.key);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("WIN+R", a));
  TEST_ASSERT_EQUAL_HEX8(hk::ModLGui, a.mod);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("WIN", a));
  TEST_ASSERT_EQUAL_HEX8(hk::ModLGui, a.mod);
  TEST_ASSERT_EQUAL_HEX8(0, a.key);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("ALT+F4", a));
  TEST_ASSERT_EQUAL_HEX8(0x3D, a.key);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("CTRL++", a));
  TEST_ASSERT_EQUAL_HEX8(hk::Equal, a.key);
  TEST_ASSERT_EQUAL_HEX8(hk::ModLCtrl | hk::ModLShift, a.mod);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("F12", a));
  TEST_ASSERT_EQUAL_HEX8(0x45, a.key);
}

void test_delay_mouse() {
  MacroAction a;
  TEST_ASSERT_TRUE(MacroParser::parseCommand("DELAY 500", a));
  TEST_ASSERT_EQUAL(T::Delay, a.type);
  TEST_ASSERT_EQUAL(500, a.a);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("MOUSE 100 -50", a));
  TEST_ASSERT_EQUAL(T::MouseMove, a.type);
  TEST_ASSERT_EQUAL(-50, a.b);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("CLICK", a));
  TEST_ASSERT_EQUAL(1, a.button);
  TEST_ASSERT_EQUAL(1, a.repeat);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("CLICK RIGHT 2", a));
  TEST_ASSERT_EQUAL(2, a.button);
  TEST_ASSERT_EQUAL(2, a.repeat);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("DBLCLICK", a));
  TEST_ASSERT_EQUAL(2, a.repeat);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("MOUSEDOWN MIDDLE", a));
  TEST_ASSERT_EQUAL(T::MouseDown, a.type);
  TEST_ASSERT_EQUAL(4, a.button);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("SCROLL -3", a));
  TEST_ASSERT_EQUAL(-3, a.a);
}

void test_not_commands_are_literal() {
  // zwykły tekst / kod w nawiasach zostaje bez zmian
  TEST_ASSERT_EQUAL_STRING("if (x) { y = {x}; }", text(run("if (x) { y = {x}; }")).c_str());
  TEST_ASSERT_EQUAL_STRING("{left} {Enter} {DELAY} {DELAY x} {FOO}",
                           text(run("{left} {Enter} {DELAY} {DELAY x} {FOO}")).c_str());
  TEST_ASSERT_EQUAL_STRING("{a}", text(run("{a}")).c_str());
  TEST_ASSERT_EQUAL_STRING("{ENTER", text(run("{ENTER")).c_str());  // niedomknięte
  TEST_ASSERT_EQUAL_STRING("{ENT\nER}", text(run("{ENT\nER}")).c_str());
}

void test_escape_and_nested() {
  TEST_ASSERT_EQUAL_STRING("{ENTER}", text(run("{{ENTER}")).c_str());
  auto v = run("{{{ENTER}");  // "{{" -> "{", potem {ENTER}
  TEST_ASSERT_EQUAL_STRING("{#", text(v).c_str());
  v = run("{a{ENTER}");  // "{a" dosłownie, potem komenda
  TEST_ASSERT_EQUAL_STRING("{a#", text(v).c_str());
}

void test_polish_inside_braces_literal() {
  auto v = run("{zażółć}");
  TEST_ASSERT_EQUAL(8, v.size());
  TEST_ASSERT_EQUAL_HEX32(0x017C, v[3].cp);
}

void test_repeat() {
  using K = MacroAction::RepeatKind;
  MacroAction a;
  TEST_ASSERT_TRUE(MacroParser::parseCommand("REPEAT 5", a));
  TEST_ASSERT_TRUE(a.type == T::Repeat && a.repeatKind == K::Count);
  TEST_ASSERT_EQUAL(5, a.a);
  TEST_ASSERT_EQUAL(-1, a.b);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("REPEAT INF 2000", a));
  TEST_ASSERT_TRUE(a.repeatKind == K::Infinite);
  TEST_ASSERT_EQUAL(2000, a.b);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("REPEAT 10M", a));
  TEST_ASSERT_TRUE(a.repeatKind == K::Duration);
  TEST_ASSERT_EQUAL(600, a.a);
  TEST_ASSERT_TRUE(MacroParser::parseCommand("REPEAT 168H", a));
  TEST_ASSERT_EQUAL(604800, a.a);
  for (const char* bad : {"REPEAT", "REPEAT 0", "REPEAT M", "REPEAT 169H", "REPEAT x", "REPEAT 5 -1", "REPEAT 5 1 1"}) {
    TEST_ASSERT_FALSE_MESSAGE(MacroParser::parseCommand(bad, a), bad);
  }
}

void test_repeat_swallows_one_newline() {
  TEST_ASSERT_EQUAL_STRING("#abc", text(run("{REPEAT 5}\nabc")).c_str());
  TEST_ASSERT_EQUAL_STRING("#\nabc", text(run("{REPEAT 5}\n\nabc")).c_str());
  TEST_ASSERT_EQUAL_STRING("#a\nb", text(run("{REPEAT 5}a\nb")).c_str());
  TEST_ASSERT_EQUAL_STRING("#\na", text(run("{ENTER}\na")).c_str());  // inne komendy bez zmian
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_plain_text);
  RUN_TEST(test_enter_tab);
  RUN_TEST(test_combos);
  RUN_TEST(test_delay_mouse);
  RUN_TEST(test_not_commands_are_literal);
  RUN_TEST(test_escape_and_nested);
  RUN_TEST(test_polish_inside_braces_literal);
  RUN_TEST(test_repeat);
  RUN_TEST(test_repeat_swallows_one_newline);
  return UNITY_END();
}
