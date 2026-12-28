// What GitHub says is the newest version, and whether to take it.
// Nothing here touches the hardware, so it is tested on a computer.
#pragma once
#include <stdint.h>
#include <string>

struct Release {
  std::string version;  // like 1.3.12
  uint32_t size = 0;
  std::string sha256;   // fingerprint of the app file, 64 hex digits
};

// Every version gets these files (see tools/release.py).
#define RELEASE_APP_FILE "EZREAD-app.bin"
#define RELEASE_INFO_FILE "version.json"

std::string releaseInfoUrl(const char* repo);
std::string releaseAppUrl(const char* repo, const Release& r);

// Reads version.json. False (and out untouched) when anything looks wrong.
bool releaseParse(const std::string& json, uint32_t maxSize, Release& out);

// Compares versions number by number: below 0, 0 or above 0.
// Something that is not a version counts as older than everything.
int versionCompare(const std::string& a, const std::string& b);

// How often a version may fail to start before EZREAD stops trying it.
const int kMaxTries = 3;

// Whether the reader installs a version by itself.
struct UpdateState {
  std::string running;
  std::string tried;     // the last version that was installed and undone
  int tries = 0;         // how often that happened
  int battery = -1;      // percent, -1 unknown
  bool usbPower = false;
};
bool updateByItself(const Release& r, const UpdateState& s);
// Enough power to write a new version safely.
bool updatePowerOk(int battery, bool usbPower, int least);
