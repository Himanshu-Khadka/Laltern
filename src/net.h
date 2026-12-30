// The home Wi-Fi network and downloads from the internet.
#pragma once
#include <Arduino.h>
#include <functional>
#include <utility>
#include <vector>

// Called often while waiting; return true to give up (a button was pressed).
typedef std::function<bool()> StopFn;

// Joins the saved home network. False with a reason when that fails.
bool netUp(uint32_t waitMs, String& why, StopFn stop = nullptr);
void netDown();
bool netIsUp();
// Signal for the Wi-Fi mark at the top: 0 = not connected, 1 to 3 = strength.
int netBars();

struct Download {
  uint32_t maxSize = 0;      // refuse more than this
  uint32_t exactSize = 0;    // when set, the answer must have this size
  String key;                // sent as "Authorization: Bearer ..." when set
  std::function<bool(const uint8_t* data, size_t n, uint32_t got)> take;  // false = stop
  StopFn stop;

  // For asking a service: the text to post, and what goes with it. This may
  // cost the owner money, so once it was sent it is never sent again.
  String post;
  std::vector<std::pair<String, String>> headers;
  uint32_t idleMs = 15000;   // longest silence in the middle of an answer
  uint32_t totalMs = 0;      // the whole answer must be here by then, 0 = no limit
  bool enough = false;       // set by take, with false: the rest is not needed
  // Filled in:
  bool sent = false;
  int code = 0;              // the answer's number, 0 when there was none
  String error;              // the start of an answer that was not 200
};
// Fetches an address. https is always checked against the built-in list of
// certificate authorities. Also sets the clock from the server's answer.
// With d.post set it posts instead.
bool netGet(const String& url, Download& d, String& why);
bool netGetText(const String& url, const String& key, uint32_t maxSize, String& out, String& why, StopFn stop = nullptr);
// Learns the time from this server's answer, whatever it is.
bool netGetTime(const String& url);
