// KB-Emu: emulator klawiatury/myszy USB sterowany przyciskiem, WWW i (dev) portem szeregowym.
//
// Przycisk BOOT:
//   krótko  – gotowy: wpisz plik oznaczony ★ na stronie (albo tekst testowy);
//             w trakcie: pauza/wznów
//   długo   – stop
// Port szeregowy (tylko env:dev) – komendy testowe, wpisz "?" po pomoc.

#include <Arduino.h>

#include <memory>

#include "config.h"
#include "hid/live_hid.h"
#include "hid/typer.h"
#include "hid/usb_hid.h"
#include "monitor/pc_monitor.h"
#include "net/ntp_clock.h"
#include "net/web_server.h"
#include "net/wifi_mgr.h"
#include "sensor/temp_sensor.h"
#include "settings/app_settings.h"
#include "storage/storage.h"
#include "ui/button.h"
#include "ui/display.h"

namespace {

// Pokrywa: polskie znaki (małe i wielkie), €, całe ASCII z klawiatury US,
// tyldę (klawisz martwy), zamienniki typograficzne i Enter.
const char kTestText[] =
    "Zażółć gęślą jaźń. ZAŻÓŁĆ GĘŚLĄ JAŹŃ. Cena: 10 €.\n"
    "0123456789 !@#$%^&*()_+-=[]{};':\",./<>?\\|`~ koniec ASCII\n"
    "„Cytat” – półpauza… koniec.\n";

Button g_boot(pins::BTN_BOOT, cfg::BUTTON_DEBOUNCE_MS, cfg::BUTTON_LONG_PRESS_MS);

void startText(const char* text, const char* name) {
  if (!usbhid::ready()) {
    LOG("host nie gotowy");
    return;
  }
  if (!typer::start(std::make_unique<MemorySource>(text, name))) LOG("zajęty");
}

// Plik oznaczony ★ na stronie; gdy brak – tekst testowy.
void startButtonFile() {
  const appsettings::ButtonFile bf = appsettings::buttonFile();
  storage::Vol v;
  if (!bf.name.isEmpty() && storage::parseVol(bf.vol, v)) {
    std::unique_ptr<TextSource> src = storage::openSource(v, bf.name);
    if (src) {
      if (!usbhid::ready()) {
        LOG("host nie gotowy");
      } else if (!typer::start(std::move(src))) {
        LOG("zajęty");
      }
      return;
    }
    LOG("brak pliku %s:%s – tekst testowy", bf.vol.c_str(), bf.name.c_str());
  }
  startText(kTestText, "test");
}

void handleButton() {
  const bool idle = typer::status().state == typer::State::Idle;
  switch (g_boot.poll()) {
    case Button::Event::Short:
      if (!idle) {
        typer::togglePause();
      } else if (pcmon::dismissMailAlert()) {
        display::forceRedraw();
        LOG("poczta: zamknięto powiadomienie");
      } else if (pcmon::shouldShowMonitor()) {
        pcmon::nextPage();
        appsettings::saveMonitorPage(pcmon::page());
        display::forceRedraw();
        LOG("monitor: karta %u (%s)", pcmon::page(), pcmon::pageName(pcmon::page()));
      } else if (pcmon::shouldShowClock()) {
        tempsensor::requestNow();
        display::forceRedraw();
        LOG("zegar: odświeżenie temperatury");
      } else {
        startButtonFile();
      }
      break;
    case Button::Event::Long:
      if (!idle) {
        typer::stop();
        LOG("stop (przycisk)");
      } else if (pcmon::shouldShowMonitor()) {
        if (pcmon::online() && pcmon::page() == 4) {
          // Na ekranie Poczta długie przytrzymanie BOOT przełącza tryb DND (cisza / tryb gry).
          const bool nextAlert = !pcmon::mailAlertEnabled();
          pcmon::setMailAlertEnabled(nextAlert);
          appsettings::saveMailAlertEnabled(nextAlert);
          display::forceRedraw();
          LOG("poczta: DND %s", nextAlert ? "WYŁ" : "WŁ");
        } else {
          pcmon::setMode(pcmon::DisplayMode::Clock);
          appsettings::saveDisplayMode(static_cast<uint8_t>(pcmon::DisplayMode::Clock));
          display::forceRedraw();
          LOG("ekran: Zegar");
        }
      } else if (pcmon::shouldShowClock()) {
        pcmon::setMode(pcmon::DisplayMode::KbEmu);
        appsettings::saveDisplayMode(static_cast<uint8_t>(pcmon::DisplayMode::KbEmu));
        display::forceRedraw();
        LOG("ekran: KB-Emu");
      } else {
        pcmon::setMode(pcmon::DisplayMode::Monitor);
        appsettings::saveDisplayMode(static_cast<uint8_t>(pcmon::DisplayMode::Monitor));
        display::forceRedraw();
        LOG("ekran: Monitor PC");
      }
      break;
    case Button::Event::None:
      break;
  }
}

#if KBEMU_DEBUG
void printSettings() {
  const typer::Settings s = typer::settings();
  Serial.printf("ustawienia: d=%u ms  j=±%u ms  h=%u ms  s=%lu ms  tylda martwa=%s  makra=%s\n",
                s.charDelayMs, s.jitterMs, s.holdMs, static_cast<unsigned long>(s.startDelayMs),
                s.tildeDeadKey ? "tak" : "nie", s.macros ? "tak" : "nie");
}

void printHelp() {
  Serial.println(
      "komendy:\n"
      "  t <tekst>  wpisz tekst        T  wpisz tekst testowy\n"
      "  p          pauza/wznów        x  stop\n"
      "  d <ms>     przerwa między znakami\n"
      "  j <ms>     jitter (±)\n"
      "  h <ms>     czas wciśnięcia klawisza\n"
      "  s <ms>     opóźnienie startu\n"
      "  k          przełącz: tylda jako klawisz martwy\n"
      "  m          przełącz: makra {ENTER} {DELAY 500}...\n"
      "  ?          status i ustawienia");
}

void handleCommand(const String& line) {
  if (line.isEmpty()) return;
  if (line == "PING") {
    Serial.println("{\"kbemu\":\"monitor\",\"ver\":1}");
    return;
  }
  if (line[0] == '{') {
    pcmon::ingestJson(line);
    return;
  }
  const char cmd = line[0];
  const String arg = line.length() > 2 ? line.substring(2) : String();
  typer::Settings s = typer::settings();

  switch (cmd) {
    case 't': startText(arg.c_str(), "serial"); return;
    case 'T': startText(kTestText, "test"); return;
    case 'p': typer::togglePause(); return;
    case 'x': typer::stop(); return;
    case 'd': s.charDelayMs = static_cast<uint16_t>(arg.toInt()); break;
    case 'j': s.jitterMs = static_cast<uint16_t>(arg.toInt()); break;
    case 'h': s.holdMs = static_cast<uint16_t>(arg.toInt()); break;
    case 's': s.startDelayMs = static_cast<uint32_t>(arg.toInt()); break;
    case 'k': s.tildeDeadKey = !s.tildeDeadKey; break;
    case 'm': s.macros = !s.macros; break;
    case '?': {
      const typer::Status st = typer::status();
      Serial.printf("stan: %s  %u%%  wpisano=%lu pominięto=%lu  usb=%s caps=%s\n",
                    typer::stateName(st.state), typer::progressPercent(st),
                    static_cast<unsigned long>(st.typed), static_cast<unsigned long>(st.skipped),
                    usbhid::ready() ? "ok" : "brak", usbhid::capsLock() ? "on" : "off");
      printSettings();
      printHelp();
      return;
    }
    default: printHelp(); return;
  }
  appsettings::saveTyper(s);
  printSettings();
}

void handleSerial() {
  static String line;
  while (Serial.available()) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\r') continue;
    if (c == '\n') {
      handleCommand(line);
      line = "";
    } else if (line.length() < 2048) {
      line += c;
    }
  }
}

