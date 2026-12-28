#include "gfx.h"
#include <Arduino.h>
#include <string.h>
#include <qrcode.h>
#include "board.h"

uint8_t* fb = nullptr;
static int rot = 0;
static int W = EPD_W, H = EPD_H;

void gfxSetRotation(int r) {
  rot = r & 3;
  W = (rot & 1) ? EPD_H : EPD_W;
  H = (rot & 1) ? EPD_W : EPD_H;
}
int gfxRotation() { return rot; }
bool gfxPortrait() { return rot & 1; }
int gfxWidth() { return W; }
int gfxHeight() { return H; }

bool gfxBegin() {
  if (!fb) fb = (uint8_t*)heap_caps_malloc(EPD_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!fb) fb = (uint8_t*)malloc(EPD_BYTES);
  return fb != nullptr;
}

void gfxClear(Ink c) { memset(fb, c == WHITE ? 0xFF : 0x00, EPD_BYTES); }

void gfxPixel(int x, int y, Ink c) {
  if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) return;
  int px = x, py = y;
  switch (rot) {
    case 1: px = y; py = EPD_H - 1 - x; break;
    case 2: px = EPD_W - 1 - x; py = EPD_H - 1 - y; break;
    case 3: px = EPD_W - 1 - y; py = x; break;
  }
  x = px;
  y = py;
  uint8_t& b = fb[y * EPD_STRIDE + (x >> 3)];
  uint8_t m = 0x80 >> (x & 7);
  if (c == WHITE) b |= m; else b &= ~m;
}

void gfxFill(int x, int y, int w, int h, Ink c) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > W) w = W - x;
  if (y + h > H) h = H - y;
  if (w <= 0 || h <= 0) return;
  for (int yy = y; yy < y + h; yy++)
    for (int xx = x; xx < x + w; xx++) gfxPixel(xx, yy, c);
}

void gfxHLine(int x, int y, int w, Ink c) { gfxFill(x, y, w, 1, c); }
void gfxVLine(int x, int y, int h, Ink c) { gfxFill(x, y, 1, h, c); }

void gfxRect(int x, int y, int w, int h, Ink c, int t) {
  gfxFill(x, y, w, t, c);
  gfxFill(x, y + h - t, w, t, c);
  gfxFill(x, y, t, h, c);
  gfxFill(x + w - t, y, t, h, c);
}

void gfxDither(int x, int y, int w, int h) {
  for (int yy = y; yy < y + h; yy++)
    for (int xx = x; xx < x + w; xx++)
      if (((xx + yy) & 1) == 0) gfxPixel(xx, yy, BLACK);
}

void gfxBitmapCentre(const Bitmap& b, int cx, int y) {
  const int stride = (b.w + 7) / 8, x0 = cx - b.w / 2, y0 = y - b.h;
  for (int row = 0; row < b.h; row++)
    for (int col = 0; col < b.w; col++)
      if (b.bits[row * stride + (col >> 3)] & (0x80 >> (col & 7))) gfxPixel(x0 + col, y0 + row, BLACK);
}

uint32_t utf8Next(const char*& p, const char* end) {
  const uint8_t* s = (const uint8_t*)p;
  if (p >= end) return 0;
  uint32_t c = s[0];
  int n = 0;
  if (c < 0x80) { p += 1; return c; }
  if ((c & 0xE0) == 0xC0) { c &= 0x1F; n = 1; }
  else if ((c & 0xF0) == 0xE0) { c &= 0x0F; n = 2; }
  else if ((c & 0xF8) == 0xF0) { c &= 0x07; n = 3; }
  else { p += 1; return '?'; }
  for (int i = 1; i <= n; i++) {
    if (p + i >= end || (s[i] & 0xC0) != 0x80) { p += i; return '?'; }
    c = (c << 6) | (s[i] & 0x3F);
  }
  p += n + 1;
  return c;
}

static uint32_t substitute(uint32_t cp) {
  switch (cp) {
    case 0x2010: case 0x2011: case 0x2012: case 0x2212: return '-';
    case 0x2015: return 0x2014;
    case 0x2032: case 0x02BC: return 0x2019;
    case 0x2033: return 0x201D;
    case 0x00AD: case 0x200B: case 0x200C: case 0x200D: case 0xFEFF: return 0;
    case 0x2002: case 0x2003: case 0x2009: case 0x200A: case 0x202F: case 0x3000: return ' ';
    case 0x2024: return '.';
    case 0x2043: case 0x2219: case 0x00B7: return 0x2022;
  }
  return '?';
}

const Glyph* fontGlyph(const Font& f, uint32_t cp) {
  for (int pass = 0; pass < 2; pass++) {
    int lo = 0, hi = f.count - 1;
    while (lo <= hi) {
      int mid = (lo + hi) >> 1;
      uint32_t v = f.cps[mid];
      if (v == cp) return &f.glyphs[mid];
      if (v < cp) lo = mid + 1; else hi = mid - 1;
    }
    cp = substitute(cp);
    if (cp == 0) return nullptr;
  }
  return nullptr;
}

int glyphAdvance(const Font& f, uint32_t cp) {
  const Glyph* g = fontGlyph(f, cp);
  return g ? g->adv : 0;
}

