#include "layout.h"
#include <string.h>
#include "gfx.h"
#include "fonts.h"
#include "board.h"

static const char* const kNames[] = {"Small", "Medium", "Large", "Extra large"};

int pageStyleCount() { return 4; }
const char* pageStyleName(int size) { return kNames[size < 0 || size > 3 ? 1 : size]; }

PageStyle pageStyle(int size) {
  static const Font* body[] = {&serif20, &serif24, &serif28, &serif34};
  static const Font* head[] = {&serifb24, &serifb28, &serifb34, &serifb34};
  if (size < 0 || size > 3) size = 1;
  PageStyle s;
  s.body = body[size];
  s.heading = head[size];
  const int margin = gfxPortrait() ? 34 : 52;
  s.left = margin;
  s.width = gfxWidth() - 2 * margin;
  s.top = 50;
  s.bottom = gfxHeight() - 42;
  const int em = s.body->ascent + s.body->descent;
  s.lineH = em + em / 4;
  const int hem = s.heading->ascent + s.heading->descent;
  s.headLineH = hem + hem / 5;
  s.paraGap = em / 3;
  return s;
}

namespace {

struct Token {
  int start, end;   // byte range in the buffer
  int width;        // pixels
  bool space;       // a space comes before this token
};

const int kMaxTokens = 160;

inline bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r'; }

bool isBreakAfter(uint32_t cp) { return cp == '-' || cp == 0x2014 || cp == 0x2013 || cp == '/'; }

// Collect the tokens of one line starting at p (inside a paragraph that ends
// at pend). Returns the number of tokens; *next gets where the next line
// starts; *lineEnds says the paragraph ends with this line.
int fillLine(const char* buf, int p, int pend, const Font& f, int maxW, Token* tok,
             int* next, bool* lastLine, bool* cutShort) {
  int n = 0, w = 0;
  const int spaceW = glyphAdvance(f, ' ');
  *cutShort = false;
  bool space = false;
  while (p < pend && isSpace(buf[p])) p++;
  while (p < pend) {
    if (isSpace(buf[p])) {
      space = true;
      while (p < pend && isSpace(buf[p])) p++;
      continue;
    }
    // Measure one token: up to a space or just after a dash.
    const int tStart = p;
    int tw = 0;
    const char* q = buf + p;
    const char* end = buf + pend;
    int lastFit = p;  // for breaking an over-long word
    int fitW = 0;
    while (q < end && !isSpace(*q)) {
      uint32_t cp = utf8Next(q, end);
      tw += glyphAdvance(f, cp);
      if (tw <= maxW) { lastFit = q - buf; fitW = tw; }
      if (isBreakAfter(cp)) break;
    }
    int tEnd = q - buf;
    const int gap = (n > 0 && space) ? spaceW : 0;
    if (n > 0 && w + gap + tw > maxW) {
      *next = tStart;
      *lastLine = false;
      return n;
    }
    if (n == 0 && tw > maxW) {  // a single word wider than the line
      tEnd = lastFit > tStart ? lastFit : tStart + 1;
      tw = fitW;
      tok[n++] = {tStart, tEnd, tw, false};
      *next = tEnd;
      *lastLine = false;
      return n;
    }
    tok[n++] = {tStart, tEnd, tw, n > 0 && space};
    w += gap + tw;
    space = false;
    p = tEnd;
    if (n == kMaxTokens) {
      *next = p;
      *lastLine = p >= pend;
      return n;
    }
  }
  *next = p;
  *lastLine = true;
  return n;
}

}  // namespace

int layoutPage(const char* buf, int len, bool atEnd, const PageStyle& st, bool draw) {
  Token tok[kMaxTokens];
  int pos = 0;
  int y = st.top;
  bool content = false;
  while (pos < len) {
    const char c = buf[pos];
    if (c == '\f') {
      if (content) return pos + 1;
      pos++;
      continue;
    }
    if (c == '\n') {  // empty paragraph
      if (content) y += st.paraGap;
      pos++;
      continue;
    }
    const bool heading = (c == '\x01');
    if (heading) pos++;
    const Font& f = heading ? *st.heading : *st.body;
    const int lh = heading ? st.headLineH : st.lineH;
    // Find the paragraph end.
    int pend = pos;
    while (pend < len && buf[pend] != '\n' && buf[pend] != '\f') pend++;
    const bool openEnded = (pend >= len && !atEnd);  // the paragraph runs past the window
    if (heading && content) y += lh / 2;
    const int paraStart = heading ? pos - 1 : pos;
    int lineStart = pos;
    while (true) {
      int next;
      bool last, cut;
      int n = fillLine(buf, lineStart, pend, f, st.width, tok, &next, &last, &cut);
      if (openEnded && next >= pend) {
        // We cannot know where this line really ends; stop the page here.
        if (!content) {
          // Should not happen with a big enough window; take what we have.
        } else {
          return lineStart == pos && heading ? paraStart : lineStart;
        }
      }
      if (n == 0) { lineStart = next; break; }
      if (y + lh > st.bottom) {
        if (!content) {
          // Nothing fits (should not happen); force progress.
        } else {
          return (lineStart == pos && heading) ? paraStart : lineStart;
        }
      }
      if (draw) {
        const int asc = f.ascent;
        const int baseline = y + (lh - (f.ascent + f.descent)) / 2 + asc;
        int words = 0, gaps = 0;
        for (int i = 0; i < n; i++) { words += tok[i].width; if (tok[i].space) gaps++; }
        const int spaceW = glyphAdvance(f, ' ');
        int extra = 0;
        if (!last && !heading && gaps > 0) {
          extra = st.width - words - gaps * spaceW;
          if (extra < 0 || extra > gaps * spaceW * 3) extra = 0;  // too loose: leave ragged
        }
        int x = st.left;
        int gapIndex = 0;
        for (int i = 0; i < n; i++) {
          if (tok[i].space) {
            x += spaceW;
            if (extra > 0) {
              x += (extra * (gapIndex + 1)) / gaps - (extra * gapIndex) / gaps;
            }
            gapIndex++;
          }
          gfxText(f, x, baseline, buf + tok[i].start, BLACK, tok[i].end - tok[i].start);
          x += tok[i].width;
        }
      }
      y += lh;
      content = true;
      lineStart = next;
      if (last) break;
    }
    pos = pend;
    if (pos < len && buf[pos] == '\n') pos++;
    y += heading ? st.paraGap * 2 : st.paraGap;
    if (y >= st.bottom) return pos;
  }
  return pos > 0 ? pos : len;
}
