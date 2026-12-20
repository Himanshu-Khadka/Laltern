#include "reader.h"
#include <algorithm>
#include "board.h"
#include "convert.h"
#include "fonts.h"
#include "gfx.h"
#include "layout.h"
#include "rfile.h"
#include "settings.h"
#include "power.h"

static const int kWindow = 12 * 1024;  // more than any page can hold
static const uint32_t kPagesMagic = 0x31585052;  // "RPX1"

static Book cur;
static bool open_ = false;
static std::vector<uint32_t> pages;
static std::vector<Chapter> chapters;
static int page = 0;
static char* win = nullptr;
static uint32_t savedPos = 0xFFFFFFFF;
static String progressTitle;
static int lastProgress = -100;

static void showProgress(int pct) {
  // The first progress screen is a full refresh (it replaces another
  // screen). After that, partial updates every 10%; with full refresh
  // chosen in Settings, only the first screen is drawn, to save flashing.
  const bool first = lastProgress < 0;
  if (!first && settings.refreshMode == 1) return;
  if (!first && pct < 100 && pct - lastProgress < 10) return;
  if (!first && pct >= 100) return;  // the book page follows straight away
  lastProgress = pct;
  uiProgress(cur.title.c_str(), progressTitle.c_str(), pct);
  uiPresent(first ? REFRESH_FULL : REFRESH_PARTIAL);
}

static int variant(int size) { return size + (gfxPortrait() ? 4 : 0); }

static int readWindow(RFile& f, uint32_t at, bool& atEnd) {
  f.seek(at);
  int n = (int)f.read(win, kWindow);
  if (n < 0) n = 0;
  atEnd = at + n >= cur.textLen;
  return n;
}

static bool loadPages(int size) {
  pages.clear();
  RFile f;
  if (!f.open(bookPagesPath(cur, variant(size)).c_str(), "r")) return false;
  uint32_t head[3];
  if (f.read(head, sizeof head) != sizeof head || head[0] != kPagesMagic || head[1] != cur.textLen ||
      head[2] == 0 || head[2] > 200000)
    return false;
  pages.resize(head[2]);
  if (f.read(pages.data(), head[2] * 4) != head[2] * 4) {
    pages.clear();
    return false;
  }
  return true;
}

static bool buildPages(int size) {
  pages.clear();
  RFile f;
  if (!f.open(bookTextPath(cur).c_str(), "r")) return false;
  const PageStyle st = pageStyle(size);
  progressTitle = "Measuring pages for this text size and orientation. This happens once.";
  if (lastProgress >= 0) lastProgress = 0;  // a progress screen is already showing
  uint32_t pos = 0;
  while (pos < cur.textLen) {
    pages.push_back(pos);
    bool atEnd;
    int n = readWindow(f, pos, atEnd);
    if (n <= 0) break;
    int used = layoutPage(win, n, atEnd, st, false);
    if (used <= 0) used = n;
    pos += used;
    if ((pages.size() & 15) == 0) showProgress((int)((uint64_t)pos * 100 / cur.textLen));
  }
  if (pages.empty()) pages.push_back(0);
  f.close();
  RFile out;
  String path = bookPagesPath(cur, variant(size));
  if (out.open(path.c_str(), "w")) {
    uint32_t head[3] = {kPagesMagic, cur.textLen, (uint32_t)pages.size()};
    out.write(head, sizeof head);
    out.write(pages.data(), pages.size() * 4);
    out.close();
  }
  return true;
}

static void findPage(uint32_t offset) {
  auto it = std::upper_bound(pages.begin(), pages.end(), offset);
  page = it == pages.begin() ? 0 : (int)(it - pages.begin()) - 1;
}

