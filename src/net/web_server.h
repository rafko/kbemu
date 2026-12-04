#pragma once
// Serwer WWW: strona sterująca, REST API, status na żywo przez SSE (/events).
//
// API (wszystko za Basic Auth; POST wymaga nagłówka X-KBEmu – ochrona przed CSRF):
//   GET  /               strona
//   GET  /api/status     stan pisania + WiFi
//   GET  /api/settings   ustawienia (bez haseł)
//   POST /api/type       treść = tekst (text/plain, UTF-8, max 32 KB)
//   POST /api/cmd        c=pause|resume|toggle|stop
//   POST /api/settings   charDelayMs, jitterMs, holdMs, startDelayMs, tildeDeadKey
//   GET  /api/wifi       znane sieci (bez haseł), zasięg, wyniki skanu
//   POST /api/wifi/scan  skanuj teraz
//   POST /api/wifi/networks/add     ssid, password (przy istniejącej: puste = bez zmian)
//   POST /api/wifi/networks/delete  ssid
//   POST /api/wifi/ap    apSsid, apPassword (puste = bez zmian) – restart
//   GET  /api/files      woluminy, pliki, plik przycisku BOOT
//   POST /api/upload?vol=flash|sd   multipart, pole "file"
//   POST /api/files/type     vol, name – wpisz plik
//   POST /api/files/delete   vol, name
//   POST /api/files/button   vol, name – plik dla przycisku BOOT (pusta nazwa = test)
//   GET  /api/files/raw?vol=&name=   podgląd pliku
//   POST /api/usbdisk    enabled=0|1 – pendrive USB (restart)
//   Woluminy: flash (LittleFS), usb (pendrive – tylko odczyt z urządzenia), sd
//   GET  /api/trace      diagnostyka: co wysłano dla ostatniego tekstu
//   GET  /api/monitor    stan monitora PC i trybu ekranu
//   POST /api/monitor    telemetria z PC (application/json, max 2 KB)
//   POST /api/monitor/mode  mode=auto|kbemu|monitor, page=0..4, mailAlert=0|1
//   SSE  /events         zdarzenie "status" (JSON jak /api/status)

namespace web {

void begin();
void loop();  // wysyłanie statusu SSE, zaplanowany restart

}  // namespace web
