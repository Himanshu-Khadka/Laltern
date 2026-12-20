#include "convert.h"
#include <string.h>
#include <stdlib.h>
#include <vector>
#include <algorithm>
#include "rfile.h"

#ifdef HOST_TEST
#include <zlib.h>
static bool inflateRaw(const uint8_t* in, size_t inLen, uint8_t* out, size_t outLen) {
  z_stream z = {};
  if (inflateInit2(&z, -15) != Z_OK) return false;
  z.next_in = (Bytef*)in;
  z.avail_in = inLen;
  z.next_out = out;
  z.avail_out = outLen;
  int r = inflate(&z, Z_FINISH);
  inflateEnd(&z);
  return r == Z_STREAM_END || z.total_out == outLen;
}
#define bigAlloc malloc
#else
#include <Arduino.h>
extern "C" {
#include "miniz.h"
}
// The decompressor's tables are about 11 KB, more than the main task's
// stack holds, so they live on the heap (tinfl_decompress_mem_to_mem would
// put them on the stack and crash the board).
static bool inflateRaw(const uint8_t* in, size_t inLen, uint8_t* out, size_t outLen) {
  tinfl_decompressor* d = (tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));
  if (!d) d = (tinfl_decompressor*)heap_caps_malloc(sizeof(tinfl_decompressor), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!d) return false;
  tinfl_init(d);
  size_t inBytes = inLen, outBytes = outLen;
  tinfl_status st = tinfl_decompress(d, in, &inBytes, out, out, &outBytes, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  free(d);
  return st == TINFL_STATUS_DONE && outBytes == outLen;
}
static void* bigAlloc(size_t n) {
  void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : malloc(n);
}
#endif

// ---------------------------------------------------------------- helpers

bool endsWithNoCase(const std::string& s, const char* suffix) {
  size_t n = strlen(suffix);
  if (s.size() < n) return false;
  return strcasecmp(s.c_str() + s.size() - n, suffix) == 0;
}

std::string titleFromFileName(const std::string& name) {
  std::string t = name;
  size_t slash = t.find_last_of('/');
  if (slash != std::string::npos) t = t.substr(slash + 1);
  size_t dot = t.find_last_of('.');
  if (dot != std::string::npos && dot > 0) t = t.substr(0, dot);
  for (char& c : t)
    if (c == '_') c = ' ';
  return t;
}

static void appendUtf8(std::string& s, uint32_t cp) {
  if (cp < 0x80) s += (char)cp;
  else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 0x3F)); }
  else if (cp < 0x10000) {
    s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F));
  } else {
    s += (char)(0xF0 | (cp >> 18)); s += (char)(0x80 | ((cp >> 12) & 0x3F));
    s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F));
  }
}

static std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (unsigned char)s[a] <= ' ') a++;
  while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
  return s.substr(a, b - a);
}

// Writes Laltern text with whitespace folded and paragraphs tracked.
class TextOut {
 public:
  bool open(const char* path) { n_ = 0; total_ = 0; atPara_ = true; space_ = false; return f_.open(path, "w"); }
  ~TextOut() { close(); }
  void close() {
    flush();
    f_.close();
  }
  uint32_t offset() const { return total_; }
  bool atParagraphStart() const { return atPara_; }
  // Text character (UTF-8 byte); whitespace is folded.
  void text(char c) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      if (!atPara_) space_ = true;
      return;
    }
    if (space_) { raw(' '); space_ = false; }
    raw(c);
    atPara_ = false;
  }
  void text(const std::string& s) { for (char c : s) text(c); }
  void endParagraph() {
    if (!atPara_) raw('\n');
    atPara_ = true;
    space_ = false;
  }
  void heading() {  // the next paragraph is a heading
    endParagraph();
    raw('\x01');
  }
  void cancelHeading() {  // heading marker with no text after it
    if (n_ > 0 && buf_[n_ - 1] == '\x01') { n_--; total_--; }
  }
  void pageBreak() {
    endParagraph();
    if (total_ > 0 && lastRaw_ != '\f') raw('\f');
  }

 private:
  void raw(char c) {
    buf_[n_++] = c;
    total_++;
    lastRaw_ = c;
    if (n_ == sizeof(buf_)) flush();
  }
  void flush() {
    if (n_ && f_.ok()) f_.write(buf_, n_);
    n_ = 0;
  }
  RFile f_;
  char buf_[4096];
  size_t n_ = 0;
  uint32_t total_ = 0;
  bool atPara_ = true, space_ = false;
  char lastRaw_ = 0;
};

