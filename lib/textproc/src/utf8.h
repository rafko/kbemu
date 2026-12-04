#pragma once
// Strumieniowy dekoder UTF-8: karmiony bajt po bajcie (np. z pliku), bez bufora całego tekstu.
#include <stdint.h>

class Utf8Decoder {
 public:
  static constexpr uint32_t kReplacement = 0xFFFD;

  // Przetwarza jeden bajt. Zapisuje 0–2 gotowe znaki do out[] i zwraca ich liczbę
  // (2, gdy przerwana sekwencja daje kReplacement, a bieżący bajt jest od razu znakiem).
  int feed(uint8_t b, uint32_t out[2]);

  // Koniec danych: jeśli została niedokończona sekwencja, zwraca 1 i kReplacement.
  int finish(uint32_t out[1]);

  void reset() { need_ = 0; acc_ = 0; }

 private:
  int start(uint8_t b, uint32_t& out);  // pierwszy bajt sekwencji

  uint32_t acc_ = 0;
  uint32_t min_ = 0;   // najmniejsza poprawna wartość (odrzucanie overlong)
  uint8_t need_ = 0;   // ile bajtów kontynuacji jeszcze brakuje
};
