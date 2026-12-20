// Laltern: an e-book reader for the Waveshare ESP32-S3-ePaper-3.97 board.
//
// Buttons
//   Library   up/down move, hold to jump a page; centre opens;
//             BOOT opens Settings; hold BOOT sleeps.
//   Reading   down = next page, up = previous page (as soon as the button
//             goes down); centre opens the book menu; hold centre
//             adds or removes a bookmark; BOOT goes to the library;
//             hold BOOT sleeps.
//   Menus     up/down move, centre chooses, BOOT goes back.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_system.h>
#include <vector>
#include "board.h"
#include "fonts.h"
#include "gfx.h"
#include "input.h"
#include "layout.h"
#include "library.h"
#include "portal.h"
#include "power.h"
#include "reader.h"
#include "settings.h"
#include "ui.h"

// Book import and page measuring use more stack than Arduino's default 8 KB.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

enum Screen { LIBRARY, READER, BOOK_MENU, CONTENTS, BOOKMARKS, SETTINGS, PORTAL, ABOUT, NOTICE };

static Screen screen = LIBRARY;
static Screen settingsBack = LIBRARY;  // where BOOT goes from Settings
static Screen noticeBack = LIBRARY;
static std::vector<Book> books;
static int libSel = 0, menuSel = 0, listSel = 0, setSel = 0;
static String noticeTitle, noticeBody;
static uint32_t lastInput = 0;
static uint32_t lastBatteryCheck = 0;
static int lastBattery = -2;
static int pageTurns = 0;
static int shownScreen = -1;  // the screen on the glass, to refresh fully on changes

static const int kSleepChoices[] = {2, 5, 10, 20, 30, 60, 0};
static const int kRefreshChoices[] = {4, 8, 16, 32, 0};
static const int kOrientOrder[] = {1, 3, 0, 2};  // portrait first

// ---------------------------------------------------------------- helpers

static String sleepLabel(int m) { return m == 0 ? String("Never") : String(m) + " min"; }

static String refreshLabel(int n) { return n > 0 ? "Every " + String(n) + " pages" : "Never"; }

static const char* orientLabel(int o) {
  switch (o) {
    case 0: return "Landscape";
    case 2: return "Landscape, flipped";
    case 3: return "Portrait, flipped";
    default: return "Portrait";
  }
}

static void showNotice(const String& title, const String& body, Screen back) {
  noticeTitle = title;
  noticeBody = body;
  noticeBack = back;
  screen = NOTICE;
}

static void rescan() {
  if (!sdReady()) sdBegin();
  libraryScan(books);
  if (libSel >= (int)books.size()) libSel = books.empty() ? 0 : (int)books.size() - 1;
}

static int findBook(const String& key) {
  for (size_t i = 0; i < books.size(); i++)
    if (books[i].key == key) return (int)i;
  return -1;
}

// ---------------------------------------------------------------- drawing

static void drawLibrary() {
  if (!sdReady()) {
    uiMessage(LALTERN_NAME,
              "No memory card found.\n\nPut a microSD card (FAT32) in the slot, then press centre. "
              "Books go in a folder called \"books\" on the card.",
              "Centre: check again   BOOT: settings   Hold BOOT: sleep");
    return;
  }
  if (books.empty()) {
    uiMessage(LALTERN_NAME,
              "No books yet.\n\nTo add some, open Settings and choose \"Send books over Wi-Fi\", or copy "
              "EPUB or TXT files into the \"books\" folder on the memory card.",
              "BOOT: settings   Hold BOOT: sleep");
    return;
  }
  std::vector<ListRow> rows;
  for (const Book& b : books) {
    ListRow r;
    r.text = b.title;
    String d = b.author;
    if (b.textLen && b.pos) {
      int pct = (int)((uint64_t)b.pos * 100 / b.textLen);
      if (d.length()) d += "  \xC2\xB7  ";
      d += String(pct) + "% read";
    } else {
      if (d.length()) d += "  \xC2\xB7  ";
      d += b.epub ? "EPUB" : "Text";
      if (!b.textLen) d += ", new";
    }
    if (!b.bookmarks.empty()) d += "  \xC2\xB7  " + String(b.bookmarks.size()) + (b.bookmarks.size() == 1 ? " bookmark" : " bookmarks");
    r.detail = d;
    rows.push_back(r);
  }
  String title = String(LALTERN_NAME) + "  \xC2\xB7  Library";
  uiList(title.c_str(), rows, libSel, "Centre: open   BOOT: settings   Hold BOOT: sleep");
}

