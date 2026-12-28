// Host tests for the parts that need no hardware: versions, the wake
// schedule, and reading briefings.
//   test/host/logic.sh
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "briefing.h"
#include "release.h"
#include "schedule.h"

static int checks = 0, failed = 0;
#define CHECK(x) do { checks++; if (!(x)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)
#define SAME(a, b) do { checks++; std::string A = (a), B = (b); if (A != B) { failed++; printf("FAILED line %d: got \"%s\", wanted \"%s\"\n", __LINE__, A.c_str(), B.c_str()); } } while (0)

static void zone(const char* tz) { setenv("TZ", tz, 1); tzset(); }
static time_t local(int y, int mo, int d, int h, int mi) {
  struct tm t = {};
  t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_isdst = -1;
  return mktime(&t);
}

static void versions() {
  CHECK(versionCompare("1.3.10", "1.3.9") > 0);
  CHECK(versionCompare("1.3.9", "1.3.9") == 0);
  CHECK(versionCompare("1.10.0", "1.9.99") > 0);
  CHECK(versionCompare("2.0.0", "1.99.99") > 0);
  CHECK(versionCompare("1.2.0", "1.3.0") < 0);
  CHECK(versionCompare("junk", "1.3.0") < 0);
  CHECK(versionCompare("1.3", "1.3.0") < 0);
  CHECK(versionCompare("1.3.0x", "1.3.0") < 0);
  CHECK(versionCompare("99999999999.0.0", "1.3.0") < 0);

  const std::string sha(64, 'a');
  Release r;
  CHECK(releaseParse("{\"version\":\"1.3.7\",\"size\":1400000,\"sha256\":\"" + sha + "\"}", 6291456, r));
  SAME(r.version, "1.3.7");
  CHECK(r.size == 1400000);
  SAME(releaseAppUrl("me/repo", r), "https://github.com/me/repo/releases/download/v1.3.7/EZREAD-app.bin");
  SAME(releaseInfoUrl("me/repo"), "https://github.com/me/repo/releases/latest/download/version.json");
  Release keep = r;
  for (const char* bad : {"", "{", "[]", "null", "{\"version\":\"1.3.8\"}", "<html>Not found</html>"}) CHECK(!releaseParse(bad, 6291456, r));
  CHECK(!releaseParse("{\"version\":\"../../x\",\"size\":1400000,\"sha256\":\"" + sha + "\"}", 6291456, r));
  CHECK(!releaseParse("{\"version\":\"1.3.8\",\"size\":7000000,\"sha256\":\"" + sha + "\"}", 6291456, r));
  CHECK(!releaseParse("{\"version\":\"1.3.8\",\"size\":-5,\"sha256\":\"" + sha + "\"}", 6291456, r));
  CHECK(!releaseParse("{\"version\":\"1.3.8\",\"size\":1400000,\"sha256\":\"" + sha.substr(1) + "z\"}", 6291456, r));
  SAME(r.version, keep.version);

  UpdateState s;
  s.running = "1.3.6"; s.battery = 80;
  CHECK(updateByItself(r, s));
  s.battery = 39; CHECK(!updateByItself(r, s));
  s.usbPower = true; CHECK(updateByItself(r, s));
  s.usbPower = false; s.battery = -1; CHECK(updateByItself(r, s));
  s.tried = "1.3.7"; s.tries = 2; CHECK(updateByItself(r, s));
  s.tries = 3; CHECK(!updateByItself(r, s));     // gave up on this one
  r.version = "1.3.8"; CHECK(updateByItself(r, s));  // but a newer one gets its chance
  s.running = "1.3.8"; CHECK(!updateByItself(r, s));
  s.running = "1.4.0"; CHECK(!updateByItself(r, s));  // never backwards
}

