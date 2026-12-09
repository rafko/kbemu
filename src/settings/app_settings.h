#pragma once
// Trwałe ustawienia w NVS (Preferences). Wartości domyślne: config.h / secrets.h.
#include <Arduino.h>

#include <vector>

#include "hid/typer.h"

struct StaNetwork {
  String ssid;
  String password;  // puste = sieć otwarta
};

struct WifiConfig {
  String apSsid;
  String apPassword;
  std::vector<StaNetwork> networks;  // znane sieci (max kMaxNetworks)
};

// Tożsamość urządzenia: deskryptory USB (VID/PID, producent, produkt) i nazwa hosta (mDNS/DHCP).
// Zmiana wymaga restartu; deskryptory USB działają tylko w env:prod.
struct DeviceIdentity {
  uint16_t vid;
  uint16_t pid;
  String manufacturer;
  String product;
  String hostname;
};

namespace appsettings {

void begin();  // wczytuje NVS i ustawia typer::setSettings()

typer::Settings typerDefaults();
// Przycina do bezpiecznych zakresów, zapisuje i stosuje od razu.
typer::Settings saveTyper(typer::Settings s);

constexpr size_t kMaxNetworks = 10;

WifiConfig wifi();
// Funkcje save* zwracają pusty String, jeśli OK, albo opis błędu walidacji.
String saveAp(const String& ssid, const String& password);
String saveNetworks(const std::vector<StaNetwork>& nets);

// Plik wpisywany po krótkim naciśnięciu BOOT (pusta nazwa = tekst testowy).
struct ButtonFile {
  String vol;   // "flash" / "sd"
  String name;
};
ButtonFile buttonFile();
void saveButtonFile(const ButtonFile& f);

// Ekran obrócony o 180° względem cfg::LCD_ROTATION.
bool lcdFlipped();
void saveLcdFlipped(bool flipped);

// Pendrive USB (MSC) widoczny w komputerze – zmiana działa po restarcie.
bool usbDiskEnabled();
void saveUsbDisk(bool enabled);

// Tryb ekranu (0=Auto, 1=KB-Emu, 2=Monitor) i wybrana karta monitora (0..3).
uint8_t displayMode();
void saveDisplayMode(uint8_t mode);
uint8_t monitorPage();
void saveMonitorPage(uint8_t page);
// Powiadomienia o nieprzeczytanej poczcie na pozostałych ekranach (false = tryb gry / DND).
bool mailAlertEnabled();
void saveMailAlertEnabled(bool enabled);

DeviceIdentity deviceIdentity();
// Zwraca pusty String, jeśli OK, albo opis błędu walidacji.
String saveDeviceIdentity(const DeviceIdentity& id);

}  // namespace appsettings