static std::vector<String> bookMenuItems() {
  std::vector<String> items = {"Contents", "Bookmarks", readerPageHasBookmark() ? "Remove bookmark here" : "Add bookmark here",
                               "Text size", "Go to the beginning", "Settings", "Back to library", "Sleep now"};
  return items;
}

static void drawBookMenu() {
  std::vector<ListRow> rows;
  for (const String& s : bookMenuItems()) {
    ListRow r;
    r.text = s;
    rows.push_back(r);
  }
  rows[0].value = String(readerChapters().size());
  rows[1].value = String(readerBook().bookmarks.size());
  rows[3].value = pageStyleName(settings.textSize);
  char pos[48];
  snprintf(pos, sizeof pos, "Page %d of %d", readerPage() + 1, readerPageCount());
  uiList(readerBook().title.c_str(), rows, menuSel, "Centre: choose   BOOT: back to the page", pos);
}

static void drawContents() {
  std::vector<ListRow> rows;
  for (const Chapter& c : readerChapters()) {
    ListRow r;
    r.text = c.title;
    r.value = String(readerPageOf(c.offset) + 1);
    rows.push_back(r);
  }
  if (rows.empty()) {
    uiMessage("Contents", "This book has no chapter list.", "BOOT: back");
    return;
  }
  uiList("Contents", rows, listSel, "Centre: go there   BOOT: back");
}

static void drawBookmarks() {
  const Book& b = readerBook();
  if (b.bookmarks.empty()) {
    uiMessage("Bookmarks",
              "No bookmarks in this book yet.\n\nWhile reading, hold the centre button to add a bookmark "
              "to the page you are on. Hold it again to remove it.",
              "BOOT: back");
    return;
  }
  std::vector<ListRow> rows;
  for (const Bookmark& m : b.bookmarks) {
    ListRow r;
    r.text = m.excerpt.length() ? m.excerpt : String("Bookmark");
    String d = "Page " + String(readerPageOf(m.offset) + 1);
    int ch = readerChapterIndex(m.offset);
    if (ch >= 0) d += "  \xC2\xB7  " + readerChapters()[ch].title;
    r.detail = d;
    rows.push_back(r);
  }
  uiList("Bookmarks", rows, listSel, "Centre: go there   Hold centre: remove   BOOT: back");
}

enum SettingItem { S_WIFI, S_SIZE, S_ORIENT, S_RMODE, S_REFRESH, S_SLEEP, S_RESCAN, S_SLEEPNOW, S_OFF, S_ABOUT };

static std::vector<SettingItem> settingItems() {
  std::vector<SettingItem> v = {S_WIFI, S_SIZE, S_ORIENT, S_RMODE};
  if (settings.refreshMode == 0) v.push_back(S_REFRESH);
  v.push_back(S_SLEEP);
  v.push_back(S_RESCAN);
  v.push_back(S_SLEEPNOW);
  if (powerHasPmu()) v.push_back(S_OFF);
  v.push_back(S_ABOUT);
  return v;
}

static void drawSettings() {
  std::vector<ListRow> rows;
  for (SettingItem it : settingItems()) {
    ListRow r;
    switch (it) {
      case S_WIFI: r.text = "Send books over Wi-Fi"; break;
      case S_SIZE: r.text = "Text size"; r.value = pageStyleName(settings.textSize); break;
      case S_ORIENT: r.text = "Screen"; r.value = orientLabel(settings.orientation); break;
      case S_RMODE: r.text = "Page refresh"; r.value = settings.refreshMode ? "Full" : "Partial"; break;
      case S_REFRESH: r.text = "Clean full refresh"; r.value = refreshLabel(settings.refreshEvery); break;
      case S_SLEEP: r.text = "Sleep when idle for"; r.value = sleepLabel(settings.sleepMinutes); break;
      case S_RESCAN: r.text = "Look for new books on the card"; break;
      case S_SLEEPNOW: r.text = "Sleep now"; break;
      case S_OFF: r.text = "Switch off"; break;
      case S_ABOUT: r.text = "About " LALTERN_NAME; break;
    }
    rows.push_back(r);
  }
  uiList("Settings", rows, setSel, "Centre: choose or change   BOOT: back");
}