static void times() {
  zone("MST7MDT,M3.2.0,M11.1.0");
  CHECK(parseHttpDate("Mon, 28 Dec 2026 10:49:13 GMT") == 1798454953);
  CHECK(parseHttpDate("Tue, 29 Feb 2028 00:00:00 GMT") == 1835395200);
  for (const char* bad : {"", "yesterday", "Mon, 28 Foo 2026 10:49:13 GMT", "Mon, 28 Dec 1999 10:49:13 GMT", "Mon, 28 Dec 2026 10:49:13 PST", "Mon, 28 anF 2026 10:49:13 GMT"})
    CHECK(parseHttpDate(bad) == 0);
  CHECK(parseHttpDate(nullptr) == 0);
  CHECK(timeZoneOk("MST7MDT,M3.2.0,M11.1.0"));
  CHECK(timeZoneOk("<+0545>-5:45"));
  CHECK(timeZoneOk("UTC0"));
  CHECK(!timeZoneOk("")); CHECK(!timeZoneOk("A\nB=1")); CHECK(!timeZoneOk("$(x)")); CHECK(!timeZoneOk(std::string(80, 'A')));
  SAME(clockText(420), "7:00 AM"); SAME(clockText(0), "12:00 AM"); SAME(clockText(12 * 60 + 5), "12:05 PM"); SAME(clockText(1439), "11:59 PM");

  const time_t now = local(2026, 12, 28, 10, 49);
  SAME(dayText(local(2026, 12, 28, 7, 0), now), "Today");
  SAME(dayText(local(2026, 12, 27, 23, 59), now), "Yesterday");
  SAME(dayText(local(2026, 12, 24, 7, 0), now), "Thu, Dec 24");
  CHECK(nextTimeAt(420, now) == local(2026, 12, 29, 7, 0));
  CHECK(lastTimeAt(420, now) == local(2026, 12, 28, 7, 0));
  // Clocks change on March 14, 2027: still 7 AM on the wall.
  CHECK(nextTimeAt(420, local(2027, 3, 13, 12, 0)) == local(2027, 3, 14, 7, 0));
  CHECK(nextTimeAt(420, local(2027, 3, 13, 12, 0)) - local(2027, 3, 13, 12, 0) == 18 * 3600);
}

static void waking() {
  zone("MST7MDT,M3.2.0,M11.1.0");
  WakePlan p;
  time_t now = local(2026, 12, 28, 22, 0);
  CHECK(secondsToWake(p, now) == 0);              // nothing on: sleep until a button
  p.updates = true;
  CHECK(secondsToWake(p, now) == 0);              // no Wi-Fi saved
  p.wifi = true;
  CHECK(secondsToWake(p, now) == 6 * 3600);       // 4 AM
  CHECK(updateDue(p, now));
  p.updateCheckedAt = now;
  CHECK(!updateDue(p, now));
  CHECK(secondsToWake(p, now) == 30 * 3600);      // not twice within a day
  CHECK(updateDue(p, local(2026, 12, 30, 4, 0)));
  p.updateCheckedAt = now + 99999;                // the clock went back
  CHECK(updateDue(p, now));
  CHECK(secondsToWake(p, now) == 6 * 3600);

  p.news = true;
  p.newsAt = local(2026, 12, 28, 7, 0);
  CHECK(!newsDue(p, now));
  CHECK(secondsToWake(p, now) == 9 * 3600);       // 7 AM
  now = local(2026, 12, 29, 6, 58);               // the sleep timer ran a bit fast
  CHECK(newsDue(p, now));
  newsTried(p, now);
  CHECK(!newsDue(p, now));
  CHECK(secondsToWake(p, now) == 15 * 60);
  now += 15 * 60; CHECK(newsDue(p, now)); newsTried(p, now); CHECK(secondsToWake(p, now) == 45 * 60);
  now += 45 * 60; CHECK(newsDue(p, now)); newsTried(p, now); CHECK(secondsToWake(p, now) == 2 * 3600);
  now += 2 * 3600; CHECK(newsDue(p, now)); newsTried(p, now);
  CHECK(!newsDue(p, now));                        // four tries, then tomorrow
  CHECK(now + secondsToWake(p, now) == local(2026, 12, 30, 7, 0));
  now = local(2026, 12, 30, 7, 0);
  CHECK(newsDue(p, now)); newsTried(p, now); CHECK(p.newsTries == 1);  // a new day starts over
  p.newsAt = now;
  CHECK(!newsDue(p, now));
  CHECK(secondsToWake(p, now) == 24 * 3600);
  // Woke far too early: nothing is lost, it wakes again at the set time.
  now = local(2026, 12, 31, 6, 40);
  CHECK(!newsDue(p, now));
  CHECK(secondsToWake(p, now) == 20 * 60);
  p.newsAt = local(2026, 12, 31, 4, 33);          // one sent at night doesn't stand in for the morning
  CHECK(newsDue(p, local(2026, 12, 31, 7, 0)));
  p.newsAt = local(2026, 12, 31, 6, 45);          // fetched by hand just before: that was it
  CHECK(!newsDue(p, local(2026, 12, 31, 7, 0)));
  // Asleep in a drawer for a week: fetches right away.
  CHECK(newsDue(p, local(2027, 1, 7, 15, 0)));
  CHECK(secondsToWake(p, local(2027, 1, 7, 15, 0)) == 60);
  // The time is not known after an empty battery.
  CHECK(newsDue(p, 500)); CHECK(updateDue(p, 500)); CHECK(secondsToWake(p, 500) == 3600);
  CHECK(secondsToWake(p, 3700) == 3700); CHECK(secondsToWake(p, 900000) == 12 * 3600);  // no clock and no Wi-Fi: less and less often
  // It never asks for a wake in the past or a busy loop.
  for (time_t t = local(2026, 12, 28, 0, 0); t < local(2027, 1, 3, 0, 0); t += 977) {
    const uint32_t s = secondsToWake(p, t);
    CHECK(s >= 60 && s <= 25 * 3600);
  }
}

