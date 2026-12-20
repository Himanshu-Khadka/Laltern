// Page layout for book text.
//
// Book text is stored in Laltern's own simple form (see convert.cpp):
//   paragraphs end with '\n', a paragraph that starts with '\x01' is a
//   heading, and '\f' forces a new page (chapter starts).
// The same function both measures pages (draw=false) and draws them, so the
// page index and what appears on screen can never disagree.
#pragma once
#include <stdint.h>
#include "font.h"

struct PageStyle {
  const Font* body;
  const Font* heading;
  int left, top, width, bottom;  // text area; bottom is exclusive
  int lineH;                     // body line pitch
  int headLineH;                 // heading line pitch
  int paraGap;                   // space after a paragraph
};

// Lays out one page from buf[0..len). atEnd says the window reaches the end
// of the book. Returns how many bytes the page used (always > 0 when len > 0).
int layoutPage(const char* buf, int len, bool atEnd, const PageStyle& st, bool draw);

// The style for a text-size setting 0..3.
PageStyle pageStyle(int size);
int pageStyleCount();
const char* pageStyleName(int size);
