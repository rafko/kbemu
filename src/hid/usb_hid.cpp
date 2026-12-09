#include "usb_hid.h"

#include "USB.h"
#include "config.h"

#if ARDUINO_USB_MODE != 0
#error "Wymagany ARDUINO_USB_MODE=0 (USB-OTG / TinyUSB) - sprawdz platformio.ini"
#endif

namespace usbhid {
namespace {

USBHIDKeyboard g_keyboard;
USBHIDMouse g_mouse;
String g_manufacturer;
String g_product;

volatile bool g_mounted   = false;
volatile bool g_suspended = false;
volatile bool g_capsLock  = false;

void onUsbEvent(void*, esp_event_base_t base, int32_t id, void*) {
  if (base != ARDUINO_USB_EVENTS) return;
  switch (id) {
    case ARDUINO_USB_STARTED_EVENT: g_mounted = true; g_suspended = false; break;
    case ARDUINO_USB_STOPPED_EVENT: g_mounted = false; break;
    case ARDUINO_USB_SUSPEND_EVENT: g_suspended = true; break;
    case ARDUINO_USB_RESUME_EVENT:  g_suspended = false; break;
    default: break;
  }
}

void onKeyboardEvent(void*, esp_event_base_t base, int32_t id, void* data) {
  if (base != ARDUINO_USB_HID_KEYBOARD_EVENTS || id != ARDUINO_USB_HID_KEYBOARD_LED_EVENT) return;
  auto* leds = static_cast<arduino_usb_hid_keyboard_event_data_t*>(data);
  g_capsLock = leds->capslock;
}

}  // namespace

void begin(const DeviceIdentity& id) {
  // Klasy HID muszą się zarejestrować PRZED USB.begin().
  g_keyboard.begin();
  g_mouse.begin();
  g_keyboard.onEvent(ARDUINO_USB_HID_KEYBOARD_LED_EVENT, onKeyboardEvent);

  g_manufacturer = id.manufacturer;
  g_product = id.product;

  USB.onEvent(onUsbEvent);
  USB.VID(id.vid);
  USB.PID(id.pid);
  USB.manufacturerName(g_manufacturer.c_str());
  USB.productName(g_product.c_str());
  USB.begin();
}

bool ready() { return g_mounted && !g_suspended; }
bool capsLock() { return g_capsLock; }
USBHIDKeyboard& keyboard() { return g_keyboard; }
USBHIDMouse& mouse() { return g_mouse; }

}  // namespace usbhid
