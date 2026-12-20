// Based on Waveshare's EPD_3in97 driver (MIT licence, see THIRD_PARTY.md).
#include "epd.h"
#include <Arduino.h>
#include <SPI.h>
#include <driver/gpio.h>
#include "board.h"

static SPIClass epdSpi(FSPI);
static const SPISettings kSpi(16000000, MSBFIRST, SPI_MODE0);
static bool asleep = true;

static void cmd(uint8_t c) {
  digitalWrite(PIN_EPD_DC, LOW);
  digitalWrite(PIN_EPD_CS, LOW);
  epdSpi.transfer(c);
  digitalWrite(PIN_EPD_CS, HIGH);
}

static void data(uint8_t d) {
  digitalWrite(PIN_EPD_DC, HIGH);
  digitalWrite(PIN_EPD_CS, LOW);
  epdSpi.transfer(d);
  digitalWrite(PIN_EPD_CS, HIGH);
}

static void dataBlock(const uint8_t* p, size_t n) {
  digitalWrite(PIN_EPD_DC, HIGH);
  digitalWrite(PIN_EPD_CS, LOW);
  // writeBytes copies through the FIFO, so PSRAM sources are fine.
  while (n) {
    size_t chunk = n > 4096 ? 4096 : n;
    epdSpi.writeBytes(p, chunk);
    p += chunk;
    n -= chunk;
  }
  digitalWrite(PIN_EPD_CS, HIGH);
}

static void waitBusy() {
  delay(20);
  uint32_t t0 = millis();
  while (digitalRead(PIN_EPD_BUSY) == HIGH) {  // high while the panel works
    if (millis() - t0 > 20000) {
      Serial.println("[epd] busy timeout");
      return;
    }
    delay(5);
  }
}

static void hwReset() {
  digitalWrite(PIN_EPD_RST, HIGH);
  delay(20);
  digitalWrite(PIN_EPD_RST, LOW);
  delay(2);
  digitalWrite(PIN_EPD_RST, HIGH);
  delay(20);
}

void epdBegin() {
  gpio_hold_dis((gpio_num_t)PIN_EPD_RST);
  gpio_hold_dis((gpio_num_t)PIN_EPD_CS);
  pinMode(PIN_EPD_CS, OUTPUT);
  pinMode(PIN_EPD_DC, OUTPUT);
  pinMode(PIN_EPD_RST, OUTPUT);
  pinMode(PIN_EPD_BUSY, INPUT);
  digitalWrite(PIN_EPD_CS, HIGH);
  digitalWrite(PIN_EPD_RST, HIGH);
  epdSpi.begin(PIN_EPD_SCK, -1, PIN_EPD_MOSI, -1);
  epdSpi.beginTransaction(kSpi);
  asleep = true;
}

// Full register set-up, the same for every update. Running it each time
// (rather than trusting what the controller kept) makes every update start
// from a known state.
static void initPanel(bool partial) {
  hwReset();
  waitBusy();
  cmd(0x12);  // software reset
  waitBusy();
  cmd(0x18); data(0x80);  // internal temperature sensor
  cmd(0x0C);  // booster soft start
  data(0xAE); data(0xC7); data(0xC3); data(0xC0); data(0x80);
  cmd(0x01);  // driver output control
  data((EPD_H - 1) % 256); data((EPD_H - 1) / 256); data(0x02);
  cmd(0x3C); data(partial ? 0x80 : 0x01);  // border: keep it during partial updates
  cmd(0x11); data(0x01);  // data entry mode
  cmd(0x44);  // RAM x window
  data(0x00); data(0x00); data((EPD_W - 1) % 256); data((EPD_W - 1) / 256);
  cmd(0x45);  // RAM y window
  data((EPD_H - 1) % 256); data((EPD_H - 1) / 256); data(0x00); data(0x00);
  waitBusy();
  asleep = false;
}

static void ramStart() {
  cmd(0x4E); data(0x00); data(0x00);
  cmd(0x4F); data(0x00); data(0x00);
}

void epdFull(const uint8_t* frame) {
  initPanel(false);
  ramStart();
  cmd(0x24);
  dataBlock(frame, EPD_BYTES);
  ramStart();
  cmd(0x26);
  dataBlock(frame, EPD_BYTES);
  cmd(0x22); data(0xF7);  // full update with the panel's normal waveform
  cmd(0x20);
  waitBusy();
}

// Partial update: the controller gets both the old image (what the glass
// shows now) and the new one for the whole screen, and only drives the
// pixels that differ, so there is no black flash. Sending whole frames
// (about 25 ms each) avoids any window arithmetic.
bool epdPartial(const uint8_t* shown, const uint8_t* frame) {
  if (memcmp(shown, frame, EPD_BYTES) == 0) return false;
  initPanel(true);
  ramStart();
  cmd(0x26);
  dataBlock(shown, EPD_BYTES);
  ramStart();
  cmd(0x24);
  dataBlock(frame, EPD_BYTES);
  cmd(0x22); data(0xFF);  // partial update waveform
  cmd(0x20);
  waitBusy();
  return true;
}

void epdSleep() {
  if (asleep) return;
  cmd(0x10); data(0x01);
  delay(50);
  asleep = true;
}

void epdHoldPins() {
  digitalWrite(PIN_EPD_CS, HIGH);
  digitalWrite(PIN_EPD_RST, HIGH);
  gpio_hold_en((gpio_num_t)PIN_EPD_CS);
  gpio_hold_en((gpio_num_t)PIN_EPD_RST);
}