struct TocEntry {
  uint32_t offset;
  std::string title;
};

static bool writeToc(const char* path, const std::vector<TocEntry>& toc) {
  RFile f;
  if (!f.open(path, "w")) return false;
  for (const TocEntry& e : toc) {
    char num[16];
    snprintf(num, sizeof num, "%u\t", (unsigned)e.offset);
    f.write(num, strlen(num));
    std::string t = e.title;
    for (char& c : t)
      if (c == '\n' || c == '\t' || c == '\r') c = ' ';
    f.write(t.data(), t.size());
    f.write("\n", 1);
  }
  return true;
}

// ---------------------------------------------------------------- entities

static const struct { const char* name; uint16_t cp; } kEntities[] = {
    {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '},
    {"mdash", 0x2014}, {"ndash", 0x2013}, {"hellip", 0x2026}, {"lsquo", 0x2018}, {"rsquo", 0x2019},
    {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"laquo", 0xAB}, {"raquo", 0xBB}, {"copy", 0xA9},
    {"reg", 0xAE}, {"trade", 0x2122}, {"deg", 0xB0}, {"middot", 0xB7}, {"bull", 0x2022},
    {"shy", 0xAD}, {"thinsp", ' '}, {"ensp", ' '}, {"emsp", ' '}, {"eacute", 0xE9},
    {"egrave", 0xE8}, {"ecirc", 0xEA}, {"aacute", 0xE1}, {"agrave", 0xE0}, {"acirc", 0xE2},
    {"iacute", 0xED}, {"oacute", 0xF3}, {"uacute", 0xFA}, {"ntilde", 0xF1}, {"ccedil", 0xE7},
    {"auml", 0xE4}, {"ouml", 0xF6}, {"uuml", 0xFC}, {"szlig", 0xDF}, {"Eacute", 0xC9},
    {"aelig", 0xE6}, {"oelig", 0x153}, {"pound", 0xA3}, {"euro", 0x20AC}, {"sect", 0xA7},
    {"para", 0xB6}, {"frac12", 0xBD}, {"frac14", 0xBC}, {"frac34", 0xBE}, {"times", 0xD7},
    {"dagger", 0x2020}, {"prime", 0x2032}, {"iexcl", 0xA1}, {"iquest", 0xBF}, {"zwnj", 0x200C},
};

// Decodes an entity at p (pointing at '&'); returns chars consumed or 0.
static int decodeEntity(const char* p, const char* end, std::string& out) {
  const char* q = p + 1;
  const char* semi = q;
  while (semi < end && semi - q < 12 && *semi != ';') semi++;
  if (semi >= end || *semi != ';') return 0;
  std::string name(q, semi - q);
  uint32_t cp = 0;
  if (!name.empty() && name[0] == '#') {
    if (name.size() > 1 && (name[1] == 'x' || name[1] == 'X')) cp = strtoul(name.c_str() + 2, nullptr, 16);
    else cp = strtoul(name.c_str() + 1, nullptr, 10);
    if (cp == 0 || cp > 0x10FFFF) return 0;
  } else {
    for (auto& e : kEntities)
      if (name == e.name) { cp = e.cp; break; }
    if (!cp) return 0;
  }
  if (cp == 0xA0) cp = ' ';
  appendUtf8(out, cp);
  return semi - p + 1;
}

static std::string decodeText(const std::string& s) {
  std::string out;
  const char* p = s.data();
  const char* end = p + s.size();
  while (p < end) {
    if (*p == '&') {
      int n = decodeEntity(p, end, out);
      if (n) { p += n; continue; }
    }
    out += *p++;
  }
  return out;
}

// ---------------------------------------------------------------- ZIP

struct ZipEntry {
  std::string name;
  uint16_t method;
  uint32_t csize, usize, local;
};

static uint16_t rd16(const uint8_t* p) { return p[0] | (p[1] << 8); }
static uint32_t rd32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

class Zip {
 public:
  bool open(const char* path) {
    if (!f_.open(path, "r")) return false;
    size_ = f_.size();
    if (size_ < 22) return false;
    uint32_t tail = std::min<uint32_t>(size_, 65557);
    std::vector<uint8_t> t(tail);
    f_.seek(size_ - tail);
    if (f_.read(t.data(), tail) != tail) return false;
    int eocd = -1;
    for (int i = (int)tail - 22; i >= 0; i--)
      if (rd32(&t[i]) == 0x06054b50) { eocd = i; break; }
    if (eocd < 0) return false;
    uint16_t count = rd16(&t[eocd + 10]);
    uint32_t cdSize = rd32(&t[eocd + 12]);
    uint32_t cdOff = rd32(&t[eocd + 16]);
    if (cdOff + cdSize > size_ || cdSize > 4 * 1024 * 1024) return false;
    std::vector<uint8_t> cd(cdSize);
    f_.seek(cdOff);
    if (f_.read(cd.data(), cdSize) != cdSize) return false;
    uint32_t p = 0;
    for (int i = 0; i < count && p + 46 <= cdSize; i++) {
      if (rd32(&cd[p]) != 0x02014b50) break;
      ZipEntry e;
      e.method = rd16(&cd[p + 10]);
      e.csize = rd32(&cd[p + 20]);
      e.usize = rd32(&cd[p + 24]);
      uint16_t nl = rd16(&cd[p + 28]), xl = rd16(&cd[p + 30]), cl = rd16(&cd[p + 32]);
      e.local = rd32(&cd[p + 42]);
      if (p + 46 + nl > cdSize) break;
      e.name.assign((const char*)&cd[p + 46], nl);
      entries_.push_back(e);
      p += 46 + nl + xl + cl;
    }
    return !entries_.empty();
  }

  const ZipEntry* find(const std::string& name) const {
    for (const auto& e : entries_)
      if (e.name == name) return &e;
    for (const auto& e : entries_)
      if (strcasecmp(e.name.c_str(), name.c_str()) == 0) return &e;
    return nullptr;
  }

  // Reads a whole entry as a NUL-terminated string.
  bool read(const ZipEntry& e, std::string& out) {
    out.clear();
    if (e.usize > 6 * 1024 * 1024 || e.csize > 6 * 1024 * 1024) return false;
    uint8_t lh[30];
    if (!f_.seek(e.local) || f_.read(lh, 30) != 30 || rd32(lh) != 0x04034b50) return false;
    uint32_t data = e.local + 30 + rd16(lh + 26) + rd16(lh + 28);
    if (data + e.csize > size_) return false;
    f_.seek(data);
    if (e.method == 0) {
      out.resize(e.csize);
      return f_.read(&out[0], e.csize) == e.csize;
    }
    if (e.method != 8) return false;
    uint8_t* in = (uint8_t*)bigAlloc(e.csize + 1);
    if (!in) return false;
    bool ok = f_.read(in, e.csize) == e.csize;
    if (ok) {
      out.resize(e.usize);
      ok = e.usize == 0 || inflateRaw(in, e.csize, (uint8_t*)&out[0], e.usize);
    }
    free(in);
    if (!ok) out.clear();
    return ok;
  }

  const std::vector<ZipEntry>& entries() const { return entries_; }

 private:
  RFile f_;
  uint32_t size_ = 0;
  std::vector<ZipEntry> entries_;
};

// ---------------------------------------------------------------- XML bits

// Finds attribute value in a tag's text (between '<' and '>').
static bool attr(const std::string& tag, const char* name, std::string& val) {
  size_t n = strlen(name);
  size_t p = 0;
  while ((p = tag.find(name, p)) != std::string::npos) {
    bool startOk = p > 0 && (tag[p - 1] == ' ' || tag[p - 1] == '\t' || tag[p - 1] == '\n' || tag[p - 1] == '\r' || tag[p - 1] == ':');
    size_t q = p + n;
    while (q < tag.size() && (tag[q] == ' ' || tag[q] == '\t')) q++;
    if (startOk && q < tag.size() && tag[q] == '=') {
      q++;
      while (q < tag.size() && (tag[q] == ' ' || tag[q] == '\t')) q++;
      if (q < tag.size() && (tag[q] == '"' || tag[q] == '\'')) {
        char quote = tag[q];
        size_t e = tag.find(quote, q + 1);
        if (e == std::string::npos) return false;
        val = decodeText(tag.substr(q + 1, e - q - 1));
        return true;
      }
    }
    p += n;
  }
  return false;
}

// Lower-case local tag name of "<ns:Name attr..." (no prefix).
static std::string tagName(const std::string& tag) {
  size_t i = 0;
  if (i < tag.size() && tag[i] == '/') i++;
  size_t s = i;
  while (i < tag.size() && !strchr(" \t\r\n/>", tag[i])) i++;
  std::string n = tag.substr(s, i - s);
  size_t colon = n.find(':');
  if (colon != std::string::npos) n = n.substr(colon + 1);
  for (char& c : n) c = tolower((unsigned char)c);
  return n;
}

// Text content of the first element with this local name.
static std::string elementText(const std::string& xml, const char* local) {
  size_t p = 0;
  while ((p = xml.find('<', p)) != std::string::npos) {
    size_t e = xml.find('>', p);
    if (e == std::string::npos) break;
    std::string tag = xml.substr(p + 1, e - p - 1);
    if (!tag.empty() && tag[0] != '/' && tagName(tag) == local) {
      size_t close = xml.find('<', e);
      if (close == std::string::npos) break;
      return trim(decodeText(xml.substr(e + 1, close - e - 1)));
    }
    p = e + 1;
  }
  return "";
}

static std::string urlDecode(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
      o += (char)strtoul(s.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    } else {
      o += s[i];
    }
  }
  return o;
}

