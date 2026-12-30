// The two screens of the Wi-Fi portal.
#pragma once
#include <string>

struct PortalView {
  bool own = false;      // EZREAD's own network instead of the home network
  bool joining = false, joined = false;  // the home network
  bool saved = false;    // a home network is saved
  std::string ssid;      // the home network, saved or being joined
  std::string qr, url, code;             // the page there, and the code to type
  std::string ownName, ownPass, ownUrl;
  std::string note;      // why joining did not work
  std::string event;     // "Received Dune.epub"
  int received = 0;
};
void uiPortal(const PortalView& v);
