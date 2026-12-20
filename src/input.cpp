#include "input.h"
#include <Arduino.h>
#include "board.h"
#include <driver/rtc_io.h>
#include <driver/gpio.h>

static const uint8_t kPins[BTN_COUNT] = {PIN_BTN_UP, PIN_BTN_PRESS, PIN_BTN_DOWN, PIN_BTN_BOOT};
static const uint16_t kLongMs[BTN_COUNT] = {650, 700, 650, 1000};
static const uint16_t kRepeatMs = 300;
static const uint8_t kDebounceMs = 30;

struct State {
  bool down = false;      // debounced
  bool raw = false;
  uint32_t rawSince = 0;
  uint32_t downAt = 0;
  bool longSent = false;
  uint32_t lastRepeat = 0;
};
static State st[BTN_COUNT];

void inputBegin() {
  // After a wake from deep sleep the wake buttons are still RTC pins.
  for (int i = 0; i < BTN_COUNT; i++)
    if (rtc_gpio_is_valid_gpio((gpio_num_t)kPins[i])) rtc_gpio_deinit((gpio_num_t)kPins[i]);
  gpio_deep_sleep_hold_dis();
  for (int i = 0; i < BTN_COUNT; i++) {
    pinMode(kPins[i], INPUT_PULLUP);
    st[i] = State();
    // A button held at start-up (for example the one that woke us) must be
    // released before it counts, so it does not also act on the new screen.
    st[i].raw = st[i].down = digitalRead(kPins[i]) == LOW;
    st[i].longSent = st[i].down;
  }
}

bool inputAnyDown() {
  for (int i = 0; i < BTN_COUNT; i++)
    if (digitalRead(kPins[i]) == LOW) return true;
  return false;
}

void inputWaitRelease() {
  uint32_t t0 = millis();
  while (inputAnyDown() && millis() - t0 < 10000) delay(10);
  delay(40);
}

InputEvent inputPoll() {
  const uint32_t now = millis();
  for (int i = 0; i < BTN_COUNT; i++) {
    State& s = st[i];
    bool raw = digitalRead(kPins[i]) == LOW;
    if (raw != s.raw) { s.raw = raw; s.rawSince = now; }
    if (raw != s.down && now - s.rawSince >= kDebounceMs) {
      s.down = raw;
      if (raw) {
        s.downAt = now;
        s.longSent = false;
        return {(Button)i, PRESS_START};
      } else {
        bool wasLong = s.longSent;
        s.longSent = false;
        if (!wasLong) return {(Button)i, PRESS_SHORT};
      }
    }
    if (s.down) {
      if (!s.longSent && now - s.downAt >= kLongMs[i]) {
        s.longSent = true;
        s.lastRepeat = now;
        return {(Button)i, PRESS_LONG};
      }
      if (s.longSent && now - s.lastRepeat >= kRepeatMs && s.downAt != 0) {
        s.lastRepeat = now;
        return {(Button)i, PRESS_REPEAT};
      }
    }
  }
  return {BTN_UP, PRESS_NONE};
}
