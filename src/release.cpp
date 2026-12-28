#include "release.h"
#include <ArduinoJson.h>
#include <ctype.h>

std::string releaseInfoUrl(const char* repo) {
  return std::string("https://github.com/") + repo + "/releases/latest/download/" RELEASE_INFO_FILE;
}

// Asks for the file of that exact version, so a release that appears between
// the two downloads cannot mix them up.
std::string releaseAppUrl(const char* repo, const Release& r) {
  return std::string("https://github.com/") + repo + "/releases/download/v" + r.version + "/" RELEASE_APP_FILE;
}

static bool versionNumbers(const std::string& v, uint32_t out[3]) {
  const char* p = v.c_str();
  for (int i = 0; i < 3; i++) {
    if (!isdigit((unsigned char)*p)) return false;
    uint32_t n = 0;
    int digits = 0;
    while (isdigit((unsigned char)*p)) {
      if (++digits > 6) return false;
      n = n * 10 + (*p++ - '0');
    }
    out[i] = n;
    if (i < 2 && *p++ != '.') return false;
  }
  return *p == 0;
}

int versionCompare(const std::string& a, const std::string& b) {
  uint32_t x[3], y[3];
  const bool okA = versionNumbers(a, x), okB = versionNumbers(b, y);
  if (!okA || !okB) return (int)okA - (int)okB;
  for (int i = 0; i < 3; i++)
    if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
  return 0;
}

bool releaseParse(const std::string& json, uint32_t maxSize, Release& out) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) return false;
  Release r;
  r.version = doc["version"] | "";
  r.sha256 = doc["sha256"] | "";
  r.size = doc["size"] | 0u;
  uint32_t n[3];
  if (!versionNumbers(r.version, n)) return false;
  if (r.size < 100000 || r.size > maxSize) return false;
  if (r.sha256.size() != 64) return false;
  for (char c : r.sha256)
    if (!isxdigit((unsigned char)c)) return false;
  out = r;
  return true;
}

bool updatePowerOk(int battery, bool usbPower, int least) {
  // An unknown level means there is no power chip to ask, so don't block on it.
  return usbPower || battery < 0 || battery >= least;
}

bool updateByItself(const Release& r, const UpdateState& s) {
  if (versionCompare(r.version, s.running) <= 0) return false;
  if (r.version == s.tried && s.tries >= kMaxTries) return false;
  return updatePowerOk(s.battery, s.usbPower, 40);
}
