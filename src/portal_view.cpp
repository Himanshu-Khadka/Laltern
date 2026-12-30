#include "portal_view.h"
#include "fonts.h"
#include "gfx.h"
#include "ui.h"

static int W() { return gfxWidth(); }

static void news(const PortalView& v, int x, int y, int w) {
  if (v.event.empty()) return;
  gfxTextFit(sansb19, x, y, v.event.c_str(), w);
  if (v.received > 1 && gfxPortrait()) {
    const std::string n = std::to_string(v.received) + " books received";
    gfxTextFit(sans19, x, y + 32, n.c_str(), w);
  }
}

// The row at the bottom that the centre button works, drawn like the chosen
// row of a list.
static void row(const char* text, const char* value) {
  const int h = 46, y = gfxHeight() - (gfxPortrait() ? 116 : 90);
  gfxFill(16, y, W() - 32, h, BLACK);
  gfxTextFit(sansb19, 32, y + 30, text, W() - 64, WHITE);
  const int left = 32 + gfxTextWidth(sansb19, text) + 24;
  int w = gfxTextWidth(sans19, value);
  if (w > W() - 32 - left) w = W() - 32 - left;
  gfxTextFit(sans19, W() - 32 - w, y + 30, value, w, WHITE);
}

static void home(const PortalView& v) {
  const bool tall = gfxPortrait();
  if (!v.joined) {
    const std::string s = "Joining " + v.ssid + "...";
    const int y = gfxHeight() / 2 - 60;
    gfxTextFit(sansb24, 36, y, s.c_str(), W() - 72);
    gfxWrap(sans19, 36, y + 44, W() - 72, 30, "This takes a few seconds. Then a code to scan shows here.");
    row("Change Wi-Fi", v.ssid.c_str());
    uiFooter("Centre: change Wi-Fi   BOOT: done");
    return;
  }
  // 29 modules at this length.
  const int scale = tall ? 9 : 8, side = 29 * scale;
  gfxQr(v.qr.c_str(), tall ? (W() - side) / 2 : 44, tall ? 88 : 84, scale);
  const int x = tall ? 36 : 44 + side + 40, w = W() - x - 24;
  int y = tall ? 88 + side + 50 : 104;
  gfxTextFit(sansb24, x, y, "Scan to add books", w);
  y += 34;
  y = gfxWrap(sans19, x, y, w, 28, ("Your phone must be on the same Wi-Fi, " + v.ssid + ".").c_str(), BLACK, 3);
  y += 16;
  gfxTextFit(sans19, x, y, "Or open this address in a browser:", w);
  y += 34;
  gfxTextFit(sansb24, x, y, v.url.c_str(), w);
  y += 30;
  gfxTextFit(sans19, x, y, ("User name ezread, code " + v.code).c_str(), w);
  if (tall) news(v, x, y + 52, w);
  else if (!v.event.empty()) news(v, 36, 364, W() - 72);
  row("Change Wi-Fi", v.ssid.c_str());
  uiFooter("Centre: change Wi-Fi   BOOT: done");
}

static void own(const PortalView& v) {
  const bool tall = gfxPortrait();
  const std::string qr = "WIFI:T:WPA;S:" + v.ownName + ";P:" + v.ownPass + ";;";
  gfxQr(qr.c_str(), tall ? (W() - 29 * 6) / 2 : 36, tall ? 80 : 78, 6);
  const int x = tall ? 36 : 290, w = W() - x - 24;
  int y = tall ? 296 : 92;
  gfxTextFit(sansb19, x, y, "1. Join this Wi-Fi on your phone", w);
  y += 32;
  gfxText(sans19, x, y, "Name:");
  gfxText(sansb19, x + 110, y, v.ownName.c_str());
  y += 30;
  gfxText(sans19, x, y, "Password:");
  gfxText(sansb19, x + 110, y, v.ownPass.c_str());
  y += 26;
  gfxTextFit(sans16, x, y, "Or scan the code with your phone's camera.", w);
  y += 40;
  gfxTextFit(sansb19, x, y, "2. Open this address in a browser", w);
  y += 34;
  gfxTextFit(sansb24, x, y, v.ownUrl.c_str(), w);
  y += 26;
  gfxTextFit(sans16, x, y, "Many phones open it by themselves.", w);
  y += 40;
  gfxTextFit(sansb19, x, y, v.saved ? "3. Enter your new Wi-Fi there" : "3. Add books, or your home Wi-Fi", w);
  const int lx = 36, lw = W() - 72;
  y = tall ? y + 32 : 354;
  if (v.joining) {
    gfxTextFit(sans19, lx, y, ("Joining " + v.ssid + "...").c_str(), lw);
  } else if (!v.note.empty()) {
    std::string n = v.note;
    if (v.joined) n += " EZREAD is still on " + v.ssid + ".";
    gfxWrap(sans19, lx, y, lw, 26, n.c_str(), BLACK, tall ? 3 : 2);
  } else if (!v.event.empty()) {
    news(v, lx, y + (tall ? 8 : 0), lw);
  } else if (!v.saved && tall) {
    gfxWrap(sans19, lx, y, lw, 28, "With your home Wi-Fi saved, a code here opens the page straight away.");
  }
  if (v.joined) {
    row("Keep this Wi-Fi", v.ssid.c_str());
    uiFooter("Centre: keep it, back to the code   BOOT: done");
  } else if (v.saved && !v.joining) {
    row("Try again", v.ssid.c_str());
    uiFooter("Centre: try again   BOOT: done");
  } else {
    uiFooter("BOOT: done, back to the library");
  }
}

void uiPortal(const PortalView& v) {
  gfxClear();
  uiHeader(v.own && v.saved ? "Change Wi-Fi" : "Send books over Wi-Fi");
  if (v.own) own(v);
  else home(v);
}
