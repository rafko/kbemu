#pragma once
#include <stdint.h>

// ---------------------------------------------------------------------------
// Piny Waveshare ESP32-S3-GEEK
// Źródło: komponent espp/ws-s3-geek (rejestr Espressif, v1.4.4) – wiki Waveshare
// była niedostępna przy pisaniu. PRZED użyciem LCD/SD potwierdź ze schematem.
// ---------------------------------------------------------------------------
namespace pins {
constexpr int BTN_BOOT = 0;   // strapping pin S3, aktywny stanem niskim

// LCD ST7789, 240x135, SPI
constexpr int LCD_MOSI = 11;
constexpr int LCD_SCLK = 12;
constexpr int LCD_CS   = 10;
constexpr int LCD_DC   = 8;
constexpr int LCD_RST  = 9;
constexpr int LCD_BL   = 7;

// microSD, SDMMC 4-bit
constexpr int SD_CLK = 36;
constexpr int SD_CMD = 35;
constexpr int SD_D0  = 37;
constexpr int SD_D1  = 33;
constexpr int SD_D2  = 38;
constexpr int SD_D3  = 34;

// Złącze I2C (4-pin: 3V3, GND, GPIO16=SDA, GPIO17=SCL) – DS18B20 1-Wire na GPIO16
constexpr int DS18B20_DATA = 16;
}  // namespace pins

namespace cfg {
constexpr int LCD_WIDTH  = 240;
constexpr int LCD_HEIGHT = 135;
constexpr int LCD_ROTATION = 3;  // bazowa orientacja; "Obróć ekran o 180°" na stronie dodaje 2

// Deskryptory USB. Całe urządzenie (klawiatura + mysz + pendrive) ma jedną parę VID/PID,
// więc trzeba wybrać jedną. Działa tylko w env:prod – w env:dev core startuje USB przed
// setup() i zostaje domyślne 303A:1001. Nazwy bez USB_VID/USB_PID, bo to makra z pins_arduino.h.
struct UsbId { uint16_t vid, pid; };
constexpr UsbId USB_ID_KEYBOARD{0x3434, 0x0933};  // Keychron V3 Max
constexpr UsbId USB_ID_MOUSE{0x046D, 0xC08B};     // Logitech G502 HERO
constexpr UsbId USB_ID = USB_ID_KEYBOARD;
constexpr const char* USB_MANUFACTURER = "Keychron";
constexpr const char* USB_PRODUCT      = "Keychron V3 Max";

// Domyślne ustawienia pisania (w kroku 3 trafią do NVS i WWW)
constexpr uint16_t DEFAULT_CHAR_DELAY_MS  = 40;    // przerwa między znakami
constexpr uint16_t DEFAULT_JITTER_MS      = 20;    // losowo ± do przerwy
constexpr uint16_t DEFAULT_HOLD_MS        = 10;    // jak długo klawisz jest wciśnięty
constexpr uint16_t DEFAULT_ENTER_DELAY_MS = 120;   // min. przerwa po Enter (chroni 1. znak nowej linii)
constexpr uint32_t DEFAULT_START_DELAY_MS = 3000;  // odliczanie przed startem

constexpr uint32_t BUTTON_DEBOUNCE_MS     = 30;
constexpr uint32_t BUTTON_LONG_PRESS_MS   = 1000;  // długie = stop

// Zegar NTP (Polska: CET/CEST z automatyczną zmianą czasu lato/zima)
constexpr const char* NTP_TZ      = "CET-1CEST,M3.5.0,M10.5.0/3";
constexpr const char* NTP_SERVER1 = "pool.ntp.org";
constexpr const char* NTP_SERVER2 = "time.google.com";
constexpr const char* NTP_SERVER3 = "tempus1.gum.gov.pl";
}  // namespace cfg

#if KBEMU_DEBUG
#define LOG(fmt, ...) Serial.printf("[kbemu] " fmt "\n", ##__VA_ARGS__)
#else
#define LOG(...) do {} while (0)
#endif
