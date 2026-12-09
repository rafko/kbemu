#pragma once
// Pendrive USB: partycja "ffat" (FAT + wear levelling) wystawiona hostowi jako USB MSC.
//
// Zasada spójności: zapisuje WYŁĄCZNIE komputer. Urządzenie tylko czyta, a przed
// listowaniem/otwarciem pliku montuje FAT od nowa, jeśli komputer coś zmienił
// (i żaden plik nie jest właśnie czytany). Dwóch piszących do jednego FAT = uszkodzenie.
#include <Arduino.h>

#include <memory>
#include <vector>

#include "hid/text_source.h"

namespace usbdisk {

struct Entry {
  String name;
  size_t size;
};

// Montuje FAT (formatuje przy pierwszym starcie). exposeMsc = wystaw hostowi jako pendrive;
// musi być wołane PRZED USB.begin().
bool begin(bool exposeMsc, const String& vendor = String(), const String& product = String());

bool available();  // FAT zamontowany
bool exposed();    // widoczny jako pendrive
uint64_t totalBytes();
uint64_t freeBytes();

std::vector<Entry> list();
bool exists(const String& name);
std::unique_ptr<TextSource> open(const String& name);

}  // namespace usbdisk
