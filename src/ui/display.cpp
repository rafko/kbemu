#include "display.h"

#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>

#include <algorithm>
#include <atomic>

#include "config.h"
#include "hid/typer.h"
#include "hid/usb_hid.h"
#include "monitor/pc_monitor.h"
#include "net/wifi_mgr.h"
#include "settings/app_settings.h"
#include "storage/storage.h"

namespace display {
namespace {

constexpr int W = cfg::LCD_WIDTH;   // 240
constexpr int H = cfg::LCD_HEIGHT;  // 135
constexpr int kCharsSize2 = W / 12;

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
constexpr uint16_t kBg     = rgb(0, 0, 0);
constexpr uint16_t kCard   = rgb(20, 22, 26);
constexpr uint16_t kBorder = rgb(44, 48, 56);
constexpr uint16_t kFg     = rgb(235, 235, 230);
constexpr uint16_t kMute   = rgb(140, 142, 145);
constexpr uint16_t kGreen  = rgb(80, 205, 120);
constexpr uint16_t kTeal   = rgb(60, 195, 165);
constexpr uint16_t kAmber  = rgb(245, 170, 55);
constexpr uint16_t kRed    = rgb(240, 85, 75);
constexpr uint16_t kCyan   = rgb(95, 185, 245);
constexpr uint16_t kViolet = rgb(175, 125, 245);
constexpr uint16_t kBarBg  = rgb(46, 48, 52);

Adafruit_ST7789* g_tft = nullptr;
GFXcanvas16* g_canvas = nullptr;  // bufor ramki – rysowanie bez migotania
uint32_t g_lastDraw = 0;
std::atomic<int> g_wantRotation{-1};
std::atomic<bool> g_dirty{false};

int rotationFor(bool flipped) { return flipped ? (cfg::LCD_ROTATION + 2) % 4 : cfg::LCD_ROTATION; }

String fmtTime(uint32_t ms) {
  const uint32_t s = (ms + 999) / 1000;
  char buf[16];
  if (s >= 3600) snprintf(buf, sizeof(buf), "%lu:%02lu:%02lu", s / 3600UL, (s / 60) % 60, s % 60);
  else snprintf(buf, sizeof(buf), "%lu:%02lu", s / 60UL, s % 60);
  return buf;
}

Adafruit_GFX& gfx() {
  if (g_canvas) return *g_canvas;
  return *g_tft;
}

void push() {
  if (g_canvas) g_tft->drawRGBBitmap(0, 0, g_canvas->getBuffer(), W, H);
}

String fit(const String& s, size_t maxChars) {
  if (s.length() <= maxChars) return s;
  return s.substring(0, maxChars - 1) + "~";
}

String fmtBytes(uint32_t b) {
  char buf[16];
  if (b < 10000) snprintf(buf, sizeof(buf), "%luB", static_cast<unsigned long>(b));
  else if (b < 10 * 1024 * 1024) snprintf(buf, sizeof(buf), "%.1fk", b / 1024.0);
  else snprintf(buf, sizeof(buf), "%.1fM", b / (1024.0 * 1024.0));
  return buf;
}

String fmtRate(float mbps) {
  char buf[16];
  if (mbps < 0) return "--";
  if (mbps < 1.0f) snprintf(buf, sizeof(buf), "%dK", static_cast<int>(mbps * 1024.0f));
  else if (mbps < 100.0f) snprintf(buf, sizeof(buf), "%.1fM", mbps);
  else snprintf(buf, sizeof(buf), "%.0fM", mbps);
  return buf;
}

uint16_t tempColor(int16_t t) {
  if (t < 0) return kMute;
  if (t >= 82) return kRed;
  if (t >= 65) return kAmber;
  return kGreen;
}

uint16_t loadColor(int16_t pct, uint16_t base) {
  if (pct >= 90) return kRed;
  if (pct >= 75) return kAmber;
  return base;
}

void text(int x, int y, uint8_t size, uint16_t color, const String& s) {
  Adafruit_GFX& g = gfx();
  g.setTextSize(size);
  g.setTextColor(color);
  g.setCursor(x, y);
  g.print(s);
}

void textRight(int rightX, int y, uint8_t size, uint16_t color, const String& s) {
  const int w = static_cast<int>(s.length()) * 6 * size;
  text(rightX - w, y, size, color, s);
}

void drawBar(int x, int y, int w, int h, int16_t pct, uint16_t color) {
  Adafruit_GFX& g = gfx();
  g.fillRoundRect(x, y, w, h, 2, kBarBg);
  if (pct > 0) {
    const int fw = w * (pct > 100 ? 100 : pct) / 100;
    if (fw > 0) g.fillRoundRect(x, y, fw < 4 ? 4 : fw, h, 2, color);
  }
}

void drawEnvelope(int x, int y, int w, int h, uint16_t color) {
  Adafruit_GFX& g = gfx();
  g.drawRect(x, y, w, h, color);
  const int mx = x + w / 2;
  const int my = y + h / 2 + 1;
  g.drawLine(x + 1, y + 1, mx, my, color);
  g.drawLine(x + w - 2, y + 1, mx, my, color);
}

void drawFullMailAlert(const pcmon::MailAlertView& a) {
  Adafruit_GFX& g = gfx();
  g.fillScreen(kBg);

  // Górna belka: NOWY MAIL + licznik kolejki
  g.fillRect(0, 0, W, 23, rgb(48, 28, 6));
  g.drawFastHLine(0, 23, W, kAmber);
  drawEnvelope(6, 5, 16, 12, kAmber);
  text(28, 4, 2, kAmber, "NOWY MAIL");
  if (a.remaining > 1) {
    char qbuf[16];
    snprintf(qbuf, sizeof(qbuf), "+%u kol.", static_cast<unsigned>(a.remaining - 1));
    textRight(W - 6, 8, 1, kFg, qbuf);
  }

  // Nadawca (duży jeśli się mieści, inaczej size 1 żeby nie ucinać adresu e-mail)
  const String from = a.from[0] ? String(a.from) : String("(bez nadawcy)");
  if (from.length() <= 19) {
    text(6, 29, 2, kCyan, from);
  } else {
    text(6, 33, 1, kCyan, fit(from, 38));
  }

  // Temat w karcie (do 36 znaków dużą czcionką, dłuższe do 3 linii = ~108 znaków)
  g.fillRoundRect(4, 51, W - 8, 52, 4, kCard);
  g.drawRoundRect(4, 51, W - 8, 52, 4, kBorder);
  const String subj = a.subj[0] ? String(a.subj) : String("(brak tematu)");
  if (subj.length() <= 36) {
    text(10, 58, 2, kFg, subj.substring(0, 18));
    if (subj.length() > 18) {
      text(10, 79, 2, kFg, subj.substring(18, 36));
    }
  } else {
    text(10, 57, 1, kFg, subj.substring(0, 36));
    text(10, 70, 1, kFg, subj.substring(36, 72));
    if (subj.length() > 72) {
      text(10, 83, 1, kFg, fit(subj.substring(72), 36));
    }
  }

  // Pasek odliczania 10 s -> 0 s
  const int16_t pct = static_cast<int16_t>((a.timeLeftMs * 100UL) / pcmon::kMailAlertDurationMs);
  drawBar(4, 109, W - 8, 6, pct, kAmber);

  // Stopka z podpowiedzią przycisku BOOT i pozostałym czasem
  text(6, 120, 1, kMute, a.remaining > 1 ? "BOOT: nastepny" : "BOOT: zamknij");
  char tbuf[12];
  snprintf(tbuf, sizeof(tbuf), "%lus", static_cast<unsigned long>((a.timeLeftMs + 999) / 1000));
  textRight(W - 6, 120, 1, kAmber, tbuf);

  push();
}

void drawHeader(const char* leftTitle, const pcmon::Telemetry& t, uint8_t page, bool isOnline) {
  Adafruit_GFX& g = gfx();
  g.fillRect(0, 0, W, 17, kCard);
  g.drawFastHLine(0, 17, W, kBorder);

  // Kropka statusu online/offline
  g.fillCircle(7, 8, 3, isOnline ? kGreen : kRed);

  // Tytuł po lewej
  text(15, 5, 1, kFg, fit(String(leftTitle), 16));

  // Kropki stron w prawym górnym rogu (x = 200..232)
  for (uint8_t i = 0; i < pcmon::kPageCount; ++i) {
    const int cx = W - 40 + i * 8;
    if (i == page) g.fillCircle(cx, 8, 3, kTeal);
    else g.drawCircle(cx, 8, 2, kMute);
  }

  // Zawsze pokazuj liczbę nieprzeczytanych maili na górnym pasku (nawet 0)
  int rightCursor = W - 47;  // x = 193
  if (t.mail >= 0) {
    String mc = String(t.mail);
    const uint16_t mCol = t.mail > 0 ? kAmber : kMute;
    textRight(rightCursor, 5, 1, mCol, mc);
    const int envX = rightCursor - static_cast<int>(mc.length()) * 6 - 12;
    drawEnvelope(envX, 5, 10, 7, mCol);
    if (!pcmon::mailAlertEnabled()) {
      // Czerwona przekreślona kreska = DND
      g.drawLine(envX - 1, 12, envX + 10, 4, kRed);
    }
    rightCursor = envX - 6;
  }

  // Zegar w nagłówku (gdy jest miejsce i to nie ekran Zegara ani Poczty)
  if (page != 3 && page != 4 && t.timeStr[0] && rightCursor >= 145) {
    String hhmm = String(t.timeStr);
    if (hhmm.length() >= 5) hhmm = hhmm.substring(0, 5);
    textRight(rightCursor, 5, 1, kMute, hhmm);
  }
}

// --- Widok 0: KOKPIT (CPU, GPU, RAM + pasek sieci/wentylatora) --------------

void drawPageCockpit(const pcmon::Telemetry& t) {
  drawHeader(t.host[0] ? t.host : "PC MONITOR", t, 0, true);
  char buf[32];

  // CPU (y = 22..50)
  const uint16_t cpuCol = loadColor(t.cpu, kTeal);
  text(4, 23, 2, kTeal, "CPU");
  if (t.cpu >= 0) snprintf(buf, sizeof(buf), "%3d%%", t.cpu);
  else snprintf(buf, sizeof(buf), " --");
  text(46, 23, 2, kFg, buf);
  if (t.cpuTemp >= 0) {
    snprintf(buf, sizeof(buf), "%dC", t.cpuTemp);
    textRight(W - 4, 23, 2, tempColor(t.cpuTemp), buf);
  } else if (t.cpuClk > 0) {
    snprintf(buf, sizeof(buf), "%.1fG", t.cpuClk / 1000.0f);
    textRight(W - 4, 23, 2, kMute, buf);
  }
  if (t.cpuW >= 0) {
    snprintf(buf, sizeof(buf), "%dW", t.cpuW);
    text(110, 29, 1, kMute, buf);
  }
  drawBar(4, 42, W - 8, 6, t.cpu, cpuCol);

  // GPU (y = 53..81)
  const uint16_t gpuCol = loadColor(t.gpu, kAmber);
  text(4, 54, 2, kAmber, "GPU");
  if (t.gpu >= 0) snprintf(buf, sizeof(buf), "%3d%%", t.gpu);
  else snprintf(buf, sizeof(buf), " --");
  text(46, 54, 2, kFg, buf);
  if (t.gpuTemp >= 0) {
    snprintf(buf, sizeof(buf), "%dC", t.gpuTemp);
    textRight(W - 4, 54, 2, tempColor(t.gpuTemp), buf);
  }
  if (t.vramUsed >= 0 && t.vramTotal > 0) {
    snprintf(buf, sizeof(buf), "%.1f/%.0fG", t.vramUsed / 1024.0f, t.vramTotal / 1024.0f);
    text(104, 60, 1, kMute, buf);
  } else if (t.gpuW >= 0) {
    snprintf(buf, sizeof(buf), "%dW", t.gpuW);
    text(110, 60, 1, kMute, buf);
  }
  drawBar(4, 73, W - 8, 6, t.gpu, gpuCol);

  // RAM (y = 84..112)
  const uint16_t ramCol = loadColor(t.ram, kCyan);
  text(4, 85, 2, kCyan, "RAM");
  if (t.ram >= 0) snprintf(buf, sizeof(buf), "%3d%%", t.ram);
  else snprintf(buf, sizeof(buf), " --");
  text(46, 85, 2, kFg, buf);
  if (t.ramUsedGb >= 0 && t.ramTotalGb > 0) {
    snprintf(buf, sizeof(buf), "%.1f/%.0fG", t.ramUsedGb, t.ramTotalGb);
    textRight(W - 4, 91, 1, kFg, buf);
  }
  drawBar(4, 104, W - 8, 6, t.ram, ramCol);

  // Dolna belka: sieć + fan/bateria (y = 117..134)
  Adafruit_GFX& g = gfx();
  g.drawFastHLine(0, 115, W, kBorder);
  String net = "D:" + fmtRate(t.netDownMb) + " U:" + fmtRate(t.netUpMb);
  text(4, 121, 1, kCyan, net);

  if (t.bat >= 0) {
    snprintf(buf, sizeof(buf), "BAT %d%%%s", t.bat, t.charging ? "+" : "");
    textRight(W - 4, 121, 1, t.bat < 20 && !t.charging ? kRed : kGreen, buf);
  } else if (t.fanRpm > 0) {
    snprintf(buf, sizeof(buf), "FAN %d", t.fanRpm);
    textRight(W - 4, 121, 1, kMute, buf);
  } else if (t.diskFreeGb >= 0) {
    snprintf(buf, sizeof(buf), "FREE %ldG", static_cast<long>(t.diskFreeGb));
    textRight(W - 4, 121, 1, kMute, buf);
  }
}

// --- Widok 1: WYKRESY NA ŻYWO (60 s historii CPU + GPU) ---------------------

void drawSparkline(int x, int y, int w, int h, const uint8_t* ring, size_t count, size_t head,
                   uint16_t lineCol, uint16_t fillCol) {
  Adafruit_GFX& g = gfx();
  g.fillRoundRect(x, y, w, h, 3, kCard);
  g.drawRoundRect(x, y, w, h, 3, kBorder);
  // Linia 50%
  for (int gx = x + 4; gx < x + w - 4; gx += 6) {
    g.drawFastHLine(gx, y + h / 2, 3, kBorder);
  }
  if (count < 2) return;

  const int innerW = w - 4;
  const int innerH = h - 4;
  const int baseY = y + h - 2;
  const size_t start = (head + pcmon::kHistoryLen - count) % pcmon::kHistoryLen;

  int prevX = -1, prevY = -1;
  for (size_t i = 0; i < count; ++i) {
    const uint8_t val = ring[(start + i) % pcmon::kHistoryLen];
    const int px = x + 2 + static_cast<int>(i * (innerW - 1) / (pcmon::kHistoryLen - 1));
    const int py = baseY - (val * (innerH - 1) / 100);
    g.drawFastVLine(px, py, baseY - py, fillCol);
    if (prevX >= 0) g.drawLine(prevX, prevY, px, py, lineCol);
    prevX = px;
    prevY = py;
  }
}

void drawPageGraphs(const pcmon::Telemetry& t, const pcmon::History& hist) {
  drawHeader("WYKRESY (60s)", t, 1, true);
  char buf[24];

  // Górny wykres: CPU (y = 21..74)
  drawSparkline(4, 21, 158, 52, hist.cpu, hist.count, hist.head, kTeal, rgb(18, 62, 54));
  text(168, 22, 1, kTeal, "CPU");
  if (t.cpu >= 0) snprintf(buf, sizeof(buf), "%d%%", t.cpu);
  else snprintf(buf, sizeof(buf), "--");
  text(168, 33, 2, kFg, buf);
  if (t.cpuTemp >= 0) {
    snprintf(buf, sizeof(buf), "%dC", t.cpuTemp);
    text(168, 54, 2, tempColor(t.cpuTemp), buf);
  }

  // Dolny wykres: GPU (y = 78..131)
  drawSparkline(4, 78, 158, 52, hist.gpu, hist.count, hist.head, kAmber, rgb(70, 46, 16));
  text(168, 79, 1, kAmber, "GPU");
  if (t.gpu >= 0) snprintf(buf, sizeof(buf), "%d%%", t.gpu);
  else snprintf(buf, sizeof(buf), "--");
  text(168, 90, 2, kFg, buf);
  if (t.gpuTemp >= 0) {
    snprintf(buf, sizeof(buf), "%dC", t.gpuTemp);
    text(168, 111, 2, tempColor(t.gpuTemp), buf);
  }
}

// --- Widok 2: TEMPERATURY, MOC, SIEĆ, DYSK ----------------------------------

void drawTempTile(int x, int y, int w, int h, const char* label, int16_t temp, int16_t watts) {
  Adafruit_GFX& g = gfx();
  const uint16_t col = tempColor(temp);
  g.fillRoundRect(x, y, w, h, 4, kCard);
  g.drawRoundRect(x, y, w, h, 4, temp >= 75 ? col : kBorder);
  text(x + 5, y + 4, 1, kMute, label);
  char buf[16];
  if (temp >= 0) snprintf(buf, sizeof(buf), "%dC", temp);
  else snprintf(buf, sizeof(buf), "--");
  text(x + 5, y + 16, 2, col, buf);
  if (watts >= 0) {
    snprintf(buf, sizeof(buf), "%dW", watts);
    text(x + 5, y + 36, 1, kFg, buf);
  }
}

void drawPageThermals(const pcmon::Telemetry& t) {
  drawHeader("TEMP & IO", t, 2, true);
  char buf[32];

  // 3 kafelki temperatur: CPU, GPU, SSD (y = 22..70)
  drawTempTile(4, 22, 74, 48, "CPU", t.cpuTemp, t.cpuW);
  drawTempTile(83, 22, 74, 48, "GPU", t.gpuTemp, t.gpuW);
  drawTempTile(162, 22, 74, 48, "SSD", t.diskTemp, -1);
  if (t.fanRpm > 0) {
    snprintf(buf, sizeof(buf), "%d RPM", t.fanRpm);
    text(167, 58, 1, kCyan, buf);
  }

  // Sieć (y = 77..102)
  text(4, 77, 1, kMute, "SIEC");
  text(40, 77, 1, kCyan, "DOWN " + fmtRate(t.netDownMb));
  text(134, 77, 1, kViolet, "UP " + fmtRate(t.netUpMb));
  // Paski sieci (skala do 50 MB/s down, 20 MB/s up)
  const int16_t dPct = t.netDownMb > 0 ? static_cast<int16_t>(std::min<float>(100.0f, t.netDownMb * 2.0f)) : 0;
  const int16_t uPct = t.netUpMb > 0 ? static_cast<int16_t>(std::min<float>(100.0f, t.netUpMb * 5.0f)) : 0;
  drawBar(4, 88, 112, 6, dPct, kCyan);
  drawBar(124, 88, 112, 6, uPct, kViolet);

  // Dysk (y = 102..130)
  text(4, 103, 1, kMute, "DYSK");
  if (t.disk >= 0) {
    snprintf(buf, sizeof(buf), "%d%%", t.disk);
    text(40, 103, 1, kFg, buf);
  }
  if (t.diskFreeGb >= 0) {
    snprintf(buf, sizeof(buf), "wolne: %ld GB", static_cast<long>(t.diskFreeGb));
    textRight(W - 4, 103, 1, kGreen, buf);
  }
  drawBar(4, 115, W - 8, 8, t.disk, loadColor(t.disk, kGreen));
}

// --- Widok 3: ZEGAR, NOW PLAYING / WIADOMOŚĆ + PASEK STATUSU ----------------

void drawPageDesk(const pcmon::Telemetry& t) {
  drawHeader(t.dateStr[0] ? t.dateStr : "DESK", t, 3, true);
  Adafruit_GFX& g = gfx();

  // Zegar HH:MM:SS + opcjonalny kafelek poczty Thunderbird (NTFNTF)
  String clk = t.timeStr[0] ? String(t.timeStr) : String("--:--");
  if (t.mail >= 0) {
    // Zegar po lewej (y = 24..56)
    if (clk.length() <= 5) {
      text(10, 26, 3, kFg, clk);
    } else {
      text(6, 26, 3, kFg, clk.substring(0, 5));
      text(100, 34, 2, kTeal, clk.substring(5));
    }
    // Kafelek poczty po prawej (x = 148..236, y = 21..58)
    const int mx = 148, my = 21, mw = 88, mh = 37;
    const bool alertOn = pcmon::mailAlertEnabled();
    const uint16_t mCol = t.mail > 1 ? kAmber : (t.mail == 1 ? kCyan : kMute);
    g.fillRoundRect(mx, my, mw, mh, 5, t.mail > 0 ? rgb(28, 22, 12) : kCard);
    g.drawRoundRect(mx, my, mw, mh, 5, t.mail > 0 ? mCol : kBorder);
    drawEnvelope(mx + 7, my + 7, 14, 10, mCol);
    char mbuf[12];
    snprintf(mbuf, sizeof(mbuf), "%d", t.mail);
    text(mx + 27, my + 5, 2, t.mail > 0 ? kFg : kMute, mbuf);
    text(mx + 7, my + 24, 1, alertOn ? kMute : kRed, alertOn ? "THUNDERBIRD" : "TRYB GRY");
  } else if (clk.length() <= 5) {
    text((W - static_cast<int>(clk.length()) * 24) / 2, 24, 4, kFg, clk);
  } else {
    // HH:MM duże (size 3) + :SS mniejsze, wyśrodkowane
    text(55, 26, 3, kFg, clk.substring(0, 5));
    text(149, 34, 2, kTeal, clk.substring(5));
  }

  // Karta Now Playing / Wiadomość / Aktywne okno (y = 66..110)
  g.fillRoundRect(4, 64, W - 8, 44, 4, kCard);
  g.drawRoundRect(4, 64, W - 8, 44, 4, kBorder);

  if (t.msg[0]) {
    text(10, 69, 1, kAmber, "INFO");
    String m = String(t.msg);
    text(10, 82, 1, kFg, fit(m, 36));
    if (m.length() > 36) text(10, 94, 1, kMute, fit(m.substring(36), 36));
  } else if (t.media[0]) {
    text(10, 69, 1, kViolet, "NOW PLAYING");
    String m = String(t.media);
    // Podziel na Artysta - Tytuł jeśli jest " - "
    const int sep = m.indexOf(" - ");
    if (sep > 0) {
      text(10, 81, 1, kFg, fit(m.substring(sep + 3), 36));
      text(10, 94, 1, kMute, fit(m.substring(0, sep), 36));
    } else {
      text(10, 83, 1, kFg, fit(m, 36));
    }
  } else if (t.app[0]) {
    text(10, 69, 1, kCyan, "OKNO");
    text(10, 84, 2, kFg, fit(String(t.app), 18));
  } else {
    text(10, 69, 1, kMute, "PODSUMOWANIE");
    char buf[40];
    snprintf(buf, sizeof(buf), "CPU %dW  GPU %dW  FAN %d",
             t.cpuW >= 0 ? t.cpuW : 0, t.gpuW >= 0 ? t.gpuW : 0, t.fanRpm > 0 ? t.fanRpm : 0);
    text(10, 86, 1, kFg, buf);
  }

  // Kompaktowy pasek vitals na dole (y = 116..134)
  char vbuf[48];
  snprintf(vbuf, sizeof(vbuf), "CPU %d%% %dC   GPU %d%% %dC   RAM %d%%",
           t.cpu >= 0 ? t.cpu : 0, t.cpuTemp >= 0 ? t.cpuTemp : 0,
           t.gpu >= 0 ? t.gpu : 0, t.gpuTemp >= 0 ? t.gpuTemp : 0,
           t.ram >= 0 ? t.ram : 0);
  text(4, 119, 1, kMute, fit(vbuf, 39));
}

// --- Widok 4: LISTA NIEPRZECZYTANYCH MAILI (Thunderbird / NTFNTF) -----------

void drawPageMail(const pcmon::Telemetry& t) {
  char hdr[28];
  if (t.mail > t.mailItemCount && t.mailItemCount > 0) {
    snprintf(hdr, sizeof(hdr), "POCZTA (%d) +%d", t.mail, t.mail - t.mailItemCount);
  } else if (t.mail >= 0) {
    snprintf(hdr, sizeof(hdr), "POCZTA (%d)", t.mail);
  } else {
    snprintf(hdr, sizeof(hdr), "POCZTA");
  }
  drawHeader(hdr, t, 4, true);
  Adafruit_GFX& g = gfx();

  // Ikona + etykieta DND w nagłówku, gdy powiadomienia są wyciszone
  if (!pcmon::mailAlertEnabled()) {
    g.fillRoundRect(112, 2, 44, 13, 3, rgb(65, 18, 18));
    g.drawRoundRect(112, 2, 44, 13, 3, kRed);
    g.fillCircle(120, 8, 4, kRed);
    g.drawFastHLine(118, 8, 5, kFg);
    text(128, 5, 1, kFg, "DND");
  }

  if (t.mail < 0) {
    text(14, 52, 2, kMute, "Brak poczty");
    text(14, 78, 1, kMute, "Sprawdz Thunderbird / NTFNTF");
    return;
  }

  if (t.mail == 0) {
    drawEnvelope(104, 42, 32, 22, kGreen);
    text(46, 74, 1, kGreen, "Wszystko przeczytane!");
    text(58, 90, 1, kMute, "0 nowych wiadomosci");
    return;
  }

  if (t.mailItemCount == 0) {
    drawEnvelope(104, 38, 32, 22, kAmber);
    char buf[32];
    snprintf(buf, sizeof(buf), "Nieprzeczytane: %d", t.mail);
    text(20, 72, 2, kFg, buf);
    text(20, 96, 1, kMute, "Brak listy tematow z .msf");
    return;
  }

  for (uint8_t i = 0; i < t.mailItemCount && i < pcmon::kMaxMailItems; ++i) {
    const int y = 21 + i * 28;
    const uint16_t acc = (i == 0) ? kAmber : kCyan;
    g.fillRect(4, y + 2, 2, 21, acc);
    const String from = t.mailItems[i].from[0] ? String(t.mailItems[i].from) : String("(bez nadawcy)");
    const String subj = t.mailItems[i].subj[0] ? String(t.mailItems[i].subj) : String("(brak tematu)");
    text(10, y + 2, 1, acc, fit(from, 37));
    text(10, y + 13, 1, kFg, fit(subj, 37));
    if (i + 1 < t.mailItemCount) {
      g.drawFastHLine(10, y + 26, W - 14, kBorder);
    }
  }
}

void drawMonitorOffline(const pcmon::Telemetry& t, uint8_t page) {
  drawHeader("MONITOR PC", t, page, false);
  text(8, 28, 2, kAmber, "Czekam na PC...");
  text(8, 54, 1, kFg, "Uruchom pc_agent/kbemu_monitor.py");
  text(8, 68, 1, kMute, "Transport: USB COM lub HTTP POST");
  String ip = wifimgr::staConnected() ? wifimgr::staIp() : wifimgr::apIp();
  text(8, 86, 2, kCyan, ip);
  text(8, 118, 1, kMute, "BOOT 1s = powrot do KB-Emu");
}

void drawMonitor() {
  const pcmon::Telemetry t = pcmon::snapshot();
  const uint8_t pg = pcmon::page();
  gfx().fillScreen(kBg);

  if (!pcmon::online()) {
    drawMonitorOffline(t, pg);
    push();
    return;
  }

  switch (pg) {
    case 0: drawPageCockpit(t); break;
    case 1: drawPageGraphs(t, pcmon::history()); break;
    case 2: drawPageThermals(t); break;
    case 3: drawPageDesk(t); break;
    default: drawPageMail(t); break;
  }
  push();
}

// --- Widok KB-Emu (oryginalny) ----------------------------------------------

void drawKbEmu(const typer::Status& st) {
  const bool usb = usbhid::ready();
  Adafruit_GFX& g = gfx();
  g.fillScreen(kBg);

  // Linia 1: duży stan
  char big[24];
  uint16_t bigColor = kGreen;
  switch (st.state) {
    case typer::State::Idle:
      snprintf(big, sizeof(big), "%s", usb ? "GOTOWY" : "BRAK USB");
      bigColor = usb ? kGreen : kRed;
      break;
    case typer::State::Countdown:
      snprintf(big, sizeof(big), "START %.1fs", st.countdownMs / 1000.0);
      bigColor = kAmber;
      break;
    case typer::State::Typing:
      snprintf(big, sizeof(big), "PISZE %u%%", typer::progressPercent(st));
      bigColor = kTeal;
      break;
    case typer::State::Paused:
      snprintf(big, sizeof(big), "PAUZA %u%%", typer::progressPercent(st));
      bigColor = kAmber;
      break;
  }
  text(4, 4, 3, bigColor, big);

  // Pasek postępu
  g.fillRect(4, 34, W - 8, 8, kBarBg);
  if (st.state != typer::State::Idle && st.total) {
    g.fillRect(4, 34, (W - 8) * typer::progressPercent(st) / 100, 8, bigColor);
  }

  // Linie 2–3: źródło i liczby albo podpowiedź
  if (st.state == typer::State::Idle) {
    const appsettings::ButtonFile bf = appsettings::buttonFile();
    text(4, 50, 2, kFg, fit("BOOT: " + (bf.name.isEmpty() ? String("test") : bf.name), kCharsSize2));
    String info = storage::available(storage::Vol::Usb) ? "USB-dysk" : "";
    if (storage::available(storage::Vol::Sd)) info += info.isEmpty() ? "SD" : " SD";
    if (usbhid::capsLock()) info += " CAPS";
    text(4, 70, 2, kMute, info);
  } else {
    text(4, 50, 2, kFg, fit(st.source, kCharsSize2));
    String nums = fmtBytes(st.position) + "/" + fmtBytes(st.total);
    if (st.timeLeftMs) nums += " " + fmtTime(st.timeLeftMs);
    else if (st.passes != 1) nums += " #" + String(st.pass) + "/" + (st.passes ? String(st.passes) : String("oo"));
    if (st.skipped) nums += " !" + String(st.skipped);
    if (st.state == typer::State::Countdown) nums = "kliknij w okno!";
    text(4, 70, 2, kMute, nums);
  }

  // Linie 4–5: WiFi
  if (wifimgr::staConnected()) {
    text(4, 96, 2, kCyan, fit(wifimgr::staSsid(), kCharsSize2));
    text(4, 116, 2, kCyan, wifimgr::staIp());
  } else {
    text(4, 96, 2, kCyan, fit(wifimgr::apSsid(), kCharsSize2));
    text(4, 116, 2, kCyan, wifimgr::apIp());
  }

  push();
}

void draw() {
  const typer::Status st = typer::status();
  if (st.state == typer::State::Idle) {
    const pcmon::MailAlertView alert = pcmon::activeMailAlert();
    if (alert.active) {
      drawFullMailAlert(alert);
      return;
    }
    if (pcmon::shouldShowMonitor()) {
      drawMonitor();
      return;
    }
  }
  drawKbEmu(st);
}

}  // namespace

void begin(bool flipped) {
  pinMode(pins::LCD_BL, OUTPUT);
  digitalWrite(pins::LCD_BL, HIGH);

  SPI.begin(pins::LCD_SCLK, -1, pins::LCD_MOSI, pins::LCD_CS);
  g_tft = new Adafruit_ST7789(&SPI, pins::LCD_CS, pins::LCD_DC, pins::LCD_RST);
  g_tft->init(H, W);  // panel 135x240 (offsety 1,14" ustawia biblioteka)
  g_tft->setSPISpeed(40000000);
  g_tft->setRotation(rotationFor(flipped));

  g_canvas = new (std::nothrow) GFXcanvas16(W, H);
  if (g_canvas && !g_canvas->getBuffer()) {
    delete g_canvas;
    g_canvas = nullptr;
  }
  if (!g_canvas) LOG("LCD: brak RAM na bufor – rysuję bezpośrednio");

  gfx().fillScreen(kBg);
  text(4, 40, 3, kTeal, "KB-Emu");
  text(4, 80, 2, kMute, "start...");
  push();
}

void setFlipped(bool flipped) { g_wantRotation = rotationFor(flipped); }

void forceRedraw() { g_dirty = true; }

void loop() {
  if (!g_tft) return;
  const int rot = g_wantRotation.exchange(-1);
  if (rot >= 0) {
    g_tft->setRotation(rot);
    g_lastDraw = 0;
  }
  const bool dirty = g_dirty.exchange(false);
  const bool active = typer::status().state != typer::State::Idle;
  const bool alertActive = !active && pcmon::activeMailAlert().active;
  const bool mon = !active && pcmon::shouldShowMonitor();
  const uint32_t interval = (active || alertActive) ? 200 : (mon ? 500 : 1000);
  if (!dirty && millis() - g_lastDraw < interval) return;
  g_lastDraw = millis();
  draw();
}

}  // namespace display
