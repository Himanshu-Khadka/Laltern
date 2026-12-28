// Battery, charging and sleep.
#pragma once
#include <stdint.h>

void powerBegin();
bool powerHasPmu();
int batteryPercent();  // -1 when unknown
bool onUsbPower();
bool isCharging();
// Light sleep until a button is pressed or maxMs passes (battery only).
void powerNap(uint32_t maxMs);
// Deep sleep; a press on up, centre or down wakes EZREAD (it restarts), and so
// does the timer when wakeAfterSeconds is set.
void powerDeepSleep(uint32_t wakeAfterSeconds = 0);
// Switch the whole board off through the power chip (PWR button turns it on).
void powerOff();
// True when this start is a wake from deep sleep by a button.
bool wokeByButton();
bool wokeByDownButton();
// True when the sleep timer started EZREAD.
bool wokeByTimer();
