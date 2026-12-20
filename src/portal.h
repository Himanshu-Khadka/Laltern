// Wi-Fi portal for sending books from a phone or computer.
//
// Laltern starts its own Wi-Fi network (WPA2, password shown on screen) and a
// small web page. If a home network is saved, it also joins that network;
// pages opened through the home network ask for the 4-digit access code.
#pragma once
#include <Arduino.h>

bool portalStart();
void portalStop();
bool portalActive();
void portalLoop();

String portalApName();
String portalApPassword();
String portalApUrl();
String portalHomeUrl();     // empty until joined
String portalHomeStatus();  // short line about the home network, may be empty

int portalReceived();        // books received since the portal opened
String portalLastEvent();    // e.g. "Received Dune.epub"
uint32_t portalLastActivity();
// True once after something changed that the screen should show.
bool portalTakeChange();