static std::string resolvePath(const std::string& base, std::string href) {
  size_t hash = href.find('#');
  if (hash != std::string::npos) href = href.substr(0, hash);
  href = urlDecode(href);
  std::string path = href[0] == '/' ? href.substr(1) : base + href;
  // fold "dir/../"
  std::vector<std::string> parts;
  size_t s = 0;
  while (s <= path.size()) {
    size_t e = path.find('/', s);
    if (e == std::string::npos) e = path.size();
    std::string part = path.substr(s, e - s);
    if (part == "..") { if (!parts.empty()) parts.pop_back(); }
    else if (!part.empty() && part != ".") parts.push_back(part);
    s = e + 1;
  }
  std::string out;
  for (size_t i = 0; i < parts.size(); i++) { if (i) out += '/'; out += parts[i]; }
  return out;
}

// ---------------------------------------------------------------- XHTML

static bool isBlock(const std::string& n) {
  static const char* const kBlocks[] = {"p", "div", "br", "li", "ul", "ol", "tr", "table", "blockquote",
                                        "section", "article", "header", "footer", "aside", "hr", "pre",
                                        "dd", "dt", "dl", "figure", "figcaption", "h4", "h5", "h6",
                                        "nav", "body", "td", "th", "center", "address", "caption"};
  for (const char* b : kBlocks)
    if (n == b) return true;
  return false;
}

