#include "temp_sensor.h"

#include <Arduino.h>
#include <driver/gpio.h>

#include <cmath>
#include <mutex>

#include "config.h"

namespace tempsensor {
namespace {

constexpr uint32_t kPollIntervalMs = 5000;   // odczyt co 5 s
constexpr uint32_t kConvertWaitMs  = 800;    // max czas konwersji 12-bit DS18B20 = 750 ms
constexpr uint8_t kMaxConsecutiveErrors = 3; // po 3 błędach z rzędu oznacz odczyt jako nieaktualny

enum class State : uint8_t { Idle, Converting };

int g_pin = -1;
gpio_num_t g_gpio = GPIO_NUM_NC;
State g_state = State::Idle;
uint32_t g_lastPollMs = 0;
uint32_t g_convertStartMs = 0;
bool g_forcePoll = true;
uint8_t g_errCount = 0;
bool g_firstRead = true;

std::mutex g_mx;
Reading g_reading;

portMUX_TYPE g_owMux = portMUX_INITIALIZER_UNLOCKED;

// Pin jest skonfigurowany raz jako GPIO_MODE_INPUT_OUTPUT_OD + PULLUP, więc
// gpio_set_level / gpio_get_level przełączają linię w < 0,1 µs (bez wolnego pinMode()).
inline void lineLow() { gpio_set_level(g_gpio, 0); }
inline void lineRelease() { gpio_set_level(g_gpio, 1); }
inline bool lineRead() { return gpio_get_level(g_gpio) != 0; }

bool owReset(bool& stuckLow) {
  stuckLow = false;
  lineRelease();
  // Upewnij się, że linia jest wysoka (niezwarta do masy)
  uint8_t retries = 125;
  while (!lineRead()) {
    if (--retries == 0) {
      stuckLow = true;
      return false;
    }
    delayMicroseconds(2);
  }

  portENTER_CRITICAL(&g_owMux);
  lineLow();
  delayMicroseconds(480);
  lineRelease();
  delayMicroseconds(70);
  const bool present = !lineRead();
  portEXIT_CRITICAL(&g_owMux);

  delayMicroseconds(410);
  return present;
}

void owWriteBit(bool v) {
  portENTER_CRITICAL(&g_owMux);
  if (v) {
    lineLow();
    delayMicroseconds(5);
    lineRelease();
    delayMicroseconds(65);
  } else {
    lineLow();
    delayMicroseconds(60);
    lineRelease();
    delayMicroseconds(15);
  }
  portEXIT_CRITICAL(&g_owMux);
}

bool owReadBit() {
  portENTER_CRITICAL(&g_owMux);
  lineLow();
  delayMicroseconds(2);
  lineRelease();
  delayMicroseconds(11);
  const bool v = lineRead();
  portEXIT_CRITICAL(&g_owMux);
  delayMicroseconds(52);
  return v;
}

void owWriteByte(uint8_t b) {
  for (uint8_t i = 0; i < 8; ++i) {
    owWriteBit((b & 0x01) != 0);
    b >>= 1;
  }
}

uint8_t owReadByte() {
  uint8_t b = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    b >>= 1;
    if (owReadBit()) b |= 0x80;
  }
  return b;
}

uint8_t crc8(const uint8_t* data, size_t len) {
  uint8_t crc = 0;
  for (size_t i = 0; i < len; ++i) {
    uint8_t in = data[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      const uint8_t mix = (crc ^ in) & 0x01;
      crc >>= 1;
      if (mix) crc ^= 0x8C;
      in >>= 1;
    }
  }
  return crc;
}

void recordError(bool present, bool stuckLow) {
  if (g_errCount < 255) ++g_errCount;
  std::lock_guard<std::mutex> lk(g_mx);
  g_reading.present = present;
  g_reading.lineStuckLow = stuckLow;
  if (g_errCount >= kMaxConsecutiveErrors) {
    g_reading.valid = false;
  }
}

}  // namespace

void begin(int pin) {
  g_pin = pin;
  if (g_pin < 0) return;
  g_gpio = static_cast<gpio_num_t>(g_pin);

  gpio_config_t io = {};
  io.pin_bit_mask = 1ULL << g_pin;
  io.mode = GPIO_MODE_INPUT_OUTPUT_OD;
  io.pull_up_en = GPIO_PULLUP_ENABLE;
  io.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&io);
  lineRelease();

  // Sąsiedni pin SCL (GPIO17) z włączonym pull-upem: zmostkowanie SDA+SCL podwaja siłę pull-upu (~22 kΩ)
  // w sytuacji awaryjnej bez zewnętrznego rezystora.
  if (g_pin == 16) {
    pinMode(17, INPUT_PULLUP);
  }

  g_state = State::Idle;
  g_forcePoll = true;
  g_firstRead = true;
  g_errCount = 0;
  LOG("DS18B20: start na GPIO%d (open-drain + internal pull-up)", g_pin);
}

void requestNow() { g_forcePoll = true; }

void loop() {
  if (g_pin < 0) return;
  const uint32_t now = millis();

  if (g_state == State::Idle) {
    if (!g_forcePoll && (now - g_lastPollMs) < kPollIntervalMs) return;
    g_forcePoll = false;
    g_lastPollMs = now;

    bool stuckLow = false;
    if (!owReset(stuckLow)) {
      recordError(false, stuckLow);
      return;
    }
    owWriteByte(0xCC);  // Skip ROM (pojedynczy czujnik na magistrali)
    owWriteByte(0x44);  // Convert T
    g_convertStartMs = now;
    g_state = State::Converting;
    return;
  }

  // State::Converting – czekamy bez blokowania na wynik konwersji
  if ((now - g_convertStartMs) < kConvertWaitMs) return;
  g_state = State::Idle;

  bool stuckLow = false;
  if (!owReset(stuckLow)) {
    recordError(false, stuckLow);
    return;
  }
  owWriteByte(0xCC);  // Skip ROM
  owWriteByte(0xBE);  // Read Scratchpad

  uint8_t buf[9];
  for (uint8_t i = 0; i < 9; ++i) buf[i] = owReadByte();

  if (crc8(buf, 8) != buf[8]) {
    LOG("DS18B20: błąd CRC (%02X %02X ...)", buf[0], buf[1]);
    recordError(true, false);
    return;
  }

  const int16_t raw = static_cast<int16_t>((static_cast<uint16_t>(buf[1]) << 8) | buf[0]);
  // Wartość 85.0°C (0x0550) przy pierwszym odczycie po włączeniu zasilania oznacza brak konwersji
  if (g_firstRead && raw == 0x0550) {
    g_firstRead = false;
    g_forcePoll = true;
    return;
  }
  g_firstRead = false;

  const float c = static_cast<float>(raw) / 16.0f;
  if (!std::isfinite(c) || c < -55.0f || c > 125.0f) {
    recordError(true, false);
    return;
  }

  g_errCount = 0;
  std::lock_guard<std::mutex> lk(g_mx);
  g_reading.present = true;
  g_reading.valid = true;
  g_reading.lineStuckLow = false;
  g_reading.tempC = c;
  g_reading.lastOkMs = now;
}

Reading reading() {
  std::lock_guard<std::mutex> lk(g_mx);
  return g_reading;
}

}  // namespace tempsensor
