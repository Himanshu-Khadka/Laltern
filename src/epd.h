// E-paper panel driver for the 3.97" 800x480 panel on the Waveshare
// ESP32-S3-ePaper-3.97. Command sequences follow Waveshare's reference
// driver (see THIRD_PARTY.md).
#pragma once
#include <stdint.h>

void epdBegin();
// Full refresh: clears ghosting, takes a few seconds and flashes.
void epdFull(const uint8_t* frame);
// Partial refresh of the area that differs between `shown` and `frame`.
// Returns false when nothing changed.
bool epdPartial(const uint8_t* shown, const uint8_t* frame);
// Put the panel controller into deep sleep (the image stays on screen).
void epdSleep();
// Before the chip enters deep sleep: hold the panel control lines steady.
void epdHoldPins();
