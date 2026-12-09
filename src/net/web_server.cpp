#include "web_server.h"

#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>

#include <algorithm>
#include <memory>
#include <string>

#include "config.h"
#include "hid/live_hid.h"
#include "hid/typer.h"
#include "hid/usb_hid.h"
#include "monitor/pc_monitor.h"
#include "net/ntp_clock.h"
#include "net/web_ui.h"
#include "net/wifi_mgr.h"
#include "sensor/temp_sensor.h"
#include "secrets.h"
#include "settings/app_settings.h"
#include "storage/storage.h"
#include "ui/display.h"

namespace web {
namespace {

constexpr size_t kMaxTextBytes = 32 * 1024;

AsyncWebServer g_server(80);
AsyncEventSource g_events("/events");
AsyncWebSocket g_ws("/ws/live");
AsyncAuthenticationMiddleware g_auth;

uint32_t g_restartAt = 0;  // 0 = brak zaplanowanego restartu

const char* stateId(typer::State s) {
  switch (s) {
    case typer::State::Idle: return "idle";
    case typer::State::Countdown: return "countdown";
    case typer::State::Typing: return "typing";
    case typer::State::Paused: return "paused";
  }
  return "idle";
}

void sendJson(AsyncWebServerRequest* r, const JsonDocument& doc, int code = 200) {
  String out;
  serializeJson(doc, out);
  AsyncWebServerResponse* resp = r->beginResponse(code, "application/json", out);
  resp->addHeader("Cache-Control", "no-store");
  r->send(resp);
}

void sendError(AsyncWebServerRequest* r, int code, const String& msg) {
  JsonDocument d;
  d["error"] = msg;
  sendJson(r, d, code);
}

void sendOk(AsyncWebServerRequest* r) {
  JsonDocument d;
  d["ok"] = true;
  sendJson(r, d);
}

// Obca strona nie wyśle własnego nagłówka bez preflightu CORS, którego nie obsługujemy,
// więc przeglądarka z zapamiętanym hasłem nie da się użyć do wstrzyknięcia tekstu.
bool csrfOk(AsyncWebServerRequest* r) {
  if (r->hasHeader("X-KBEmu")) return true;
  sendError(r, 403, "brak nagłówka X-KBEmu");
  return false;
}

String param(AsyncWebServerRequest* r, const char* name, const String& def = String()) {
  const AsyncWebParameter* p = r->getParam(name, true);
  return p ? p->value() : def;
}

long paramInt(AsyncWebServerRequest* r, const char* name, long def) {
  const AsyncWebParameter* p = r->getParam(name, true);
  return p ? p->value().toInt() : def;
}

String statusJson() {
  const typer::Status st = typer::status();
  JsonDocument d;
  d["state"] = stateId(st.state);
  d["label"] = typer::stateName(st.state);
  d["percent"] = typer::progressPercent(st);
  d["position"] = st.position;
  d["total"] = st.total;
  d["typed"] = st.typed;
  d["skipped"] = st.skipped;
  d["countdownMs"] = st.countdownMs;
  d["source"] = st.source;
  d["pass"] = st.pass;
  d["passes"] = st.passes;
  d["timeLeftMs"] = st.timeLeftMs;
  d["usb"] = usbhid::ready();
  d["caps"] = usbhid::capsLock();
  JsonObject w = d["wifi"].to<JsonObject>();
  w["apSsid"] = wifimgr::apSsid();
  w["apIp"] = wifimgr::apIp();
  w["staSsid"] = wifimgr::staSsid();
  w["staConnected"] = wifimgr::staConnected();
  w["staIp"] = wifimgr::staIp();
  w["staState"] = wifimgr::staStateText();
  w["networks"] = wifimgr::networkCount();
  w["hostname"] = wifimgr::hostname();
  JsonObject m = d["monitor"].to<JsonObject>();
  m["mode"] = pcmon::modeId(pcmon::mode());
  m["page"] = pcmon::page();
  m["pageName"] = pcmon::pageName(pcmon::page());
  m["online"] = pcmon::online();
  m["mail"] = pcmon::snapshot().mail;
  m["mailAlert"] = pcmon::mailAlertEnabled();
  const tempsensor::Reading tr = tempsensor::reading();
  m["tempOk"] = tr.valid;
  if (tr.valid) m["temp"] = roundf(tr.tempC * 10.0f) / 10.0f;
  m["ntpSynced"] = ntpclock::synced();
  String out;
  serializeJson(d, out);
  return out;
}

void handleSettingsGet(AsyncWebServerRequest* r) {
  const typer::Settings s = typer::settings();
  const WifiConfig w = appsettings::wifi();
  JsonDocument d;
  JsonObject t = d["typer"].to<JsonObject>();
  t["charDelayMs"] = s.charDelayMs;
  t["jitterMs"] = s.jitterMs;
  t["holdMs"] = s.holdMs;
  t["enterDelayMs"] = s.enterDelayMs;
  t["startDelayMs"] = s.startDelayMs;
  t["tildeDeadKey"] = s.tildeDeadKey;
  t["macros"] = s.macros;
  t["repeatMode"] = typer::repeatModeId(s.repeatMode);
  t["repeatCount"] = s.repeatCount;
  t["repeatDurationS"] = s.repeatDurationS;
  t["repeatGapMs"] = s.repeatGapMs;
  t["humanize"] = s.humanize;
  t["humanTypoPct"] = s.humanTypoPct;
  t["humanPausePct"] = s.humanPausePct;
  t["humanJitterPct"] = s.humanJitterPct;
  t["humanBurstPct"] = s.humanBurstPct;
  t["humanRollover"] = s.humanRollover;
  t["humanMouse"] = s.humanMouse;
  t["spacesToTab"] = s.spacesToTab;
  t["resetIndent"] = s.resetIndent;
  d["lcdFlip"] = appsettings::lcdFlipped();
  JsonObject wj = d["wifi"].to<JsonObject>();
  wj["apSsid"] = w.apSsid;
  sendJson(r, d);
}

void handleSettingsPost(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  typer::Settings s = typer::settings();
  bool typerChanged = false;
  auto takeBool = [&](const char* name, bool& dst) {
    if (r->hasParam(name, true)) {
      dst = param(r, name) == "1";
      typerChanged = true;
    }
  };
  if (r->hasParam("charDelayMs", true)) {
    s.charDelayMs = static_cast<uint16_t>(constrain(paramInt(r, "charDelayMs", s.charDelayMs), 0, 65535));
    typerChanged = true;
  }
  if (r->hasParam("jitterMs", true)) {
    s.jitterMs = static_cast<uint16_t>(constrain(paramInt(r, "jitterMs", s.jitterMs), 0, 65535));
    typerChanged = true;
  }
  if (r->hasParam("holdMs", true)) {
    s.holdMs = static_cast<uint16_t>(constrain(paramInt(r, "holdMs", s.holdMs), 0, 65535));
    typerChanged = true;
  }
  if (r->hasParam("enterDelayMs", true)) {
    s.enterDelayMs = static_cast<uint16_t>(constrain(paramInt(r, "enterDelayMs", s.enterDelayMs), 0, 5000));
    typerChanged = true;
  }
  if (r->hasParam("startDelayMs", true)) {
    s.startDelayMs = static_cast<uint32_t>(constrain(paramInt(r, "startDelayMs", s.startDelayMs), 0, 600000));
    typerChanged = true;
  }
  takeBool("tildeDeadKey", s.tildeDeadKey);
  takeBool("macros", s.macros);
  if (r->hasParam("repeatMode", true)) {
    typer::parseRepeatMode(param(r, "repeatMode").c_str(), s.repeatMode);
    typerChanged = true;
  }
  if (r->hasParam("repeatCount", true)) {
    s.repeatCount = static_cast<uint16_t>(constrain(paramInt(r, "repeatCount", s.repeatCount), 1, 65535));
    typerChanged = true;
  }
  if (r->hasParam("repeatDurationS", true)) {
    s.repeatDurationS = static_cast<uint32_t>(constrain(paramInt(r, "repeatDurationS", s.repeatDurationS), 1, 604800));
    typerChanged = true;
  }
  if (r->hasParam("repeatGapMs", true)) {
    s.repeatGapMs = static_cast<uint32_t>(constrain(paramInt(r, "repeatGapMs", s.repeatGapMs), 0, 3600000));
    typerChanged = true;
  }
  takeBool("humanize", s.humanize);
  if (r->hasParam("humanTypoPct", true)) {
    s.humanTypoPct = static_cast<uint8_t>(constrain(paramInt(r, "humanTypoPct", s.humanTypoPct), 0, 15));
    typerChanged = true;
  }
  if (r->hasParam("humanPausePct", true)) {
    s.humanPausePct = static_cast<uint8_t>(constrain(paramInt(r, "humanPausePct", s.humanPausePct), 0, 100));
    typerChanged = true;
  }
  if (r->hasParam("humanJitterPct", true)) {
    s.humanJitterPct = static_cast<uint8_t>(constrain(paramInt(r, "humanJitterPct", s.humanJitterPct), 0, 80));
    typerChanged = true;
  }
  if (r->hasParam("humanBurstPct", true)) {
    s.humanBurstPct = static_cast<uint8_t>(constrain(paramInt(r, "humanBurstPct", s.humanBurstPct), 0, 100));
    typerChanged = true;
  }
  takeBool("humanRollover", s.humanRollover);
  takeBool("humanMouse", s.humanMouse);
  if (r->hasParam("spacesToTab", true)) {
    const int v = paramInt(r, "spacesToTab", s.spacesToTab);
    s.spacesToTab = (v == 2 || v == 4) ? static_cast<uint8_t>(v) : 0;
    typerChanged = true;
  }
  takeBool("resetIndent", s.resetIndent);
  if (r->hasParam("lcdFlip", true)) {
    const bool flip = param(r, "lcdFlip") == "1";
    appsettings::saveLcdFlipped(flip);
    display::setFlipped(flip);
  }
  if (typerChanged) appsettings::saveTyper(s);
  handleSettingsGet(r);  // odeślij wartości po przycięciu do zakresów
}

// --- WiFi -------------------------------------------------------------------

// Lista znanych sieci (bez haseł) z informacją o zasięgu + wyniki ostatniego skanu.
void handleWifiGet(AsyncWebServerRequest* r) {
  const WifiConfig cfg = appsettings::wifi();
  const std::vector<wifimgr::ScanResult> scan = wifimgr::lastScan();
  const String current = wifimgr::staConnected() ? wifimgr::staSsid() : String();
  JsonDocument d;
  d["apSsid"] = cfg.apSsid;
  d["max"] = appsettings::kMaxNetworks;
  JsonArray nets = d["networks"].to<JsonArray>();
  for (const StaNetwork& n : cfg.networks) {
    JsonObject o = nets.add<JsonObject>();
    o["ssid"] = n.ssid;
    o["open"] = n.password.isEmpty();
    o["connected"] = n.ssid == current;
    for (const wifimgr::ScanResult& s : scan) {
      if (s.ssid == n.ssid) o["rssi"] = s.rssi;
    }
  }
  JsonObject sj = d["scan"].to<JsonObject>();
  sj["scanning"] = wifimgr::scanning();
  const uint32_t age = wifimgr::lastScanAgeMs();
  if (age != UINT32_MAX) sj["ageMs"] = age;
  JsonArray res = sj["results"].to<JsonArray>();
  for (const wifimgr::ScanResult& s : scan) {
    JsonObject o = res.add<JsonObject>();
    o["ssid"] = s.ssid;
    o["rssi"] = s.rssi;
    o["open"] = s.open;
    o["known"] = s.known;
  }
  sendJson(r, d);
}

void handleWifiScan(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  wifimgr::requestScan();
  sendOk(r);
}

// Dodaj sieć albo zmień hasło istniejącej (puste hasło przy istniejącej = bez zmian).
void handleNetworkAdd(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  const String ssid = param(r, "ssid");
  const String pass = param(r, "password");
  std::vector<StaNetwork> nets = appsettings::wifi().networks;
  bool found = false;
  for (StaNetwork& n : nets) {
    if (n.ssid == ssid) {
      if (!pass.isEmpty()) n.password = pass;
      found = true;
    }
  }
  if (!found) nets.push_back({ssid, pass});
  const String err = appsettings::saveNetworks(nets);
  if (!err.isEmpty()) return sendError(r, 400, err);
  wifimgr::setNetworks(nets);
  sendOk(r);
}

void handleNetworkDelete(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  const String ssid = param(r, "ssid");
  std::vector<StaNetwork> nets = appsettings::wifi().networks;
  nets.erase(std::remove_if(nets.begin(), nets.end(), [&](const StaNetwork& n) { return n.ssid == ssid; }),
             nets.end());
  const String err = appsettings::saveNetworks(nets);
  if (!err.isEmpty()) return sendError(r, 400, err);
  wifimgr::setNetworks(nets);
  sendOk(r);
}

// Zmiana własnej sieci (AP) wymaga restartu.
void handleApPost(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  if (typer::status().state != typer::State::Idle) return sendError(r, 409, "Najpierw zatrzymaj pisanie");
  const WifiConfig cur = appsettings::wifi();
  const String pass = param(r, "apPassword");
  const String err = appsettings::saveAp(param(r, "apSsid", cur.apSsid), pass.isEmpty() ? cur.apPassword : pass);
  if (!err.isEmpty()) return sendError(r, 400, err);
  sendOk(r);
  g_restartAt = millis() + 1500;  // daj czas na wysłanie odpowiedzi
  LOG("AP zapisane – restart");
}

bool parseHex16(String s, uint16_t& out) {
  s.trim();
  if (s.startsWith("0x") || s.startsWith("0X")) s.remove(0, 2);
  if (s.isEmpty() || s.length() > 4) return false;
  uint32_t v = 0;
  for (size_t i = 0; i < s.length(); ++i) {
    const char c = s[i];
    uint8_t d = 0;
    if (c >= '0' && c <= '9') d = static_cast<uint8_t>(c - '0');
    else if (c >= 'a' && c <= 'f') d = static_cast<uint8_t>(10 + c - 'a');
    else if (c >= 'A' && c <= 'F') d = static_cast<uint8_t>(10 + c - 'A');
    else return false;
    v = (v << 4) | d;
  }
  if (v == 0 || v > 0xFFFF) return false;
  out = static_cast<uint16_t>(v);
  return true;
}

void handleIdentityGet(AsyncWebServerRequest* r) {
  const DeviceIdentity id = appsettings::deviceIdentity();
  char vidBuf[8], pidBuf[8];
  snprintf(vidBuf, sizeof(vidBuf), "%04X", id.vid);
  snprintf(pidBuf, sizeof(pidBuf), "%04X", id.pid);
  JsonDocument d;
  d["vid"] = vidBuf;
  d["pid"] = pidBuf;
  d["manufacturer"] = id.manufacturer;
  d["product"] = id.product;
  d["hostname"] = id.hostname;
  d["usbActive"] = (ARDUINO_USB_CDC_ON_BOOT == 0);
  sendJson(r, d);
}

void handleIdentityPost(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  if (typer::status().state != typer::State::Idle) return sendError(r, 409, "Najpierw zatrzymaj pisanie");
  DeviceIdentity id = appsettings::deviceIdentity();
  if (r->hasParam("vid", true)) {
    if (!parseHex16(param(r, "vid"), id.vid)) return sendError(r, 400, "VID: 4 znaki hex (0001–FFFF)");
  }
  if (r->hasParam("pid", true)) {
    if (!parseHex16(param(r, "pid"), id.pid)) return sendError(r, 400, "PID: 4 znaki hex (0001–FFFF)");
  }
  if (r->hasParam("manufacturer", true)) id.manufacturer = param(r, "manufacturer");
  if (r->hasParam("product", true)) id.product = param(r, "product");
  if (r->hasParam("hostname", true)) id.hostname = param(r, "hostname");
  const String err = appsettings::saveDeviceIdentity(id);
  if (!err.isEmpty()) return sendError(r, 400, err);
  sendOk(r);
  g_restartAt = millis() + 1500;
  LOG("tożsamość zapisana – restart");
}

void handleCmd(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  const String c = param(r, "c");
  if (c == "pause") typer::pause();
  else if (c == "resume") typer::resume();
  else if (c == "toggle") typer::togglePause();
  else if (c == "stop") typer::stop();
  else return sendError(r, 400, "nieznana komenda");
  sendOk(r);
}

// Treść POST /api/type zapisujemy strumieniowo do ukrytego pliku "/.type.part" -> "/.type.tmp"
// w LittleFS, dzięki czemu wklejenie do 32 KB tekstu nie alokuje dużych bloków RAM
// (ESP32-S3 bez PSRAM ma mało ciągłego heapu przy WiFi + buforze LCD).
// Gdy LittleFS niedostępny – awaryjnie pojedynczy bufor RAM bez kopiowania (OwnedBufferSource).
struct TypeCtx {
  bool useFile;
  bool ok;
  size_t written;
  char err[64];
};

constexpr const char* kTypePartPath = "/.type.part";
constexpr const char* kTypeTmpPath = "/.type.tmp";

void handleTypeBody(AsyncWebServerRequest* r, uint8_t* data, size_t len, size_t index, size_t total) {
  if (total == 0 || total > kMaxTextBytes) return;

  if (index == 0 && !r->_tempObject) {
    if (!r->hasHeader("X-KBEmu") || !r->authenticate(SECRET_WEB_USER, SECRET_WEB_PASSWORD)) return;
    if (storage::writable(storage::Vol::Flash)) {
      auto* ctx = static_cast<TypeCtx*>(calloc(1, sizeof(TypeCtx)));
      if (!ctx) return;
      ctx->useFile = true;
      r->_tempObject = ctx;
      if (typer::status().state != typer::State::Idle) {
        strlcpy(ctx->err, "Już piszę – zatrzymaj albo poczekaj", sizeof(ctx->err));
        return;
      }
      r->_tempFile = storage::fs(storage::Vol::Flash).open(kTypePartPath, "w");
      if (!r->_tempFile) {
        strlcpy(ctx->err, "Nie można utworzyć pliku tymczasowego", sizeof(ctx->err));
        return;
      }
    } else {
      r->_tempObject = malloc(total);
    }
  }

  if (!r->_tempObject || index + len > total) return;

  if (storage::writable(storage::Vol::Flash)) {
    auto* ctx = static_cast<TypeCtx*>(r->_tempObject);
    if (!ctx->useFile || ctx->err[0] || !r->_tempFile) return;
    if (len && r->_tempFile.write(data, len) != len) {
      r->_tempFile.close();
      storage::fs(storage::Vol::Flash).remove(kTypePartPath);
      strlcpy(ctx->err, "Błąd zapisu bufora tekstu (brak miejsca?)", sizeof(ctx->err));
      return;
    }
    ctx->written += len;
    if (index + len >= total) {
      r->_tempFile.close();
      if (typer::status().state != typer::State::Idle) {
        storage::fs(storage::Vol::Flash).remove(kTypePartPath);
        strlcpy(ctx->err, "Już piszę – zatrzymaj albo poczekaj", sizeof(ctx->err));
        return;
      }
      fs::FS& f = storage::fs(storage::Vol::Flash);
      f.remove(kTypeTmpPath);
      if (!f.rename(kTypePartPath, kTypeTmpPath)) {
        f.remove(kTypePartPath);
        strlcpy(ctx->err, "Nie można zapisać bufora tekstu", sizeof(ctx->err));
        return;
      }
      ctx->ok = true;
    }
  } else {
    memcpy(static_cast<uint8_t*>(r->_tempObject) + index, data, len);
  }
}

void handleType(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  const size_t len = r->contentLength();
  LOG("type: %u B, heap=%lu/%lu", static_cast<unsigned>(len),
      static_cast<unsigned long>(ESP.getFreeHeap()),
      static_cast<unsigned long>(ESP.getMaxAllocHeap()));
  if (len > kMaxTextBytes) return sendError(r, 413, "Tekst za długi (max 32 KB) – użyj pliku");
  if (len == 0) return sendError(r, 400, "Pusty tekst");
  if (!usbhid::ready()) return sendError(r, 409, "Komputer nie widzi klawiatury (USB)");
  if (typer::status().state != typer::State::Idle) return sendError(r, 409, "Już piszę – zatrzymaj albo poczekaj");
  if (!r->_tempObject) {
    // ESPAsyncWebServer parsuje text/plain zawierający '=' jako formularz i pomija handleBody,
    // albo zabrakło pamięci RAM na bufor awaryjny.
    return sendError(r, 400, "Nie odebrano treści (użyj Content-Type: application/octet-stream)");
  }

  std::unique_ptr<TextSource> src;
  if (storage::writable(storage::Vol::Flash)) {
    const auto* ctx = static_cast<const TypeCtx*>(r->_tempObject);
    if (!ctx->ok) {
      return sendError(r, 500, ctx->err[0] ? ctx->err : "Nie odebrano pełnej treści");
    }
    src = storage::openPath(storage::Vol::Flash, kTypeTmpPath, "WWW");
    if (!src) return sendError(r, 500, "Nie można otworzyć bufora tekstu");
  } else {
    auto* buf = static_cast<uint8_t*>(r->_tempObject);
    r->_tempObject = nullptr;  // własność przechodzi na OwnedBufferSource
    src = std::make_unique<OwnedBufferSource>(buf, len, "WWW");
  }

  if (!typer::start(std::move(src))) {
    return sendError(r, 409, "Już piszę – zatrzymaj albo poczekaj");
  }
  sendOk(r);
}

// --- pliki ------------------------------------------------------------------

bool volFromRequest(AsyncWebServerRequest* r, storage::Vol& v, bool post) {
  const AsyncWebParameter* p = r->getParam("vol", post);
  if (!p || !storage::parseVol(p->value(), v)) {
    sendError(r, 400, "nieznany wolumin");
    return false;
  }
  if (!storage::available(v)) {
    sendError(r, 409, String(storage::label(v)) + " niedostępna");
    return false;
  }
  return true;
}

void handleFilesGet(AsyncWebServerRequest* r) {
  JsonDocument d;
  const appsettings::ButtonFile bf = appsettings::buttonFile();
  d["button"]["vol"] = bf.vol;
  d["button"]["name"] = bf.name;
  d["usbDisk"] = appsettings::usbDiskEnabled();
  JsonArray vols = d["volumes"].to<JsonArray>();
  for (storage::Vol v : storage::kAllVols) {
    JsonObject o = vols.add<JsonObject>();
    o["id"] = storage::id(v);
    o["label"] = storage::label(v);
    o["available"] = storage::available(v);
    o["writable"] = storage::writable(v);
    if (!storage::available(v)) continue;
    o["total"] = storage::totalBytes(v);
    if (v != storage::Vol::Sd) o["used"] = storage::usedBytes(v);
    JsonArray files = o["files"].to<JsonArray>();
    for (const storage::FileInfo& f : storage::list(v)) {
      JsonObject fo = files.add<JsonObject>();
      fo["name"] = f.name;
      fo["size"] = f.size;
    }
  }
  sendJson(r, d);
}

void handleFileType(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  storage::Vol v;
  if (!volFromRequest(r, v, true)) return;
  if (!usbhid::ready()) return sendError(r, 409, "Komputer nie widzi klawiatury (USB)");
  std::unique_ptr<TextSource> src = storage::openSource(v, param(r, "name"));
  if (!src) return sendError(r, 404, "Nie można otworzyć pliku");
  if (!typer::start(std::move(src))) return sendError(r, 409, "Już piszę – zatrzymaj albo poczekaj");
  sendOk(r);
}

void handleFileDelete(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  storage::Vol v;
  if (!volFromRequest(r, v, true)) return;
  if (!storage::writable(v)) return sendError(r, 409, "Pliki na pendrivie usuwasz z Eksploratora Windows");
  if (typer::status().state != typer::State::Idle) return sendError(r, 409, "Najpierw zatrzymaj pisanie");
  if (!storage::remove(v, param(r, "name"))) return sendError(r, 404, "Nie usunięto pliku");
  sendOk(r);
}

void handleFileButton(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  const String name = param(r, "name");
  if (name.isEmpty()) {
    appsettings::saveButtonFile({"flash", ""});
    return sendOk(r);
  }
  storage::Vol v;
  if (!volFromRequest(r, v, true)) return;
  if (!storage::exists(v, name)) return sendError(r, 404, "Brak pliku");
  appsettings::saveButtonFile({storage::id(v), v == storage::Vol::Usb ? name : storage::sanitizeName(name)});
  sendOk(r);
}

void handleFileRaw(AsyncWebServerRequest* r) {
  storage::Vol v;
  if (!volFromRequest(r, v, false)) return;
  const AsyncWebParameter* p = r->getParam("name");
  std::shared_ptr<TextSource> src(p ? storage::openSource(v, p->value()).release() : nullptr);
  if (!src) return sendError(r, 404, "Brak pliku");
  // Strumieniowo przez TextSource – działa tak samo dla LittleFS, SD i pendrive'a (FAT).
  AsyncWebServerResponse* resp = r->beginResponse(
      "text/plain; charset=utf-8", src->size(), [src](uint8_t* buf, size_t maxLen, size_t) -> size_t {
        size_t n = 0;
        int b;
        while (n < maxLen && (b = src->read()) >= 0) buf[n++] = static_cast<uint8_t>(b);
        return n;
      });
  r->send(resp);
}

// Pendrive USB włącz/wyłącz – zmienia zestaw interfejsów USB, więc wymaga restartu.
void handleUsbDisk(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  if (typer::status().state != typer::State::Idle) return sendError(r, 409, "Najpierw zatrzymaj pisanie");
  appsettings::saveUsbDisk(param(r, "enabled") == "1");
  sendOk(r);
  g_restartAt = millis() + 1500;
  LOG("pendrive: zmiana ustawienia – restart");
}

// Wysyłanie pliku: zapis do "<nazwa>.part", po sukcesie zamiana na docelową nazwę.
struct UploadCtx {
  bool ok;
  char err[80];
};

void uploadFail(AsyncWebServerRequest* r, UploadCtx* ctx, const char* msg) {
  if (ctx && !ctx->err[0]) strlcpy(ctx->err, msg, sizeof(ctx->err));
  if (r->_tempFile) {
    const String path = String("/") + r->_tempFile.name();
    r->_tempFile.close();
    storage::Vol v;
    const AsyncWebParameter* p = r->getParam("vol");
    if (p && storage::parseVol(p->value(), v)) storage::fs(v).remove(path);
  }
}

void handleUploadData(AsyncWebServerRequest* r, const String& filename, size_t index, uint8_t* data, size_t len,
                      bool final) {
  auto* ctx = static_cast<UploadCtx*>(r->_tempObject);
  storage::Vol v = storage::Vol::Flash;
  const String name = storage::sanitizeName(filename);

  if (index == 0) {
    ctx = static_cast<UploadCtx*>(calloc(1, sizeof(UploadCtx)));
    r->_tempObject = ctx;
    if (!ctx) return;
    const AsyncWebParameter* p = r->getParam("vol");
    if (!r->hasHeader("X-KBEmu")) return uploadFail(r, ctx, "brak nagłówka X-KBEmu");
    if (!p || !storage::parseVol(p->value(), v)) return uploadFail(r, ctx, "nieznany wolumin");
    if (!storage::available(v)) return uploadFail(r, ctx, "wolumin niedostępny");
    if (!storage::writable(v)) return uploadFail(r, ctx, "na pendrive kopiuj pliki z Eksploratora Windows");
    if (name.isEmpty()) return uploadFail(r, ctx, "niedozwolona nazwa pliku");
    if (v == storage::Vol::Flash &&
        r->contentLength() > storage::totalBytes(v) - storage::usedBytes(v)) {
      return uploadFail(r, ctx, "za mało miejsca w pamięci wewnętrznej");
    }
    r->_tempFile = storage::fs(v).open("/" + name + ".part", "w");
    if (!r->_tempFile) return uploadFail(r, ctx, "nie można utworzyć pliku");
    LOG("upload: %s -> %s", name.c_str(), storage::id(v));
  }
  if (!ctx || ctx->err[0] || !r->_tempFile) return;

  if (len && r->_tempFile.write(data, len) != len) return uploadFail(r, ctx, "błąd zapisu (brak miejsca?)");

  if (final) {
    r->_tempFile.close();
    const AsyncWebParameter* p = r->getParam("vol");
    storage::parseVol(p->value(), v);
    fs::FS& f = storage::fs(v);
    f.remove("/" + name);
    if (!f.rename("/" + name + ".part", "/" + name)) return uploadFail(r, ctx, "nie można zapisać pliku");
    ctx->ok = true;
    LOG("upload: gotowe %s (%u B)", name.c_str(), static_cast<unsigned>(index + len));
  }
}

void handleUploadDone(AsyncWebServerRequest* r) {
  const auto* ctx = static_cast<const UploadCtx*>(r->_tempObject);
  if (ctx && ctx->ok) return sendOk(r);
  sendError(r, 400, ctx && ctx->err[0] ? ctx->err : "wysyłanie nieudane");
}

// --- Monitor PC -------------------------------------------------------------

constexpr size_t kMaxMonitorBytes = 2048;

void handleMonitorGet(AsyncWebServerRequest* r) {
  const pcmon::Telemetry t = pcmon::snapshot();
  JsonDocument d;
  d["mode"] = pcmon::modeId(pcmon::mode());
  d["page"] = pcmon::page();
  d["pageName"] = pcmon::pageName(pcmon::page());
  d["online"] = pcmon::online();
  d["host"] = t.host;
  d["cpu"] = t.cpu;
  d["cpuT"] = t.cpuTemp;
  d["gpu"] = t.gpu;
  d["gpuT"] = t.gpuTemp;
  d["ram"] = t.ram;
  d["media"] = t.media;
  d["msg"] = t.msg;
  d["mail"] = t.mail;
  d["mailAlert"] = pcmon::mailAlertEnabled();
  const tempsensor::Reading tr = tempsensor::reading();
  d["tempOk"] = tr.valid;
  if (tr.valid) d["temp"] = roundf(tr.tempC * 10.0f) / 10.0f;
  d["ntpSynced"] = ntpclock::synced();
  sendJson(r, d);
}

void handleMonitorBody(AsyncWebServerRequest* r, uint8_t* data, size_t len, size_t index, size_t total) {
  if (total == 0 || total > kMaxMonitorBytes) return;
  if (index == 0 && !r->_tempObject) r->_tempObject = malloc(total);
  if (!r->_tempObject || index + len > total) return;
  memcpy(static_cast<uint8_t*>(r->_tempObject) + index, data, len);
}

void handleMonitorPost(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  const size_t len = r->contentLength();
  if (len == 0 || len > kMaxMonitorBytes || !r->_tempObject) {
    return sendError(r, 400, "niepoprawny JSON (1..2048 B)");
  }
  if (!pcmon::ingestJson(static_cast<const char*>(r->_tempObject), len)) {
    return sendError(r, 400, "błąd parsowania JSON");
  }
  sendOk(r);
}

void handleMonitorMode(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  if (r->hasParam("mode", true)) {
    pcmon::DisplayMode m;
    if (!pcmon::parseMode(param(r, "mode").c_str(), m)) {
      return sendError(r, 400, "nieznany tryb (auto/kbemu/monitor/clock)");
    }
    pcmon::setMode(m);
    appsettings::saveDisplayMode(static_cast<uint8_t>(m));
  }
  if (r->hasParam("page", true)) {
    const uint8_t pg = static_cast<uint8_t>(constrain(paramInt(r, "page", 0), 0, pcmon::kPageCount - 1));
    pcmon::setPage(pg);
    appsettings::saveMonitorPage(pg);
  }
  if (r->hasParam("mailAlert", true)) {
    const bool en = param(r, "mailAlert") == "1";
    pcmon::setMailAlertEnabled(en);
    appsettings::saveMailAlertEnabled(en);
  }
  display::forceRedraw();
  JsonDocument d;
  d["ok"] = true;
  d["mode"] = pcmon::modeId(pcmon::mode());
  d["page"] = pcmon::page();
  d["pageName"] = pcmon::pageName(pcmon::page());
  d["mailAlert"] = pcmon::mailAlertEnabled();
  sendJson(r, d);
}

// --- Live HID (WebSocket /ws/live) ------------------------------------------

// Ochrona przed CSWSH (Cross-Site WebSocket Hijacking): przeglądarka wysyła Origin,
// który musi odpowiadać bieżącemu Hostowi urządzenia.
bool wsOriginOk(AsyncWebServerRequest* r) {
  if (!r->hasHeader("Origin") || !r->hasHeader("Host")) return false;
  const String& origin = r->header("Origin");
  const String& host = r->header("Host");
  return origin.equalsIgnoreCase("http://" + host) || origin.equalsIgnoreCase("https://" + host);
}

void onWsEvent(AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    LOG("live ws +%lu", static_cast<unsigned long>(client->id()));
    return;
  }
  if (type == WS_EVT_DISCONNECT || type == WS_EVT_ERROR) {
    livehid::releaseAll();
    LOG("live ws -%lu", static_cast<unsigned long>(client->id()));
    return;
  }
  if (type != WS_EVT_DATA || !arg || !data || len == 0 || len > 256) return;
  const auto* info = static_cast<const AwsFrameInfo*>(arg);
  if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT) return;

