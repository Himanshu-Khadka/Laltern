#include "schedule.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int kEarly = 120;                 // the sleep timer runs a little fast or slow
static const int kUpdateEvery = 20 * 3600;     // about once a day
static const int kUpdateMinute = 4 * 60;       // 4 AM when there is no news to combine it with
// An AI app can be late. Wait this long after each try that brought nothing.
static const int kRetryAfter[] = {15 * 60, 45 * 60, 2 * 3600};
static const int kNewsTries = 4;

bool clockKnown(time_t now) { return now > 1767225600; }  // Jan 1, 2026

static int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int era = y / 400;
  const int yoe = y - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + doe - 719468;
}

time_t parseHttpDate(const char* s) {
  static const char kMonths[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = "", zone[4] = "";
  int d, y, hh, mm, ss;
  if (!s || sscanf(s, "%*3s, %2d %3s %4d %2d:%2d:%2d %3s", &d, mon, &y, &hh, &mm, &ss, zone) != 7) return 0;
  const char* at = strlen(mon) == 3 ? strstr(kMonths, mon) : nullptr;
  if (!at || (at - kMonths) % 3 || strcmp(zone, "GMT")) return 0;
  if (y < 2026 || y > 2100 || d < 1 || d > 31 || hh > 23 || mm > 59 || ss > 60) return 0;
  return (time_t)(daysFromCivil(y, (at - kMonths) / 3 + 1, d) * 86400 + hh * 3600 + mm * 60 + ss);
}

bool timeZoneOk(const std::string& tz) {
  if (tz.size() < 4 || tz.size() > 60) return false;
  for (char c : tz)
    if (!isalnum((unsigned char)c) && !strchr("<>+-,./:", c)) return false;
  return isalpha((unsigned char)tz[0]) || tz[0] == '<';
}

std::string clockText(int m) {
  char b[16];
  const int h = m / 60 % 24;
  snprintf(b, sizeof b, "%d:%02d %s", h % 12 ? h % 12 : 12, m % 60, h < 12 ? "AM" : "PM");
  return b;
}

std::string clockText(time_t t) {
  struct tm tm;
  localtime_r(&t, &tm);
  return clockText(tm.tm_hour * 60 + tm.tm_min);
}

static time_t onDay(time_t now, int addDays, int minute) {
  struct tm tm;
  localtime_r(&now, &tm);
  tm.tm_mday += addDays;
  tm.tm_hour = minute / 60;
  tm.tm_min = minute % 60;
  tm.tm_sec = 0;
  tm.tm_isdst = -1;
  return mktime(&tm);
}

std::string dayText(time_t t, time_t now) {
  if (t >= onDay(now, 0, 0) && t < onDay(now, 1, 0)) return "Today";
  if (t >= onDay(now, -1, 0) && t < onDay(now, 0, 0)) return "Yesterday";
  struct tm tm;
  localtime_r(&t, &tm);
  char b[24];
  strftime(b, sizeof b, "%a, %b ", &tm);
  return b + std::to_string(tm.tm_mday);
}

time_t lastTimeAt(int minute, time_t now) {
  const time_t t = onDay(now, 0, minute);
  return t <= now ? t : onDay(now, -1, minute);
}

time_t nextTimeAt(int minute, time_t now) {
  const time_t t = onDay(now, 0, minute);
  return t > now ? t : onDay(now, 1, minute);
}

// A briefing that came up to half an hour before the set time counts for it,
// for example one the owner fetched by hand.
static bool newsOpen(const WakePlan& p, time_t now) {
  const time_t slot = lastTimeAt(p.newsMinute, now + kEarly);
  if (p.newsAt >= slot - 1800 && p.newsAt <= now + kEarly) return false;
  return !(p.newsTriedAt >= slot - kEarly && p.newsTries >= kNewsTries);
}

static time_t newsNextTry(const WakePlan& p, time_t now) {
  const time_t slot = lastTimeAt(p.newsMinute, now + kEarly);
  if (p.newsTries < 1 || p.newsTriedAt < slot - kEarly || p.newsTriedAt > now + kEarly) return now;
  return p.newsTriedAt + kRetryAfter[p.newsTries - 1];
}

bool newsDue(const WakePlan& p, time_t now) {
  if (!p.wifi || !p.news) return false;
  if (!clockKnown(now)) return true;  // fetching also tells the time
  return newsOpen(p, now) && newsNextTry(p, now) <= now + kEarly;
}

void newsTried(WakePlan& p, time_t now) {
  const time_t slot = lastTimeAt(p.newsMinute, now + kEarly);
  if (p.newsTriedAt < slot - kEarly || p.newsTriedAt > now + kEarly) p.newsTries = 0;
  p.newsTriedAt = now;
  p.newsTries++;
}

bool updateDue(const WakePlan& p, time_t now) {
  if (!p.wifi || !p.updates) return false;
  if (!clockKnown(now)) return true;
  return p.updateCheckedAt > now || now - p.updateCheckedAt >= kUpdateEvery;
}

uint32_t secondsToWake(const WakePlan& p, time_t now) {
  if (!p.wifi || (!p.news && !p.updates)) return 0;
  // No time yet: go online soon and learn it. Until then the clock counts from
  // the start, so away from the home Wi-Fi the waits get longer by themselves.
  if (!clockKnown(now)) return now < 3600 ? 3600 : now > 12 * 3600 ? 12 * 3600 : (uint32_t)now;
  time_t at;
  if (p.news) {
    at = newsOpen(p, now) ? newsNextTry(p, now) : nextTimeAt(p.newsMinute, now + kEarly);
  } else {
    // At 4 AM, but not twice within a day.
    const time_t from = p.updateCheckedAt > now ? now : p.updateCheckedAt + kUpdateEvery;
    at = nextTimeAt(kUpdateMinute, from > now ? from : now);
  }
  return at - now < 60 ? 60 : (uint32_t)(at - now);
}
