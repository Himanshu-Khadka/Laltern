// A briefing: news sent to the reader, as plain text in short sections.
//
// Everything that arrives is treated as text to show. Nothing in it is run,
// opened or followed. Nothing here touches the hardware, so it is tested on a
// computer.
#pragma once
#include <stdint.h>
#include <time.h>
#include <string>
#include <vector>

struct Section {
  std::string heading;  // may be empty
  std::string text;     // paragraphs separated by '\n'
};

struct Briefing {
  std::string title;
  std::string from;     // who sent it, may be empty
  time_t at = 0;        // when it reached the reader's mailbox
  std::vector<Section> sections;
};

const size_t kMaxNews = 16 * 1024;  // longest message EZREAD reads, in bytes

// Reads a message as the API gets it: JSON (see README) or plain text.
// False when there is nothing to show; why says so in a few words.
bool briefingParse(const std::string& body, Briefing& out, std::string& why, size_t longest = kMaxNews);
// Turns a plain message into sections. A heading is a short line in capitals,
// or one that starts with # or ends with a colon.
void briefingFromText(const std::string& text, Briefing& out);
// The answer of an AI that was asked for a briefing: "Title: ..." first.
bool briefingFromAnswer(const std::string& text, Briefing& out);

// The form kept on the memory card.
std::string briefingToJson(const Briefing& b);

// The messages in an answer from an ntfy mailbox that came after `after`,
// oldest first, at most the five newest.
std::vector<Briefing> mailboxNew(const std::string& lines, time_t after);

// Compared in constant time, so the answer time gives nothing away.
bool keyMatches(const std::string& given, const std::string& wanted);
// The key from an "Authorization: Bearer ..." line.
std::string bearerKey(const std::string& header);

// A web address EZREAD may fetch news from: https anywhere, plain http only
// inside the home network.
bool newsAddressOk(const std::string& url);
uint32_t textFingerprint(const std::string& s);
