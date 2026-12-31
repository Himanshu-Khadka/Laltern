// News from AI apps: fetching it, keeping it on the card, and the schedule.
#pragma once
#include <Arduino.h>
#include <vector>
#include "briefing.h"
#include "inbox.h"
#include "net.h"
#include "schedule.h"

#define NEWS_DIR "/.ezread/news"

// Ready to fetch by itself: a source is chosen and a home network saved.
bool newsOn();
String newsMailAddress();   // where AI apps send mail to
String newsBoxUrl();        // the same mailbox for apps that can call a web address

// The online inbox (see inbox.h). These ask it over the home Wi-Fi, which must
// be joined already.
String inboxAddress();                                      // empty: none is set up
bool inboxGetApps(std::vector<InboxApp>& apps, String& why);  // also opens the inbox
bool inboxGetCode(InboxCode& code, String& why);
bool inboxDisconnect(String& why);                          // all apps
void inboxClose();                                          // deletes everything there

// Fetches what is new from the chosen source and keeps it. count: how many
// briefings came in, 0 when there was nothing new. byHand: the owner pressed
// the button, so an AI is asked even if today's briefing is already here.
bool newsFetch(int& count, String& why, StopFn stop, bool byHand = false);
// Takes one briefing that an app sent straight to the reader.
void newsAccept(Briefing& b);

// Kept briefings, newest first.
int newsCount();
bool newsGet(int index, Briefing& b);
// True when the newest one could not be written because the card is full.
bool newsNotSaved();

// The wake schedule, filled in from the settings.
WakePlan& wakePlan();
