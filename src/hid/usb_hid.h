#pragma once
// Composite USB HID: klawiatura + mysz. Jedyne miejsce, które woła USB.begin().
#include "USBHIDKeyboard.h"
#include "USBHIDMouse.h"

namespace usbhid {

void begin();

bool ready();     // zamontowane przez hosta i nie w uśpieniu
bool capsLock();  // stan diody Caps Lock zgłoszony przez hosta

USBHIDKeyboard& keyboard();
USBHIDMouse& mouse();

}  // namespace usbhid
