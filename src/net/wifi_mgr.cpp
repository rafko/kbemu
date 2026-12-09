#include "wifi_mgr.h"

#include <ESPmDNS.h>
#include <WiFi.h>

#include <algorithm>
#include <mutex>

#include "config.h"

namespace wifimgr {
namespace {

constexpr uint32_t kConnectTimeoutMs = 15000;
constexpr uint32_t kRetryNoNetworkMs = 30000;  // nic znanego w zasięgu – kolejny skan
constexpr uint32_t kFailedBackoffMs  = 60000;  // sieć, która odrzuciła połączenie, czeka

enum class St : uint8_t { Idle, Waiting, Scanning, Connecting, Connected };

std::mutex g_mx;  // chroni dane współdzielone z zadaniem serwera WWW
std::vector<StaNetwork> g_networks;
std::vector<ScanResult> g_scan;
uint32_t g_scanAt = 0;
bool g_haveScan = false;
bool g_networksChanged = false;
volatile bool g_scanRequested = false;

String g_apSsid;
String g_hostname;
String g_target;  // sieć, z którą łączymy / jesteśmy połączeni
String g_failedSsid;
uint32_t g_failedAt = 0;

volatile St g_state = St::Idle;
uint32_t g_nextScanAt = 0;
uint32_t g_connectStart = 0;

void onWifiEvent(arduino_event_id_t event, arduino_event_info_t) {
  if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED) LOG("WiFi AP: klient dołączył");
}

bool findPassword(const String& ssid, String& pass) {
  for (const StaNetwork& n : g_networks) {
    if (n.ssid == ssid) {
      pass = n.password;
      return true;
    }
  }
  return false;
}

void startScan() {
  // Skan przełącza kanały radia – klienci AP mogą na chwilę stracić łączność.
  WiFi.scanDelete();
  if (WiFi.scanNetworks(true, false) == WIFI_SCAN_FAILED) {
    g_state = St::Waiting;
    g_nextScanAt = millis() + 5000;
    return;
  }
  g_state = St::Scanning;
}

// Skan zakończony: zapisz wyniki, a jeśli nie jesteśmy połączeni – wybierz najlepszą znaną sieć.
void onScanDone(int n, bool wasConnected) {
  std::vector<ScanResult> res;
  {
    std::lock_guard<std::mutex> lk(g_mx);
    for (int i = 0; i < n; ++i) {
      const String ssid = WiFi.SSID(i);
      if (ssid.isEmpty()) continue;
      bool dup = false;
      for (ScanResult& r : res) {
        if (r.ssid == ssid) {  // ten sam SSID z kilku punktów dostępowych – zostaw najsilniejszy
          if (WiFi.RSSI(i) > r.rssi) r.rssi = WiFi.RSSI(i);
          dup = true;
        }
      }
      if (dup) continue;
      String pass;
      res.push_back({ssid, WiFi.RSSI(i), WiFi.encryptionType(i) == WIFI_AUTH_OPEN, findPassword(ssid, pass)});
    }
    std::sort(res.begin(), res.end(), [](const ScanResult& a, const ScanResult& b) { return a.rssi > b.rssi; });
    g_scan = res;
    g_scanAt = millis();
    g_haveScan = true;
  }
  WiFi.scanDelete();

  if (wasConnected && WiFi.isConnected()) {
    g_state = St::Connected;
    return;
  }

  // Najsilniejsza znana; sieć, która niedawno odrzuciła połączenie, tylko gdy nie ma innej.
  const ScanResult* best = nullptr;
  const ScanResult* fallback = nullptr;
  const bool backoff = !g_failedSsid.isEmpty() && millis() - g_failedAt < kFailedBackoffMs;
  for (const ScanResult& r : res) {
    if (!r.known) continue;
    if (backoff && r.ssid == g_failedSsid) {
      if (!fallback) fallback = &r;
      continue;
    }
    best = &r;
    break;
  }
  if (!best) best = fallback;

  if (!best) {
    g_state = St::Waiting;
    g_nextScanAt = millis() + kRetryNoNetworkMs;
    return;
  }
  String pass;
  {
    std::lock_guard<std::mutex> lk(g_mx);
    findPassword(best->ssid, pass);
    g_target = best->ssid;
  }
  LOG("WiFi STA: łączę z %s (%ld dBm)", best->ssid.c_str(), static_cast<long>(best->rssi));
  WiFi.begin(best->ssid.c_str(), pass.isEmpty() ? nullptr : pass.c_str());
  g_connectStart = millis();
  g_state = St::Connecting;
}

}  // namespace

void begin(const WifiConfig& cfg, const String& hostname) {
  g_apSsid = cfg.apSsid;
  g_hostname = hostname.isEmpty() ? String(kHostname) : hostname;
  g_networks = cfg.networks;

  WiFi.onEvent(onWifiEvent);
  WiFi.persistent(false);  // konfiguracja trzymana w naszym NVS, nie w SDK
  WiFi.setHostname(g_hostname.c_str());
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(false);  // ponowne łączenie i roaming robi loop()

  WiFi.softAP(cfg.apSsid.c_str(), cfg.apPassword.c_str());
  LOG("WiFi AP: %s, http://%s", cfg.apSsid.c_str(), WiFi.softAPIP().toString().c_str());
  LOG("WiFi STA: %u znanych sieci", static_cast<unsigned>(g_networks.size()));

  if (MDNS.begin(g_hostname.c_str())) MDNS.addService("http", "tcp", 80);

  g_state = g_networks.empty() ? St::Idle : St::Waiting;
  g_nextScanAt = millis();
}

