#pragma once
// Ekran statusu ST7789 240x135: KB-Emu oraz 4-kartowy Monitor PC.

namespace display {

void begin(bool flipped);       // inicjalizacja + ekran startowy
void loop();                    // odświeżanie (sam ogranicza częstotliwość)
void setFlipped(bool flipped);  // obrót o 180° – bezpieczne z innego zadania
void forceRedraw();             // wymuś natychmiastowe przerysowanie – bezpieczne z innego zadania

}  // namespace display
