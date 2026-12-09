#include "app_settings.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_mac.h>

#include "config.h"
#include "secrets.h"

namespace appsettings {
namespace {

constexpr const char* kNamespace = "kbemu";

String defaultApSsid() {
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);  // działa także przed startem WiFi
  char buf[24];
  snprintf(buf, sizeof(buf), "KB-Emu-%02X%02X", mac[4], mac[5]);
  return buf;
}

template <typename T>
T clampVal(T v, T lo, T hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

typer::Settings clampTyper(typer::Settings s) {
  s.charDelayMs  = clampVal<uint16_t>(s.charDelayMs, 0, 5000);
  s.jitterMs     = clampVal<uint16_t>(s.jitterMs, 0, 5000);
  s.holdMs       = clampVal<uint16_t>(s.holdMs, 1, 500);
  s.enterDelayMs = clampVal<uint16_t>(s.enterDelayMs, 0, 5000);
  s.startDelayMs = clampVal<uint32_t>(s.startDelayMs, 0, 60000);
  s.repeatCount  = clampVal<uint16_t>(s.repeatCount, 1, 10000);
  s.repeatDurationS = clampVal<uint32_t>(s.repeatDurationS, 1, 7 * 24 * 3600);
  s.repeatGapMs  = clampVal<uint32_t>(s.repeatGapMs, 0, 3600000);
  s.humanTypoPct   = clampVal<uint8_t>(s.humanTypoPct, 0, 15);
  s.humanPausePct  = clampVal<uint8_t>(s.humanPausePct, 0, 100);
  s.humanJitterPct = clampVal<uint8_t>(s.humanJitterPct, 0, 80);
  s.humanBurstPct  = clampVal<uint8_t>(s.humanBurstPct, 0, 100);
  if (s.spacesToTab != 2 && s.spacesToTab != 4) s.spacesToTab = 0;
  return s;
}

}  // namespace

typer::Settings typerDefaults() {
  return {cfg::DEFAULT_CHAR_DELAY_MS, cfg::DEFAULT_JITTER_MS, cfg::DEFAULT_HOLD_MS,
          cfg::DEFAULT_ENTER_DELAY_MS, cfg::DEFAULT_START_DELAY_MS, true, true,
          typer::RepeatMode::Once, 1, 60, 1000,
          false, 3, 35, 45, 40, true, true, 0, false};
}

void begin() {
  Preferences p;
  p.begin(kNamespace, true);
  const typer::Settings d = typerDefaults();
  typer::Settings s;
  s.charDelayMs  = p.getUShort("charDelay", d.charDelayMs);
  s.jitterMs     = p.getUShort("jitter", d.jitterMs);
  s.holdMs       = p.getUShort("hold", d.holdMs);
  s.enterDelayMs = p.getUShort("enterDelay", d.enterDelayMs);
  s.startDelayMs = p.getULong("startDelay", d.startDelayMs);
  s.tildeDeadKey = p.getBool("tildeDead", d.tildeDeadKey);
  s.macros       = p.getBool("macros", d.macros);
  s.repeatMode   = static_cast<typer::RepeatMode>(p.getUChar("repMode", static_cast<uint8_t>(d.repeatMode)));
  if (static_cast<uint8_t>(s.repeatMode) > static_cast<uint8_t>(typer::RepeatMode::Duration)) {
    s.repeatMode = typer::RepeatMode::Once;
  }
  s.repeatCount     = p.getUShort("repCount", d.repeatCount);
  s.repeatDurationS = p.getULong("repDur", d.repeatDurationS);
  s.repeatGapMs     = p.getULong("repGap", d.repeatGapMs);
  s.humanize        = p.getBool("humEn", d.humanize);
  s.humanTypoPct    = p.getUChar("humTypo", d.humanTypoPct);
  s.humanPausePct   = p.getUChar("humPause", d.humanPausePct);
  s.humanJitterPct  = p.getUChar("humJit", d.humanJitterPct);
  s.humanBurstPct   = p.getUChar("humBurst", d.humanBurstPct);
  s.humanRollover   = p.getBool("humRoll", d.humanRollover);
  s.humanMouse      = p.getBool("humMouse", d.humanMouse);
  s.spacesToTab     = p.getUChar("sp2tab", d.spacesToTab);
  s.resetIndent     = p.getBool("rstInd", d.resetIndent);
  p.end();
  typer::setSettings(clampTyper(s));
}

typer::Settings saveTyper(typer::Settings s) {
  s = clampTyper(s);
  Preferences p;
  p.begin(kNamespace, false);
  p.putUShort("charDelay", s.charDelayMs);
  p.putUShort("jitter", s.jitterMs);
  p.putUShort("hold", s.holdMs);
  p.putUShort("enterDelay", s.enterDelayMs);
  p.putULong("startDelay", s.startDelayMs);
  p.putBool("tildeDead", s.tildeDeadKey);
  p.putBool("macros", s.macros);
  p.putUChar("repMode", static_cast<uint8_t>(s.repeatMode));
  p.putUShort("repCount", s.repeatCount);
  p.putULong("repDur", s.repeatDurationS);
  p.putULong("repGap", s.repeatGapMs);
  p.putBool("humEn", s.humanize);
  p.putUChar("humTypo", s.humanTypoPct);
  p.putUChar("humPause", s.humanPausePct);
  p.putUChar("humJit", s.humanJitterPct);
  p.putUChar("humBurst", s.humanBurstPct);
  p.putBool("humRoll", s.humanRollover);
  p.putBool("humMouse", s.humanMouse);
  p.putUChar("sp2tab", s.spacesToTab);
  p.putBool("rstInd", s.resetIndent);
  p.end();
  typer::setSettings(s);
  return s;
}

// Lista sieci trzymana w NVS jako JSON: [{"s":"ssid","p":"hasło"}, ...].
// Brak klucza (pierwszy start) = sieć z secrets.h, jeśli podana.
WifiConfig wifi() {
  Preferences p;
  p.begin(kNamespace, true);
  WifiConfig w;
  w.apSsid     = p.getString("apSsid", defaultApSsid());
  w.apPassword = p.getString("apPass", SECRET_AP_PASSWORD);
  const bool hasList = p.isKey("staList");
  const String list = p.getString("staList", "");
  const String legacySsid = p.getString("staSsid", "");  // format sprzed listy
  const String legacyPass = p.getString("staPass", "");
  p.end();

  if (hasList) {
    JsonDocument d;
    if (!deserializeJson(d, list)) {
      for (JsonObject o : d.as<JsonArray>()) {
        StaNetwork n{o["s"] | "", o["p"] | ""};
        if (!n.ssid.isEmpty() && w.networks.size() < kMaxNetworks) w.networks.push_back(n);
      }
    }
  } else if (!legacySsid.isEmpty()) {
    w.networks.push_back({legacySsid, legacyPass});
  } else if (strlen(SECRET_STA_SSID) > 0) {
    w.networks.push_back({SECRET_STA_SSID, SECRET_STA_PASSWORD});
  }
  return w;
}

String saveAp(const String& ssid, const String& password) {
  if (ssid.isEmpty() || ssid.length() > 32) return "Nazwa AP: 1–32 znaki";
  if (password.length() < 8 || password.length() > 63) return "Hasło AP: 8–63 znaki";
  Preferences p;
  p.begin(kNamespace, false);
  p.putString("apSsid", ssid);
  p.putString("apPass", password);
  p.end();
  return String();
}

String saveNetworks(const std::vector<StaNetwork>& nets) {
  if (nets.size() > kMaxNetworks) return "Za dużo sieci (max " + String(kMaxNetworks) + ")";
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (const StaNetwork& n : nets) {
    if (n.ssid.isEmpty() || n.ssid.length() > 32) return "Nazwa sieci: 1–32 znaki";
    if (!n.password.isEmpty() && (n.password.length() < 8 || n.password.length() > 63)) {
      return "Hasło sieci: 8–63 znaki (albo puste dla sieci otwartej)";
    }
    JsonObject o = a.add<JsonObject>();
    o["s"] = n.ssid;
    o["p"] = n.password;
  }
  String out;
  serializeJson(d, out);
  Preferences p;
  p.begin(kNamespace, false);
  p.putString("staList", out);
  p.remove("staSsid");
  p.remove("staPass");
  p.end();
  return String();
}

ButtonFile buttonFile() {
  Preferences p;
  p.begin(kNamespace, true);
  ButtonFile f{p.getString("btnVol", "flash"), p.getString("btnFile", "")};
  p.end();
  return f;
}

bool lcdFlipped() {
  Preferences p;
  p.begin(kNamespace, true);
  const bool on = p.getBool("lcdFlip", false);
  p.end();
  return on;
}

void saveLcdFlipped(bool flipped) {
  Preferences p;
  p.begin(kNamespace, false);
  p.putBool("lcdFlip", flipped);
  p.end();
}

bool usbDiskEnabled() {
  Preferences p;
  p.begin(kNamespace, true);
  const bool on = p.getBool("usbDisk", true);
  p.end();
  return on;
}

void saveUsbDisk(bool enabled) {
  Preferences p;
  p.begin(kNamespace, false);
  p.putBool("usbDisk", enabled);
  p.end();
}

void saveButtonFile(const ButtonFile& f) {
  Preferences p;
  p.begin(kNamespace, false);
  p.putString("btnVol", f.vol);
  p.putString("btnFile", f.name);
  p.end();
}

uint8_t displayMode() {
  Preferences p;
  p.begin(kNamespace, true);
  const uint8_t m = p.getUChar("dispMode", 0);
  p.end();
  return m <= 3 ? m : 0;
}

void saveDisplayMode(uint8_t mode) {
  Preferences p;
  p.begin(kNamespace, false);
  p.putUChar("dispMode", mode <= 3 ? mode : 0);
  p.end();
}

uint8_t monitorPage() {
  Preferences p;
  p.begin(kNamespace, true);
  const uint8_t pg = p.getUChar("monPage", 0);
  p.end();
  return pg;
}

void saveMonitorPage(uint8_t page) {
  Preferences p;
  p.begin(kNamespace, false);
  p.putUChar("monPage", page);
  p.end();
}

bool mailAlertEnabled() {
  Preferences p;
  p.begin(kNamespace, true);
  const bool on = p.getBool("mailAlert", true);
  p.end();
  return on;
}

void saveMailAlertEnabled(bool enabled) {
  Preferences p;
  p.begin(kNamespace, false);
  p.putBool("mailAlert", enabled);
  p.end();
}

namespace {

bool isPrintableAscii(const String& s) {
  for (size_t i = 0; i < s.length(); ++i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x20 || c > 0x7E) return false;
  }
  return true;
}

bool isValidHostname(const String& s) {
  if (s.isEmpty() || s.length() > 32) return false;
  if (s[0] == '-' || s[s.length() - 1] == '-') return false;
  for (size_t i = 0; i < s.length(); ++i) {
    const char c = s[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    if (!ok) return false;
  }
  return true;
}

}  // namespace

DeviceIdentity deviceIdentity() {
  Preferences p;
  p.begin(kNamespace, true);
  DeviceIdentity id;
  id.vid = p.getUShort("usbVid", cfg::USB_ID.vid);
  id.pid = p.getUShort("usbPid", cfg::USB_ID.pid);
  id.manufacturer = p.getString("usbMfg", cfg::USB_MANUFACTURER);
  id.product = p.getString("usbProd", cfg::USB_PRODUCT);
  id.hostname = p.getString("devHost", "keychron-v3-max");
  p.end();
  if (id.vid == 0) id.vid = cfg::USB_ID.vid;
  if (id.pid == 0) id.pid = cfg::USB_ID.pid;
  if (id.manufacturer.isEmpty()) id.manufacturer = cfg::USB_MANUFACTURER;
  if (id.product.isEmpty()) id.product = cfg::USB_PRODUCT;
  if (!isValidHostname(id.hostname)) id.hostname = "keychron-v3-max";
  return id;
}

String saveDeviceIdentity(const DeviceIdentity& raw) {
  DeviceIdentity id = raw;
  id.manufacturer.trim();
  id.product.trim();
  id.hostname.trim();
  id.hostname.toLowerCase();

  if (id.vid == 0) return "VID musi być w zakresie 0001–FFFF";
  if (id.pid == 0) return "PID musi być w zakresie 0001–FFFF";
  if (id.manufacturer.isEmpty() || id.manufacturer.length() > 32 || !isPrintableAscii(id.manufacturer)) {
    return "Producent: 1–32 znaki ASCII";
  }
  if (id.product.isEmpty() || id.product.length() > 32 || !isPrintableAscii(id.product)) {
    return "Nazwa produktu: 1–32 znaki ASCII";
  }
  if (!isValidHostname(id.hostname)) {
    return "Nazwa w sieci: 1–32 znaki (małe litery a–z, cyfry 0–9, myślnik w środku)";
  }

  Preferences p;
  p.begin(kNamespace, false);
  p.putUShort("usbVid", id.vid);
  p.putUShort("usbPid", id.pid);
  p.putString("usbMfg", id.manufacturer);
  p.putString("usbProd", id.product);
  p.putString("devHost", id.hostname);
  p.end();
  return String();
}

}  // namespace appsettings
