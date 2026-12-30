// The radio while the Wi-Fi page is open: the home network, and EZREAD's own.
#pragma once
#include <Arduino.h>

// Starts joining a home network. Ask radioHomeUp until it says yes.
void radioJoin(const String& ssid, const String& pass);
void radioLeave();
bool radioHomeUp(const String& ssid);  // joined, and it is this network
IPAddress radioHomeIp();

bool radioOwnStart(const String& name, const String& pass);
void radioOwnStop();
IPAddress radioOwnIp();                // 0.0.0.0 while it is off
String radioOwnName();                 // EZREAD-XXXX

void radioOff();
