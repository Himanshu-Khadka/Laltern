// Bitmap font format used by the generated headers in fonts/.
#pragma once
#include <stdint.h>

struct Glyph {
  uint32_t offset;  // first byte in the font bitmap
  uint8_t w, h;     // bitmap size in pixels
  int8_t xo, yo;    // bitmap top-left relative to the pen on the baseline
  uint8_t adv;      // pen advance in pixels
};

struct Font {
  const uint8_t* bitmap;
  const uint16_t* cps;   // sorted code points
  const Glyph* glyphs;   // same order as cps
  uint16_t count;
  uint8_t ascent, descent;
};
