// Wi-Fi portal for sending books from a phone or computer.
//
// EZREAD starts its own Wi-Fi network (WPA2, password shown on screen) and a
// small web page. If a home network is saved, it also joins that network;
// pages opened through the home network ask for the 4-digit access code.
//
// Apps can also send news here, see README. That takes the news key. It works
// while the portal is open, and when switched on in the settings also while
// EZREAD is on the charger ("listening"). Listening offers nothing but news.
#pragma once
#include <Arduino.h>

bool portalStart();
void portalStop();
bool portalActive();

bool listenStart();         // the home network must be up
void listenStop();
bool listenActive();
// True once after an app sent a briefing.
bool portalTakeNews();

void portalLoop();          // for both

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
