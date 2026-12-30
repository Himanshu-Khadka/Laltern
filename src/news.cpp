#include "news.h"
#include <SD_MMC.h>
#include <algorithm>
#include "ask.h"
#include "library.h"
#include "settings.h"

static const int kKeep = 20;

static std::vector<String> files;   // newest first
static bool listed = false;
static Briefing unsaved;            // the newest one, when the card would not take it
static bool haveUnsaved = false;

// Kept through deep sleep, so a late AI app gets its later tries.
RTC_DATA_ATTR static int64_t triedAt = 0;
RTC_DATA_ATTR static int tries = 0;

bool newsOn() {
  if (settings.homeSsid.isEmpty()) return false;
  if (settings.newsSource == NEWS_ASK) return settings.askKey.length() > 0;
  if (settings.newsSource == NEWS_INBOX) return inboxAddress().length() > 0;
  return settings.newsSource == NEWS_MAILBOX || (settings.newsSource == NEWS_ADDRESS && settings.newsUrl.length());
}

// The part after ntfy- is the name of the mailbox. Keep the two in step.
String newsMailAddress() { return "ntfy-" + settings.newsBox + "@ntfy.sh"; }
String newsBoxUrl() { return "https://ntfy.sh/" + settings.newsBox; }

WakePlan& wakePlan() {
  static WakePlan p;
  p.wifi = settings.homeSsid.length() > 0;
  p.news = newsOn();
  p.newsMinute = settings.newsMinute;
  p.newsAt = settings.newsAt;
  p.newsTriedAt = triedAt;
  p.newsTries = tries;
  p.updates = settings.autoUpdate;
  p.updateCheckedAt = settings.updateCheckedAt;
  return p;
}

// ---------------------------------------------------------------- the card

static void list() {
  files.clear();
  listed = sdReady();
  if (!listed) return;
  File d = SD_MMC.open(NEWS_DIR);
  if (!d || !d.isDirectory()) return;
  while (File f = d.openNextFile()) {
    String n = f.name();
    n = n.substring(n.lastIndexOf('/') + 1);
    if (n.length() == 15 && n.endsWith(".json")) files.push_back(n);
    f.close();
  }
  // Names are the time of arrival with leading zeros, so they sort by age.
  std::sort(files.begin(), files.end(), [](const String& a, const String& b) { return strcmp(a.c_str(), b.c_str()) > 0; });
}

static String path(const String& name) { return String(NEWS_DIR "/") + name; }

static bool write(const String& name, const std::string& json) {
  const String tmp = NEWS_DIR "/new.part";
  File f = SD_MMC.open(tmp, FILE_WRITE);
  if (!f) return false;
  const bool all = f.write((const uint8_t*)json.data(), json.size()) == json.size();
  f.close();
  // A full card can also fail quietly at the end, so look at what arrived.
  File g = SD_MMC.open(tmp);
  const bool ok = all && g && g.size() == json.size();
  if (g) g.close();
  if (ok && SD_MMC.rename(tmp, path(name))) return true;
  SD_MMC.remove(tmp);
  return false;
}

static bool save(const Briefing& b) {
  if (!sdReady()) return false;
  if (!SD_MMC.exists(NEWS_DIR)) SD_MMC.mkdir(NEWS_DIR);
  list();
  // Named by time, but always after the newest one, whatever the clock says.
  uint32_t id = (uint32_t)time(nullptr);
  if (!files.empty()) {
    const uint32_t last = strtoul(files[0].c_str(), nullptr, 10);
    if (id <= last) id = last + 1;
  }
  char name[20];
  snprintf(name, sizeof name, "%010u.json", (unsigned)id);
  const std::string json = briefingToJson(b);
  while (!write(name, json)) {
    // On a full card old news makes room for new. Books are never touched.
    if (files.empty() || sdFreeBytes() > 256 * 1024) return false;
    SD_MMC.remove(path(files.back()));
    files.pop_back();
  }
  files.insert(files.begin(), name);
  while ((int)files.size() > kKeep) {
    SD_MMC.remove(path(files.back()));
    files.pop_back();
  }
  return true;
}

