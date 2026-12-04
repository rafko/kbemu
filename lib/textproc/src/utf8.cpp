#include "utf8.h"

int Utf8Decoder::start(uint8_t b, uint32_t& out) {
  if (b < 0x80) { out = b; return 1; }
  if (b >= 0xC2 && b <= 0xDF) { acc_ = b & 0x1F; need_ = 1; min_ = 0x80; return 0; }
  if (b >= 0xE0 && b <= 0xEF) { acc_ = b & 0x0F; need_ = 2; min_ = 0x800; return 0; }
  if (b >= 0xF0 && b <= 0xF4) { acc_ = b & 0x07; need_ = 3; min_ = 0x10000; return 0; }
  out = kReplacement;  // samotny bajt kontynuacji, 0xC0/0xC1, 0xF5–0xFF
  return 1;
}

int Utf8Decoder::feed(uint8_t b, uint32_t out[2]) {
  if (need_ == 0) return start(b, out[0]);

  if ((b & 0xC0) != 0x80) {  // przerwana sekwencja
    reset();
    out[0] = kReplacement;
    return 1 + start(b, out[1]);
  }

  acc_ = (acc_ << 6) | (b & 0x3F);
  if (--need_ > 0) return 0;

  const bool invalid = acc_ < min_ || acc_ > 0x10FFFF || (acc_ >= 0xD800 && acc_ <= 0xDFFF);
  out[0] = invalid ? kReplacement : acc_;
  reset();
  return 1;
}

int Utf8Decoder::finish(uint32_t out[1]) {
  if (need_ == 0) return 0;
  reset();
  out[0] = kReplacement;
  return 1;
}
