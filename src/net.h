// The home Wi-Fi network and downloads from the internet.
#pragma once
#include <Arduino.h>
#include <functional>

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
};
// Fetches an address. https is always checked against the built-in list of
// certificate authorities. Also sets the clock from the server's answer.
bool netGet(const String& url, Download& d, String& why);
bool netGetText(const String& url, const String& key, uint32_t maxSize, String& out, String& why, StopFn stop = nullptr);
