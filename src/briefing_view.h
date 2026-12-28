// Puts a briefing on the page: title, sender, then the sections, each closed
// with a thin line. Long ones take several pages.
#pragma once
#include <string>
#include <vector>
#include "briefing.h"

struct BriefingView {
  enum Kind : uint8_t { TITLE, SENDER, HEADING, BODY, RULE };
  struct Line {
    Kind kind;
    std::string text;
    int y;         // baseline, or the line itself for RULE
    bool stretch;  // spread the words to both edges
  };
  std::vector<std::vector<Line>> pages;
  int textSize = 1;
};

// textSize as in the settings, 0..3. bottom: where the footer starts.
BriefingView briefingLayout(const Briefing& b, time_t now, int textSize, int bottom);
void briefingDraw(const BriefingView& v, int page);
// "Sent by Grok · Today, 7:00 AM"
std::string briefingSender(const Briefing& b, time_t now);