void loop() {
  const uint32_t now = millis();

  bool changed = false;
  bool empty = false;
  {
    std::lock_guard<std::mutex> lk(g_mx);
    changed = g_networksChanged;
    g_networksChanged = false;
    empty = g_networks.empty();
  }

  if (changed) {
    String pass;
    bool stillKnown;
    {
      std::lock_guard<std::mutex> lk(g_mx);
      stillKnown = findPassword(g_target, pass);
    }
    if ((g_state == St::Connected || g_state == St::Connecting) && !stillKnown) {
      LOG("WiFi STA: sieć %s usunięta z listy – rozłączam", g_target.c_str());
      WiFi.disconnect(false);
      g_state = St::Waiting;
    }
    if (g_state == St::Idle || g_state == St::Waiting) {
      g_state = empty ? St::Idle : St::Waiting;
      g_nextScanAt = now;  // nowa sieć – sprawdź od razu
    }
  }

  switch (g_state) {
    case St::Idle:
      if (g_scanRequested) {
        g_scanRequested = false;
        startScan();
      }
      break;

    case St::Waiting:
      // Gdy ktoś korzysta z AP, nie skanuj cyklicznie (skan zakłóca AP) – tylko na żądanie.
      if (g_scanRequested || (static_cast<int32_t>(now - g_nextScanAt) >= 0 && WiFi.softAPgetStationNum() == 0)) {
        g_scanRequested = false;
        startScan();
      }
      break;

    case St::Scanning: {
      const int n = WiFi.scanComplete();
      if (n == WIFI_SCAN_RUNNING) break;
      if (n < 0) {  // błąd skanu
        g_state = WiFi.isConnected() ? St::Connected : St::Waiting;
        g_nextScanAt = now + 5000;
        break;
      }
      onScanDone(n, WiFi.isConnected());
      if (empty && g_state != St::Connected) g_state = St::Idle;
      break;
    }

    case St::Connecting:
      if (WiFi.status() == WL_CONNECTED) {
        g_state = St::Connected;
        g_failedSsid = "";
        LOG("WiFi STA: połączono z %s, IP %s, http://%s.local", g_target.c_str(),
            WiFi.localIP().toString().c_str(), g_hostname.c_str());
      } else if (now - g_connectStart > kConnectTimeoutMs) {
        LOG("WiFi STA: nie udało się połączyć z %s", g_target.c_str());
        WiFi.disconnect(false);
        g_failedSsid = g_target;
        g_failedAt = now;
        g_state = St::Waiting;
        g_nextScanAt = now + 2000;
      }
      break;

    case St::Connected:
      if (!WiFi.isConnected()) {
        LOG("WiFi STA: utracono %s – szukam sieci", g_target.c_str());
        g_state = empty ? St::Idle : St::Waiting;
        g_nextScanAt = now + 1000;
      } else if (g_scanRequested) {
        g_scanRequested = false;
        startScan();  // po skanie wraca do Connected
      }
      break;
  }
}

void setNetworks(const std::vector<StaNetwork>& nets) {
  std::lock_guard<std::mutex> lk(g_mx);
  g_networks = nets;
  g_networksChanged = true;
}

void requestScan() { g_scanRequested = true; }

std::vector<ScanResult> lastScan() {
  std::lock_guard<std::mutex> lk(g_mx);
  std::vector<ScanResult> out = g_scan;
  for (ScanResult& r : out) {  // "known" mogło się zmienić po edycji listy
    String pass;
    r.known = findPassword(r.ssid, pass);
  }
  return out;
}

uint32_t lastScanAgeMs() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_haveScan ? millis() - g_scanAt : UINT32_MAX;
}

bool scanning() { return g_state == St::Scanning; }

String apSsid() { return g_apSsid; }
String apIp() { return WiFi.softAPIP().toString(); }
String hostname() { return g_hostname.isEmpty() ? String(kHostname) : g_hostname; }

String staSsid() {
  std::lock_guard<std::mutex> lk(g_mx);
  return (g_state == St::Connected || g_state == St::Connecting) ? g_target : String();
}

bool staConnected() { return g_state == St::Connected && WiFi.isConnected(); }
String staIp() { return staConnected() ? WiFi.localIP().toString() : String(); }

String staStateText() {
  switch (g_state) {
    case St::Idle: return "brak zapisanych sieci";
    case St::Waiting: return "brak znanej sieci w zasięgu";
    case St::Scanning: return "skanowanie…";
    case St::Connecting: return "łączenie z " + staSsid() + "…";
    case St::Connected: return "połączono z " + staSsid();
  }
  return "";
}

size_t networkCount() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_networks.size();
}

}  // namespace wifimgr
