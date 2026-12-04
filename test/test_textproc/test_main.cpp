#include <unity.h>

#include <string>
#include <vector>

#include "hid_keys.h"
#include "keymap.h"
#include "utf8.h"

void setUp() {}
void tearDown() {}

static std::vector<uint32_t> decode(const std::string& s) {
  Utf8Decoder d;
  std::vector<uint32_t> cps;
  uint32_t out[2];
  for (unsigned char c : s) {
    int n = d.feed(c, out);
    for (int i = 0; i < n; ++i) cps.push_back(out[i]);
  }
  if (d.finish(out)) cps.push_back(out[0]);
  return cps;
}

static KeyStroke key(uint32_t cp) {
  KeyStroke k;
  TEST_ASSERT_TRUE_MESSAGE(lookupKey(cp, k), "brak mapowania");
  return k;
}

// --- UTF-8 ---------------------------------------------------------------

void test_utf8_ascii() {
  auto c = decode("Ab\n");
  TEST_ASSERT_EQUAL(3, c.size());
  TEST_ASSERT_EQUAL_HEX32('A', c[0]);
  TEST_ASSERT_EQUAL_HEX32('\n', c[2]);
}

void test_utf8_polish() {
  auto c = decode("zażółć ŹŻ");
  const uint32_t exp[] = {'z', 'a', 0x017C, 0x00F3, 0x0142, 0x0107, ' ', 0x0179, 0x017B};
  TEST_ASSERT_EQUAL(9, c.size());
  TEST_ASSERT_EQUAL_HEX32_ARRAY(exp, c.data(), 9);
}

void test_utf8_3_and_4_byte() {
  auto c = decode("\xE2\x82\xAC\xF0\x9F\x98\x80");  // € 😀
  TEST_ASSERT_EQUAL(2, c.size());
  TEST_ASSERT_EQUAL_HEX32(0x20AC, c[0]);
  TEST_ASSERT_EQUAL_HEX32(0x1F600, c[1]);
}

void test_utf8_invalid() {
  // przerwana sekwencja + 'a' -> FFFD, 'a'
  auto c = decode("\xC5" "a");
  TEST_ASSERT_EQUAL(2, c.size());
  TEST_ASSERT_EQUAL_HEX32(Utf8Decoder::kReplacement, c[0]);
  TEST_ASSERT_EQUAL_HEX32('a', c[1]);

  // overlong '/', samotna kontynuacja, ucięta końcówka
  c = decode("\xC0\xAF");
  for (auto cp : c) TEST_ASSERT_EQUAL_HEX32(Utf8Decoder::kReplacement, cp);
  c = decode("\xE2\x82");
  TEST_ASSERT_EQUAL(1, c.size());
  TEST_ASSERT_EQUAL_HEX32(Utf8Decoder::kReplacement, c[0]);

  // tekst w CP1250 (np. 'ą' = 0xB9) nie jest poprawnym UTF-8
  c = decode("\xB9");
  TEST_ASSERT_EQUAL_HEX32(Utf8Decoder::kReplacement, c[0]);
}

// --- keymap ---------------------------------------------------------------

void test_letters_digits() {
  KeyStroke k = key('a');
  TEST_ASSERT_EQUAL_HEX8(0, k.mod);
  TEST_ASSERT_EQUAL_HEX8(0x04, k.key);
  k = key('Z');
  TEST_ASSERT_EQUAL_HEX8(hk::ModLShift, k.mod);
  TEST_ASSERT_EQUAL_HEX8(0x1D, k.key);
  TEST_ASSERT_EQUAL_HEX8(0x27, key('0').key);
  TEST_ASSERT_EQUAL_HEX8(0x26, key('9').key);
}

void test_all_printable_ascii_mapped() {
  for (uint32_t c = 0x20; c < 0x7F; ++c) {
    KeyStroke k;
    TEST_ASSERT_TRUE_MESSAGE(lookupKey(c, k), "brak znaku ASCII");
    TEST_ASSERT_NOT_EQUAL(0, k.key);
  }
}