static void drawPortal() {
  gfxClear();
  uiHeader("Send books over Wi-Fi");
  const bool tall = gfxPortrait();
  const int W = gfxWidth();
  String qr = "WIFI:T:WPA;S:" + portalApName() + ";P:" + portalApPassword() + ";;";
  // About 29 modules at this length; centred above the text in portrait.
  gfxQr(qr.c_str(), tall ? (W - 29 * 6) / 2 : 36, tall ? 84 : 78, 6);
  const int x = tall ? 36 : 290;
  const int maxW = W - x - 24;
  int y = tall ? 310 : 92;
  gfxTextFit(sansb19, x, y, "1. Join this Wi-Fi on your phone or laptop", maxW);
  y += 34;
  gfxText(sans19, x, y, "Name:");
  gfxText(sansb19, x + 110, y, portalApName().c_str());
  y += 30;
  gfxText(sans19, x, y, "Password:");
  gfxText(sansb19, x + 110, y, portalApPassword().c_str());
  y += 22;
  gfxTextFit(sans16, x, y + 6, "Or scan the code with your phone's camera.", maxW);
  y += 50;
  gfxTextFit(sansb19, x, y, "2. Open this address in a browser", maxW);
  y += 34;
  gfxText(sansb24, x, y, portalApUrl().c_str());
  y += 26;
  gfxTextFit(sans16, x, y, "Many phones open it by themselves.", maxW);
  y = tall ? y + 56 : 330;
  const int lx = 36, lw = W - 72;
  String home = portalHomeUrl();
  if (home.length()) {
    String l = "On your home Wi-Fi: " + home + "   code " + settings.accessCode;
    gfxTextFit(sans19, lx, y, l.c_str(), lw);
  } else {
    String st = portalHomeStatus();
    if (st.length()) gfxTextFit(sans19, lx, y, st.c_str(), lw);
  }
  String ev = portalLastEvent();
  if (ev.length()) gfxTextFit(sansb19, lx, y + 50, ev.c_str(), lw);
  if (portalReceived() > 0) {
    String n = String(portalReceived()) + (portalReceived() == 1 ? " book received" : " books received");
    gfxText(sans19, lx, y + 84, n.c_str());
  }
  uiFooter("BOOT: done, back to the library");
}

static void drawAbout() {
  gfxClear();
  uiHeader("About " LALTERN_NAME);
  const int W = gfxWidth();
  gfxTextCentre(serifb40, W / 2, 120, LALTERN_NAME);
  gfxTextCentre(sans16, W / 2, 150, "Version " LALTERN_VERSION);
  const int x = gfxPortrait() ? 36 : 120, maxW = W - x - 36;
  int y = 205;
  char line[96];
  snprintf(line, sizeof line, "Books on the card: %d", (int)books.size());
  gfxTextFit(sans19, x, y, line, maxW);
  y += 32;
  if (sdReady()) {
    snprintf(line, sizeof line, "Card space: %.1f GB free of %.1f GB", sdFreeBytes() / 1e9, sdTotalBytes() / 1e9);
  } else {
    snprintf(line, sizeof line, "Card: not found");
  }
  gfxTextFit(sans19, x, y, line, maxW);
  y += 32;
  int pct = batteryPercent();
  if (pct >= 0)
    snprintf(line, sizeof line, "Battery: %d%%%s", pct, isCharging() ? ", charging" : (onUsbPower() ? ", on USB" : ""));
  else
    snprintf(line, sizeof line, "Battery: %s", powerHasPmu() ? "not connected" : "unknown");
  gfxTextFit(sans19, x, y, line, maxW);
  y += 32;
  snprintf(line, sizeof line, "Own Wi-Fi password: %s", settings.apPass.c_str());
  gfxTextFit(sans19, x, y, line, maxW);
  y += 32;
  snprintf(line, sizeof line, "Home access code: %s", settings.accessCode.c_str());
  gfxTextFit(sans19, x, y, line, maxW);
  y += 32;
  gfxWrap(sans19, x, y, maxW, 30, "Books are read from the \"books\" folder on the memory card.");
  uiFooter("BOOT: back");
}

static void drawNotice() { uiMessage(noticeTitle.c_str(), noticeBody.c_str(), "Any button: continue"); }