// Appends one XHTML document; returns the first heading's text.
static std::string convertXhtml(const std::string& doc, TextOut& out) {
  std::string firstHeading, headingText;
  int skip = 0;          // inside head/script/style
  int inHeading = 0;     // inside h1..h3
  bool headingOpen = false;
  const char* p = doc.data();
  const char* end = p + doc.size();
  std::string ent;
  while (p < end) {
    if (*p == '<') {
      if (end - p >= 4 && memcmp(p, "<!--", 4) == 0) {
        const char* e = strstr(p + 4, "-->");
        p = e ? e + 3 : end;
        continue;
      }
      if (end - p >= 9 && memcmp(p, "<![CDATA[", 9) == 0) {
        const char* e = strstr(p + 9, "]]>");
        const char* stop = e ? e : end;
        if (!skip) for (const char* q = p + 9; q < stop; q++) out.text(*q);
        p = e ? e + 3 : end;
        continue;
      }
      const char* e = (const char*)memchr(p, '>', end - p);
      if (!e) break;
      std::string tag(p + 1, e - p - 1);
      p = e + 1;
      if (tag.empty() || tag[0] == '?' || tag[0] == '!') continue;
      const bool closing = tag[0] == '/';
      const bool selfClosing = tag.back() == '/';
      std::string n = tagName(tag);
      if (n == "head" || n == "script" || n == "style" || n == "svg" || n == "math") {
        if (selfClosing) continue;
        skip += closing ? -1 : 1;
        if (skip < 0) skip = 0;
        continue;
      }
      if (skip) continue;
      if (n == "h1" || n == "h2" || n == "h3") {
        if (!closing) {
          if (inHeading == 0) { out.heading(); headingOpen = true; headingText.clear(); }
          inHeading++;
        } else if (inHeading > 0) {
          inHeading--;
          if (inHeading == 0) {
            if (out.atParagraphStart()) out.cancelHeading();  // empty heading
            out.endParagraph();
            if (firstHeading.empty()) firstHeading = trim(headingText);
            headingOpen = false;
          }
        }
        continue;
      }
      if (n == "br" && inHeading) { out.text(' '); headingText += ' '; continue; }
      if (isBlock(n) && !inHeading) out.endParagraph();
      if (n == "img" && !closing) {
        // Keep the picture's description, if any, as its own line.
        std::string alt;
        if (attr(tag, "alt", alt) && trim(alt).size() > 1) {
          out.endParagraph();
          out.text("[" + trim(alt) + "]");
          out.endParagraph();
        }
      }
      continue;
    }
    if (skip) { p++; continue; }
    if (*p == '&') {
      ent.clear();
      int k = decodeEntity(p, end, ent);
      if (k) {
        out.text(ent);
        if (inHeading) headingText += ent;
        p += k;
        continue;
      }
    }
    out.text(*p);
    if (inHeading) headingText += (*p == '\n' || *p == '\r' || *p == '\t') ? ' ' : *p;
    p++;
  }
  if (headingOpen) {
    if (out.atParagraphStart()) out.cancelHeading();
    out.endParagraph();
  }
  out.endParagraph();
  // Squash runs of spaces in the heading text.
  std::string h;
  for (char c : firstHeading)
    if (!(c == ' ' && !h.empty() && h.back() == ' ')) h += c;
  if (h.size() > 90) h = h.substr(0, 87) + "...";
  return h;
}

