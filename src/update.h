// New versions of EZREAD from GitHub.
//
// A new version is written into the half of the flash that is not running,
// so a download that stops halfway changes nothing. It is then started on
// trial: only when the screen, the card and the home Wi-Fi work may it stay.
// A crash, a hang or a power cut before that brings the old version back.
// Settings, books, places and bookmarks are kept elsewhere and never touched.
#pragma once
#include <Arduino.h>
#include "net.h"
#include "release.h"

enum AfterUpdate { AFTER_SHOW, AFTER_SLEEP, AFTER_STAY };

// Call first thing in setup(). Starts the clock that undoes a version which
// hangs. True while this start is a trial.
bool updateBegin();
bool updateOnTrial();
// Decides the trial. Does not return when the new version has to go.
void updateFinishTrial(bool screenOk, bool cardOk);
AfterUpdate updateAfter();        // what to do once the trial is over
bool updateJustInstalled();       // this start is the first of a new version
bool updateUndone();              // this start is the first after going back
String updateNote();              // what happened last, for the settings; may be empty

// Asks GitHub for the newest version. newer: whether it is newer than this one.
bool updateCheck(Release& r, bool& newer, String& why, StopFn stop);
UpdateState updateState();
// Downloads, checks and starts the new version. Only returns when it failed.
void updateInstall(const Release& r, AfterUpdate after, String& why, StopFn stop, std::function<void(int percent)> progress);
