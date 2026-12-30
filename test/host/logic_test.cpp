// Host tests for the parts that need no hardware: versions, the wake
// schedule, and reading briefings.
//   test/host/logic.sh
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <ArduinoJson.h>
#include "ask.h"
#include "briefing.h"
#include "chunked.h"
#include "inbox.h"
#include "mcp.h"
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

static std::string unchunk(const std::string& in, size_t piece, bool& done, bool& broken) {
  Unchunk u;
  std::string out;
  for (size_t i = 0; i < in.size(); i += piece) {
    std::string p = in.substr(i, piece);
    const size_t n = u.feed((uint8_t*)&p[0], p.size());
    out += p.substr(0, n);
  }
  done = u.done;
  broken = u.broken;
  return out;
}

static void chunks() {
  bool done, broken;
  const std::string all = "5\r\nHello\r\n1B;name=x\r\n, this is a longer piece.\r\n\r\n0\r\n\r\n";
  for (size_t piece = 1; piece < 70; piece++) {
    SAME(unchunk(all, piece, done, broken), "Hello, this is a longer piece.\r\n");
    CHECK(done); CHECK(!broken);
  }
  SAME(unchunk("5\r\nHel", 3, done, broken), "Hel"); CHECK(!done); CHECK(!broken);
  unchunk("<html>", 9, done, broken); CHECK(broken);
  unchunk("\r\n", 9, done, broken); CHECK(broken);
  unchunk("fffffffff\r\n", 9, done, broken); CHECK(broken);
  unchunk("2\r\nabc", 9, done, broken); CHECK(broken);
}

static bool answer(int service, const std::string& stream, std::string& text, std::string& why, size_t piece = 7) {
  AskReader r(service);
  for (size_t i = 0; i < stream.size(); i += piece) r.feed(stream.c_str() + i, std::min(piece, stream.size() - i));
  text = why = "";
  return r.result(text, why);
}