struct Opf {
  std::string title, author, dir;
  std::vector<std::string> spine;  // zip paths in reading order
  std::string ncx, nav;
};

static bool readOpf(Zip& zip, Opf& opf) {
  std::string container, opfPath;
  const ZipEntry* c = zip.find("META-INF/container.xml");
  if (c && zip.read(*c, container)) {
    size_t p = container.find("<rootfile");
    if (p != std::string::npos) {
      size_t e = container.find('>', p);
      attr(container.substr(p, e - p), "full-path", opfPath);
    }
  }
  if (opfPath.empty()) {  // fall back to the first .opf file
    for (const auto& e : zip.entries())
      if (endsWithNoCase(e.name, ".opf")) { opfPath = e.name; break; }
  }
  const ZipEntry* oe = opfPath.empty() ? nullptr : zip.find(opfPath);
  std::string xml;
  if (!oe || !zip.read(*oe, xml)) return false;
  size_t slash = opfPath.find_last_of('/');
  opf.dir = slash == std::string::npos ? "" : opfPath.substr(0, slash + 1);
  opf.title = elementText(xml, "title");
  opf.author = elementText(xml, "creator");
  struct Item { std::string id, href, type, props; };
  std::vector<Item> items;
  std::vector<std::pair<std::string, bool>> refs;
  std::string tocId;
  size_t p = 0;
  while ((p = xml.find('<', p)) != std::string::npos) {
    size_t e = xml.find('>', p);
    if (e == std::string::npos) break;
    std::string tag = xml.substr(p + 1, e - p - 1);
    std::string n = tagName(tag);
    if (n == "item" && tag[0] != '/') {
      Item it;
      attr(tag, "id", it.id);
      attr(tag, "href", it.href);
      attr(tag, "media-type", it.type);
      attr(tag, "properties", it.props);
      items.push_back(it);
    } else if (n == "itemref" && tag[0] != '/') {
      std::string id, linear;
      attr(tag, "idref", id);
      attr(tag, "linear", linear);
      refs.push_back({id, linear != "no"});
    } else if (n == "spine" && tag[0] != '/') {
      attr(tag, "toc", tocId);
    }
    p = e + 1;
  }
  for (const auto& r : refs) {
    for (const auto& it : items) {
      if (it.id == r.first && r.second) {
        opf.spine.push_back(resolvePath(opf.dir, it.href));
        break;
      }
    }
  }
  for (const auto& it : items) {
    if (it.props.find("nav") != std::string::npos) opf.nav = resolvePath(opf.dir, it.href);
    if (it.id == tocId || it.type == "application/x-dtbncx+xml") opf.ncx = resolvePath(opf.dir, it.href);
  }
  return !opf.spine.empty();
}

