#include "ui.h"
#include <string.h>
#include "board.h"
#include "epd.h"
#include "briefing_view.h"
#include "gfx.h"
#include "logo.h"
#include "net.h"
#include "power.h"
#include "settings.h"
#include "fonts.h"

static uint8_t* shown = nullptr;  // what the panel shows now
static bool shownValid = false;
static int partials = 0;

bool uiBegin() {
  if (!gfxBegin()) return false;
  shown = (uint8_t*)heap_caps_malloc(EPD_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!shown) shown = (uint8_t*)malloc(EPD_BYTES);
  if (!shown) return false;
  epdBegin();
  return true;
}

void uiPresent(Refresh mode) {
  bool full = mode == REFRESH_FULL || !shownValid || settings.refreshMode == 1;
  if (mode == REFRESH_AUTO && settings.refreshEvery > 0 && partials >= settings.refreshEvery) full = true;
  if (full) {
    epdFull(fb);
    partials = 0;
  } else if (epdPartial(shown, fb)) {
    partials++;
  }
  memcpy(shown, fb, EPD_BYTES);
  shownValid = true;
}

static int W() { return gfxWidth(); }
static int H() { return gfxHeight(); }

void uiHeader(const char* title, bool big) {
  const Font& f = big ? sansb24 : sansb19;
  gfxTextFit(f, 24, 36, title, W() - (netBars() > 0 ? 196 : 160));
  int pct = batteryPercent();
  int left = W() - 24;  // how far the marks on the right reach
  if (pct >= 0) {
    char b[16];
    snprintf(b, sizeof b, "%d%%", pct);
    int w = gfxTextWidth(sans16, b);
    gfxText(sans16, W() - 66 - w, 33, b);
    gfxBattery(W() - 58, 20, pct, isCharging());
    left = W() - 66 - w;
  } else if (onUsbPower()) {
    gfxTextRight(sans16, W() - 24, 33, "USB");
    left -= gfxTextWidth(sans16, "USB");
  }
  if (netBars() > 0) gfxWifi(left - 36, 18, netBars());
  gfxHLine(24, 50, W() - 48);
}

// The footer has room for two lines in portrait, where hints are narrower.
static int footerTop() { return gfxPortrait() ? H() - 64 : H() - 40; }

// Splits a hint like "Centre: open   BOOT: back" at its wide gaps so it
// fits in maxW over at most two lines. Returns the number of lines.
static int splitHint(const char* s, int maxW, String& a, String& b) {
  a = s;
  b = "";
  if (gfxTextWidth(sans16, s) <= maxW) return 1;
  String all = s;
  int best = -1;
  for (int i = all.indexOf("   "); i >= 0; i = all.indexOf("   ", i + 3)) {
    if (gfxTextWidth(sans16, all.substring(0, i).c_str()) <= maxW) best = i;
  }
  if (best < 0) return 1;
  a = all.substring(0, best);
  b = all.substring(best + 3);
  b.trim();
  return 2;
}

void uiFooter(const char* left, const char* right) {
  const int top = footerTop();
  gfxHLine(24, top, W() - 48);
  const int rightW = right ? gfxTextWidth(sans16, right) + 24 : 0;
  if (left && gfxPortrait()) {
    String a, b;
    int n = splitHint(left, W() - 48 - rightW, a, b);
    if (n == 2) {
      gfxTextFit(sans16, 24, top + 24, a.c_str(), W() - 48 - rightW);
      gfxTextFit(sans16, 24, top + 50, b.c_str(), W() - 48 - rightW);
    } else {
      gfxTextFit(sans16, 24, top + 37, a.c_str(), W() - 48 - rightW);
    }
    if (right) gfxTextRight(sans16, W() - 24, top + 37, right);
    return;
  }
  if (left) gfxTextFit(sans16, 24, top + 26, left, W() - 48 - rightW);
  if (right) gfxTextRight(sans16, W() - 24, top + 26, right);
}

static const int kListTop = 58;
static int listBottom() { return footerTop() - 6; }

static int rowHeight(const std::vector<ListRow>& rows) {
  for (const ListRow& r : rows)
    if (r.detail.length()) return 62;
  return 46;
}

int uiListRowsPerPage(const std::vector<ListRow>& rows) {
  return (listBottom() - kListTop) / rowHeight(rows);
}