void test_punctuation() {
  KeyStroke k = key('!');
  TEST_ASSERT_EQUAL_HEX8(hk::ModLShift, k.mod);
  TEST_ASSERT_EQUAL_HEX8(hk::Num1, k.key);
  k = key(')');
  TEST_ASSERT_EQUAL_HEX8(hk::Num0, k.key);
  k = key('"');
  TEST_ASSERT_EQUAL_HEX8(hk::ModLShift, k.mod);
  TEST_ASSERT_EQUAL_HEX8(hk::Apostrophe, k.key);
  k = key('\\');
  TEST_ASSERT_EQUAL_HEX8(0, k.mod);
  TEST_ASSERT_EQUAL_HEX8(hk::Backslash, k.key);
  k = key('?');
  TEST_ASSERT_EQUAL_HEX8(hk::ModLShift, k.mod);
  TEST_ASSERT_EQUAL_HEX8(hk::Slash, k.key);
  TEST_ASSERT_EQUAL_HEX8(hk::Enter, key('\n').key);
  TEST_ASSERT_EQUAL_HEX8(hk::Tab, key('\t').key);
}

void test_tilde_dead_key() {
  KeyStroke k = key('~');
  TEST_ASSERT_TRUE(k.deadKey);
  KeymapOptions opt;
  opt.tildeIsDeadKey = false;
  TEST_ASSERT_TRUE(lookupKey('~', k, opt));
  TEST_ASSERT_FALSE(k.deadKey);
  TEST_ASSERT_FALSE(key('`').deadKey);
}

void test_polish_altgr() {
  KeyStroke k = key(0x0105);  // ą
  TEST_ASSERT_EQUAL_HEX8(hk::ModRAlt, k.mod);
  TEST_ASSERT_EQUAL_HEX8(hk::letter('a'), k.key);
  k = key(0x0141);  // Ł
  TEST_ASSERT_EQUAL_HEX8(hk::ModRAlt | hk::ModLShift, k.mod);
  TEST_ASSERT_EQUAL_HEX8(hk::letter('l'), k.key);
  TEST_ASSERT_EQUAL_HEX8(hk::letter('x'), key(0x017A).key);  // ź -> AltGr+X
  TEST_ASSERT_EQUAL_HEX8(hk::letter('z'), key(0x017C).key);  // ż -> AltGr+Z
  TEST_ASSERT_EQUAL_HEX8(hk::letter('u'), key(0x20AC).key);  // €
}

void test_unknown_and_fallback() {
  KeyStroke k;
  TEST_ASSERT_FALSE(lookupKey(0x1F600, k));
  TEST_ASSERT_FALSE(lookupKey(0x00E9, k));  // é
  TEST_ASSERT_FALSE(lookupKey('\r', k));    // CR obsługuje silnik pisania
  TEST_ASSERT_EQUAL_STRING("\"", asciiFallback(0x201E));
  TEST_ASSERT_EQUAL_STRING("-", asciiFallback(0x2013));
  TEST_ASSERT_EQUAL_STRING("...", asciiFallback(0x2026));
  TEST_ASSERT_EQUAL_STRING("", asciiFallback(0xFEFF));
  TEST_ASSERT_NULL(asciiFallback(0x1F600));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_utf8_ascii);
  RUN_TEST(test_utf8_polish);
  RUN_TEST(test_utf8_3_and_4_byte);
  RUN_TEST(test_utf8_invalid);
  RUN_TEST(test_letters_digits);
  RUN_TEST(test_all_printable_ascii_mapped);
  RUN_TEST(test_punctuation);
  RUN_TEST(test_tilde_dead_key);
  RUN_TEST(test_polish_altgr);
  RUN_TEST(test_unknown_and_fallback);
  return UNITY_END();
}
