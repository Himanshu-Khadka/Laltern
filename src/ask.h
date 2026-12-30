// Asking an AI for the briefing, with the owner's own API key.
//
// EZREAD sends one question a day to the service the owner chose, lets it
// search the web, and reads the answer as it is written. Nothing here touches
// the hardware or the network, so it is tested on a computer.
#pragma once
#include <stdint.h>
#include <time.h>
#include <string>
#include <utility>
#include <vector>

enum AskService { ASK_CLAUDE, ASK_OPENAI, ASK_GROK, ASK_GEMINI, ASK_COUNT };

struct AskInfo {
  const char* name;   // shown to the owner and as the sender
  const char* host;
  const char* model;  // used unless the owner names another
};
const AskInfo& askInfo(int service);

bool askKeyOk(const std::string& key);
bool askModelOk(const std::string& model);  // may be empty

struct AskRequest {
  std::string url, body;
  std::vector<std::pair<std::string, std::string>> headers;
};
// what: the owner's own words, empty for the usual news. now: 0 if unknown.
AskRequest askBuild(int service, const std::string& key, const std::string& model, const std::string& what, time_t now);

// Reads the answer piece by piece.
class AskReader {
 public:
  explicit AskReader(int service) : service(service) {}
  void feed(const char* data, size_t n);
  bool finished() const { return over; }
  // The text of the answer. False with a reason when there is none.
  bool result(std::string& text, std::string& why);

 private:
  int service;
  std::string line, text, stop, problem;
  bool skipping = false, over = false;
  void event(const char* json, size_t n);
};

// What went wrong, in words for the owner. body: the answer of the service.
std::string askProblem(int service, int code, const std::string& body, const std::string& model);