  JsonDocument d;
  if (deserializeJson(d, data, len) != DeserializationError::Ok) return;
  const char* t = d["t"] | "";

  if (strcmp(t, "kr") == 0) {
    const uint8_t mod = static_cast<uint8_t>((d["m"] | 0) & 0xFF);
    uint8_t keys[6] = {};
    uint8_t cnt = 0;
    JsonArrayConst arr = d["k"].as<JsonArrayConst>();
    if (!arr.isNull()) {
      for (JsonVariantConst v : arr) {
        if (cnt >= 6) break;
        const int code = v | 0;
        if (code > 0 && code <= 0xFF) keys[cnt++] = static_cast<uint8_t>(code);
      }
    }
    livehid::keyReport(mod, keys, cnt);
  } else if (strcmp(t, "kt") == 0) {
    const uint8_t mod = static_cast<uint8_t>((d["m"] | 0) & 0xFF);
    const uint8_t key = static_cast<uint8_t>((d["k"] | 0) & 0xFF);
    livehid::keyTap(mod, key);
  } else if (strcmp(t, "txt") == 0) {
    const char* s = d["s"] | "";
    const uint8_t mod = static_cast<uint8_t>((d["m"] | 0) & 0xFF);
    if (s[0]) livehid::typeText(s, strlen(s), mod);
  } else if (strcmp(t, "mm") == 0) {
    const int16_t x = static_cast<int16_t>(constrain(d["x"] | 0, -500, 500));
    const int16_t y = static_cast<int16_t>(constrain(d["y"] | 0, -500, 500));
    livehid::mouseMove(x, y);
  } else if (strcmp(t, "mb") == 0) {
    const uint8_t b = static_cast<uint8_t>((d["b"] | 0) & 0x07);
    const bool down = (d["d"] | 0) != 0;
    livehid::mouseButton(b, down);
  } else if (strcmp(t, "mc") == 0) {
    const uint8_t b = static_cast<uint8_t>((d["b"] | 1) & 0x07);
    const uint8_t n = static_cast<uint8_t>((d["n"] | 1) >= 2 ? 2 : 1);
    livehid::mouseClick(b, n);
  } else if (strcmp(t, "ms") == 0) {
    const int16_t v = static_cast<int16_t>(constrain(d["v"] | 0, -127, 127));
    const int16_t h = static_cast<int16_t>(constrain(d["h"] | 0, -127, 127));
    livehid::mouseScroll(v, h);
  } else if (strcmp(t, "rel") == 0) {
    livehid::releaseAll();
  } else if (strcmp(t, "ping") == 0) {
    client->text("{\"t\":\"pong\"}");
  }
}