bool readerOpen(const Book& b, String& err) {
  readerClose();
  lastProgress = -100;
  cur = b;
  if (!win) win = (char*)heap_caps_malloc(kWindow + 4, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!win) win = (char*)malloc(kWindow + 4);
  if (!win) {
    err = "Not enough memory to open a book.";
    return false;
  }
  if (cur.textLen == 0) {
    ConvertResult res;
    progressTitle = "Preparing \"" + cur.file + "\" for reading. This happens once.";
    lastProgress = -100;
    showProgress(0);
    if (!convertBook(cur.path.c_str(), bookTextPath(cur).c_str(), bookTocPath(cur).c_str(), res, showProgress)) {
      err = res.error.empty() ? String("This book could not be opened.") : String(res.error.c_str());
      return false;
    }
    if (!res.title.empty()) cur.title = res.title.c_str();
    if (!res.author.empty()) cur.author = res.author.c_str();
    cur.textLen = res.textLen;
    cur.pos = 0;
    for (int i = 0; i < 8; i++) SD_MMC.remove(bookPagesPath(cur, i));
  }
  if (cur.textLen == 0) {
    err = "This book has no text Laltern can show.";
    return false;
  }
  if (!loadPages(settings.textSize) && !buildPages(settings.textSize)) {
    err = "The book's text could not be read from the card.";
    return false;
  }
  loadChapters(cur, chapters);
  if (cur.pos >= cur.textLen) cur.pos = 0;
  findPage(cur.pos);
  cur.seq = ++settings.seq;
  settings.lastKey = cur.key;
  settingsSave();
  open_ = true;
  savedPos = 0xFFFFFFFF;
  readerSave(true);
  return true;
}

void readerClose() {
  if (open_) readerSave(true);
  open_ = false;
  pages.clear();
  chapters.clear();
}

bool readerIsOpen() { return open_; }
Book& readerBook() { return cur; }
int readerPage() { return page; }
int readerPageCount() { return (int)pages.size(); }

int readerPageOf(uint32_t offset) {
  auto it = std::upper_bound(pages.begin(), pages.end(), offset);
  return it == pages.begin() ? 0 : (int)(it - pages.begin()) - 1;
}

int readerPercent() {
  if (pages.size() <= 1) return 100;
  return page * 100 / ((int)pages.size() - 1);
}

const std::vector<Chapter>& readerChapters() { return chapters; }

int readerChapterIndex(uint32_t offset) {
  int idx = -1;
  for (size_t i = 0; i < chapters.size(); i++) {
    if (chapters[i].offset <= offset) idx = (int)i;
    else break;
  }
  return idx;
}

static uint32_t pageEnd(int p) { return p + 1 < (int)pages.size() ? pages[p + 1] : cur.textLen; }

static int bookmarkOnPage() {
  uint32_t a = pages[page], b = pageEnd(page);
  for (size_t i = 0; i < cur.bookmarks.size(); i++)
    if (cur.bookmarks[i].offset >= a && cur.bookmarks[i].offset < b) return (int)i;
  return -1;
}

bool readerPageHasBookmark() { return open_ && bookmarkOnPage() >= 0; }

static void ribbon() {
  const int x = gfxWidth() - 106, w = 26, h = 44;
  gfxFill(x, 0, w, h);
  for (int i = 0; i < 10; i++) gfxHLine(x + 3 + i, h - 10 + i, w - 6 - 2 * i, WHITE);  // notch
}

void readerShow(Refresh mode) {
  if (!open_) return;
  const PageStyle st = pageStyle(settings.textSize);
  const int W = gfxWidth(), H = gfxHeight();
  const int left = st.left, right = st.left + st.width;
  gfxClear();
  RFile f;
  if (f.open(bookTextPath(cur).c_str(), "r")) {
    bool atEnd;
    int n = readWindow(f, pages[page], atEnd);
    layoutPage(win, n, atEnd, st, true);
  }
  // Header: title and battery.
  gfxTextFit(sans16, left, 28, cur.title.c_str(), W - left - 140);
  int pct = batteryPercent();
  if (pct >= 0) gfxBattery(W - 58, 12, pct, isCharging());
  if (bookmarkOnPage() >= 0) ribbon();
  // Footer: chapter and page.
  int ch = readerChapterIndex(pages[page]);
  char pg[32];
  snprintf(pg, sizeof pg, "%d of %d", page + 1, (int)pages.size());
  int pw = gfxTextWidth(sans16, pg);
  if (ch >= 0) gfxTextFit(sans16, left, H - 12, chapters[ch].title.c_str(), right - left - pw - 32);
  gfxTextRight(sans16, right, H - 12, pg);
  // A thin progress line along the bottom edge.
  const int span = right - left;
  int done = (int)((uint64_t)span * (page + 1) / pages.size());
  gfxHLine(left, H - 4, span);
  gfxFill(left, H - 5, done, 3);
  uiPresent(mode);
}

