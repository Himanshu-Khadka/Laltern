#include "library.h"
#include <FS.h>
#include <SD_MMC.h>
#include <ArduinoJson.h>
#include <algorithm>
#include "board.h"
#include "convert.h"

static bool mounted = false;

bool sdBegin() {
  if (mounted) return true;
  SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0, PIN_SD_D1, PIN_SD_D2, PIN_SD_D3);
  // Try the fast 4-bit bus first, then the 1-bit bus Waveshare's examples use.
  mounted = SD_MMC.begin("/sdcard", false, false, SDMMC_FREQ_DEFAULT);
  if (!mounted) {
    SD_MMC.end();
    mounted = SD_MMC.begin("/sdcard", true, false, SDMMC_FREQ_DEFAULT);
  }
  if (!mounted) return false;
  if (SD_MMC.cardType() == CARD_NONE) {
    SD_MMC.end();
    mounted = false;
    return false;
  }
  if (!SD_MMC.exists(BOOKS_DIR)) SD_MMC.mkdir(BOOKS_DIR);
  // Earlier versions kept their files in /.laltern, /.linden or /.recto; keep
  // places and bookmarks.
  if (!SD_MMC.exists(EZREAD_DIR) && SD_MMC.exists("/.laltern")) SD_MMC.rename("/.laltern", EZREAD_DIR);
  if (!SD_MMC.exists(EZREAD_DIR) && SD_MMC.exists("/.linden")) SD_MMC.rename("/.linden", EZREAD_DIR);
  if (!SD_MMC.exists(EZREAD_DIR) && SD_MMC.exists("/.recto")) SD_MMC.rename("/.recto", EZREAD_DIR);
  if (!SD_MMC.exists(EZREAD_DIR)) SD_MMC.mkdir(EZREAD_DIR);
  if (!SD_MMC.exists(CACHE_DIR)) SD_MMC.mkdir(CACHE_DIR);
  if (!SD_MMC.exists(STATE_DIR)) SD_MMC.mkdir(STATE_DIR);
  return true;
}

bool sdReady() { return mounted; }

void sdEnd() {
  if (mounted) SD_MMC.end();
  mounted = false;
}

uint64_t sdFreeBytes() { return mounted ? SD_MMC.totalBytes() - SD_MMC.usedBytes() : 0; }
uint64_t sdTotalBytes() { return mounted ? SD_MMC.totalBytes() : 0; }

static bool isBookName(const String& n) {
  if (n.length() == 0 || n[0] == '.') return false;  // hidden and macOS "._" files
  String l = n;
  l.toLowerCase();
  return l.endsWith(".epub") || l.endsWith(".txt");
}

static void scanDir(const String& dir, int depth, std::vector<BookFile>& out) {
  File d = SD_MMC.open(dir);
  if (!d || !d.isDirectory()) return;
  while (true) {
    File f = d.openNextFile();
    if (!f) break;
    String name = f.name();
    int slash = name.lastIndexOf('/');
    if (slash >= 0) name = name.substring(slash + 1);
    String path = dir == "/" ? "/" + name : dir + "/" + name;
    if (f.isDirectory()) {
      if (depth > 0 && name[0] != '.' && path != BOOKS_DIR && name != "System Volume Information")
        scanDir(path, depth - 1, out);
    } else if (isBookName(name)) {
      out.push_back({path, name, (uint32_t)f.size()});
    }
    f.close();
    if (out.size() >= 500) break;
  }
  d.close();
}

std::vector<BookFile> listBookFiles() {
  std::vector<BookFile> out;
  if (!mounted) return out;
  scanDir(BOOKS_DIR, 3, out);
  scanDir("/", 0, out);
  return out;
}

static String makeKey(const String& name, uint32_t size) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < name.length(); i++) { h ^= (uint8_t)name[i]; h *= 16777619u; }
  h ^= size; h *= 16777619u;
  h ^= size >> 16; h *= 16777619u;
  char k[9];
  snprintf(k, sizeof k, "%08x", (unsigned)h);
  return String(k);
}