static void draw(Refresh mode = REFRESH_AUTO) {
  // A new screen gets a full refresh so nothing of the last one stays
  // behind; moving within a screen uses the faster partial refresh.
  if ((int)screen != shownScreen) mode = REFRESH_FULL;
  shownScreen = (int)screen;
  switch (screen) {
    case LIBRARY: drawLibrary(); break;
    case READER: readerShow(mode); return;
    case BOOK_MENU: drawBookMenu(); break;
    case CONTENTS: drawContents(); break;
    case BOOKMARKS: drawBookmarks(); break;
    case SETTINGS: drawSettings(); break;
    case PORTAL: drawPortal(); break;
    case ABOUT: drawAbout(); break;
    case NOTICE: drawNotice(); break;
  }
  uiPresent(mode);
}

// ---------------------------------------------------------------- actions

static void openBook(int idx) {
  if (idx < 0 || idx >= (int)books.size()) return;
  String err;
  if (!readerOpen(books[idx], err)) {
    showNotice("Could not open this book", err, LIBRARY);
    draw();
    return;
  }
  screen = READER;
  pageTurns = 0;
  draw(REFRESH_FULL);
}

static void leaveReader() {
  if (readerIsOpen()) {
    String key = readerBook().key;
    readerClose();
    settings.lastKey = "";
    settingsSave();
    rescan();
    int i = findBook(key);
    if (i >= 0) libSel = i;
  }
  screen = LIBRARY;
}

static void goToSleep(const char* reason = nullptr) {
  String line;
  if (reason) {
    line = reason;
  } else if (readerIsOpen()) {
    line = readerBook().title + "  \xC2\xB7  page " + String(readerPage() + 1) + " of " + String(readerPageCount());
  }
  if (readerIsOpen()) {
    readerSave(true);
    settings.lastKey = readerBook().key;
  } else {
    settings.lastKey = "";
  }
  settingsSave();
  portalStop();
  uiSleepScreen(line.c_str());
  inputWaitRelease();
  powerDeepSleep();
}

static void switchOff() {
  if (readerIsOpen()) readerSave(true);
  settings.lastKey = "";
  settingsSave();
  portalStop();
  uiOffScreen();
  inputWaitRelease();
  powerOff();
}

static void cycleSetting(SettingItem it) {
  switch (it) {
    case S_SIZE: {
      int s = (settings.textSize + 1) % pageStyleCount();
      if (readerIsOpen()) { readerSetTextSize(s); shownScreen = -1; }
      else { settings.textSize = s; settingsSave(); }
      break;
    }
    case S_ORIENT: {
      int i = 0;
      while (i < 4 && kOrientOrder[i] != settings.orientation) i++;
      settings.orientation = kOrientOrder[(i + 1) % 4];
      settingsSave();
      gfxSetRotation(settings.orientation);
      if (readerIsOpen()) readerRelayout();
      shownScreen = -1;  // everything moves: redraw in full
      break;
    }
    case S_RMODE:
      settings.refreshMode = settings.refreshMode ? 0 : 1;
      settingsSave();
      break;
    case S_REFRESH: {
      int n = sizeof kRefreshChoices / sizeof kRefreshChoices[0], i = 0;
      while (i < n && kRefreshChoices[i] != settings.refreshEvery) i++;
      settings.refreshEvery = kRefreshChoices[(i + 1) % n];
      settingsSave();
      break;
    }
    case S_SLEEP: {
      int n = sizeof kSleepChoices / sizeof kSleepChoices[0], i = 0;
      while (i < n && kSleepChoices[i] != settings.sleepMinutes) i++;
      settings.sleepMinutes = kSleepChoices[(i + 1) % n];
      settingsSave();
      break;
    }
    default: break;
  }
}

static void moveSel(int& sel, int count, int delta, int page) {
  if (count <= 0) { sel = 0; return; }
  int step = page ? delta * page : delta;
  sel += step;
  if (page) {
    if (sel < 0) sel = 0;
    if (sel >= count) sel = count - 1;
  } else {
    sel = (sel % count + count) % count;  // wrap around
  }
}

static int rowsPerPage(bool twoLine) {
  std::vector<ListRow> probe(1);
  if (twoLine) probe[0].detail = "x";
  return uiListRowsPerPage(probe);
}

