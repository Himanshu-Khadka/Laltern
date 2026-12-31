#include "settings.h"
#include <Preferences.h>
#include <bootloader_random.h>
#include <esp_random.h>
#include "ask.h"

Settings settings;
static Preferences prefs;

String randomString(const char* alphabet, int n) {
  String s;
  const int len = strlen(alphabet);
  for (int i = 0; i < n; i++) s += alphabet[esp_random() % len];
  return s;
}

// 24 characters out of 31 are about 118 bits: nobody guesses these. Lower case
// only, because the mailbox name also has to work as a mail address.
static String secret() { return randomString("abcdefghjkmnpqrstuvwxyz23456789", 24); }
void settingsNewMailbox() { settings.newsBox = "ezread-" + secret(); }
void settingsNewKey() { settings.newsKey = secret(); }
void settingsNewInbox() {
  const char* a = "abcdefghjkmnpqrstuvwxyz23456789";
  settings.inboxId = randomString(a, 16);
  settings.inboxKey = randomString(a, 32);
  settings.inboxSend = randomString(a, 32);
  settings.inboxMark = "";
}

void settingsApplyTimeZone() {
  setenv("TZ", settings.timeZone.isEmpty() ? "UTC0" : settings.timeZone.c_str(), 1);
  tzset();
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
  settings.timeZone = prefs.getString("tz", "");
  settings.autoUpdate = prefs.getBool("autoupd", true);
  settings.updateCheckedAt = prefs.getUInt("updat", 0);
  settings.newsSource = prefs.getInt("nsrc", NEWS_OFF);
  settings.newsMinute = prefs.getInt("nmin", 7 * 60);
  settings.newsBox = prefs.getString("nbox", "");
  settings.newsUrl = prefs.getString("nurl", "");
  settings.newsUrlKey = prefs.getString("nurlkey", "");
  settings.askService = prefs.getInt("aserv", 0);
  settings.askKey = prefs.getString("akey", "");
  settings.askModel = prefs.getString("amodel", "");
  settings.askWhat = prefs.getString("awhat", "");
  settings.newsKey = prefs.getString("nkey", "");
  settings.newsListen = prefs.getBool("nlisten", false);
  settings.newsAt = prefs.getUInt("nat", 0);
  settings.newsSeen = prefs.getUInt("nseen", 0);
  settings.newsPrint = prefs.getUInt("nprint", 0);
  settings.newsOnGlass = prefs.getBool("nglass", false);
  settings.inboxUrl = prefs.getString("iurl", "");
  settings.inboxId = prefs.getString("iid", "");
  settings.inboxKey = prefs.getString("ikey", "");
  settings.inboxSend = prefs.getString("isend", "");
  settings.inboxMark = prefs.getString("imark", "");
  prefs.end();
  if (settings.textSize < 0 || settings.textSize > 3) settings.textSize = 1;
  if (settings.orientation < 0 || settings.orientation > 3) settings.orientation = 1;
  if (settings.refreshMode < 0 || settings.refreshMode > 1) settings.refreshMode = 0;
  if (settings.refreshEvery != 0 && (settings.refreshEvery < 2 || settings.refreshEvery > 50)) settings.refreshEvery = 8;
  if (settings.newsSource < NEWS_OFF || settings.newsSource > NEWS_INBOX) settings.newsSource = NEWS_OFF;
  if (settings.askService < 0 || settings.askService >= ASK_COUNT) settings.askService = 0;
  if (settings.newsMinute < 0 || settings.newsMinute > 1439) settings.newsMinute = 7 * 60;
  settingsApplyTimeZone();
  bool changed = migrate;
  // With Wi-Fi off the chip's random numbers need this extra noise source.
  const bool fresh = settings.newsBox.isEmpty() || settings.newsKey.isEmpty() || settings.inboxId.isEmpty() || settings.apPass.length() < 8;
  if (fresh) bootloader_random_enable();
  if (settings.newsBox.isEmpty()) { settingsNewMailbox(); changed = true; }
  if (settings.newsKey.isEmpty()) { settingsNewKey(); changed = true; }
  if (settings.inboxId.isEmpty()) { settingsNewInbox(); changed = true; }
  if (settings.apPass.length() < 8) {
    // No look-alike characters, so it is easy to type on a phone.
    settings.apPass = randomString("abcdefghjkmnpqrstuvwxyz23456789", 8);
    changed = true;
  }
  if (settings.accessCode.length() != 4) {
    settings.accessCode = randomString("0123456789", 4);
    changed = true;
  }
  if (fresh) bootloader_random_disable();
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
  prefs.putString("tz", settings.timeZone);
  prefs.putBool("autoupd", settings.autoUpdate);
  prefs.putUInt("updat", settings.updateCheckedAt);
  prefs.putInt("nsrc", settings.newsSource);
  prefs.putInt("nmin", settings.newsMinute);
  prefs.putString("nbox", settings.newsBox);
  prefs.putString("nurl", settings.newsUrl);
  prefs.putString("nurlkey", settings.newsUrlKey);
  prefs.putInt("aserv", settings.askService);
  prefs.putString("akey", settings.askKey);
  prefs.putString("amodel", settings.askModel);
  prefs.putString("awhat", settings.askWhat);
  prefs.putString("nkey", settings.newsKey);
  prefs.putBool("nlisten", settings.newsListen);
  prefs.putUInt("nat", settings.newsAt);
  prefs.putUInt("nseen", settings.newsSeen);
  prefs.putUInt("nprint", settings.newsPrint);
  prefs.putBool("nglass", settings.newsOnGlass);
  prefs.putString("iurl", settings.inboxUrl);
  prefs.putString("iid", settings.inboxId);
  prefs.putString("ikey", settings.inboxKey);
  prefs.putString("isend", settings.inboxSend);
  prefs.putString("imark", settings.inboxMark);
  prefs.end();
}