static void drawGlyph(const Font& f, const Glyph* g, int x, int y, Ink c) {
  const uint8_t* bits = f.bitmap + g->offset;
  int gx = x + g->xo, gy = y + g->yo;
  uint32_t bit = 0;
  for (int row = 0; row < g->h; row++) {
    for (int col = 0; col < g->w; col++, bit++) {
      if (bits[bit >> 3] & (0x80 >> (bit & 7))) gfxPixel(gx + col, gy + row, c);
    }
  }
}

int gfxText(const Font& f, int x, int y, const char* s, Ink c, int len) {
  const char* end = s + (len < 0 ? strlen(s) : len);
  while (s < end) {
    uint32_t cp = utf8Next(s, end);
    const Glyph* g = fontGlyph(f, cp);
    if (!g) continue;
    drawGlyph(f, g, x, y, c);
    x += g->adv;
  }
  return x;
}

int gfxTextWidth(const Font& f, const char* s, int len) {
  const char* end = s + (len < 0 ? strlen(s) : len);
  int w = 0;
  while (s < end) w += glyphAdvance(f, utf8Next(s, end));
  return w;
}

int gfxTextFit(const Font& f, int x, int y, const char* s, int maxW, Ink c) {
  if (gfxTextWidth(f, s) <= maxW) return gfxText(f, x, y, s, c);
  const int ell = glyphAdvance(f, 0x2026);
  const char* p = s;
  const char* end = s + strlen(s);
  int w = 0;
  const char* cut = s;
  while (p < end) {
    int a = glyphAdvance(f, utf8Next(p, end));
    if (w + a + ell > maxW) break;
    w += a;
    cut = p;
  }
  int nx = gfxText(f, x, y, s, c, cut - s);
  const char* e = "\xE2\x80\xA6";
  return gfxText(f, nx, y, e, c);
}

void gfxTextCentre(const Font& f, int cx, int y, const char* s, Ink c) {
  gfxText(f, cx - gfxTextWidth(f, s) / 2, y, s, c);
}

void gfxTextRight(const Font& f, int rx, int y, const char* s, Ink c) {
  gfxText(f, rx - gfxTextWidth(f, s), y, s, c);
}

int gfxWrap(const Font& f, int x, int y, int maxW, int lineH, const char* s, Ink c, int maxLines) {
  const char* p = s;
  int lines = 0;
  while (*p && lines < maxLines) {
    while (*p == ' ') p++;
    if (*p == '\n') {  // empty line
      y += lineH;
      lines++;
      p++;
      continue;
    }
    const char* lineStart = p;
    const char* lastBreak = nullptr;
    int w = 0;
    const char* q = p;
    const char* end = p + strlen(p);
    while (q < end && *q != '\n') {
      const char* before = q;
      uint32_t cp = utf8Next(q, end);
      if (cp == ' ') lastBreak = before;
      w += glyphAdvance(f, cp);
      if (w > maxW) {
        q = lastBreak ? lastBreak : before;
        break;
      }
    }
    if (q == lineStart) q = lineStart + 1;  // always make progress
    gfxText(f, x, y, lineStart, c, q - lineStart);
    y += lineH;
    lines++;
    p = q;
    if (*p == '\n') p++;
  }
  return y;
}

void gfxBattery(int x, int y, int percent, bool charging) {
  // 34 x 16 outline with a nub; y is the top edge.
  gfxRect(x, y, 34, 16, BLACK, 2);
  gfxFill(x + 34, y + 5, 3, 6, BLACK);
  if (percent < 0) return;
  int w = (30 - 4) * percent / 100;
  if (w > 0) gfxFill(x + 4, y + 4, w, 8, BLACK);
  if (charging) {
    // a small plus sign left of the battery
    gfxFill(x - 12, y + 7, 8, 2, BLACK);
    gfxFill(x - 9, y + 4, 2, 8, BLACK);
  }
}

void gfxWifi(int x, int y, int bars) {
  // Rings around the point at the bottom middle, cut to a quarter circle.
  const int cx = x + 12, cy = y + 16;
  for (int dy = -17; dy <= 1; dy++) {
    for (int dx = -12; dx <= 12; dx++) {
      const int r2 = dx * dx + dy * dy;
      if (r2 <= 5) { gfxPixel(cx + dx, cy + dy, BLACK); continue; }
      if (-dy < abs(dx)) continue;
      if ((bars >= 2 && r2 >= 36 && r2 <= 72) || (bars >= 3 && r2 >= 132 && r2 <= 196)) gfxPixel(cx + dx, cy + dy, BLACK);
    }
  }
}

static int qrX, qrY, qrScale;
static void qrDraw(esp_qrcode_handle_t q) {
  int n = esp_qrcode_get_size(q);
  gfxFill(qrX - 2 * qrScale, qrY - 2 * qrScale, (n + 4) * qrScale, (n + 4) * qrScale, WHITE);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++)
      if (esp_qrcode_get_module(q, x, y)) gfxFill(qrX + x * qrScale, qrY + y * qrScale, qrScale, qrScale, BLACK);
}

void gfxQr(const char* text, int x, int y, int scale) {
  qrX = x; qrY = y; qrScale = scale;
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func = qrDraw;
  cfg.max_qrcode_version = 10;
  cfg.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
  esp_qrcode_generate(&cfg, text);
}