static void asking() {
  CHECK(askKeyOk("sk-test-0123456789")); CHECK(!askKeyOk("")); CHECK(!askKeyOk("short")); CHECK(!askKeyOk("key with spaces")); CHECK(!askKeyOk("key\r\nX: 1234567"));
  CHECK(askModelOk("")); CHECK(askModelOk("gpt-6.2-sol")); CHECK(!askModelOk("../x")); CHECK(!askModelOk("a b")); CHECK(!askModelOk("a?b=c")); CHECK(!askModelOk(std::string(61, 'a')));

  setenv("TZ", "UTC0", 1); tzset();
  const time_t now = 1798466460;
  for (int s = 0; s < ASK_COUNT; s++) {
    const AskRequest q = askBuild(s, "KEY-0123456789", "", "Robots \"and\" ducks\nin Edmonton", now);
    CHECK(q.url.compare(0, 8, "https://") == 0);
    JsonDocument d;
    CHECK(!deserializeJson(d, q.body));
    CHECK(q.body.find("KEY-0") == std::string::npos); CHECK(q.url.find("KEY-0") == std::string::npos);
    CHECK(q.body.find("Robots \\\"and\\\" ducks\\nin Edmonton") != std::string::npos);
    CHECK(q.body.find("Monday, December 28, 2026") != std::string::npos);
    int keys = 0;
    for (const auto& h : q.headers) keys += h.second.find("KEY-0123456789") != std::string::npos;
    CHECK(keys == 1);
    CHECK(askBuild(s, "KEY-0123456789", "other-model", "", 0).body.find("Monday") == std::string::npos);
    CHECK(q.body.find("search") != std::string::npos);
  }
  CHECK(askBuild(ASK_GEMINI, "k", "my-model", "", now).url.find("/models/my-model:streamGenerateContent?alt=sse") != std::string::npos);
  CHECK(askBuild(ASK_OPENAI, "k", "chat-latest", "", now).body.find("reasoning") == std::string::npos);
  CHECK(askBuild(99, "k", "", "", now).url.find("anthropic") != std::string::npos);

  std::string t, why;
  // Claude: what it says before searching is not the briefing.
  const std::string c1 =
      "event: message_start\r\ndata: {\"type\":\"message_start\",\"message\":{\"id\":\"m\"}}\r\n\r\n"
      "data: {\"type\":\"content_block_start\",\"index\":0,\"content_block\":{\"type\":\"text\",\"text\":\"\"}}\n\n"
      "data: {\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"I will search.\"}}\n\n"
      "data: {\"type\":\"content_block_start\",\"index\":1,\"content_block\":{\"type\":\"server_tool_use\",\"name\":\"web_search\"}}\n\n"
      "data: {\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"input_json_delta\",\"partial_json\":\"{\"}}\n\nevent: ping\ndata: {\"type\": \"ping\"}\n\n"
      "data: {\"type\":\"content_block_start\",\"index\":2,\"content_block\":{\"type\":\"web_search_tool_result\",\"content\":[{\"title\":\"" + std::string(300000, 'x') + "\"}]}}\n\n"
      "data: {\"type\":\"content_block_start\",\"index\":3,\"content_block\":{\"type\":\"thinking\",\"thinking\":\"\"}}\n\n"
      "data: {\"type\":\"content_block_delta\",\"index\":3,\"delta\":{\"type\":\"thinking_delta\",\"thinking\":\"secret\"}}\n\n";
  const std::string c2 =
      "data: {\"type\":\"content_block_delta\",\"index\":4,\"delta\":{\"type\":\"text_delta\",\"text\":\"Title: Good morning\\n# World\\n\"}}\n\n"
      "data: {\"type\":\"content_block_delta\",\"index\":4,\"delta\":{\"type\":\"citations_delta\",\"citation\":{\"url\":\"https://x.y\"}}}\n\n"
      "data: {\"type\":\"content_block_delta\",\"index\":5,\"delta\":{\"type\":\"text_delta\",\"text\":\"Caf\\u00e9s open.\"}}\n\n";
  auto stop = [](const char* r) { return std::string("data: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"") + r + "\"}}\n\ndata: {\"type\":\"message_stop\"}\n\n"; };
  CHECK(answer(ASK_CLAUDE, c1 + c2 + stop("end_turn"), t, why, 1400));
  SAME(t, "Title: Good morning\n# World\nCaf\xC3\xA9s open.");
  Briefing b;
  CHECK(briefingFromAnswer(t, b)); SAME(b.title, "Good morning"); CHECK(b.sections.size() == 1); SAME(b.sections[0].heading, "World");
  CHECK(!answer(ASK_CLAUDE, c1 + stop("refusal"), t, why)); SAME(why, "Claude declined to write it");
  CHECK(!answer(ASK_CLAUDE, c2 + stop("pause_turn"), t, why));
  CHECK(!answer(ASK_CLAUDE, c1 + c2, t, why)); SAME(why, "the answer from Claude broke off");
  CHECK(!answer(ASK_CLAUDE, c1 + stop("end_turn"), t, why)); SAME(why, "Claude sent no text");
  CHECK(!answer(ASK_CLAUDE, "data: {\"type\":\"error\",\"error\":{\"type\":\"overloaded_error\",\"message\":\"Overloaded.\"}}\n\n", t, why)); SAME(why, "Claude says: Overloaded");

  // ChatGPT and Grok speak the same way.
  const std::string o1 =
      "data: {\"type\":\"response.created\",\"response\":{\"status\":\"in_progress\"}}\n\n"
      "data: {\"type\":\"response.output_item.added\",\"item\":{\"type\":\"message\"}}\n\ndata: {\"type\":\"response.output_text.delta\",\"delta\":\"Looking.\"}\n\n"
      "data: {\"type\":\"response.output_item.added\",\"item\":{\"type\":\"web_search_call\"}}\n\n"
      "data: {\"type\":\"response.output_item.added\",\"item\":{\"type\":\"message\"}}\n\n"
      "data: {\"type\":\"response.output_text.delta\",\"delta\":\"Title: A\\n\"}\n\ndata: {\"type\":\"response.output_text.delta\",\"delta\":\"News.\"}\n\n";
  for (int s : {ASK_OPENAI, ASK_GROK}) {
    CHECK(answer(s, o1 + "data: {\"type\":\"response.completed\",\"response\":{\"output\":[]}}\n\n", t, why)); SAME(t, "Title: A\nNews.");
    CHECK(answer(s, o1 + "data: {\"type\":\"response.completed\",\"response\":{\"output\":[{\"type\":\"reasoning\"},{\"type\":\"message\",\"content\":[{\"type\":\"output_text\",\"text\":\"Title: B\\n\"},{\"type\":\"output_text\",\"text\":\"Whole.\"}]}]}}", t, why));
    SAME(t, "Title: B\nWhole.");
    CHECK(answer(s, o1 + "data: {\"type\":\"response.incomplete\",\"response\":{\"incomplete_details\":{\"reason\":\"max_output_tokens\"}}}\n\n", t, why));
    CHECK(!answer(s, o1 + "data: {\"type\":\"response.incomplete\",\"response\":{\"incomplete_details\":{\"reason\":\"content_filter\"}}}\n\n", t, why));
    CHECK(!answer(s, o1 + "data: {\"type\":\"response.failed\",\"response\":{\"error\":{\"message\":\"No credit\"}}}\n\n", t, why)); CHECK(why.find("says: No credit") != std::string::npos);
    CHECK(!answer(s, "data: {\"type\":\"error\",\"message\":\"Too busy\"}\n\n", t, why)); CHECK(why.find("says: Too busy") != std::string::npos);
    CHECK(!answer(s, o1, t, why)); CHECK(!answer(s, "", t, why));
  }

  const std::string g = "data: {\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"hidden\",\"thought\":true},{\"text\":\"Title: G\\n\"}]}}]}\r\n\r\n";
  CHECK(answer(ASK_GEMINI, g + "data: {\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"News.\"}]},\"finishReason\":\"STOP\",\"groundingMetadata\":{\"x\":1}}]}\r\n\r\n", t, why)); SAME(t, "Title: G\nNews.");
  CHECK(!answer(ASK_GEMINI, g, t, why)); CHECK(!answer(ASK_GEMINI, g + "data: {\"candidates\":[{\"finishReason\":\"SAFETY\"}]}\n\n", t, why));
  CHECK(!answer(ASK_GEMINI, "data: {\"promptFeedback\":{\"blockReason\":\"OTHER\"}}\n\n", t, why)); SAME(why, "Gemini declined to write it");

  SAME(askProblem(ASK_CLAUDE, 401, "{\"type\":\"error\",\"error\":{\"message\":\"invalid x-api-key\"}}", ""), "Claude did not accept the key");
  SAME(askProblem(ASK_OPENAI, 404, "", "gpt-0"), "ChatGPT does not know the model \"gpt-0\"");
  SAME(askProblem(ASK_CLAUDE, 400, "{\"error\":{\"message\":\"Your credit balance is too low.\"}}", ""), "Claude says: Your credit balance is too low");
  SAME(askProblem(ASK_GROK, 400, "{\"code\":\"x\",\"error\":\"Bad thing\"}", ""), "Grok says: Bad thing");
  SAME(askProblem(ASK_GEMINI, 403, "[{\"error\":{\"message\":\"Not enabled\"}}]", ""), "Gemini says: Not enabled");
  SAME(askProblem(ASK_OPENAI, 429, "", ""), "the limit or the credit of the key for ChatGPT is used up");
  SAME(askProblem(ASK_OPENAI, 503, "<html>", ""), "ChatGPT answered 503");
  CHECK(askProblem(ASK_OPENAI, 400, "{\"error\":{\"message\":\"" + std::string(500, 'y') + "\"}}", "").size() < 170);

  CHECK(briefingFromAnswer("Here is your briefing:\n\n**Title: Snow day**\n\n# Weather\nSnow ([cbc.ca](https://cbc.ca/x?utm=1)).\n- one", b));
  SAME(b.title, "Snow day"); CHECK(b.sections.size() == 1); SAME(b.sections[0].text, "Snow (cbc.ca).\n\xE2\x80\xA2 one");
  CHECK(briefingFromAnswer("WORLD\nNo title here.", b)); SAME(b.title, "Briefing"); SAME(b.sections[0].heading, "WORLD");
  CHECK(!briefingFromAnswer("Title: only this", b)); CHECK(!briefingFromAnswer("", b));
  CHECK(briefingFromAnswer("Title: Long\n" + std::string(40000, 'z') + "\nend", b));
}

static void agents() {
  std::string news;
  McpTools tools = {"1.3.3",
                    [&](const std::string& j, std::string& said) {
                      Briefing b;
                      if (!briefingParse(j, b, said)) return false;
                      news = b.title + "|" + b.from + "|" + b.sections[0].text;
                      said = "It is on the reader.";
                      return true;
                    },
                    [] { return std::string("Fine."); }};
  auto old = [&](const std::string& body, const std::string& version = "") { return mcpAnswer({body, version, "", ""}, tools); };
  JsonDocument d;
  auto read = [&](const McpReply& r) { d.clear(); CHECK(!deserializeJson(d, r.body)); return r.code; };

  // Older agents start with a handshake.
  CHECK(read(old("{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{},\"clientInfo\":{\"name\":\"x\"}}}")) == 200);
  CHECK(d["id"] == 0); CHECK(d["result"]["protocolVersion"] == "2025-06-18"); CHECK(d["result"]["serverInfo"]["name"] == "ezread"); CHECK(d["result"]["capabilities"]["tools"].is<JsonObject>());
  read(old("{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"1999-01-01\"}}")); CHECK(d["result"]["protocolVersion"] == "2025-11-25");
  const McpReply notice = old("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}", "2025-06-18"); CHECK(notice.code == 202); CHECK(notice.body.empty());
  CHECK(read(old("{\"jsonrpc\":\"2.0\",\"id\":\"a\",\"method\":\"tools/list\"}", "2025-11-25")) == 200);
  CHECK(d["id"] == "a"); CHECK(d["result"]["tools"].size() == 2); CHECK(d["result"]["resultType"].isNull());
  for (JsonObjectConst t : d["result"]["tools"].as<JsonArrayConst>()) { CHECK(t["inputSchema"]["type"] == "object"); CHECK(t["inputSchema"]["properties"].is<JsonObjectConst>()); CHECK(t["description"].is<const char*>()); }
  read(old("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}")); CHECK(d["result"].is<JsonObject>());
  read(old("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"send_news\",\"arguments\":{\"title\":\"Hi\",\"from\":\"Agent\",\"text\":\"Text.\"}}}"));
  SAME(news, "Hi|Agent|Text."); CHECK(d["result"]["isError"] == false); CHECK(d["result"]["content"][0]["text"] == "It is on the reader.");
  news = "";
  read(old("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"send_news\",\"arguments\":{\"title\":\"Hi\"}}}")); CHECK(d["result"]["isError"] == true); SAME(news, "");
  read(old("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"send_news\"}}")); CHECK(d["result"]["isError"] == true);
  read(old("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"reader_status\",\"arguments\":{}}}")); CHECK(d["result"]["content"][0]["text"] == "Fine.");
  read(old("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":\"format_card\"}}")); CHECK(d["error"]["code"] == -32602);
  read(old("{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"resources/list\"}")); CHECK(d["error"]["code"] == -32601);
  CHECK(read(old("{")) == 400); CHECK(d["error"]["code"] == -32700); CHECK(read(old("[]")) == 400); CHECK(read(old("")) == 400); CHECK(read(old("{\"id\":1}")) == 400);

  // Agents since July 2026 say their version with every request.
  auto body = [](const std::string& method, const std::string& more = "", const std::string& v = "2026-07-28") {
    return "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"" + method + "\",\"params\":{" + more + "\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"" + v + "\"}}}";
  };
  CHECK(read(mcpAnswer({body("server/discover"), "2026-07-28", "server/discover", ""}, tools)) == 200);
  CHECK(d["result"]["resultType"] == "complete"); CHECK(d["result"]["supportedVersions"][0] == "2026-07-28"); CHECK(d["result"]["cacheScope"] == "private"); CHECK(d["result"]["ttlMs"].is<int>());
  CHECK(d["result"]["_meta"]["io.modelcontextprotocol/serverInfo"]["version"] == "1.3.3");
  read(mcpAnswer({body("tools/list"), "2026-07-28", "tools/list", ""}, tools)); CHECK(d["result"]["tools"].size() == 2); CHECK(d["result"]["ttlMs"].is<int>()); CHECK(d["result"]["resultType"] == "complete");
  read(mcpAnswer({body("tools/call", "\"name\":\"send_news\",\"arguments\":{\"title\":\"New\",\"text\":\"T\"},"), "2026-07-28", "tools/call", "send_news"}, tools)); SAME(news, "New||T"); CHECK(d["result"]["resultType"] == "complete");
  news = "";
  CHECK(read(mcpAnswer({body("tools/call", "\"name\":\"send_news\",\"arguments\":{\"title\":\"New\",\"text\":\"T\"},"), "2026-07-28", "tools/call", "reader_status"}, tools)) == 400); CHECK(d["error"]["code"] == -32020); SAME(news, "");
  CHECK(read(mcpAnswer({body("tools/list"), "2026-07-28", "tools/call", ""}, tools)) == 400); CHECK(d["error"]["code"] == -32020);
  CHECK(read(mcpAnswer({body("tools/list"), "", "tools/list", ""}, tools)) == 400); CHECK(d["error"]["code"] == -32020);
  CHECK(read(mcpAnswer({body("tools/list", "", "2030-01-01"), "2030-01-01", "tools/list", ""}, tools)) == 400); CHECK(d["error"]["code"] == -32022); CHECK(d["error"]["data"]["supported"].size() == 4);
  CHECK(read(old("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/list\"}", "2030-01-01")) == 400); CHECK(d["error"]["code"] == -32022);
  CHECK(read(mcpAnswer({body("initialize"), "2026-07-28", "initialize", ""}, tools)) == 404); CHECK(d["error"]["code"] == -32601);
}

static void inbox() {
  InboxNews n;
  CHECK(inboxNews("{\"ok\":true,\"mark\":\"abc.12\",\"news\":[{\"title\":\"One\",\"from\":\"Claude\",\"at\":1798660000,\"sections\":[{\"heading\":\"World\",\"text\":\"Calm.\"}]},{\"title\":\"Two\",\"text\":\"T\",\"at\":1798660100}]}", n));
  SAME(n.mark, "abc.12"); CHECK(n.news.size() == 2);
  SAME(n.news[0].title, "One"); SAME(n.news[0].from, "Claude"); CHECK(n.news[0].at == 1798660000); SAME(n.news[0].sections[0].heading, "World");
  SAME(n.news[1].sections[0].text, "T");
  CHECK(inboxNews("{\"mark\":\"abc.12\",\"news\":[]}", n)); CHECK(n.news.empty());
  // One that can't be shown doesn't hold up the others.
  CHECK(inboxNews("{\"mark\":\"a.1\",\"news\":[{},5,null,\"x\",{\"title\":\"Good\",\"text\":\"T\"}]}", n)); CHECK(n.news.size() == 1); SAME(n.news[0].title, "Good");
  std::string many = "{\"mark\":\"a.9\",\"news\":[";
  for (int i = 0; i < 9; i++) many += std::string(i ? "," : "") + "{\"title\":\"N\",\"text\":\"" + std::string(15000, 'x') + "\"}";
  CHECK(inboxNews(many + "]}", n)); CHECK(n.news.size() == 5); CHECK(n.news[4].sections[0].text.size() == 15000);
  n.mark = "keep";
  for (const char* bad : {"", "{", "[]", "null", "<html>", "{\"news\":{}}", "{\"news\":[],\"mark\":\"a&b=c\"}", "{\"news\":[],\"mark\":\"a b\"}"}) CHECK(!inboxNews(bad, n));
  CHECK(!inboxNews("{\"news\":[],\"mark\":\"" + std::string(41, 'a') + "\"}", n)); SAME(n.mark, "keep");

  std::vector<InboxApp> a;
  CHECK(inboxApps("{\"ok\":true,\"apps\":[{\"name\":\"Claude\",\"since\":1798660000,\"used\":1}]}", a)); CHECK(a.size() == 1); SAME(a[0].name, "Claude"); CHECK(a[0].since == 1798660000);
  CHECK(inboxApps("{\"apps\":[]}", a)); CHECK(a.empty()); CHECK(!inboxApps("{}", a)); CHECK(!inboxApps("no", a));

  InboxCode c;
  CHECK(inboxCode("{\"code\":\"ABCD2345\",\"minutes\":15,\"address\":\"https://inbox.example.com/mcp\"}", c));
  SAME(c.code, "ABCD-2345"); SAME(c.address, "https://inbox.example.com/mcp"); CHECK(c.minutes == 15);
  for (const char* bad : {"{}", "{\"code\":\"ABC\",\"address\":\"x\"}", "{\"code\":\"ABCD<345\",\"address\":\"x\"}", "{\"code\":\"ABCD2345\"}"}) CHECK(!inboxCode(bad, c));

  for (const char* ok : {"https://inbox.example.com", "https://a.b.workers.dev", "http://192.168.1.5:8787", "http://box.local"}) CHECK(inboxAddressOk(ok));
  for (const char* bad : {"", "https://", "http://inbox.example.com", "https://a.com/x", "https://a.com?x", "https://u@a.com", "ftp://a.com", "inbox.example.com"}) CHECK(!inboxAddressOk(bad));
}

int main() {
  versions(); times(); waking(); briefings(); mailbox(); doors(); chunks(); asking(); agents(); inbox();
  printf("%d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
