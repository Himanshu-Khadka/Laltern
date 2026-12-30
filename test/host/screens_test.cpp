// Draws EZREAD's main screens to PBM files for a visual check.
#include <cstdio>
#include <cstdlib>
#include "board.h"
#include "briefing_view.h"
#include "schedule.h"
#include "fonts.h"
#include "gfx.h"
#include "layout.h"
#include "portal_view.h"
#include "settings.h"
#include "ui.h"

Settings settings;
static const char* outDir = "/tmp";
static int rotation = 1;
static int shot = 0;
static const char* names[] = {"library", "bookmenu", "settings", "progress", "sleep", "off", "reader", "message", "news", "news_long1", "news_long2", "news_asleep",
                              "portal_home", "portal_joining", "portal_own", "portal_change", "portal_failed"};

static void save() {
  char path[256];
  snprintf(path, sizeof path, "%s/screen_r%d_%s.pbm", outDir, rotation, names[shot++]);
  FILE* f = fopen(path, "wb");
  fprintf(f, "P4\n%d %d\n", EPD_W, EPD_H);
  for (int i = 0; i < EPD_BYTES; i++) fputc(~fb[i] & 0xFF, f);
  fclose(f);
}
// Panel and power stand-ins.
void epdBegin() {}
void epdFull(const uint8_t*) { save(); }
bool epdPartial(const uint8_t*, const uint8_t*) { save(); return true; }
void epdSleep() {}
int netBars() { return 3; }
int batteryPercent() { return 76; }
bool isCharging() { return false; }
bool onUsbPower() { return false; }