void reportProgress() {
  static typer::State lastState = typer::State::Idle;
  static uint32_t lastPrint = 0;
  const typer::Status st = typer::status();
  const bool changed = st.state != lastState;
  if (changed || (st.state == typer::State::Typing && millis() - lastPrint >= 1000)) {
    lastState = st.state;
    lastPrint = millis();
    if (st.state == typer::State::Countdown) {
      Serial.printf("[%s] start za %lu ms\n", typer::stateName(st.state),
                    static_cast<unsigned long>(st.countdownMs));
    } else {
      Serial.printf("[%s] %u%% (%lu/%lu B)\n", typer::stateName(st.state),
                    typer::progressPercent(st), static_cast<unsigned long>(st.position),
                    static_cast<unsigned long>(st.total));
    }
  }
}
#endif

}  // namespace

void setup() {
  g_boot.begin();
  appsettings::begin();
  pcmon::setMode(static_cast<pcmon::DisplayMode>(appsettings::displayMode()));
  pcmon::setPage(appsettings::monitorPage());
  pcmon::setMailAlertEnabled(appsettings::mailAlertEnabled());
  const DeviceIdentity devId = appsettings::deviceIdentity();
  display::begin(appsettings::lcdFlipped());  // od razu ekran startowy
  storage::begin(appsettings::usbDiskEnabled(), devId.manufacturer, devId.product);  // pendrive MSC musi być przed USB.begin()
  pcmon::beginUsb();  // w env:prod rejestruje USB CDC przed USB.begin()
  usbhid::begin(devId);
  livehid::begin();
  typer::begin();
  Serial.begin(115200);  // dev: CDC po USB, prod: UART0
  LOG("boot – BOOT krótko: test/pauza/karta, długo: stop/tryb ekranu");
  wifimgr::begin(appsettings::wifi(), devId.hostname);
  ntpclock::begin();
  tempsensor::begin(pins::DS18B20_DATA);
  web::begin();
}

void loop() {
  handleButton();
  pcmon::loop();
  wifimgr::loop();
  ntpclock::loop();
  tempsensor::loop();
  web::loop();
  display::loop();
#if KBEMU_DEBUG
  handleSerial();
  reportProgress();
#endif
  delay(5);
}