// Handles up/down in a list. Returns true when the selection moved.
static bool listNav(InputEvent e, int& sel, int count, bool twoLine) {
  if (e.button != BTN_UP && e.button != BTN_DOWN) return false;
  int d = e.button == BTN_DOWN ? 1 : -1;
  int before = sel;
  if (e.press == PRESS_SHORT) moveSel(sel, count, d, 0);
  else if (e.press == PRESS_LONG || e.press == PRESS_REPEAT) moveSel(sel, count, d, rowsPerPage(twoLine));
  return sel != before;
}

static void handle(InputEvent e) {
  // Hold BOOT anywhere: sleep.
  if (e.button == BTN_BOOT && e.press == PRESS_LONG) {
    goToSleep();
    return;
  }
  switch (screen) {
    case LIBRARY: {
      if (e.button == BTN_BOOT && e.press == PRESS_SHORT) {
        settingsBack = LIBRARY;
        setSel = 0;
        screen = SETTINGS;
        break;
      }
      if (!sdReady()) {
        if (e.button == BTN_PRESS && e.press == PRESS_SHORT) rescan();
        else return;
        break;
      }
      if (listNav(e, libSel, books.size(), true)) break;
      if (e.button == BTN_PRESS && e.press == PRESS_SHORT && !books.empty()) {
        openBook(libSel);
        return;
      }
      return;
    }
    case READER: {
      bool moved = false;
      // Pages turn the moment the button goes down, so a slow press never
      // turns into a chapter jump. Chapters are in the book menu's Contents.
      if (e.button == BTN_DOWN && e.press == PRESS_START) moved = readerNext();
      else if (e.button == BTN_UP && e.press == PRESS_START) moved = readerPrev();
      else if (e.button == BTN_PRESS && e.press == PRESS_LONG) {
        readerToggleBookmark();
        moved = true;
      } else if (e.button == BTN_PRESS && e.press == PRESS_SHORT) {
        menuSel = 0;
        screen = BOOK_MENU;
        break;
      } else if (e.button == BTN_BOOT && e.press == PRESS_SHORT) {
        leaveReader();
        break;
      }
      if (moved) readerShow();
      return;
    }
    case BOOK_MENU: {
      const int count = bookMenuItems().size();
      if (e.button == BTN_BOOT && e.press == PRESS_SHORT) {
        screen = READER;
        break;
      }
      if (listNav(e, menuSel, count, false)) break;
      if (!(e.button == BTN_PRESS && e.press == PRESS_SHORT)) return;
      switch (menuSel) {
        case 0: {
          listSel = max(0, readerChapterIndex(readerBook().pos));
          screen = CONTENTS;
          break;
        }
        case 1: listSel = 0; screen = BOOKMARKS; break;
        case 2: readerToggleBookmark(); screen = READER; break;
        case 3: {
          readerSetTextSize((settings.textSize + 1) % pageStyleCount());
          shownScreen = -1;  // a progress screen may have been shown
          break;  // stay in the menu so the size can be stepped again
        }
        case 4: readerGoTo(0); screen = READER; break;
        case 5: settingsBack = BOOK_MENU; setSel = 0; screen = SETTINGS; break;
        case 6: leaveReader(); break;
        case 7: goToSleep(); return;
      }
      break;
    }
    case CONTENTS: {
      const auto& ch = readerChapters();
      if (e.button == BTN_BOOT && e.press == PRESS_SHORT) { screen = BOOK_MENU; break; }
      if (listNav(e, listSel, ch.size(), false)) break;
      if (e.button == BTN_PRESS && e.press == PRESS_SHORT && !ch.empty()) {
        readerGoTo(ch[listSel].offset);
        screen = READER;
        break;
      }
      return;
    }
    case BOOKMARKS: {
      Book& b = readerBook();
      if (e.button == BTN_BOOT && e.press == PRESS_SHORT) { screen = BOOK_MENU; break; }
      if (listNav(e, listSel, b.bookmarks.size(), true)) break;
      if (e.button == BTN_PRESS && e.press == PRESS_SHORT && !b.bookmarks.empty()) {
        readerGoTo(b.bookmarks[listSel].offset);
        screen = READER;
        break;
      }
      if (e.button == BTN_PRESS && e.press == PRESS_LONG && !b.bookmarks.empty()) {
        b.bookmarks.erase(b.bookmarks.begin() + listSel);
        readerSave(true);
        if (listSel >= (int)b.bookmarks.size() && listSel > 0) listSel--;
        break;
      }
      return;
    }
    case SETTINGS: {
      auto items = settingItems();
      if (e.button == BTN_BOOT && e.press == PRESS_SHORT) {
        screen = settingsBack;
        break;
      }
      if (listNav(e, setSel, items.size(), false)) break;
      if (!(e.button == BTN_PRESS && e.press == PRESS_SHORT)) return;
      SettingItem it = items[setSel];
      switch (it) {
        case S_WIFI:
          if (!sdReady()) {
            showNotice("No memory card", "Books are saved on the memory card. Put a card in, then try again.", SETTINGS);
          } else if (portalStart()) {
            screen = PORTAL;
          } else {
            showNotice("Wi-Fi did not start", "Laltern could not start its Wi-Fi network. Try again in a moment.", SETTINGS);
          }
          break;
        case S_RESCAN:
          rescan();
          showNotice("Library updated",
                     String(books.size()) + (books.size() == 1 ? " book" : " books") + " on the card.", SETTINGS);
          break;
        case S_SLEEPNOW: goToSleep(); return;
        case S_OFF: switchOff(); return;
        case S_ABOUT: screen = ABOUT; break;
        default: cycleSetting(it); break;
      }
      break;
    }
    case PORTAL: {
      if (e.button == BTN_BOOT && e.press == PRESS_SHORT) {
        int got = portalReceived();
        portalStop();
        rescan();
        if (got > 0) libSel = 0;
        screen = LIBRARY;
        // Newly received books are unread, so they sort by title; show the
        // first one that is new.
        for (size_t i = 0; got > 0 && i < books.size(); i++)
          if (books[i].seq == 0) { libSel = (int)i; break; }
        break;
      }
      return;
    }
    case ABOUT:
      if (e.button == BTN_BOOT && e.press == PRESS_SHORT) { screen = SETTINGS; break; }
      return;
    case NOTICE:
      if (e.press != PRESS_SHORT) return;
      screen = noticeBack;
      break;
  }
  draw();
}

