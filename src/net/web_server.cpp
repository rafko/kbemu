#include "web_server.h"

#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>

#include <algorithm>
#include <memory>
#include <string>

#include "config.h"
#include "hid/typer.h"
#include "hid/usb_hid.h"
#include "monitor/pc_monitor.h"
#include "net/web_ui.h"
#include "net/wifi_mgr.h"
#include "secrets.h"
#include "settings/app_settings.h"
#include "storage/storage.h"
#include "ui/display.h"

namespace web {
namespace {

constexpr size_t kMaxTextBytes = 32 * 1024;

AsyncWebServer g_server(80);
AsyncEventSource g_events("/events");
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
  r->send(code, "application/json", out);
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
  w["hostname"] = wifimgr::kHostname;
  JsonObject m = d["monitor"].to<JsonObject>();
  m["mode"] = pcmon::modeId(pcmon::mode());
  m["page"] = pcmon::page();
  m["pageName"] = pcmon::pageName(pcmon::page());
  m["online"] = pcmon::online();
  m["mail"] = pcmon::snapshot().mail;
  m["mailAlert"] = pcmon::mailAlertEnabled();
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
  t["startDelayMs"] = s.startDelayMs;
  t["tildeDeadKey"] = s.tildeDeadKey;
  t["macros"] = s.macros;
  t["repeatMode"] = typer::repeatModeId(s.repeatMode);
  t["repeatCount"] = s.repeatCount;
  t["repeatDurationS"] = s.repeatDurationS;
  t["repeatGapMs"] = s.repeatGapMs;
  d["lcdFlip"] = appsettings::lcdFlipped();
  JsonObject wj = d["wifi"].to<JsonObject>();
  wj["apSsid"] = w.apSsid;
  sendJson(r, d);
}

void handleSettingsPost(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  typer::Settings s = typer::settings();
  s.charDelayMs = static_cast<uint16_t>(constrain(paramInt(r, "charDelayMs", s.charDelayMs), 0, 65535));
  s.jitterMs = static_cast<uint16_t>(constrain(paramInt(r, "jitterMs", s.jitterMs), 0, 65535));
  s.holdMs = static_cast<uint16_t>(constrain(paramInt(r, "holdMs", s.holdMs), 0, 65535));
  s.startDelayMs = static_cast<uint32_t>(constrain(paramInt(r, "startDelayMs", s.startDelayMs), 0, 600000));
  if (r->hasParam("tildeDeadKey", true)) s.tildeDeadKey = param(r, "tildeDeadKey") == "1";
  if (r->hasParam("macros", true)) s.macros = param(r, "macros") == "1";
  if (r->hasParam("repeatMode", true)) typer::parseRepeatMode(param(r, "repeatMode").c_str(), s.repeatMode);
  s.repeatCount = static_cast<uint16_t>(constrain(paramInt(r, "repeatCount", s.repeatCount), 1, 65535));
  s.repeatDurationS = static_cast<uint32_t>(constrain(paramInt(r, "repeatDurationS", s.repeatDurationS), 1, 604800));
  s.repeatGapMs = static_cast<uint32_t>(constrain(paramInt(r, "repeatGapMs", s.repeatGapMs), 0, 3600000));
  if (r->hasParam("lcdFlip", true)) {
    const bool flip = param(r, "lcdFlip") == "1";
    appsettings::saveLcdFlipped(flip);
    display::setFlipped(flip);
  }
  appsettings::saveTyper(s);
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

// Treść POST /api/type przychodzi kawałkami; składamy ją w buforze _tempObject
// (biblioteka zwalnia go przez free() razem z żądaniem).
void handleTypeBody(AsyncWebServerRequest* r, uint8_t* data, size_t len, size_t index, size_t total) {
  if (total == 0 || total > kMaxTextBytes) return;
  if (index == 0) r->_tempObject = malloc(total);
  if (!r->_tempObject || index + len > total) return;
  memcpy(static_cast<uint8_t*>(r->_tempObject) + index, data, len);
}

void handleType(AsyncWebServerRequest* r) {
  if (!csrfOk(r)) return;
  const size_t len = r->contentLength();
  if (len > kMaxTextBytes) return sendError(r, 413, "Tekst za długi (max 32 KB) – użyj pliku");
  if (len == 0 || !r->_tempObject) return sendError(r, 400, "Pusty tekst");
  if (!usbhid::ready()) return sendError(r, 409, "Komputer nie widzi klawiatury (USB)");

  std::string text(static_cast<const char*>(r->_tempObject), len);
  if (!typer::start(std::make_unique<MemorySource>(std::move(text), "WWW"))) {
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
  sendJson(r, d);
}

void handleMonitorBody(AsyncWebServerRequest* r, uint8_t* data, size_t len, size_t index, size_t total) {
  if (total == 0 || total > kMaxMonitorBytes) return;
  if (index == 0) r->_tempObject = malloc(total);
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
      return sendError(r, 400, "nieznany tryb (auto/kbemu/monitor)");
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

}  // namespace

void begin() {
  g_auth.setUsername(SECRET_WEB_USER);
  g_auth.setPassword(SECRET_WEB_PASSWORD);
  g_auth.setRealm("KB-Emu");
  g_auth.setAuthType(AUTH_BASIC);
  g_server.addMiddleware(&g_auth);

  g_server.on("/", HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send(200, "text/html; charset=utf-8", reinterpret_cast<const uint8_t*>(kIndexHtml),
            sizeof(kIndexHtml) - 1);
  });
  g_server.on("/api/status", HTTP_GET,
              [](AsyncWebServerRequest* r) { r->send(200, "application/json", statusJson()); });
  g_server.on("/api/files", HTTP_GET, handleFilesGet);
  g_server.on("/api/files/type", HTTP_POST, handleFileType);
  g_server.on("/api/files/delete", HTTP_POST, handleFileDelete);
  g_server.on("/api/files/button", HTTP_POST, handleFileButton);
  g_server.on("/api/files/raw", HTTP_GET, handleFileRaw);
  g_server.on("/api/usbdisk", HTTP_POST, handleUsbDisk);
  g_server.on("/api/upload", HTTP_POST, handleUploadDone, handleUploadData);
  g_server.on("/api/trace", HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send(200, "text/plain; charset=utf-8", String(typer::traceText().c_str()));
  });
  g_server.on("/api/settings", HTTP_GET, handleSettingsGet);
  g_server.on("/api/settings", HTTP_POST, handleSettingsPost);
  g_server.on("/api/wifi", HTTP_GET, handleWifiGet);
  g_server.on("/api/wifi/scan", HTTP_POST, handleWifiScan);
  g_server.on("/api/wifi/networks/add", HTTP_POST, handleNetworkAdd);
  g_server.on("/api/wifi/networks/delete", HTTP_POST, handleNetworkDelete);
  g_server.on("/api/wifi/ap", HTTP_POST, handleApPost);
  g_server.on("/api/cmd", HTTP_POST, handleCmd);
  g_server.on("/api/type", HTTP_POST, handleType, nullptr, handleTypeBody);
  g_server.on("/api/monitor", HTTP_GET, handleMonitorGet);
  g_server.on("/api/monitor", HTTP_POST, handleMonitorPost, nullptr, handleMonitorBody);
  g_server.on("/api/monitor/mode", HTTP_POST, handleMonitorMode);

  g_events.onConnect([](AsyncEventSourceClient* c) { c->send(statusJson().c_str(), "status"); });
  g_server.addHandler(&g_events);

  g_server.onNotFound([](AsyncWebServerRequest* r) { r->send(404, "text/plain", "404"); });
  g_server.begin();
}

void loop() {
  static uint32_t lastSent = 0;
  static typer::State lastState = typer::State::Idle;

  const typer::Status st = typer::status();
  const bool active = st.state != typer::State::Idle;
  const uint32_t interval = active ? 250 : 2000;
  if (g_events.count() > 0 && (st.state != lastState || millis() - lastSent >= interval)) {
    g_events.send(statusJson().c_str(), "status");
    lastSent = millis();
    lastState = st.state;
  }

  if (g_restartAt && static_cast<int32_t>(millis() - g_restartAt) >= 0) ESP.restart();
}

}  // namespace web
