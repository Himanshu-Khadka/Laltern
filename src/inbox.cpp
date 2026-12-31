#include "inbox.h"
#include <ArduinoJson.h>
#include <ctype.h>

const char kInboxAddress[] = "";

bool inboxNews(const std::string& json, InboxNews& out) {
  JsonDocument d;
  if (deserializeJson(d, json) || !d["news"].is<JsonArrayConst>()) return false;
  InboxNews r;
  r.mark = d["mark"] | "";
  if (r.mark.size() > 40) return false;
  for (char c : r.mark)
    if (!isalnum((unsigned char)c) && c != '.') return false;
  for (JsonVariantConst v : d["news"].as<JsonArrayConst>()) {
    if (r.news.size() == 5) break;
    std::string one, why;
    serializeJson(v, one);
    Briefing b;
    if (one[0] == '{' && briefingParse(one, b, why, 2 * kMaxNews)) r.news.push_back(b);
  }
  out = r;
  return true;
}

static std::string shown(const char* s, size_t max) {
  std::string t;
  for (; s && *s && t.size() < max; s++)
    if ((unsigned char)*s >= 0x20 && *s != 0x7F) t += *s;
  return t;
}

bool inboxApps(const std::string& json, std::vector<InboxApp>& out) {
  JsonDocument d;
  if (deserializeJson(d, json) || !d["apps"].is<JsonArrayConst>()) return false;
  out.clear();
  for (JsonVariantConst v : d["apps"].as<JsonArrayConst>()) {
    if (out.size() == 10) break;
    out.push_back({shown(v["name"] | "", 60), v["since"] | 0L});
  }
  return true;
}

bool inboxCode(const std::string& json, InboxCode& out) {
  JsonDocument d;
  if (deserializeJson(d, json)) return false;
  const std::string c = d["code"] | "";
  if (c.size() != 8) return false;
  for (char x : c)
    if (!isupper((unsigned char)x) && !isdigit((unsigned char)x)) return false;
  out.code = c.substr(0, 4) + "-" + c.substr(4);
  out.address = shown(d["address"] | "", 200);
  out.minutes = d["minutes"] | 0;
  return !out.address.empty();
}

bool inboxAddressOk(const std::string& url) {
  if (!newsAddressOk(url)) return false;
  const size_t host = url.find("://") + 3;
  return url.size() <= 200 && url.find_first_of("/?#@", host) == std::string::npos;
}
