// Wi-Fi portal for sending books from a phone or computer.
//
// With a home network saved, EZREAD joins it and shows a QR code that opens
// its small web page straight away. The code holds a random pass that is made
// anew each time; without it the page asks for the 4-digit access code.
//
// Without a home network, when it can't be joined, or to change it, EZREAD
// starts its own Wi-Fi network (WPA2, password shown on screen). A new home
// network is only kept once EZREAD has joined it.
//
// Apps and AI agents can also send news here, see README. That takes the news
// key. It works while the portal is open, and when switched on in the settings
// also while EZREAD is on the charger ("listening"). Listening offers nothing
// but news.
#pragma once
#include <Arduino.h>
#include "portal_view.h"

bool portalStart();
void portalStop();
bool portalActive();

bool listenStart();         // the home network must be up
void listenStop();
bool listenActive();
// True once after an app sent a briefing.
bool portalTakeNews();

void portalLoop();          // for both

// What the screen shows. The centre button switches between the code for the
// home network and EZREAD's own network, where the home network is changed.
const PortalView& portalView();
void portalToggle();

int portalReceived();        // books received since the portal opened
uint32_t portalLastActivity();
// True once after something changed that the screen should show.
bool portalTakeChange();