void uiList(const char* title, const std::vector<ListRow>& rows, int sel, const char* hintLeft,
            const char* hintRight) {
  gfxClear();
  uiHeader(title);
  const int rh = rowHeight(rows);
  const int per = uiListRowsPerPage(rows);
  const int pages = rows.empty() ? 1 : (int)(rows.size() + per - 1) / per;
  const int page = sel < 0 ? 0 : sel / per;
  const int first = page * per;
  const int inner = W() - 64;  // text area width
  for (int i = first; i < (int)rows.size() && i < first + per; i++) {
    const ListRow& r = rows[i];
    int y = kListTop + (i - first) * rh;
    bool on = i == sel;
    Ink ink = on ? WHITE : BLACK;
    if (on) gfxFill(16, y, W() - 32, rh - 4, BLACK);
    int valueW = r.value.length() ? gfxTextWidth(sans19, r.value.c_str()) + 24 : 0;
    if (r.detail.length()) {
      gfxTextFit(sansb19, 32, y + 25, r.text.c_str(), inner - valueW, ink);
      gfxTextFit(sans16, 32, y + 49, r.detail.c_str(), inner - valueW, ink);
    } else {
      gfxTextFit(sans19, 32, y + 29, r.text.c_str(), inner - valueW, ink);
    }
    if (valueW) gfxTextRight(sans19, W() - 32, y + (r.detail.length() ? 37 : 29), r.value.c_str(), ink);
    if (!on && i + 1 < first + per && i + 1 < (int)rows.size()) gfxHLine(32, y + rh - 2, inner);
  }
  char pg[32] = "";
  if (pages > 1) snprintf(pg, sizeof pg, "%d / %d", page + 1, pages);
  uiFooter(hintLeft, hintRight ? hintRight : (pages > 1 ? pg : nullptr));
}

void uiMessage(const char* title, const char* body, const char* hint) {
  gfxClear();
  uiHeader(title);
  const int m = gfxPortrait() ? 36 : 56;
  gfxWrap(serif20, m, 110, W() - 2 * m, 32, body);
  if (hint) uiFooter(hint);
}

void uiProgress(const char* title, const char* what, int percent) {
  gfxClear();
  uiHeader(title);
  const int m = gfxPortrait() ? 36 : 56;
  gfxWrap(serif20, m, 150, W() - 2 * m, 32, what, BLACK, 4);
  const int w = W() - 200, x = 100, y = gfxPortrait() ? 360 : 270, h = 22;
  gfxRect(x, y, w, h, BLACK, 2);
  int fill = (w - 8) * (percent < 0 ? 0 : percent > 100 ? 100 : percent) / 100;
  gfxFill(x + 4, y + 4, fill, h - 8);
  char p[8];
  snprintf(p, sizeof p, "%d%%", percent);
  gfxTextCentre(sans19, W() / 2, y + 60, p);
}

static void ornament(int y) {
  const int cx = W() / 2;
  gfxHLine(cx - 120, y, 100);
  gfxHLine(cx + 20, y, 100);
  gfxFill(cx - 4, y - 4, 9, 9);
}

static void frame() {
  gfxRect(12, 12, W() - 24, H() - 24, BLACK, 2);
  gfxRect(20, 20, W() - 40, H() - 40, BLACK, 1);
}

static void centreFit(const Font& f, int y, const char* s) {
  const int maxW = W() - 80;
  int w = gfxTextWidth(f, s);
  if (w <= maxW) gfxTextCentre(f, W() / 2, y, s);
  else gfxTextFit(f, 40, y, s, maxW);
}

void uiSleepScreen(const char* reading) {
  gfxClear();
  frame();
  const int cy = H() / 2;
  gfxBitmapCentre(logoLarge, W() / 2, cy - 20);
  ornament(cy + 22);
  gfxTextCentre(serifb40, W() / 2, cy + 90, "Sleeping");
  if (reading && *reading) centreFit(serif20, cy + 138, reading);
  centreFit(sans16, H() - 50, "Press up, centre or down to wake");
  uiPresent(REFRESH_FULL);
}

void uiOffScreen() {
  gfxClear();
  frame();
  const int cy = H() / 2;
  gfxBitmapCentre(logoLarge, W() / 2, cy - 10);
  ornament(cy + 32);
  gfxTextCentre(serifb40, W() / 2, cy + 100, "Switched off");
  if (gfxPortrait()) {
    gfxTextCentre(sans16, W() / 2, H() - 76, "Press the power button or plug in");
    gfxTextCentre(sans16, W() / 2, H() - 50, "USB to switch on");
  } else {
    gfxTextCentre(sans16, W() / 2, H() - 60, "Press the power button or plug in USB to switch on");
  }
  uiPresent(REFRESH_FULL);
}

int uiBriefingBottom() { return footerTop() - 8; }

void uiBriefing(const BriefingView& v, int page, const char* hintLeft, const char* hintRight) {
  gfxClear();
  uiHeader(EZREAD_NAME);
  briefingDraw(v, page);
  uiFooter(hintLeft, hintRight);
}
