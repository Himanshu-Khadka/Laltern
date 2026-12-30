#include "briefing.h"
#include <ArduinoJson.h>
#include <ctype.h>
#include <string.h>
#include <algorithm>

static const size_t kMaxSections = 40;
static const size_t kMaxTitle = 90, kMaxHeading = 60, kMaxFrom = 40;

static std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// Cuts at a character boundary, never inside a UTF-8 sequence.
static std::string cut(std::string s, size_t max) {
  if (s.size() <= max) return s;
  while (max > 0 && ((unsigned char)s[max] & 0xC0) == 0x80) max--;
  s.resize(max);
  return trim(s) + "\xE2\x80\xA6";
}

// Pictures the fonts don't have, and marks that only change how text looks.
static bool skipped(uint32_t c) {
  return c >= 0x1F000 || (c >= 0x2600 && c <= 0x27BF) || (c >= 0x2B00 && c <= 0x2BFF) || (c >= 0xFE00 && c <= 0xFE0F) ||
         (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF || c == 0x20E3;
}

// Keeps valid UTF-8 text and line breaks, drops everything else.
static std::string clean(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size();) {
    const unsigned char c = in[i];
    if (c < 0x80) {
      if (c == '\n' || (c >= 0x20 && c != 0x7F)) out += (char)c;
      else if (c == '\t') out += ' ';
      else if (c == '\r' && (i + 1 >= in.size() || in[i + 1] != '\n')) out += '\n';
      i++;
      continue;
    }
    const int n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
    uint32_t cp = n == 2 ? c & 0x1F : n == 3 ? c & 0x0F : c & 0x07;
    bool ok = n && i + n <= in.size();
    for (int k = 1; ok && k < n; k++) {
      const unsigned char d = in[i + k];
      if ((d & 0xC0) != 0x80) ok = false;
      cp = (cp << 6) | (d & 0x3F);
    }
    if (!ok) { out += '?'; i++; continue; }
    if (cp >= 0xA0 && !skipped(cp)) out.append(in, i, n);
    i += n;
  }
  return out;
}

static std::string oneLine(const std::string& s, size_t max) {
  std::string t;
  for (char c : clean(s)) {
    if (c == '\n') c = ' ';
    if (c != ' ' || (!t.empty() && t.back() != ' ')) t += c;
  }
  return cut(trim(t), max);
}

// Takes out the marks AI apps like to put around words: **bold**, `code`
// and [words](address), which keeps the words.
static std::string plain(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '`') continue;
    if (s[i] == '*' && i + 1 < s.size() && s[i + 1] == '*') { i++; continue; }
    if (s[i] == '[') {
      const size_t e = s.find(']', i);
      if (e != std::string::npos && e + 1 < s.size() && s[e + 1] == '(') {
        const size_t f = s.find(')', e);
        if (f != std::string::npos) {
          out += plain(s.substr(i + 1, e - i - 1));
          i = f;
          continue;
        }
      }
    }
    out += s[i];
  }
  return trim(out);
}

static bool isHeading(const std::string& line, std::string& heading) {
  if (line[0] == '#') {
    heading = plain(line.substr(line.find_first_not_of('#') == std::string::npos ? line.size() : line.find_first_not_of('#')));
    return !heading.empty();
  }
  const bool bold = line.size() > 4 && line.compare(0, 2, "**") == 0 && line.compare(line.size() - 2, 2, "**") == 0 &&
                    line.find("**", 2) == line.size() - 2;
  std::string t = plain(line);
  if (t.empty() || t.size() > kMaxHeading) return false;
  if (t.back() == ':') { heading = trim(t.substr(0, t.size() - 1)); return !heading.empty(); }
  bool letter = false, lower = false;
  for (unsigned char c : t) {
    if (isalpha(c)) letter = true;
    if (islower(c)) lower = true;
  }
  const char last = t.back();
  if (!bold && (lower || !letter || t.size() < 3 || last == '.' || last == '!' || last == '?' || last == ',')) return false;
  heading = t;
  return true;
}

