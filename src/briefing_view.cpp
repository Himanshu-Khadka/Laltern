#include "briefing_view.h"
#include "fonts.h"
#include "gfx.h"
#include "layout.h"
#include "schedule.h"

static const int kTop = 58;

static int margin() { return gfxPortrait() ? 34 : 52; }
static int lineHeight(const Font& f) { const int em = f.ascent + f.descent; return em + em / 4; }

static std::string upper(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    unsigned char c = s[i];
    if (c == 0xC3 && i + 1 < s.size()) {  // à..þ to À..Þ
      unsigned char d = s[++i];
      if (d >= 0xA0 && d <= 0xBE && d != 0xB7) d -= 0x20;
      o += (char)c;
      o += (char)d;
    } else {
      o += (char)(c >= 'a' && c <= 'z' ? c - 32 : c);
    }
  }
  return o;
}

// Breaks one paragraph into lines that fit; a word longer than a line is cut.
static std::vector<std::string> wrap(const Font& f, const std::string& s, int maxW) {
  std::vector<std::string> out;
  std::string line;
  int w = 0;
  const int space = glyphAdvance(f, ' ');
  for (size_t p = 0; p < s.size();) {
    while (p < s.size() && s[p] == ' ') p++;
    size_t e = s.find(' ', p);
    if (e == std::string::npos) e = s.size();
    if (e == p) break;
    std::string word = s.substr(p, e - p);
    p = e;
    int ww = gfxTextWidth(f, word.c_str());
    if (!line.empty() && w + space + ww > maxW) { out.push_back(line); line.clear(); w = 0; }
    while (ww > maxW) {
      const char* c = word.c_str();
      const char* end = c + word.size();
      const char* fit = c;
      for (int sum = 0; c < end; fit = c) {
        sum += glyphAdvance(f, utf8Next(c, end));
        if (sum > maxW) break;
      }
      size_t n = fit - word.c_str();
      if (n == 0) n = word.size();
      out.push_back(word.substr(0, n));
      word = word.substr(n);
      ww = gfxTextWidth(f, word.c_str());
    }
    if (word.empty()) continue;
    if (!line.empty()) { line += ' '; w += space; }
    line += word;
    w += ww;
  }
  if (!line.empty()) out.push_back(line);
  return out;
}

std::string briefingSender(const Briefing& b, time_t now) {
  std::string s = "Sent by " + (b.from.empty() ? std::string("your AI assistant") : b.from);
  if (clockKnown(b.at)) {
    const std::string day = clockKnown(now) ? dayText(b.at, now) : "";
    s += "  \xC2\xB7  " + (day.empty() || day == "Today" ? "" : day + ", ") + clockText(b.at);
  }
  return s;
}

BriefingView briefingLayout(const Briefing& b, time_t now, int textSize, int bottom) {
  BriefingView v;
  v.textSize = textSize;
  v.pages.emplace_back();
  const PageStyle st = pageStyle(textSize);
  const Font& body = *st.body;
  const int maxW = gfxWidth() - 2 * margin();
  int y = kTop;  // top of the next line
  auto put = [&](BriefingView::Kind k, const std::string& t, const Font& f, int h, bool stretch) {
    v.pages.back().push_back({k, t, y + (h - (f.ascent + f.descent)) / 2 + f.ascent, stretch});
    y += h;
  };
  auto turn = [&]() { v.pages.emplace_back(); y = kTop + 6; };

  y += 10;
  for (const std::string& l : wrap(serifb28, b.title, maxW)) put(BriefingView::TITLE, l, serifb28, lineHeight(serifb28), false);
  put(BriefingView::SENDER, briefingSender(b, now), sans16, 30, false);
  y += 16;
  const int bh = lineHeight(body), hh = 30;
  for (const Section& s : b.sections) {
    // A heading stays with the first two lines of its text.
    if (y + (s.heading.empty() ? 0 : hh) + (s.text.empty() ? 0 : 2 * bh) > bottom && y > kTop + 6) turn();
    if (!s.heading.empty()) put(BriefingView::HEADING, upper(s.heading), sansb19, hh, false);
    for (size_t p = 0; p < s.text.size();) {
      size_t e = s.text.find('\n', p);
      if (e == std::string::npos) e = s.text.size();
      if (p) y += bh / 4;
      const auto lines = wrap(body, s.text.substr(p, e - p), maxW);
      for (size_t i = 0; i < lines.size(); i++) {
        if (y + bh > bottom) turn();
        put(BriefingView::BODY, lines[i], body, bh, i + 1 < lines.size());
      }
      p = e + 1;
    }
    y += 12;
    if (y < bottom) v.pages.back().push_back({BriefingView::RULE, "", y, false});
    y += 16;
  }
  return v;
}

static void drawStretched(const Font& f, int x, int y, const std::string& s, int maxW) {
  int gaps = 0;
  for (char c : s) if (c == ' ') gaps++;
  const int extra = maxW - gfxTextWidth(f, s.c_str());
  // Leave a line ragged when stretching it would tear holes in it.
  if (gaps == 0 || extra <= 0 || extra > gaps * glyphAdvance(f, ' ') * 3) { gfxText(f, x, y, s.c_str()); return; }
  int gap = 0;
  for (size_t p = 0; p < s.size();) {
    size_t e = s.find(' ', p);
    if (e == std::string::npos) e = s.size();
    x = gfxText(f, x, y, s.c_str() + p, BLACK, e - p);
    x += glyphAdvance(f, ' ') + extra * (gap + 1) / gaps - extra * gap / gaps;
    gap++;
    p = e + 1;
  }
}

void briefingDraw(const BriefingView& v, int page) {
  if (page < 0 || page >= (int)v.pages.size()) return;
  const int x = margin(), w = gfxWidth() - 2 * x;
  const Font& body = *pageStyle(v.textSize).body;
  for (const auto& l : v.pages[page]) {
    switch (l.kind) {
      case BriefingView::TITLE: gfxText(serifb28, x, l.y, l.text.c_str()); break;
      case BriefingView::SENDER: gfxTextFit(sans16, x, l.y, l.text.c_str(), w); break;
      case BriefingView::HEADING: gfxTextFit(sansb19, x, l.y, l.text.c_str(), w); break;
      case BriefingView::BODY:
        if (l.stretch) drawStretched(body, x, l.y, l.text, w);
        else gfxText(body, x, l.y, l.text.c_str());
        break;
      case BriefingView::RULE: gfxHLine(x, l.y, w); break;
    }
  }
}
