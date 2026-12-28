#include "power.h"
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include <driver/gpio.h>
#define XPOWERS_CHIP_AXP2101
#include <XPowersLib.h>
#include "board.h"
#include "epd.h"
#include "library.h"

static XPowersPMU pmu;
static bool pmuOk = false;
static const gpio_num_t kWakePins[] = {(gpio_num_t)PIN_BTN_UP, (gpio_num_t)PIN_BTN_PRESS, (gpio_num_t)PIN_BTN_DOWN};

void powerBegin() {
  pmuOk = pmu.begin(Wire, PMU_ADDR, PIN_I2C_SDA, PIN_I2C_SCL);
  if (!pmuOk) {
    Serial.println("[power] power chip not found; battery level unknown");
    return;
  }
  // Same charging setup as Waveshare's examples for this board.
  pmu.setVbusVoltageLimit(XPOWERS_AXP2101_VBUS_VOL_LIM_4V36);
  pmu.setVbusCurrentLimit(XPOWERS_AXP2101_VBUS_CUR_LIM_1500MA);
  pmu.setSysPowerDownVoltage(2600);
  pmu.setPowerKeyPressOffTime(XPOWERS_POWEROFF_4S);
  pmu.setPowerKeyPressOnTime(XPOWERS_POWERON_1S);
  pmu.enableBattDetection();
  pmu.enableVbusVoltageMeasure();
  pmu.enableBattVoltageMeasure();
  pmu.enableSystemVoltageMeasure();
  pmu.setChargingLedMode(XPOWERS_CHG_LED_OFF);
  pmu.setPrechargeCurr(XPOWERS_AXP2101_PRECHARGE_50MA);
  pmu.setChargerConstantCurr(XPOWERS_AXP2101_CHG_CUR_200MA);
  pmu.setChargerTerminationCurr(XPOWERS_AXP2101_CHG_ITERM_25MA);
  pmu.setChargeTargetVoltage(XPOWERS_AXP2101_CHG_VOL_4V2);
  pmu.setLowBatWarnThreshold(10);
  pmu.setLowBatShutdownThreshold(5);
}

bool powerHasPmu() { return pmuOk; }

int batteryPercent() {
  if (!pmuOk || !pmu.isBatteryConnect()) return -1;
  int p = pmu.getBatteryPercent();
  return (p < 0 || p > 100) ? -1 : p;
}

bool onUsbPower() { return pmuOk && pmu.isVbusIn(); }
bool isCharging() { return pmuOk && pmu.isCharging(); }

void powerNap(uint32_t maxMs) {
  // Light sleep stops USB serial, so only nap when running on the battery.
  if (!pmuOk || onUsbPower() || maxMs < 50) {
    delay(maxMs < 20 ? maxMs : 20);
    return;
  }
  // Keep the buttons' pull-ups on while asleep so a press reads as low.
  for (gpio_num_t p : kWakePins) {
    gpio_sleep_sel_dis(p);
    gpio_wakeup_enable(p, GPIO_INTR_LOW_LEVEL);
  }
  gpio_sleep_sel_dis((gpio_num_t)PIN_BTN_BOOT);
  gpio_wakeup_enable((gpio_num_t)PIN_BTN_BOOT, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  esp_sleep_enable_timer_wakeup((uint64_t)maxMs * 1000ULL);
  esp_light_sleep_start();
  for (gpio_num_t p : kWakePins) gpio_wakeup_disable(p);
  gpio_wakeup_disable((gpio_num_t)PIN_BTN_BOOT);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
}

void powerDeepSleep(uint32_t wakeAfterSeconds) {
  WiFi.mode(WIFI_OFF);
  sdEnd();
  epdSleep();
  epdHoldPins();
  gpio_deep_sleep_hold_en();
  uint64_t mask = 0;
  for (gpio_num_t p : kWakePins) {
    rtc_gpio_init(p);
    rtc_gpio_set_direction(p, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_en(p);
    rtc_gpio_pulldown_dis(p);
    mask |= 1ULL << p;
  }
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
  esp_sleep_enable_ext1_wakeup(mask, ESP_EXT1_WAKEUP_ANY_LOW);
  if (wakeAfterSeconds) esp_sleep_enable_timer_wakeup((uint64_t)wakeAfterSeconds * 1000000ULL);
  Serial.flush();
  esp_deep_sleep_start();
}

void powerOff() {
  sdEnd();
  epdSleep();
  if (pmuOk) {
    pmu.shutdown();
    delay(2000);
  }
  // No power chip answered: fall back to deep sleep.
  powerDeepSleep();
}

bool wokeByButton() { return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1; }
bool wokeByDownButton() { return wokeByButton() && (esp_sleep_get_ext1_wakeup_status() & (1ULL << PIN_BTN_DOWN)); }
bool wokeByTimer() { return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER; }
