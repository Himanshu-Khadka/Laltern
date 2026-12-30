// The online inbox: AI apps leave the news there on the plan their owner
// already has, and EZREAD picks it up when it wakes. The inbox itself is in
// the folder inbox/ of this repository.
//
// This part reads its answers. Nothing here touches the hardware, so it is
// tested on a computer.
#pragma once
#include <string>
#include <vector>
#include "briefing.h"

// Where the inbox is, without a slash at the end.
extern const char kInboxAddress[];

struct InboxNews {
  std::string mark;             // sent along next time, so that the inbox forgets these
  std::vector<Briefing> news;   // oldest first
};
// What GET /v1/news answers.
bool inboxNews(const std::string& json, InboxNews& out);

struct InboxApp { std::string name; long since = 0; };
// What POST /v1/reader answers: the connected apps.
bool inboxApps(const std::string& json, std::vector<InboxApp>& out);

struct InboxCode {
  std::string code;     // like ABCD-EFGH
  std::string address;  // what the owner gives the app
  int minutes = 0;
};
// What POST /v1/code answers.
bool inboxCode(const std::string& json, InboxCode& out);

// An inbox of the owner's own: https anywhere, plain http only at home, and
// only the name of a server.
bool inboxAddressOk(const std::string& url);