// Chapter names from the book's own contents (EPUB 2 toc.ncx), by file.
static void readNcx(Zip& zip, const std::string& path, std::vector<std::pair<std::string, std::string>>& out) {
  const ZipEntry* e = zip.find(path);
  std::string xml;
  if (!e || !zip.read(*e, xml)) return;
  size_t slash = path.find_last_of('/');
  std::string dir = slash == std::string::npos ? "" : path.substr(0, slash + 1);
  size_t p = 0;
  while ((p = xml.find("<navPoint", p)) != std::string::npos) {
    size_t lab = xml.find("<text", p);
    size_t con = xml.find("<content", p);
    if (lab == std::string::npos || con == std::string::npos) break;
    size_t ls = xml.find('>', lab), le = xml.find("</", ls);
    size_t ce = xml.find('>', con);
    std::string src;
    attr(xml.substr(con, ce - con), "src", src);
    if (ls != std::string::npos && le != std::string::npos && !src.empty()) {
      std::string file = resolvePath(dir, src);
      bool seen = false;
      for (auto& o : out) if (o.first == file) { seen = true; break; }
      if (!seen) out.push_back({file, trim(decodeText(xml.substr(ls + 1, le - ls - 1)))});
    }
    p = con + 1;
  }
}

// Chapter names from an EPUB 3 nav document, by file.
static void readNav(Zip& zip, const std::string& path, std::vector<std::pair<std::string, std::string>>& out) {
  const ZipEntry* e = zip.find(path);
  std::string xml;
  if (!e || !zip.read(*e, xml)) return;
  size_t slash = path.find_last_of('/');
  std::string dir = slash == std::string::npos ? "" : path.substr(0, slash + 1);
  size_t navStart = xml.find("epub:type=\"toc\"");
  size_t p = navStart == std::string::npos ? 0 : navStart;
  size_t navEnd = xml.find("</nav>", p);
  while ((p = xml.find("<a", p)) != std::string::npos && (navEnd == std::string::npos || p < navEnd)) {
    size_t te = xml.find('>', p);
    if (te == std::string::npos) break;
    std::string href;
    if (!attr(xml.substr(p, te - p), "href", href)) { p = te; continue; }
    size_t close = xml.find("</a>", te);
    if (close == std::string::npos) break;
    std::string inner = xml.substr(te + 1, close - te - 1), text;
    bool inTag = false;  // drop nested tags
    for (char c : inner) {
      if (c == '<') inTag = true;
      else if (c == '>') inTag = false;
      else if (!inTag) text += c;
    }
    std::string file = resolvePath(dir, href);
    bool seen = false;
    for (auto& o : out) if (o.first == file) { seen = true; break; }
    if (!seen) out.push_back({file, trim(decodeText(text))});
    p = close;
  }
}

bool epubMetadata(const char* srcPath, std::string& title, std::string& author) {
  Zip zip;
  Opf opf;
  if (!zip.open(srcPath) || !readOpf(zip, opf)) return false;
  title = opf.title;
  author = opf.author;
  return true;
}

static bool convertEpub(const char* src, TextOut& out, std::vector<TocEntry>& toc, ConvertResult& r,
                        ProgressFn progress) {
  Zip zip;
  if (!zip.open(src)) { r.error = "This EPUB file could not be opened"; return false; }
  Opf opf;
  if (!readOpf(zip, opf)) { r.error = "This EPUB has no readable contents"; return false; }
  r.title = opf.title;
  r.author = opf.author;
  std::vector<std::pair<std::string, std::string>> names;
  if (!opf.nav.empty()) readNav(zip, opf.nav, names);
  if (names.empty() && !opf.ncx.empty()) readNcx(zip, opf.ncx, names);
  std::string doc;
  for (size_t i = 0; i < opf.spine.size(); i++) {
    if (progress) progress((int)(i * 100 / opf.spine.size()));
    const ZipEntry* e = zip.find(opf.spine[i]);
    if (!e || !zip.read(*e, doc)) continue;
    out.pageBreak();
    uint32_t start = out.offset();
    std::string heading = convertXhtml(doc, out);
    if (out.offset() == start) continue;  // nothing readable in this part
    std::string name;
    for (auto& n : names)
      if (n.first == opf.spine[i]) { name = n.second; break; }
    if (name.empty()) name = heading;
    if (!name.empty()) toc.push_back({start, name});
  }
  doc.clear();
  doc.shrink_to_fit();
  if (out.offset() == 0) { r.error = "No text found in this EPUB"; return false; }
  return true;
}

