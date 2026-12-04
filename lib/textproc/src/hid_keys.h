#pragma once
// Kody klawiszy HID (USB HID Usage Tables, strona 0x07) i bity modyfikatorów.
// Nazwy w CamelCase, bo Arduino definiuje makra KEY_TAB, KEY_ESC itp.
#include <stdint.h>

namespace hk {

// Modyfikatory (bajt 0 raportu klawiatury)
constexpr uint8_t ModLCtrl  = 0x01;
constexpr uint8_t ModLShift = 0x02;
constexpr uint8_t ModLAlt   = 0x04;
constexpr uint8_t ModLGui   = 0x08;
constexpr uint8_t ModRCtrl  = 0x10;
constexpr uint8_t ModRShift = 0x20;
constexpr uint8_t ModRAlt   = 0x40;  // AltGr w układach z AltGr (np. Polski programisty)
constexpr uint8_t ModRGui   = 0x80;

// Klawisze
constexpr uint8_t A          = 0x04;  // ...Z = 0x1D
constexpr uint8_t Num1       = 0x1E;  // ...9 = 0x26
constexpr uint8_t Num0       = 0x27;
constexpr uint8_t Enter      = 0x28;
constexpr uint8_t Escape     = 0x29;
constexpr uint8_t Backspace  = 0x2A;
constexpr uint8_t Tab        = 0x2B;
constexpr uint8_t Space      = 0x2C;
constexpr uint8_t Minus      = 0x2D;
constexpr uint8_t Equal      = 0x2E;
constexpr uint8_t LBracket   = 0x2F;
constexpr uint8_t RBracket   = 0x30;
constexpr uint8_t Backslash  = 0x31;
constexpr uint8_t Semicolon  = 0x33;
constexpr uint8_t Apostrophe = 0x34;
constexpr uint8_t Grave      = 0x35;
constexpr uint8_t Comma      = 0x36;
constexpr uint8_t Period     = 0x37;
constexpr uint8_t Slash      = 0x38;
constexpr uint8_t CapsLock   = 0x39;

constexpr uint8_t letter(char c) { return static_cast<uint8_t>(A + (c - 'a')); }

}  // namespace hk
