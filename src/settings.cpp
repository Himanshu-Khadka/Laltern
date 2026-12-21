#include "settings.h"
#include <Preferences.h>
#include <esp_random.h>

Settings settings;
static Preferences prefs;

static String randomString(const char* alphabet, int n) {
  String s;
  const int len = strlen(alphabet);
  for (int i = 0; i < n; i++) s += alphabet[esp_random() % len];
  return s;
}

void settingsLoad() {
  // Before the rename to EZREAD, settings were stored under "laltern". The
  // read-only open fails when nothing has been saved under the new name yet.
  const bool migrate = !prefs.begin("ezread", true) && prefs.begin("laltern", true);
  settings.textSize = prefs.getInt("size", 1);
  settings.orientation = prefs.getInt("orient", 1);
  settings.refreshMode = prefs.getInt("rmode", 0);
  settings.refreshEvery = prefs.getInt("refresh", 8);
  settings.sleepMinutes = prefs.getInt("sleep", 10);
  settings.homeSsid = prefs.getString("hssid", "");
  settings.homePass = prefs.getString("hpass", "");
  settings.apPass = prefs.getString("appass", "");
  settings.accessCode = prefs.getString("code", "");
  settings.seq = prefs.getUInt("seq", 0);
  settings.lastKey = prefs.getString("last", "");
  prefs.end();
  if (settings.textSize < 0 || settings.textSize > 3) settings.textSize = 1;
  if (settings.orientation < 0 || settings.orientation > 3) settings.orientation = 1;
  if (settings.refreshMode < 0 || settings.refreshMode > 1) settings.refreshMode = 0;
  if (settings.refreshEvery != 0 && (settings.refreshEvery < 2 || settings.refreshEvery > 50)) settings.refreshEvery = 8;
  bool changed = migrate;
  if (settings.apPass.length() < 8) {
    // No look-alike characters, so it is easy to type on a phone.
    settings.apPass = randomString("abcdefghjkmnpqrstuvwxyz23456789", 8);
    changed = true;
  }
  if (settings.accessCode.length() != 4) {
    settings.accessCode = randomString("0123456789", 4);
    changed = true;
  }
  if (changed) settingsSave();
}

void settingsSave() {
  prefs.begin("ezread", false);
  prefs.putInt("size", settings.textSize);
  prefs.putInt("orient", settings.orientation);
  prefs.putInt("rmode", settings.refreshMode);
  prefs.putInt("refresh", settings.refreshEvery);
  prefs.putInt("sleep", settings.sleepMinutes);
  prefs.putString("hssid", settings.homeSsid);
  prefs.putString("hpass", settings.homePass);
  prefs.putString("appass", settings.apPass);
  prefs.putString("code", settings.accessCode);
  prefs.putUInt("seq", settings.seq);
  prefs.putString("last", settings.lastKey);
  prefs.end();
}