void briefingFromText(const std::string& raw, Briefing& out) {
  const std::string text = clean(raw);
  out.sections.clear();
  Section cur;
  bool joining = false;  // the last line was long, so the next one belongs to it
  auto flush = [&]() {
    while (!cur.text.empty() && cur.text.back() == '\n') cur.text.pop_back();
    if ((!cur.text.empty() || !cur.heading.empty()) && out.sections.size() < kMaxSections) out.sections.push_back(cur);
    cur = Section();
  };
  size_t p = 0;
  bool first = true;
  while (p <= text.size()) {
    size_t e = text.find('\n', p);
    if (e == std::string::npos) e = text.size();
    const std::string rawLine = text.substr(p, e - p);
    p = e + 1;
    std::string line = trim(rawLine);
    if (rawLine == "-- " || line == "--") break;  // a mail signature follows
    if (line.empty() || line == "---" || line == "***" || line == "___") { joining = false; continue; }
    if (first && strncasecmp(line.c_str(), "from:", 5) == 0) {
      out.from = cut(plain(line.substr(5)), kMaxFrom);
      first = false;
      continue;
    }
    first = false;
    std::string h;
    if (!joining && isHeading(line, h)) {
      flush();
      cur.heading = h;
      continue;
    }
    const bool bullet = line.size() > 2 && (line[0] == '-' || line[0] == '*' || line[0] == '+') && line[1] == ' ';
    if (bullet) line = "\xE2\x80\xA2 " + trim(line.substr(2));
    const bool wrapped = rawLine.size() >= 55;  // mail programs break long lines
    line = plain(line);
    if (line.empty()) continue;
    if (!cur.text.empty()) cur.text += joining && !bullet ? ' ' : '\n';
    cur.text += line;
    joining = wrapped;
  }
  flush();
}

static std::string anyOf(JsonObjectConst o, const char* a, const char* b, const char* c = nullptr) {
  for (const char* k : {a, b, c})
    if (k && o[k].is<const char*>()) return o[k].as<const char*>();
  return "";
}

static bool fromJson(JsonObjectConst o, Briefing& out) {
  out.title = oneLine(anyOf(o, "title", "subject"), kMaxTitle);
  out.from = oneLine(anyOf(o, "from", "sender"), kMaxFrom);
  out.at = o["at"] | (int64_t)0;
  for (JsonVariantConst v : o["sections"].as<JsonArrayConst>()) {
    if (out.sections.size() >= kMaxSections) break;
    Section s;
    if (v.is<const char*>()) {
      s.text = v.as<const char*>();
    } else {
      s.heading = oneLine(plain(anyOf(v, "heading", "title")), kMaxHeading);
      s.text = anyOf(v, "text", "body", "content");
    }
    // The same cleaning as plain text, but the heading stays the sender's.
    Briefing part;
    briefingFromText(s.text, part);
    std::string t;
    for (const Section& q : part.sections) {
      if (!q.heading.empty()) t += (t.empty() ? "" : "\n") + q.heading;
      if (!q.text.empty()) t += (t.empty() ? "" : "\n") + q.text;
    }
    s.text = t;
    if (!s.text.empty() || !s.heading.empty()) out.sections.push_back(s);
  }
  if (out.sections.empty()) {
    Briefing part;
    briefingFromText(anyOf(o, "text", "message", "body"), part);
    out.sections = part.sections;
    if (out.from.empty()) out.from = part.from;
  }
  return !out.sections.empty();
}

bool briefingParse(const std::string& body, Briefing& out, std::string& why, size_t longest) {
  if (body.size() > longest) { why = "the message is longer than 16 KB"; return false; }
  Briefing b;
  const size_t start = body.find_first_not_of(" \t\r\n");
  if (start == std::string::npos) { why = "the message is empty"; return false; }
  if (body[start] == '{') {
    JsonDocument doc;
    if (deserializeJson(doc, body)) { why = "the JSON could not be read"; return false; }
    if (!fromJson(doc.as<JsonObjectConst>(), b)) { why = "there is no text in it"; return false; }
  } else {
    briefingFromText(body, b);
    if (b.sections.empty()) { why = "there is no text in it"; return false; }
  }
  if (b.title.empty()) b.title = "Briefing";
  out = b;
  return true;
}