static Briefing text(const char* s) { Briefing b; std::string why; CHECK(briefingParse(s, b, why)); return b; }
static bool refused(const std::string& s) { Briefing b; std::string why; return !briefingParse(s, b, why) && !why.empty(); }

static void briefings() {
  Briefing b = text("{\"title\":\"Morning briefing\",\"from\":\"Grok\",\"sections\":[{\"heading\":\"Weather\",\"text\":\"Cold.\\nSnow later.\"},{\"heading\":\"Reminder\",\"text\":\"Books are due.\"}]}");
  SAME(b.title, "Morning briefing"); SAME(b.from, "Grok");
  CHECK(b.sections.size() == 2);
  SAME(b.sections[0].heading, "Weather"); SAME(b.sections[0].text, "Cold.\nSnow later.");
  b.at = 1798454953;
  Briefing c = text(briefingToJson(b).c_str());   // what is saved reads back the same
  SAME(c.title, b.title); SAME(c.from, b.from); CHECK(c.at == b.at); CHECK(c.sections.size() == 2); SAME(c.sections[0].text, b.sections[0].text);

  // As a mail program sends it: lines broken at about 75 characters, a signature.
  b = text("From: Grok\r\n\r\nWEATHER\r\nMinus twelve and clear this morning, with light snow after three in the\r\nafternoon. Wear the warm boots.\r\n\r\n"
           "YOUR DAY\r\n- Design review at 10:00\r\n- Call at 2:30\r\n\r\n-- \r\nSent from my phone\r\n");
  SAME(b.from, "Grok"); CHECK(b.sections.size() == 2);
  SAME(b.sections[0].heading, "WEATHER");
  SAME(b.sections[0].text, "Minus twelve and clear this morning, with light snow after three in the afternoon. Wear the warm boots.");
  SAME(b.sections[1].text, "\xE2\x80\xA2 Design review at 10:00\n\xE2\x80\xA2 Call at 2:30");

  // As AI apps like to write.
  b = text("## Top story\nA **big** day for `rockets`, says [the paper](https://example.com/a?b=c). \xF0\x9F\x9A\x80\n\n**Markets**\nUp 2%.\n\n---\nIn short:\nAll quiet.");
  CHECK(b.sections.size() == 3);
  SAME(b.sections[0].heading, "Top story"); SAME(b.sections[0].text, "A big day for rockets, says the paper.");
  SAME(b.sections[1].heading, "Markets"); SAME(b.sections[2].heading, "In short"); SAME(b.title, "Briefing");

  // Plain text only: markup and code are shown as they are, control characters go.
  b = text("<script>alert(1)</script>\x1b[31m red\x07 \x01 \xE2\x80\xAEright to left");
  SAME(b.sections[0].text, "<script>alert(1)</script>[31m red  right to left");
  b = text("bad \xFF\xC3 bytes \xE2\x82");
  SAME(b.sections[0].text, "bad ?? bytes ??");

  CHECK(refused("")); CHECK(refused("  \n ")); CHECK(refused("{")); CHECK(refused("{\"title\":\"x\"}")); CHECK(refused("{\"sections\":5}"));
  CHECK(refused(std::string(kMaxNews + 1, 'a')));
  CHECK(refused(std::string(8000, '{'))); CHECK(refused("{\"a\":" + std::string(8000, '[')));
  b = text(std::string(kMaxNews, 'a').c_str()); CHECK(b.sections[0].text.size() == kMaxNews);
  std::string many;
  for (int i = 0; i < 500; i++) many += "HEAD\ntext\n";
  CHECK(text(many.c_str()).sections.size() <= 41);
  b = text(("{\"title\":\"" + std::string(500, 'x') + "\",\"text\":\"y\"}").c_str());
  CHECK(b.title.size() < 100);
}

