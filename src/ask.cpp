#include "ask.h"
#include <ArduinoJson.h>
#include <ctype.h>
#include <string.h>

static const size_t kMaxLine = 256 * 1024;  // longer ones are search results, never the briefing
static const size_t kMaxAnswer = 64 * 1024;

const AskInfo& askInfo(int s) {
  static const AskInfo k[ASK_COUNT] = {
      {"Claude", "api.anthropic.com", "claude-sonnet-5-6"},
      {"ChatGPT", "api.openai.com", "gpt-6.2-sol"},
      {"Grok", "api.x.ai", "grok-4.7"},
      {"Gemini", "generativelanguage.googleapis.com", "gemini-3.8-flash"},
  };
  return k[s >= 0 && s < ASK_COUNT ? s : 0];
}

bool askKeyOk(const std::string& key) {
  if (key.size() < 10 || key.size() > 300) return false;
  for (unsigned char c : key)
    if (c <= 0x20 || c >= 0x7F) return false;
  return true;
}

bool askModelOk(const std::string& m) {
  if (m.size() > 60) return false;
  for (unsigned char c : m)
    if (!isalnum(c) && !strchr(".-_:", c)) return false;
  return true;
}

static std::string question(const std::string& what, time_t now) {
  std::string q = "Write a briefing";
  if (now) {
    struct tm tm;
    localtime_r(&now, &tm);
    char day[48];
    strftime(day, sizeof day, "%A, %B %d, %Y", &tm);
    q += std::string(" for ") + day;
  }
  q += ".\n\nWhat I want to read:\n";
  q += what.empty() ? "The most important news of the last 24 hours: the world, technology and AI." : what;
  q += "\n\nLook up on the web whatever may have changed, and only write what you found there. "
       "It is shown on a small black-and-white reading screen, so answer with the briefing alone, in this form:\n"
       "- The first line is \"Title: \" and a title of two to five words.\n"
       "- Each section starts with a line \"# \" and a heading of one to three words.\n"
       "- Under it, short plain sentences or lines that start with \"- \". Name the source in a few words where it matters.\n"
       "- No links, tables, pictures or emoji, nothing before the title and nothing after the last section.\n"
       "- At most 350 words in all.";
  return q;
}

AskRequest askBuild(int service, const std::string& key, const std::string& model, const std::string& what, time_t now) {
  const AskInfo& info = askInfo(service);
  const std::string m = model.empty() ? info.model : model;
  const std::string q = question(what, now);
  AskRequest r;
  r.headers.push_back({"Content-Type", "application/json"});
  JsonDocument d;
  if (service == ASK_CLAUDE) {
    r.url = std::string("https://") + info.host + "/v1/messages";
    r.headers.push_back({"x-api-key", key});
    r.headers.push_back({"anthropic-version", "2026-10-21"});
    d["model"] = m;
    d["max_tokens"] = 16000;
    d["stream"] = true;
    d["output_config"]["effort"] = "low";
    JsonObject t = d["tools"].add<JsonObject>();
    t["type"] = "web_search_20260318";
    t["name"] = "web_search";
    t["max_uses"] = 5;
    t["response_inclusion"] = "excluded";  // the search results themselves are not needed here
    JsonObject u = d["messages"].add<JsonObject>();
    u["role"] = "user";
    u["content"] = q;
  } else if (service == ASK_GEMINI) {
    r.url = std::string("https://") + info.host + "/v1beta/models/" + m + ":streamGenerateContent?alt=sse";
    r.headers.push_back({"x-goog-api-key", key});
    d["contents"][0]["role"] = "user";
    d["contents"][0]["parts"][0]["text"] = q;
    d["tools"][0]["google_search"].to<JsonObject>();
  } else {
    r.url = std::string("https://") + info.host + "/v1/responses";
    r.headers.push_back({"Authorization", "Bearer " + key});
    d["model"] = m;
    d["stream"] = true;
    d["store"] = false;
    d["input"][0]["role"] = "user";
    d["input"][0]["content"] = q;
    d["tools"][0]["type"] = "web_search";
    if (service == ASK_GROK) d["include"][0] = "no_inline_citations";
    else if (m.compare(0, 4, "gpt-") == 0) d["reasoning"]["effort"] = "low";
  }
  serializeJson(d, r.body);
  return r;
}

void AskReader::feed(const char* p, size_t n) {
  for (size_t i = 0; i < n && !over; i++) {
    if (p[i] == '\n') {
      if (!skipping && line.compare(0, 5, "data:") == 0) event(line.c_str() + 5, line.size() - 5);
      line.clear();
      skipping = false;
    } else if (!skipping) {
      line += p[i];
      if (line.size() > kMaxLine) { skipping = true; std::string().swap(line); }
    }
  }
}

// Only what is needed is taken out of each event, so long lists of search
// results take no room.
static const JsonDocument& wanted() {
  static JsonDocument f;
  if (f.isNull()) {
    f["type"] = true;
    f["delta"] = true;
    f["content_block"]["type"] = true;
    f["error"] = true;
    f["message"] = true;
    f["item"]["type"] = true;
    f["response"]["error"]["message"] = true;
    f["response"]["incomplete_details"]["reason"] = true;
    f["response"]["output"][0]["type"] = true;
    f["response"]["output"][0]["content"][0]["type"] = true;
    f["response"]["output"][0]["content"][0]["text"] = true;
    f["candidates"][0]["finishReason"] = true;
    f["candidates"][0]["content"]["parts"][0]["text"] = true;
    f["candidates"][0]["content"]["parts"][0]["thought"] = true;
    f["promptFeedback"]["blockReason"] = true;
  }
  return f;
}

