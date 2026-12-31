// Settings kept in the chip's flash (they survive a missing SD card).
#pragma once
#include <Arduino.h>

enum NewsSource { NEWS_OFF, NEWS_MAILBOX, NEWS_ADDRESS, NEWS_ASK, NEWS_INBOX };

struct Settings {
  int textSize = 1;       // 0..3
  int orientation = 1;    // 0 landscape, 1 portrait, 2 landscape flipped, 3 portrait flipped
  int refreshMode = 0;    // 0 partial (fast), 1 full every time
  int refreshEvery = 8;   // partial updates between full refreshes
  int sleepMinutes = 10;  // 0 = never
  String homeSsid, homePass;
  String apPass;          // password of EZREAD's own Wi-Fi
  String accessCode;      // asked for when used over the home network
  uint32_t seq = 0;       // reading order counter
  String lastKey;         // book open when EZREAD went to sleep

  String timeZone;            // like MST7MDT,M3.2.0,M11.1.0; the Wi-Fi page sends it
  bool autoUpdate = true;     // look for new versions once a day and install them asleep
  uint32_t updateCheckedAt = 0;

  int newsSource = NEWS_OFF;
  int newsMinute = 7 * 60;    // when to fetch it, minutes after midnight
  String newsBox;             // name of the private mailbox at ntfy.sh
  String newsUrl, newsUrlKey; // or an address of the owner's own
  String inboxUrl;            // or an online inbox (see inbox.h); empty = EZREAD's own
  String inboxId, inboxKey;   // this reader's name there, and the key only it knows
  String inboxSend;           // the key for programs that send news there
  String inboxMark;           // what was already picked up
  int askService = 0;         // or an AI, asked with the owner's own API key (see ask.h)
  String askKey, askModel, askWhat;
  String newsKey;             // lets apps send news straight to the reader
  bool newsListen = false;    // take news straight from apps while on the charger
  uint32_t newsAt = 0;        // when the last briefing came in
  uint32_t newsSeen = 0;      // mailbox: time of the newest message already fetched
  uint32_t newsPrint = 0;     // own address: fingerprint of the last text
  bool newsOnGlass = false;   // the sleep screen shows a briefing
};

extern Settings settings;
void settingsLoad();
void settingsSave();
// New random names and keys, so nobody who knew the old ones can send news.
void settingsNewMailbox();
void settingsNewKey();
void settingsNewInbox();
void settingsApplyTimeZone();
// Only random enough while Wi-Fi is on, or with bootloader_random_enable().
String randomString(const char* alphabet, int n);