static void mailbox() {
  const std::string open = "{\"id\":\"a\",\"time\":100,\"event\":\"open\",\"topic\":\"t\"}\n";
  const std::string one = "{\"id\":\"b\",\"time\":200,\"expires\":999,\"event\":\"message\",\"topic\":\"t\",\"title\":\"Morning briefing\",\"message\":\"WEATHER\\nCold.\"}\n";
  const std::string two = "{\"id\":\"c\",\"time\":300,\"event\":\"message\",\"topic\":\"t\",\"message\":\"{\\\"title\\\":\\\"JSON\\\",\\\"text\\\":\\\"works too\\\"}\"}\n";
  auto v = mailboxNew(open + two + one, 0);
  CHECK(v.size() == 2); SAME(v[0].title, "Morning briefing"); CHECK(v[0].at == 200); SAME(v[1].title, "JSON"); CHECK(v[1].at == 300);
  CHECK(mailboxNew(one + two, 200).size() == 1);
  CHECK(mailboxNew(one + two, 300).empty());
  CHECK(mailboxNew("", 0).empty());
  CHECK(mailboxNew("<html>busy</html>\n" + one, 0).size() == 1);
  CHECK(mailboxNew(one.substr(0, 60), 0).empty());   // the connection broke off
  std::string flood;
  for (int i = 0; i < 50; i++) flood += "{\"time\":" + std::to_string(1000 + i) + ",\"event\":\"message\",\"message\":\"n" + std::to_string(i) + "\"}\n";
  v = mailboxNew(flood, 0);
  CHECK(v.size() == 5); CHECK(v[4].at == 1049);
}

static void doors() {
  const std::string key = "k3y-0123456789abcdef";
  CHECK(keyMatches(key, key));
  CHECK(!keyMatches("", key)); CHECK(!keyMatches(key + "x", key)); CHECK(!keyMatches(key.substr(1), key)); CHECK(!keyMatches("K3y-0123456789abcdef", key));
  CHECK(!keyMatches("", "")); CHECK(!keyMatches("short", "short"));
  SAME(bearerKey("Bearer abc"), "abc"); SAME(bearerKey("bearer  abc "), "abc"); SAME(bearerKey("Basic abc"), ""); SAME(bearerKey(""), "");

  CHECK(newsAddressOk("https://example.com/news.json"));
  CHECK(newsAddressOk("http://192.168.1.20:8080/briefing"));
  CHECK(newsAddressOk("http://server.local/x"));
  CHECK(newsAddressOk("http://10.0.0.5/x"));
  CHECK(!newsAddressOk("http://example.com/x"));      // would go over the internet unprotected
  CHECK(!newsAddressOk("http://172.32.0.1/x"));
  CHECK(!newsAddressOk("http://192.168.1.20.evil.com/x"));
  CHECK(!newsAddressOk("ftp://example.com/x")); CHECK(!newsAddressOk("")); CHECK(!newsAddressOk("https://"));
  CHECK(!newsAddressOk("https://a b.com/")); CHECK(!newsAddressOk("https://user:pass@example.com/")); CHECK(!newsAddressOk("https://localhost/x"));
  CHECK(!newsAddressOk("https://example.com/\r\nX: y"));
}

int main() {
  versions(); times(); waking(); briefings(); mailbox(); doors();
  printf("%d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