static std::string messageOf(JsonVariantConst v) {
  if (v.is<const char*>()) return v.as<const char*>();
  if (v["message"].is<const char*>()) return v["message"].as<const char*>();
  return "";
}

void AskReader::event(const char* json, size_t n) {
  JsonDocument d;
  if (deserializeJson(d, json, n, DeserializationOption::Filter(wanted()))) return;  // "[DONE]" and the like
  const std::string type = d["type"] | "";
  if (service == ASK_GEMINI) {
    if (!d["error"].isNull()) { problem = messageOf(d["error"]); over = true; return; }
    if (d["promptFeedback"]["blockReason"].is<const char*>()) stop = "refusal";
    for (JsonObjectConst p : d["candidates"][0]["content"]["parts"].as<JsonArrayConst>())
      if (!(p["thought"] | false)) text += p["text"] | "";
    const char* f = d["candidates"][0]["finishReason"] | "";
    if (*f) stop = !strcmp(f, "STOP") ? "end" : !strcmp(f, "MAX_TOKENS") ? "length" : "refusal";
  } else if (service == ASK_CLAUDE) {
    if (type == "content_block_start") {
      // What is written before or between searches is not the briefing yet.
      const std::string b = d["content_block"]["type"] | "";
      if (b.find("tool") != std::string::npos) text.clear();
    } else if (type == "content_block_delta") {
      if (!strcmp(d["delta"]["type"] | "", "text_delta")) text += d["delta"]["text"] | "";
    } else if (type == "message_delta") {
      if (d["delta"]["stop_reason"].is<const char*>()) stop = d["delta"]["stop_reason"].as<const char*>();
    } else if (type == "message_stop") {
      over = true;
    } else if (type == "error") {
      problem = messageOf(d["error"]);
      over = true;
    }
  } else {
    if (type == "response.output_item.added") {
      if (!strcmp(d["item"]["type"] | "", "message")) text.clear();
    } else if (type == "response.output_text.delta") {
      text += d["delta"] | "";
    } else if (type == "response.completed" || type == "response.incomplete") {
      // The whole answer once more: better than the pieces if one got lost.
      std::string whole;
      for (JsonObjectConst o : d["response"]["output"].as<JsonArrayConst>()) {
        if (strcmp(o["type"] | "", "message")) continue;
        whole.clear();
        for (JsonObjectConst c : o["content"].as<JsonArrayConst>())
          if (!strcmp(c["type"] | "", "output_text")) whole += c["text"] | "";
          else if (!strcmp(c["type"] | "", "refusal")) stop = "refusal";
      }
      if (!whole.empty()) text = whole;
      if (!strcmp(d["response"]["incomplete_details"]["reason"] | "", "content_filter")) stop = "refusal";
      over = true;
    } else if (type == "response.failed") {
      problem = messageOf(d["response"]["error"]);
      if (problem.empty()) problem = "it could not finish";
      over = true;
    } else if (type == "error") {
      problem = messageOf(d["error"]);
      if (problem.empty()) problem = messageOf(d.as<JsonVariantConst>());
      over = true;
    }
  }
  if (text.size() > kMaxAnswer) { text.resize(kMaxAnswer); over = true; }
}

static std::string shorten(std::string s) {
  for (char& c : s)
    if ((unsigned char)c < 0x20) c = ' ';
  if (s.size() > 140) {
    size_t n = 137;
    while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    s = s.substr(0, n) + "...";
  }
  while (!s.empty() && (s.back() == '.' || s.back() == ' ') && s.size() < 137) s.pop_back();
  return s;
}

bool AskReader::result(std::string& out, std::string& why) {
  const std::string name = askInfo(service).name;
  // A last line without a line break after it.
  if (!over && !skipping && line.compare(0, 5, "data:") == 0) event(line.c_str() + 5, line.size() - 5);
  line.clear();
  if (!problem.empty()) { why = name + " says: " + shorten(problem); return false; }
  if (stop == "refusal") { why = name + " declined to write it"; return false; }
  if (stop == "pause_turn") { why = name + " did not finish in time"; return false; }
  if (service == ASK_GEMINI ? stop.empty() : !over) { why = "the answer from " + name + " broke off"; return false; }
  if (text.find_first_not_of(" \t\r\n") == std::string::npos) { why = name + " sent no text"; return false; }
  out = text;
  return true;
}

std::string askProblem(int service, int code, const std::string& body, const std::string& model) {
  const AskInfo& info = askInfo(service);
  const std::string name = info.name;
  std::string said;
  JsonDocument d;
  if (!deserializeJson(d, body)) {
    JsonVariantConst v = d.is<JsonArrayConst>() ? d.as<JsonArrayConst>()[0] : d.as<JsonVariantConst>();
    said = messageOf(v["error"]);
    if (said.empty()) said = messageOf(v);
  }
  if (code == 401) return name + " did not accept the key";
  if (code == 404) return name + " does not know the model \"" + (model.empty() ? info.model : model) + "\"";
  if (!said.empty()) return name + " says: " + shorten(said);
  if (code == 403) return name + " did not allow it with this key";
  if (code == 429) return "the limit or the credit of the key for " + name + " is used up";
  return name + " answered " + std::to_string(code);
}