bool readerNext() {
  if (page + 1 >= (int)pages.size()) return false;
  page++;
  return true;
}

bool readerPrev() {
  if (page == 0) return false;
  page--;
  return true;
}

void readerGoTo(uint32_t offset) {
  if (offset >= cur.textLen) offset = 0;
  findPage(offset);
}

bool readerNextChapter() {
  uint32_t here = pages[page];
  for (const Chapter& c : chapters) {
    if (readerPageOf(c.offset) > page && c.offset > here) {
      findPage(c.offset);
      return true;
    }
  }
  return false;
}

bool readerPrevChapter() {
  int ch = readerChapterIndex(pages[page]);
  if (ch < 0) {
    if (page == 0) return false;
    page = 0;
    return true;
  }
  int start = readerPageOf(chapters[ch].offset);
  if (start < page) {
    page = start;
    return true;
  }
  if (ch == 0) {
    if (page == 0) return false;
    page = 0;
    return true;
  }
  findPage(chapters[ch - 1].offset);
  return true;
}

static String excerptAt(uint32_t offset) {
  RFile f;
  String s;
  if (!f.open(bookTextPath(cur).c_str(), "r")) return s;
  char buf[160];
  f.seek(offset);
  int n = (int)f.read(buf, sizeof buf - 1);
  if (n <= 0) return s;
  buf[n] = 0;
  // Words only: control marks and line breaks become spaces.
  int chars = 0;
  bool space = true;
  for (int i = 0; i < n && chars < 70; i++) {
    unsigned char c = buf[i];
    if (c < 0x20) {
      if (!space) { s += ' '; space = true; }
      continue;
    }
    if (c == ' ' && space) continue;
    if ((c & 0xC0) == 0xC0) {
      // Copy a whole UTF-8 sequence or stop.
      int len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
      if (i + len > n) break;
      for (int k = 0; k < len; k++) s += buf[i + k];
      i += len - 1;
    } else if ((c & 0xC0) == 0x80) {
      continue;  // stray continuation byte at the start
    } else {
      s += (char)c;
    }
    space = c == ' ';
    chars++;
  }
  s.trim();
  if (chars >= 70) s += "\xE2\x80\xA6";
  return s;
}

bool readerToggleBookmark() {
  int at = bookmarkOnPage();
  if (at >= 0) {
    cur.bookmarks.erase(cur.bookmarks.begin() + at);
    readerSave(true);
    return false;
  }
  Bookmark m;
  m.offset = pages[page];
  m.excerpt = excerptAt(m.offset);
  cur.bookmarks.push_back(m);
  std::sort(cur.bookmarks.begin(), cur.bookmarks.end(),
            [](const Bookmark& a, const Bookmark& b) { return a.offset < b.offset; });
  readerSave(true);
  return true;
}

void readerRelayout() {
  if (!open_) return;
  lastProgress = -100;
  uint32_t here = pages[page];
  if (!loadPages(settings.textSize)) buildPages(settings.textSize);
  findPage(here);
}

void readerSetTextSize(int size) {
  if (size < 0 || size >= pageStyleCount()) return;
  uint32_t here = open_ ? pages[page] : 0;
  settings.textSize = size;
  settingsSave();
  if (!open_) return;
  lastProgress = -100;
  if (!loadPages(size)) buildPages(size);
  findPage(here);
}

void readerSave(bool force) {
  if (!open_ || pages.empty()) return;
  cur.pos = pages[page];
  if (!force && cur.pos == savedPos) return;
  if (bookSaveState(cur)) savedPos = cur.pos;
}
