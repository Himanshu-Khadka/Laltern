#include "radio.h"
#include <WiFi.h>
#include <esp_mac.h>
#include "board.h"

static bool own = false, home = false;

static void mode() {
  WiFi.persistent(false);
  WiFi.mode(own && home ? WIFI_AP_STA : own ? WIFI_AP : home ? WIFI_STA : WIFI_OFF);
}

// Lets go of the network EZREAD is on or is still trying to join.
static void letGo() {
  if (!home) return;
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false, false, 1000);
  delay(200);  // the radio takes no new network while it is still busy with the old one
}

void radioJoin(const String& ssid, const String& pass) {
  letGo();
  home = true;
  WiFi.setHostname("ezread");
  mode();
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), pass.length() ? pass.c_str() : nullptr);
}

void radioLeave() {
  letGo();
  home = false;
  mode();
}

bool radioHomeUp(const String& ssid) { return home && WiFi.status() == WL_CONNECTED && WiFi.SSID() == ssid; }
IPAddress radioHomeIp() { return WiFi.localIP(); }

bool radioOwnStart(const String& name, const String& pass) {
  if (own) return true;
  own = true;
  mode();
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  if (WiFi.softAP(name.c_str(), pass.c_str(), 6, 0, 4)) return true;
  own = false;
  mode();
  return false;
}

void radioOwnStop() {
  if (!own) return;
  WiFi.softAPdisconnect(false);
  own = false;
  mode();
}

IPAddress radioOwnIp() { return own ? WiFi.softAPIP() : IPAddress(); }

String radioOwnName() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char name[20];
  snprintf(name, sizeof name, "%s-%02X%02X", EZREAD_NAME, mac[4], mac[5]);
  return name;
}

void radioOff() {
  if (own) WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  own = home = false;
}