void newsAccept(Briefing& b) {
  if (!clockKnown(b.at)) b.at = clockKnown(time(nullptr)) ? time(nullptr) : 0;
  haveUnsaved = !save(b);
  if (haveUnsaved) unsaved = b;
}

bool newsNotSaved() { return haveUnsaved; }

int newsCount() {
  if (!listed) list();
  return (int)files.size() + haveUnsaved;
}

bool newsGet(int i, Briefing& b) {
  const int n = newsCount();
  if (i < 0 || i >= n) return false;
  if (haveUnsaved) {
    if (i == 0) { b = unsaved; return true; }
    i--;
  }
  File f = SD_MMC.open(path(files[i]));
  if (!f) return false;
  const String s = f.readString();
  f.close();
  std::string why;
  return briefingParse(s.c_str(), b, why, 4 * kMaxNews);  // the saved form is a bit longer
}

// ---------------------------------------------------------------- fetching

static bool fetchMailbox(int& count, String& why, StopFn stop) {
  // The mailbox keeps messages for 12 hours. Ask for all of them and leave
  // out what was fetched before.
  String body;
  if (!netGetText(newsBoxUrl() + "/json?poll=1&since=24h", "", 128 * 1024, body, why, stop)) return false;
  auto fresh = mailboxNew(body.c_str(), settings.newsSeen);
  for (Briefing& b : fresh) {
    newsAccept(b);
    settings.newsSeen = (uint32_t)b.at;
  }
  count = fresh.size();
  return true;
}

String inboxAddress() { return settings.inboxUrl.length() ? settings.inboxUrl : String(kInboxAddress); }

// Sends `post` to the inbox, or asks for something without it.
static bool inboxCall(const String& path, const String& post, String& out, String& why, StopFn stop, int* code = nullptr) {
  Download d;
  d.maxSize = 160 * 1024;  // five long briefings
  d.key = settings.inboxId + "." + settings.inboxKey;
  d.stop = stop;
  d.post = post;
  if (post.length()) d.headers.push_back({"Content-Type", "application/json"});
  d.take = [&](const uint8_t* p, size_t n, uint32_t got) {
    if (got == n) out = "";
    return out.concat((const char*)p, n);
  };
  out = "";
  const bool ok = inboxAddress().length() && netGet(inboxAddress() + path, d, why);
  if (code) *code = d.code;
  return ok;
}

bool inboxGetApps(std::vector<InboxApp>& apps, String& why) {
  String body;
  if (!inboxCall("/v1/reader", "{\"send\":\"" + settings.inboxSend + "\"}", body, why, nullptr)) return false;
  if (inboxApps(body.c_str(), apps)) return true;
  why = "the inbox gave an answer EZREAD can't read";
  return false;
}

bool inboxGetCode(InboxCode& code, String& why) {
  String body;
  if (!inboxCall("/v1/code", "{}", body, why, nullptr)) return false;
  if (inboxCode(body.c_str(), code)) return true;
  why = "the inbox gave an answer EZREAD can't read";
  return false;
}

bool inboxDisconnect(String& why) {
  String body;
  return inboxCall("/v1/disconnect", "{}", body, why, nullptr);
}

void inboxClose() {
  String body, why;
  inboxCall("/v1/close", "{}", body, why, nullptr);
}

static bool fetchInbox(int& count, String& why, StopFn stop) {
  String body;
  int code = 0;
  if (!inboxCall("/v1/news?after=" + settings.inboxMark, "", body, why, stop, &code)) {
    if (code != 401) return false;
    // The inbox doesn't know this reader: it is new there, or was away for
    // more than a year. Then there is no news either.
    std::vector<InboxApp> apps;
    return inboxGetApps(apps, why);
  }
  InboxNews got;
  if (!inboxNews(body.c_str(), got)) { why = "the inbox gave an answer EZREAD can't read"; return false; }
  for (Briefing& b : got.news) newsAccept(b);
  count = got.news.size();
  // Kept only now, so that nothing is lost when the battery ends in between.
  if (settings.inboxMark != got.mark.c_str()) {
    settings.inboxMark = got.mark.c_str();
    settingsSave();
  }
  return true;
}