// ---------------------------------------------------------------- TXT

static bool validUtf8(const uint8_t* s, size_t n) {
  size_t i = 0;
  while (i < n) {
    uint8_t c = s[i];
    int k = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (k < 0) return false;
    if (i + k >= n) return true;  // cut at the end of the sample
    for (int j = 1; j <= k; j++)
      if ((s[i + j] & 0xC0) != 0x80) return false;
    i += k + 1;
  }
  return true;
}

static const uint16_t kCp1252[32] = {
    0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F,
    0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};

static bool startsWithNumber(const std::string& rest) {
  if (rest.empty()) return true;
  if (isdigit((unsigned char)rest[0])) return true;
  size_t i = 0;
  while (i < rest.size() && strchr("IVXLCivxlc", rest[i])) i++;
  if (i > 0 && (i == rest.size() || strchr(".: -", rest[i]))) return true;
  static const char* const kNums[] = {"One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine",
                                      "Ten", "Eleven", "Twelve", "First", "Second", "Third", "The ", "ONE",
                                      "TWO", "THREE", "FOUR", "FIVE", "SIX", "SEVEN", "EIGHT", "NINE", "TEN",
                                      "FIRST", "SECOND", "THIRD", "THE "};
  for (const char* n : kNums)
    if (rest.compare(0, strlen(n), n) == 0) return true;
  return false;
}

static bool looksLikeChapter(const std::string& line) {
  if (line.empty() || line.size() > 60) return false;
  static const char* const kWords[] = {"CHAPTER", "Chapter", "BOOK", "Book", "PART", "Part", "STAVE", "Stave",
                                       "LETTER", "Letter"};
  for (const char* w : kWords) {
    size_t n = strlen(w);
    if (line.compare(0, n, w) == 0 && (line.size() == n || line[n] == ' ' || line[n] == '.')) {
      size_t r = n;
      while (r < line.size() && (line[r] == ' ' || line[r] == '.')) r++;
      if (startsWithNumber(line.substr(r))) return true;
    }
  }
  static const char* const kAlone[] = {"PROLOGUE", "Prologue", "EPILOGUE", "Epilogue", "PREFACE", "Preface",
                                       "INTRODUCTION", "Introduction", "AFTERWORD", "Afterword"};
  for (const char* w : kAlone)
    if (line.compare(0, strlen(w), w) == 0 && line.size() < 30) return true;
  // A Roman numeral on its own: "IV." or "XII"
  size_t i = 0;
  while (i < line.size() && strchr("IVXLC", line[i])) i++;
  if (i > 0 && i <= 7) {
    std::string rest = line.substr(i);
    if (rest.empty() || rest == ".") return true;
  }
  return false;
}

