#pragma once
// Pliki tekstowe na trzech woluminach: LittleFS (flash, pliki z WWW), microSD (SDMMC)
// i pendrive USB (FAT na flashu, zapisywany przez komputer). Pliki w katalogu głównym.
#include <Arduino.h>
#include <FS.h>

#include <memory>
#include <vector>

#include "hid/text_source.h"

namespace storage {

enum class Vol : uint8_t { Flash, Sd, Usb };
constexpr Vol kAllVols[] = {Vol::Flash, Vol::Usb, Vol::Sd};

struct FileInfo {
  String name;
  size_t size;
};

// exposeUsb = pendrive widoczny w komputerze; wołać PRZED USB.begin().
void begin(bool exposeUsb, const String& usbVendor = String(), const String& usbProduct = String());

bool available(Vol v);
bool writable(Vol v);         // false dla pendrive'a: zapisuje tylko komputer
const char* id(Vol v);        // "flash" / "sd" / "usb"
const char* label(Vol v);     // do wyświetlania
bool parseVol(const String& s, Vol& out);
fs::FS& fs(Vol v);            // tylko dla woluminów writable()
uint64_t totalBytes(Vol v);
uint64_t usedBytes(Vol v);    // dla SD: 0 = nieznane

std::vector<FileInfo> list(Vol v);
bool exists(Vol v, const String& name);
bool remove(Vol v, const String& name);

// Bezpieczna nazwa pliku: bez ścieżek, tylko [A-Za-z0-9 ._-], max 48 znaków.
// Pusty wynik = nazwa niedozwolona.
String sanitizeName(const String& name);

// Źródło tekstu do pisania, czytane strumieniowo. nullptr, jeśli nie da się otworzyć.
std::unique_ptr<TextSource> openSource(Vol v, const String& name);
// Wewnętrzne otwieranie konkretnej ścieżki (np. ukrytego bufora "/.type.tmp").
std::unique_ptr<TextSource> openPath(Vol v, const String& path, const String& displayName);

}  // namespace storage