static bool fetchAddress(int& count, String& why, StopFn stop) {
  if (!newsAddressOk(settings.newsUrl.c_str())) { why = "the news address is not valid"; return false; }
  String body;
  if (!netGetText(settings.newsUrl, settings.newsUrlKey, kMaxNews, body, why, stop)) return false;
  const uint32_t print = textFingerprint(body.c_str());
  if (print == settings.newsPrint) return true;  // still the same text
  Briefing b;
  std::string bad;
  if (!briefingParse(body.c_str(), b, bad)) { why = bad.c_str(); return false; }
  b.at = 0;  // it arrived now
  newsAccept(b);
  settings.newsPrint = print;
  count = 1;
  return true;
}

// asked: the question went out, so it may cost money to ask again.
static bool fetchAnswer(int& count, String& why, StopFn stop, bool& asked) {
  const int service = settings.askService;
  const std::string model = settings.askModel.c_str();
  const time_t now = time(nullptr);
  const AskRequest q = askBuild(service, settings.askKey.c_str(), model, settings.askWhat.c_str(), clockKnown(now) ? now : 0);
  AskReader answer(service);
  Download d;
  d.maxSize = 4 * 1024 * 1024;
  d.idleMs = 120000;  // searching and thinking can be silent for a while
  d.totalMs = 300000;
  d.stop = stop;
  d.post = q.body.c_str();
  for (const auto& h : q.headers) d.headers.push_back({h.first.c_str(), h.second.c_str()});
  d.take = [&](const uint8_t* p, size_t n, uint32_t) {
    answer.feed((const char*)p, n);
    d.enough = answer.finished();
    return !d.enough;
  };
  const bool got = netGet(q.url.c_str(), d, why);
  // An answer that says no costs nothing.
  asked = d.sent && (d.code == 200 || d.code == 0);
  if (!got) {
    if (d.code && d.code != 200) why = askProblem(service, d.code, d.error.c_str(), model).c_str();
    return false;
  }
  std::string text, bad;
  Briefing b;
  if (!answer.result(text, bad)) { why = bad.c_str(); return false; }
  if (!briefingFromAnswer(text, b)) { why = String(askInfo(service).name) + " sent no text"; return false; }
  b.from = askInfo(service).name;
  newsAccept(b);
  count = 1;
  return true;
}

bool newsFetch(int& count, String& why, StopFn stop, bool byHand) {
  count = 0;
  bool asked = false;
  bool ok = netUp(30000, why, stop);
  if (ok && settings.newsSource == NEWS_ASK) {
    // After an empty battery the time is not known. Learn it first, so that
    // the question isn't asked at any odd hour.
    if (!clockKnown(time(nullptr)) && !netGetTime(String("https://") + askInfo(settings.askService).host + "/")) {
      why = "the time could not be found out";
      ok = false;
    } else if (!byHand && !newsDue(wakePlan(), time(nullptr))) {
      return true;
    } else {
      ok = fetchAnswer(count, why, stop, asked);
    }
  } else if (ok) {
    ok = settings.newsSource == NEWS_ADDRESS ? fetchAddress(count, why, stop)
         : settings.newsSource == NEWS_INBOX ? fetchInbox(count, why, stop)
                                             : fetchMailbox(count, why, stop);
  }
  if (count > 0) {
    settings.newsAt = (uint32_t)time(nullptr);
    settingsSave();
  } else if (!(stop && stop())) {
    WakePlan& p = wakePlan();
    newsTried(p, time(nullptr));
    // At most one more paid question today, two hours from now.
    while (asked && !byHand && p.newsTries < 3) newsTried(p, time(nullptr));
    triedAt = p.newsTriedAt;
    tries = p.newsTries;
  }
  Serial.printf("[news] %d new%s%s\n", count, ok ? "" : ": ", ok ? "" : why.c_str());
  return ok;
}