static bool convertTxt(const char* src, TextOut& out, std::vector<TocEntry>& toc, ConvertResult& r,
                       ProgressFn progress) {
  RFile f;
  if (!f.open(src, "r")) { r.error = "This text file could not be opened"; return false; }
  const uint32_t size = f.size();
  // Look at the start to pick the encoding and the line style.
  std::vector<uint8_t> sample(std::min<uint32_t>(size, 65536));
  f.read(sample.data(), sample.size());
  const bool utf8 = validUtf8(sample.data(), sample.size());
  int lines = 0, blank = 0, shortish = 0;
  {
    int len = 0;
    for (uint8_t c : sample) {
      if (c == '\r') continue;
      if (c == '\n') {
        lines++;
        if (len == 0) blank++;
        else if (len >= 40 && len <= 90) shortish++;
        len = 0;
      } else if (c != ' ' || len) {
        len++;
      }
    }
  }
  const int nonBlank = lines - blank;
  // Hard-wrapped text (like Project Gutenberg): join lines, blank line = new paragraph.
  const bool wrapped = nonBlank > 20 && blank * 20 > nonBlank && shortish * 2 > nonBlank;
  // Project Gutenberg wrappers: skip licence text around the book.
  std::string sampleStr((const char*)sample.data(), sample.size());
  const bool gutenberg = sampleStr.find("*** START OF") != std::string::npos;
  bool inBook = !gutenberg;
  if (gutenberg) {
    size_t t = sampleStr.find("\nTitle:");
    if (t != std::string::npos) r.title = trim(sampleStr.substr(t + 7, sampleStr.find('\n', t + 7) - t - 7));
    size_t a = sampleStr.find("\nAuthor:");
    if (a != std::string::npos) r.author = trim(sampleStr.substr(a + 8, sampleStr.find('\n', a + 8) - a - 8));
  }
  sample.clear();
  sample.shrink_to_fit();

  f.seek(0);
  std::string line, raw;
  int prevBlank = 1;
  bool first = true;
  uint8_t buf[2048];
  uint32_t done = 0;
  int lastPct = -1;
  auto handleLine = [&](std::string& l) {
    // l is UTF-8 without the newline
    if (gutenberg) {
      if (!inBook) {
        if (l.find("*** START OF") != std::string::npos) inBook = true;
        return;
      }
      if (l.find("*** END OF") != std::string::npos) { inBook = false; return; }
    }
    if (!inBook) return;
    std::string t = trim(l);
    if (t.empty()) {
      if (wrapped || prevBlank) out.endParagraph();
      prevBlank++;
      return;
    }
    const bool chapter = (prevBlank > 0 || !wrapped) && looksLikeChapter(t);
    if (chapter) {
      out.pageBreak();
      toc.push_back({out.offset(), t});
      out.heading();
      out.text(t);
      out.endParagraph();
    } else {
      if (!wrapped) out.endParagraph();
      else if (l[0] == ' ' || l[0] == '\t') out.endParagraph();  // indented line starts a paragraph
      out.text(t);
      out.text(' ');
      if (!wrapped) out.endParagraph();
    }
    prevBlank = 0;
  };
  while (true) {
    size_t n = f.read(buf, sizeof buf);
    if (n == 0) break;
    size_t i0 = 0;
    if (first && n >= 3 && buf[0] == 0xEF && buf[1] == 0xBB && buf[2] == 0xBF) i0 = 3;  // byte order mark
    first = false;
    for (size_t i = i0; i < n; i++) {
      uint8_t c = buf[i];
      if (c == '\n') { handleLine(line); line.clear(); continue; }
      if (c == '\r') continue;
      if (c == '\f') c = ' ';
      if (utf8) line += (char)c;
      else if (c < 0x80) line += (char)c;
      else if (c < 0xA0) appendUtf8(line, kCp1252[c - 0x80]);
      else appendUtf8(line, c);
    }
    done += n;
    int pct = size ? (int)((uint64_t)done * 100 / size) : 100;
    if (progress && pct / 5 != lastPct) { lastPct = pct / 5; progress(pct); }
  }
  if (!line.empty()) handleLine(line);
  out.endParagraph();
  if (out.offset() == 0) { r.error = "This text file is empty"; return false; }
  return true;
}

// ---------------------------------------------------------------- entry

bool convertBook(const char* srcPath, const char* textPath, const char* tocPath,
                 ConvertResult& r, ProgressFn progress) {
  std::string src(srcPath);
  const bool epub = endsWithNoCase(src, ".epub");
  TextOut out;
  if (!out.open(textPath)) { r.error = "Could not write to the SD card"; return false; }
  std::vector<TocEntry> toc;
  bool ok = epub ? convertEpub(srcPath, out, toc, r, progress) : convertTxt(srcPath, out, toc, r, progress);
  r.textLen = out.offset();
  out.close();
  if (!ok) return false;
  // The contents always start at the beginning of the book.
  if (toc.empty() || toc[0].offset > 2000) toc.insert(toc.begin(), {0, "Beginning"});
  r.chapters = toc.size();
  if (r.title.empty()) r.title = titleFromFileName(src);
  if (!writeToc(tocPath, toc)) { r.error = "Could not write to the SD card"; return false; }
  if (progress) progress(100);
  return true;
}
