#include "storage.h"

#include <LittleFS.h>
#include <SD_MMC.h>

#include <algorithm>

#include "config.h"
#include "storage/usb_disk.h"

namespace storage {
namespace {

bool g_flashOk = false;
bool g_sdOk = false;

// Czyta plik blokami po 512 B – szybko i bez trzymania całości w RAM.
class FileSource : public TextSource {
 public:
  FileSource(File f, const String& name) : file_(std::move(f)), name_(name), size_(file_.size()) {}

  int read() override {
    if (bufPos_ >= bufLen_) {
      bufLen_ = file_.read(buf_, sizeof(buf_));
      bufPos_ = 0;
      if (bufLen_ == 0) return -1;
    }
    ++pos_;
    return buf_[bufPos_++];
  }
  uint32_t position() const override { return pos_; }
  uint32_t size() const override { return size_; }
  const char* name() const override { return name_.c_str(); }
  bool rewind() override {
    bufLen_ = bufPos_ = 0;
    pos_ = 0;
    return file_.seek(0);
  }

 private:
  File file_;
  String name_;
  uint32_t size_;
  uint32_t pos_ = 0;
  uint8_t buf_[512];
  size_t bufLen_ = 0;
  size_t bufPos_ = 0;
};

bool mountSd() {
  if (!SD_MMC.setPins(pins::SD_CLK, pins::SD_CMD, pins::SD_D0, pins::SD_D1, pins::SD_D2, pins::SD_D3)) {
    return false;
  }
  if (SD_MMC.begin("/sdcard", false)) return true;  // 4-bit
  SD_MMC.end();
  // Zapasowo 1-bit (gdyby D1–D3 nie były podłączone)
  if (!SD_MMC.setPins(pins::SD_CLK, pins::SD_CMD, pins::SD_D0)) return false;
  return SD_MMC.begin("/sdcard", true);
}

}  // namespace

void begin(bool exposeUsb, const String& usbVendor, const String& usbProduct) {
  usbdisk::begin(exposeUsb, usbVendor, usbProduct);  // przed SD – oba biorą napęd FatFS
  g_flashOk = LittleFS.begin(true);  // pierwszy start: formatuje pustą partycję
  LOG("LittleFS: %s", g_flashOk ? "ok" : "BŁĄD");

  g_sdOk = mountSd() && SD_MMC.cardType() != CARD_NONE;
  if (g_sdOk) {
    LOG("SD: %llu MB", static_cast<unsigned long long>(SD_MMC.cardSize() / (1024 * 1024)));
  } else {
    LOG("SD: brak karty");
  }
}

bool available(Vol v) {
  switch (v) {
    case Vol::Flash: return g_flashOk;
    case Vol::Sd: return g_sdOk;
    case Vol::Usb: return usbdisk::available();
  }
  return false;
}

bool writable(Vol v) { return v != Vol::Usb && available(v); }

const char* id(Vol v) {
  switch (v) {
    case Vol::Flash: return "flash";
    case Vol::Sd: return "sd";
    case Vol::Usb: return "usb";
  }
  return "";
}

const char* label(Vol v) {
  switch (v) {
    case Vol::Flash: return "Pamięć wewnętrzna";
    case Vol::Sd: return "Karta SD";
    case Vol::Usb: return "Pendrive (USB)";
  }
  return "";
}

bool parseVol(const String& s, Vol& out) {
  for (Vol v : kAllVols) {
    if (s == id(v)) {
      out = v;
      return true;
    }
  }
  return false;
}

fs::FS& fs(Vol v) {
  if (v == Vol::Sd) return SD_MMC;
  return LittleFS;
}

uint64_t totalBytes(Vol v) {
  if (!available(v)) return 0;
  switch (v) {
    case Vol::Flash: return LittleFS.totalBytes();
    case Vol::Sd: return SD_MMC.cardSize();
    case Vol::Usb: return usbdisk::totalBytes();
  }
  return 0;
}

uint64_t usedBytes(Vol v) {
  // Na FAT liczenie wolnego miejsca potrafi trwać sekundy (skan tablicy FAT) –
  // nie robimy tego z serwera WWW. Dla SD zwracamy 0 = nieznane.
  if (!available(v) || v == Vol::Sd) return 0;
  if (v == Vol::Usb) return usbdisk::totalBytes() - usbdisk::freeBytes();  // mały FAT – szybko
  return LittleFS.usedBytes();
}

std::vector<FileInfo> list(Vol v) {
  std::vector<FileInfo> out;
  if (!available(v)) return out;
  if (v == Vol::Usb) {
    for (const usbdisk::Entry& e : usbdisk::list()) out.push_back({e.name, e.size});
    return out;
  }
  File root = fs(v).open("/");
  if (!root || !root.isDirectory()) return out;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    if (f.isDirectory()) continue;
    String name = f.name();
    const int slash = name.lastIndexOf('/');
    if (slash >= 0) name = name.substring(slash + 1);
    if (name.startsWith(".") || name.endsWith(".part")) continue;  // ukryte i niedokończone
    out.push_back({name, f.size()});
  }
  std::sort(out.begin(), out.end(), [](const FileInfo& a, const FileInfo& b) { return a.name < b.name; });
  return out;
}

bool exists(Vol v, const String& name) {
  if (v == Vol::Usb) return usbdisk::exists(name);  // nazwy nadaje Windows – bez zmian
  const String n = sanitizeName(name);
  return available(v) && !n.isEmpty() && fs(v).exists("/" + n);
}

bool remove(Vol v, const String& name) {
  const String n = sanitizeName(name);
  return writable(v) && !n.isEmpty() && fs(v).remove("/" + n);
}

String sanitizeName(const String& name) {
  String base = name;
  const int slash = max(base.lastIndexOf('/'), base.lastIndexOf('\\'));
  if (slash >= 0) base = base.substring(slash + 1);
  String out;
  for (size_t i = 0; i < base.length() && out.length() < 48; ++i) {
    const char c = base[i];
    const bool okChar = isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_' || c == ' ';
    out += okChar ? c : '_';
  }
  out.trim();
  if (out.isEmpty() || out == "." || out == ".." || out.startsWith(".")) return String();
  return out;
}

std::unique_ptr<TextSource> openSource(Vol v, const String& name) {
  if (v == Vol::Usb) return usbdisk::open(name);
  const String n = sanitizeName(name);
  if (!available(v) || n.isEmpty()) return nullptr;
  return openPath(v, "/" + n, n);
}

std::unique_ptr<TextSource> openPath(Vol v, const String& path, const String& displayName) {
  if (v == Vol::Usb || !available(v) || path.isEmpty()) return nullptr;
  File f = fs(v).open(path, "r");
  if (!f || f.isDirectory()) return nullptr;
  return std::make_unique<FileSource>(std::move(f), displayName);
}

}  // namespace storage
