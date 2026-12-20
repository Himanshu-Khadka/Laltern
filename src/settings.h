// Settings kept in the chip's flash (they survive a missing SD card).
#pragma once
#include <Arduino.h>

struct Settings {
  int textSize = 1;       // 0..3
  int orientation = 1;    // 0 landscape, 1 portrait, 2 landscape flipped, 3 portrait flipped
  int refreshMode = 0;    // 0 partial (fast), 1 full every time
  int refreshEvery = 8;   // partial updates between full refreshes
  int sleepMinutes = 10;  // 0 = never
  String homeSsid, homePass;
  String apPass;          // password of Laltern's own Wi-Fi
  String accessCode;      // asked for when used over the home network
  uint32_t seq = 0;       // reading order counter
  String lastKey;         // book open when Laltern went to sleep
};

extern Settings settings;
void settingsLoad();
void settingsSave();
