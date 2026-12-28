// Drawing into the one-bit framebuffer (bit set = white paper).
// The panel is 800 x 480; drawing coordinates follow the chosen rotation:
//   0 landscape, 1 portrait, 2 landscape flipped, 3 portrait flipped.
#pragma once
#include <stdint.h>
#include "font.h"

enum Ink : uint8_t { BLACK = 0, WHITE = 1 };

extern uint8_t* fb;  // the frame being drawn

bool gfxBegin();
void gfxSetRotation(int r);
int gfxRotation();
bool gfxPortrait();
int gfxWidth();   // 800 in landscape, 480 in portrait
int gfxHeight();
void gfxClear(Ink c = WHITE);
void gfxPixel(int x, int y, Ink c);
void gfxHLine(int x, int y, int w, Ink c = BLACK);
void gfxVLine(int x, int y, int h, Ink c = BLACK);
void gfxRect(int x, int y, int w, int h, Ink c = BLACK, int t = 1);
void gfxFill(int x, int y, int w, int h, Ink c = BLACK);
void gfxDither(int x, int y, int w, int h);  // 50% grey pattern

// UTF-8 helpers.
uint32_t utf8Next(const char*& p, const char* end);
const Glyph* fontGlyph(const Font& f, uint32_t cp);
int glyphAdvance(const Font& f, uint32_t cp);

// Text. y is the baseline. Returns the pen x after drawing.
int gfxText(const Font& f, int x, int y, const char* s, Ink c = BLACK, int len = -1);
int gfxTextWidth(const Font& f, const char* s, int len = -1);
// Draw text cut to maxW pixels with an ellipsis when it does not fit.
int gfxTextFit(const Font& f, int x, int y, const char* s, int maxW, Ink c = BLACK);
void gfxTextCentre(const Font& f, int cx, int y, const char* s, Ink c = BLACK);
void gfxTextRight(const Font& f, int rx, int y, const char* s, Ink c = BLACK);
// Word-wrapped paragraph; returns the baseline after the last line.
int gfxWrap(const Font& f, int x, int y, int maxW, int lineH, const char* s, Ink c = BLACK, int maxLines = 99);

// One-bit picture: rows padded to whole bytes, bit set = black.
struct Bitmap {
  const uint8_t* bits;
  int w, h;
};
// Centred on cx, with its bottom edge at y.
void gfxBitmapCentre(const Bitmap& b, int cx, int y);

void gfxBattery(int x, int y, int percent, bool charging);
// Wi-Fi mark, 24 x 18, y is the top edge. bars: 1 to 3 arcs filled in.
void gfxWifi(int x, int y, int bars);
void gfxQr(const char* text, int x, int y, int scale);
