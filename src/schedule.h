// When EZREAD wakes by itself to fetch news and look for a new version.
// Nothing here touches the hardware, so it is tested on a computer.
#pragma once
#include <stdint.h>
#include <time.h>
#include <string>

// The clock starts at 1970 when the battery was empty; anything before 2026
// means the time is not known yet.
bool clockKnown(time_t now);
// Reads the Date line of a web server, "Mon, 28 Dec 2026 10:49:13 GMT". 0 = unreadable.
time_t parseHttpDate(const char* s);
// A time zone in the form the C library understands, like MST7MDT,M3.2.0,M11.1.0.
bool timeZoneOk(const std::string& tz);

std::string clockText(time_t t);                // 7:00 AM
std::string clockText(int minuteOfDay);
std::string dayText(time_t t, time_t now);      // Today, Yesterday or Mon, Dec 28

// The last and next moment the clock shows this minute of the day (0..1439).
time_t lastTimeAt(int minuteOfDay, time_t now);
time_t nextTimeAt(int minuteOfDay, time_t now);

struct WakePlan {
  bool wifi = false;        // a home network is saved
  bool news = false;        // news is switched on
  int newsMinute = 420;     // when to fetch it
  time_t newsAt = 0;        // when the newest briefing was fetched
  time_t newsTriedAt = 0;   // the last try, and how many tries since the last set time
  int newsTries = 0;
  bool updates = false;     // look for new versions by itself
  time_t updateCheckedAt = 0;
};

// Is it time? Early by up to two minutes counts, the sleep timer isn't exact.
bool newsDue(const WakePlan& p, time_t now);
bool updateDue(const WakePlan& p, time_t now);
// Call after a try that brought nothing.
void newsTried(WakePlan& p, time_t now);
// Seconds until the next wake. 0 = nothing to wake for.
uint32_t secondsToWake(const WakePlan& p, time_t now);
