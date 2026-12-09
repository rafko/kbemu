#pragma once
// Źródło tekstu dla silnika pisania: czytane bajt po bajcie, żeby duże pliki
// (LittleFS/SD, krok 4) nie musiały mieścić się w RAM.
#include <stdint.h>
#include <stdlib.h>

#include <string>

class TextSource {
 public:
  virtual ~TextSource() = default;
  virtual int read() = 0;                  // kolejny bajt albo -1 na końcu
  virtual uint32_t position() const = 0;   // ile bajtów przeczytano
  virtual uint32_t size() const = 0;       // całkowity rozmiar (do postępu %)
  virtual const char* name() const { return ""; }
  virtual bool rewind() = 0;               // od początku (powtarzanie tekstu)
};

class MemorySource : public TextSource {
 public:
  explicit MemorySource(std::string text, const char* name = "tekst")
      : text_(std::move(text)), name_(name) {}

  int read() override {
    return pos_ < text_.size() ? static_cast<uint8_t>(text_[pos_++]) : -1;
  }
  uint32_t position() const override { return pos_; }
  uint32_t size() const override { return text_.size(); }
  const char* name() const override { return name_.c_str(); }
  bool rewind() override {
    pos_ = 0;
    return true;
  }

 private:
  std::string text_;
  std::string name_;
  size_t pos_ = 0;
};

// Przejmuje na własność bufor zaalokowany przez malloc() (zero kopiowania w RAM).
class OwnedBufferSource : public TextSource {
 public:
  OwnedBufferSource(uint8_t* data, size_t size, const char* name = "tekst")
      : data_(data), size_(size), name_(name) {}
  ~OwnedBufferSource() override { free(data_); }

  OwnedBufferSource(const OwnedBufferSource&) = delete;
  OwnedBufferSource& operator=(const OwnedBufferSource&) = delete;

  int read() override { return pos_ < size_ ? data_[pos_++] : -1; }
  uint32_t position() const override { return pos_; }
  uint32_t size() const override { return size_; }
  const char* name() const override { return name_.c_str(); }
  bool rewind() override {
    pos_ = 0;
    return true;
  }

 private:
  uint8_t* data_;
  size_t size_;
  std::string name_;
  size_t pos_ = 0;
};