// ---------------------------------------------------------------- main

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_OFF);
  settingsLoad();
  gfxSetRotation(settings.orientation);
  inputBegin();
  powerBegin();
  if (!uiBegin()) {
    Serial.println("[laltern] not enough memory for the display");
    while (true) delay(1000);
  }
  sdBegin();
  rescan();
  // Woken from sleep while reading: go straight back to the page.
  if (wokeByButton() && settings.lastKey.length()) {
    int i = findBook(settings.lastKey);
    if (i >= 0) {
      libSel = i;
      openBook(i);
      lastInput = millis();
      return;
    }
  }
  screen = LIBRARY;
  // If the last run ended in a crash, say so once instead of failing silently.
  esp_reset_reason_t why = esp_reset_reason();
  if (why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT) {
    showNotice("Laltern restarted",
               "Something went wrong and Laltern had to restart. Your books and places are safe.\n\n"
               "If it happens again with the same book, try copying that book to the card again.",
               LIBRARY);
  }
  draw(REFRESH_FULL);
  lastInput = millis();
}

void loop() {
  InputEvent e = inputPoll();
  if (e.press != PRESS_NONE) {
    lastInput = millis();
    handle(e);
  }
  // Save the place a few seconds after the last page turn.
  if (screen == READER && millis() - lastInput > 4000) readerSave();

  if (portalActive()) {
    portalLoop();
    if (portalTakeChange() && screen == PORTAL) draw(REFRESH_PARTIAL);
  }

  const uint32_t now = millis();
  uint32_t idleFrom = lastInput;
  if (portalActive() && portalLastActivity() > idleFrom) idleFrom = portalLastActivity();
  if (settings.sleepMinutes > 0 && now - idleFrom > (uint32_t)settings.sleepMinutes * 60000UL) {
    goToSleep();
    return;
  }

  // Low battery: sleep before the battery runs flat, keeping the place.
  if (now - lastBatteryCheck > 60000 || lastBattery == -2) {
    lastBatteryCheck = now;
    lastBattery = batteryPercent();
    if (lastBattery >= 0 && lastBattery <= 3 && !onUsbPower()) {
      goToSleep("Battery low. Please charge.");
      return;
    }
  }

  // Between presses on battery, rest the chip in light sleep.
  if (!portalActive() && !inputAnyDown() && now - lastInput > 1500) powerNap(10000);
  else delay(5);
}