bool briefingFromAnswer(const std::string& text, Briefing& out) {
  Briefing b;
  size_t from = 0;
  // Some words of welcome may come before the title; they are left out.
  for (size_t p = 0, lines = 0; p < text.size() && lines < 12; lines++) {
    size_t e = text.find('\n', p);
    if (e == std::string::npos) e = text.size();
    const std::string l = text.substr(p, e - p);
    const size_t t = l.find_first_not_of(" \t*#");
    p = e + 1;
    if (t == std::string::npos || strncasecmp(l.c_str() + t, "title:", 6)) continue;
    b.title = oneLine(plain(l.substr(t + 6)), kMaxTitle);
    while (!b.title.empty() && b.title[0] == '*') b.title.erase(0, 1);
    b.title = trim(b.title);
    from = p < text.size() ? p : text.size();
    break;
  }
  std::string body = text.substr(from);
  if (body.size() > kMaxNews) body = cut(body, kMaxNews);
  briefingFromText(body, b);
  if (b.sections.empty()) return false;
  if (b.title.empty()) b.title = "Briefing";
  out = b;
  return true;
}

std::string briefingToJson(const Briefing& b) {
  JsonDocument doc;
  doc["title"] = b.title;
  doc["from"] = b.from;
  doc["at"] = (int64_t)b.at;
  JsonArray arr = doc["sections"].to<JsonArray>();
  for (const Section& s : b.sections) {
    JsonObject o = arr.add<JsonObject>();
    o["heading"] = s.heading;
    o["text"] = s.text;
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

std::vector<Briefing> mailboxNew(const std::string& lines, time_t after) {
  std::vector<Briefing> out;
  for (size_t p = 0; p < lines.size();) {
    size_t e = lines.find('\n', p);
    if (e == std::string::npos) e = lines.size();
    const std::string line = lines.substr(p, e - p);
    p = e + 1;
    JsonDocument doc;
    if (line.empty() || deserializeJson(doc, line)) continue;
    if (strcmp(doc["event"] | "", "message")) continue;
    const time_t at = doc["time"] | (int64_t)0;
    if (at <= after) continue;
    Briefing b;
    std::string why;
    if (!briefingParse(doc["message"] | "", b, why)) continue;
    const std::string title = oneLine(plain(doc["title"] | ""), kMaxTitle);
    if (!title.empty()) b.title = title;
    b.at = at;
    out.push_back(b);
  }
  std::stable_sort(out.begin(), out.end(), [](const Briefing& a, const Briefing& b) { return a.at < b.at; });
  if (out.size() > 5) out.erase(out.begin(), out.end() - 5);
  return out;
}

bool keyMatches(const std::string& given, const std::string& wanted) {
  if (wanted.size() < 16) return false;  // no key set: nobody gets in
  unsigned char diff = given.size() != wanted.size();
  for (size_t i = 0; i < wanted.size(); i++) diff |= (unsigned char)wanted[i] ^ (unsigned char)(i < given.size() ? given[i] : 0);
  return diff == 0;
}

std::string bearerKey(const std::string& h) {
  return strncasecmp(h.c_str(), "bearer ", 7) == 0 ? trim(h.substr(7)) : "";
}

static bool homeHost(const std::string& host) {
  int a, b, c, d;
  char rest;
  if (sscanf(host.c_str(), "%3d.%3d.%3d.%3d%c", &a, &b, &c, &d, &rest) == 4) {
    if (a > 255 || b > 255 || c > 255 || d > 255) return false;
    return a == 10 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31);
  }
  return host.size() > 6 && host.compare(host.size() - 6, 6, ".local") == 0;
}

bool newsAddressOk(const std::string& url) {
  if (url.size() > 400) return false;
  for (unsigned char c : url) if (c <= 0x20 || c >= 0x7F || c == '"' || c == '<' || c == '>' || c == '\\') return false;
  const bool https = url.compare(0, 8, "https://") == 0;
  if (!https && url.compare(0, 7, "http://") != 0) return false;
  const size_t from = https ? 8 : 7;
  std::string host = url.substr(from, url.find_first_of("/?#", from) - from);
  if (host.find('@') != std::string::npos) return false;
  host = host.substr(0, host.find(':'));
  if (host.empty() || host.find('.') == std::string::npos) return false;
  return https || homeHost(host);
}

uint32_t textFingerprint(const std::string& s) {
  uint32_t h = 2166136261u;
  for (unsigned char c : s) { h ^= c; h *= 16777619u; }
  return h;
}