String bookTextPath(const Book& b) { return String(CACHE_DIR "/") + b.key + ".txt"; }
String bookTocPath(const Book& b) { return String(CACHE_DIR "/") + b.key + ".toc"; }
String bookPagesPath(const Book& b, int variant) { return String(CACHE_DIR "/") + b.key + ".p" + String(variant); }
static String statePath(const String& key) { return String(STATE_DIR "/") + key + ".json"; }

bool bookLoadState(Book& b) {
  File f = SD_MMC.open(statePath(b.key));
  if (!f) return false;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return false;
  b.title = doc["title"] | b.title.c_str();
  b.author = doc["author"] | "";
  b.pos = doc["pos"] | 0;
  b.textLen = doc["len"] | 0;
  b.seq = doc["seq"] | 0;
  b.bookmarks.clear();
  for (JsonObject m : doc["bm"].as<JsonArray>()) {
    Bookmark bm;
    bm.offset = m["o"] | 0;
    bm.excerpt = m["t"] | "";
    b.bookmarks.push_back(bm);
  }
  // A converted book needs its text file; if it is gone, convert again.
  if (b.textLen && !SD_MMC.exists(bookTextPath(b))) b.textLen = 0;
  return true;
}

bool bookSaveState(const Book& b) {
  JsonDocument doc;
  doc["file"] = b.file;
  doc["title"] = b.title;
  doc["author"] = b.author;
  doc["pos"] = b.pos;
  doc["len"] = b.textLen;
  doc["seq"] = b.seq;
  JsonArray arr = doc["bm"].to<JsonArray>();
  for (const Bookmark& m : b.bookmarks) {
    JsonObject o = arr.add<JsonObject>();
    o["o"] = m.offset;
    o["t"] = m.excerpt;
  }
  String tmp = statePath(b.key) + ".new";
  File f = SD_MMC.open(tmp, FILE_WRITE);
  if (!f) return false;
  serializeJson(doc, f);
  f.close();
  SD_MMC.remove(statePath(b.key));
  return SD_MMC.rename(tmp, statePath(b.key));
}

void libraryScan(std::vector<Book>& books) {
  books.clear();
  for (const BookFile& bf : listBookFiles()) {
    Book b;
    b.path = bf.path;
    b.file = bf.name;
    b.size = bf.size;
    b.key = makeKey(bf.name, bf.size);
    String lower = bf.name;
    lower.toLowerCase();
    b.epub = lower.endsWith(".epub");
    b.title = titleFromFileName(bf.name.c_str()).c_str();
    bookLoadState(b);
    books.push_back(b);
  }
  std::sort(books.begin(), books.end(), [](const Book& a, const Book& b) {
    if (a.seq != b.seq) return a.seq > b.seq;
    return strcasecmp(a.title.c_str(), b.title.c_str()) < 0;
  });
}

bool bookDelete(const String& path) {
  for (const BookFile& bf : listBookFiles()) {
    if (bf.path != path) continue;
    String key = makeKey(bf.name, bf.size);
    SD_MMC.remove(statePath(key));
    SD_MMC.remove(String(CACHE_DIR "/") + key + ".txt");
    SD_MMC.remove(String(CACHE_DIR "/") + key + ".toc");
    for (int i = 0; i < 8; i++) SD_MMC.remove(String(CACHE_DIR "/") + key + ".p" + String(i));
    return SD_MMC.remove(path);
  }
  return false;
}

bool loadChapters(const Book& b, std::vector<Chapter>& out) {
  out.clear();
  File f = SD_MMC.open(bookTocPath(b));
  if (!f) return false;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    int tab = line.indexOf('\t');
    if (tab <= 0) continue;
    Chapter c;
    c.offset = strtoul(line.substring(0, tab).c_str(), nullptr, 10);
    c.title = line.substring(tab + 1);
    out.push_back(c);
    if (out.size() >= 2000) break;
  }
  f.close();
  return !out.empty();
}