int main(int argc, char** argv) {
  if (argc > 1) outDir = argv[1];
  if (argc > 3) rotation = atoi(argv[3]);
  gfxSetRotation(rotation);
  uiBegin();
  std::vector<ListRow> rows = {
      {"The Keeper & the Visitor", "A. Sample Writer  \xC2\xB7  34% read  \xC2\xB7  2 bookmarks", ""},
      {"Plain cp1252", "Text, new", ""},
      {"A Very Long Title That Will Certainly Not Fit On One Line Of The Library Screen At All", "Someone  \xC2\xB7  EPUB, new", ""},
      {"The Keeper", "A. Sample Writer  \xC2\xB7  100% read", ""},
      {"Fifth", "EPUB, new", ""}, {"Sixth", "EPUB, new", ""}, {"Seventh", "EPUB, new", ""}};
  uiList("EZREAD  \xC2\xB7  Library", rows, 1, "Centre: open   BOOT: settings   Hold BOOT: sleep");
  uiPresent(REFRESH_FULL);
  std::vector<ListRow> menu = {{"Contents", "", "6"}, {"Bookmarks", "", "2"}, {"Add bookmark here", "", ""},
                               {"Text size", "", "Medium"}, {"Go to the beginning", "", ""}, {"Settings", "", ""},
                               {"Back to library", "", ""}, {"Sleep now", "", ""}};
  uiList("The Keeper & the Visitor", menu, 0, "Centre: choose   BOOT: back to the page", "Page 12 of 34");
  uiPresent(REFRESH_FULL);
  std::vector<ListRow> set = {{"Send books over Wi-Fi", "", ""}, {"Text size", "", "Medium"},
                              {"Screen", "", "Portrait"}, {"Page refresh", "", "Partial"}, {"Clean full refresh", "", "Every 8 pages"}, {"Sleep when idle for", "", "10 min"},
                              {"Look for new books on the card", "", ""}, {"Sleep now", "", ""},
                              {"Switch off", "", ""}, {"About EZREAD", "", ""}};
  uiList("Settings", set, 3, "Centre: choose or change   BOOT: back");
  uiPresent(REFRESH_FULL);
  uiProgress("The Keeper", "Preparing \"keeper.epub\" for reading. This happens once.", 40);
  uiPresent(REFRESH_FULL);
  uiSleepScreen("The Keeper & the Visitor  \xC2\xB7  page 12 of 34");
  uiOffScreen();
  // Reader page, drawn the way reader.cpp does.
  FILE* f = fopen(argc > 2 ? argv[2] : "/dev/null", "rb");
  static char buf[12 * 1024];
  int n = f ? (int)fread(buf, 1, sizeof buf, f) : 0;
  gfxClear();
  const PageStyle st = pageStyle(1);
  const int W = gfxWidth(), H = gfxHeight(), left = st.left, right = st.left + st.width;
  layoutPage(buf, n, false, st, true);
  gfxTextFit(sans16, left, 28, "The Keeper & the Visitor", W - left - 140);
  gfxBattery(W - 58, 12, 76, false);
  gfxFill(W - 106, 0, 26, 44);
  for (int i = 0; i < 10; i++) gfxHLine(W - 106 + 3 + i, 44 - 10 + i, 26 - 6 - 2 * i, WHITE);
  int pw = gfxTextWidth(sans16, "12 of 34");
  gfxTextFit(sans16, left, H - 12, "Chapter One: The Lamp", right - left - pw - 32);
  gfxTextRight(sans16, right, H - 12, "12 of 34");
  gfxHLine(left, H - 4, right - left);
  gfxFill(left, H - 5, (right - left) * 12 / 34, 3);
  uiPresent(REFRESH_FULL);
  uiMessage("EZREAD", "No books yet.\n\nTo add some, open Settings and choose \"Send books over Wi-Fi\", or copy EPUB or TXT files into the \"books\" folder on the memory card.", "BOOT: settings   Hold BOOT: sleep");
  uiPresent(REFRESH_FULL);

  setenv("TZ", "<-06>6", 1);
  tzset();
  const time_t now = 1798466460;
  std::string why;
  Briefing b;
  briefingParse("WEATHER\n\xE2\x88\x92" "12\xC2\xB0" "C and clear this morning, light snow after 3 PM. Wear the warm boots.\n\nYOUR DAY\nTwo meetings: design review at 10:00 and a call at 2:30. "
                "The afternoon is free after 3.\n\nREADING\nYou are 3% into Alice's Adventures in Wonderland. Chapter 2 takes about 12 minutes.\n\nREMINDER\nThe library books are due back on Friday.", b, why);
  b.title = "Morning briefing";
  b.at = now - 60;
  BriefingView v = briefingLayout(b, now, 0, uiBriefingBottom());
  uiBriefing(v, 0, "Up / down: turn   Centre: look for news   BOOT: back", nullptr);
  uiPresent(REFRESH_FULL);
  std::string big = "From: Grok\n";
  for (int i = 0; i < 6; i++)
    big += "## Story number " + std::to_string(i + 1) + "\nA longer piece of news that runs over several lines, with a Verylongwordthatdoesnotfitanywhereonasinglelineofthisreaderatall in it, and "
           "then some more words to fill the page.\n- first point\n- second point, a bit longer than the first one\n\n";
  briefingParse(big, b, why);
  b.title = "A long title that needs more than one line on this screen";
  b.at = now - 90000;
  v = briefingLayout(b, now, 1, uiBriefingBottom());
  char pg[16];
  for (int i = 0; i < 2; i++) {
    snprintf(pg, sizeof pg, "%d / %d", i + 1, (int)v.pages.size());
    uiBriefing(v, i, "Up / down: turn   Centre: look for news   BOOT: back", pg);
    uiPresent(REFRESH_FULL);
  }
  uiBriefing(v, 0, "Next briefing tomorrow at 7:00 AM   Asleep. Down: read on, centre: books", pg);
  uiPresent(REFRESH_FULL);

  PortalView p;
  p.saved = p.joined = true;
  p.ssid = "HomeNet 5G";
  p.url = "http://192.168.1.157";
  p.qr = p.url + "/s/abcdefghjkmnpqrstuvw";
  p.code = "4821";
  p.ownName = "EZREAD-A1B2";
  p.ownPass = "abcd2345";
  p.ownUrl = "http://192.168.4.1";
  p.event = "Received The Keeper & the Visitor.epub";
  p.received = 2;
  uiPortal(p);
  uiPresent(REFRESH_FULL);
  p.event = "";
  p.joined = false;
  p.joining = true;
  uiPortal(p);
  uiPresent(REFRESH_FULL);
  p.own = true;
  p.joining = p.saved = false;
  uiPortal(p);
  uiPresent(REFRESH_FULL);
  p.saved = p.joined = true;
  uiPortal(p);
  uiPresent(REFRESH_FULL);
  p.joined = false;
  p.note = "Could not join A network with a long name. Check the name and the password.";
  uiPortal(p);
  uiPresent(REFRESH_FULL);
  return 0;
}
