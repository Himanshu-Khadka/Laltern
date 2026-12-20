// The board's four buttons: up, centre (press), down and BOOT.
#pragma once
#include <stdint.h>

enum Button : uint8_t { BTN_UP, BTN_PRESS, BTN_DOWN, BTN_BOOT, BTN_COUNT };
enum Press : uint8_t { PRESS_NONE, PRESS_START, PRESS_SHORT, PRESS_LONG, PRESS_REPEAT };

struct InputEvent {
  Button button;
  Press press;
};

void inputBegin();
// Call often. PRESS_START comes the moment a button goes down. Short presses
// are reported on release, long presses as soon as the hold time is reached,
// then repeats while still held.
InputEvent inputPoll();
bool inputAnyDown();
// Wait until every button is up (before sleeping).
void inputWaitRelease();