void sendHtml(AsyncWebServerRequest* r) {
  AsyncWebServerResponse* resp = r->beginResponse(
      200, "text/html; charset=utf-8", reinterpret_cast<const uint8_t*>(kIndexHtml), sizeof(kIndexHtml) - 1);
  resp->addHeader("Content-Security-Policy",
                  "default-src 'self'; script-src 'self'; style-src 'self'; "
                  "connect-src 'self' ws: wss:; frame-ancestors 'none'; object-src 'none'; base-uri 'self'");
  resp->addHeader("Cache-Control", "no-cache");
  r->send(resp);
}

void sendAsset(AsyncWebServerRequest* r, const char* mime, const char* data, size_t len) {
  AsyncWebServerResponse* resp =
      r->beginResponse(200, mime, reinterpret_cast<const uint8_t*>(data), len);
  resp->addHeader("Cache-Control", "no-cache");
  r->send(resp);
}

}  // namespace

void begin() {
  // TODO(security): ESP32-S3 bez PSRAM serwuje panel wyłącznie w lokalnej sieci/AP po HTTP
  // z uwierzytelnianiem Basic Auth (brak TLS/OAuth/MFA na mikrokontrolerze).
  DefaultHeaders::Instance().addHeader("X-Content-Type-Options", "nosniff");
  DefaultHeaders::Instance().addHeader("X-Frame-Options", "DENY");
  DefaultHeaders::Instance().addHeader("Referrer-Policy", "no-referrer");
  DefaultHeaders::Instance().addHeader("Permissions-Policy", "camera=(), microphone=(), geolocation=()");

  g_auth.setUsername(SECRET_WEB_USER);
  g_auth.setPassword(SECRET_WEB_PASSWORD);
  g_auth.setRealm("KB-Emu");
  g_auth.setAuthType(AUTH_BASIC);
  g_server.addMiddleware(&g_auth);

  // AsyncURIMatcher::exact zapobiega domyślnemu dopasowaniu prefiksowemu w ESPAsyncWebServer
  // (gdzie np. /api/monitor przechwytywało /api/monitor/mode, a /api/files przechwytywało /api/files/raw).
  g_server.on(AsyncURIMatcher::exact("/"), HTTP_GET, sendHtml);
  g_server.on(AsyncURIMatcher::exact("/config"), HTTP_GET, sendHtml);
  g_server.on(AsyncURIMatcher::exact("/app.css"), HTTP_GET, [](AsyncWebServerRequest* r) {
    sendAsset(r, "text/css; charset=utf-8", kAppCss, sizeof(kAppCss) - 1);
  });
  g_server.on(AsyncURIMatcher::exact("/app.js"), HTTP_GET, [](AsyncWebServerRequest* r) {
    sendAsset(r, "application/javascript; charset=utf-8", kAppJs, sizeof(kAppJs) - 1);
  });
  g_server.on(AsyncURIMatcher::exact("/api/status"), HTTP_GET, [](AsyncWebServerRequest* r) {
    AsyncWebServerResponse* resp = r->beginResponse(200, "application/json", statusJson());
    resp->addHeader("Cache-Control", "no-store");
    r->send(resp);
  });
  g_server.on(AsyncURIMatcher::exact("/api/files"), HTTP_GET, handleFilesGet);
  g_server.on(AsyncURIMatcher::exact("/api/files/type"), HTTP_POST, handleFileType);
  g_server.on(AsyncURIMatcher::exact("/api/files/delete"), HTTP_POST, handleFileDelete);
  g_server.on(AsyncURIMatcher::exact("/api/files/button"), HTTP_POST, handleFileButton);
  g_server.on(AsyncURIMatcher::exact("/api/files/raw"), HTTP_GET, handleFileRaw);
  g_server.on(AsyncURIMatcher::exact("/api/usbdisk"), HTTP_POST, handleUsbDisk);
  g_server.on(AsyncURIMatcher::exact("/api/upload"), HTTP_POST, handleUploadDone, handleUploadData);
  g_server.on(AsyncURIMatcher::exact("/api/trace"), HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send(200, "text/plain; charset=utf-8", String(typer::traceText().c_str()));
  });
  g_server.on(AsyncURIMatcher::exact("/api/settings"), HTTP_GET, handleSettingsGet);
  g_server.on(AsyncURIMatcher::exact("/api/settings"), HTTP_POST, handleSettingsPost);
  g_server.on(AsyncURIMatcher::exact("/api/wifi"), HTTP_GET, handleWifiGet);
  g_server.on(AsyncURIMatcher::exact("/api/wifi/scan"), HTTP_POST, handleWifiScan);
  g_server.on(AsyncURIMatcher::exact("/api/wifi/networks/add"), HTTP_POST, handleNetworkAdd);
  g_server.on(AsyncURIMatcher::exact("/api/wifi/networks/delete"), HTTP_POST, handleNetworkDelete);
  g_server.on(AsyncURIMatcher::exact("/api/wifi/ap"), HTTP_POST, handleApPost);
  g_server.on(AsyncURIMatcher::exact("/api/identity"), HTTP_GET, handleIdentityGet);
  g_server.on(AsyncURIMatcher::exact("/api/identity"), HTTP_POST, handleIdentityPost);
  g_server.on(AsyncURIMatcher::exact("/api/cmd"), HTTP_POST, handleCmd);
  g_server.on(AsyncURIMatcher::exact("/api/type"), HTTP_POST, handleType, nullptr, handleTypeBody);
  g_server.on(AsyncURIMatcher::exact("/api/monitor"), HTTP_GET, handleMonitorGet);
  g_server.on(AsyncURIMatcher::exact("/api/monitor"), HTTP_POST, handleMonitorPost, nullptr, handleMonitorBody);
  g_server.on(AsyncURIMatcher::exact("/api/monitor/mode"), HTTP_POST, handleMonitorMode);

  g_events.onConnect([](AsyncEventSourceClient* c) { c->send(statusJson().c_str(), "status"); });
  g_server.addHandler(&g_events);

  g_ws.handleHandshake(wsOriginOk);
  g_ws.onEvent(onWsEvent);
  g_server.addHandler(&g_ws);

  g_server.onNotFound([](AsyncWebServerRequest* r) { r->send(404, "text/plain", "404"); });
  g_server.begin();
}

void loop() {
  static uint32_t lastSent = 0;
  static uint32_t lastWsCleanup = 0;
  static typer::State lastState = typer::State::Idle;

  const typer::Status st = typer::status();
  const bool active = st.state != typer::State::Idle;
  const uint32_t interval = active ? 250 : 2000;
  if (g_events.count() > 0 && (st.state != lastState || millis() - lastSent >= interval)) {
    g_events.send(statusJson().c_str(), "status");
    lastSent = millis();
    lastState = st.state;
  }

  if (millis() - lastWsCleanup >= 1000) {
    g_ws.cleanupClients(2);
    lastWsCleanup = millis();
  }

  if (g_restartAt && static_cast<int32_t>(millis() - g_restartAt) >= 0) ESP.restart();
}

}  // namespace web
