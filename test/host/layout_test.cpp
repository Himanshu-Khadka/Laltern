// Host test: paginate a Laltern text file and write a few pages as PBM images.
//   g++ -std=c++17 -Itest/host/stub -Isrc test/host/layout_test.cpp src/layout.cpp src/gfx.cpp -o /tmp/lt
//   usage: lt text size [outdir] [rotation 0..3]
#include <cstdio>
#include <vector>
#include <string>
#include "gfx.h"
#include "layout.h"
#include "board.h"

static void savePbm(const char* path) {
  FILE* f = fopen(path, "wb");
  fprintf(f, "P4\n%d %d\n", EPD_W, EPD_H);
  for (int i = 0; i < EPD_BYTES; i++) fputc(~fb[i] & 0xFF, f);
  fclose(f);
}

int main(int argc, char** argv) {
  if (argc < 3) { fprintf(stderr, "usage: lt text size [outdir]\n"); return 2; }
  FILE* f = fopen(argv[1], "rb");
  std::string text;
  char b[65536]; size_t n;
  while ((n = fread(b, 1, sizeof b, f)) > 0) text.append(b, n);
  fclose(f);
  int size = atoi(argv[2]);
  const int rot = argc > 4 ? atoi(argv[4]) : 0;
  gfxSetRotation(rot);
  PageStyle st = pageStyle(size);
  gfxBegin();
  std::vector<int> pages;
  int pos = 0;
  const int win = 8192;
  while (pos < (int)text.size()) {
    pages.push_back(pos);
    int len = std::min<int>(win, text.size() - pos);
    bool atEnd = pos + len >= (int)text.size();
    int used = layoutPage(text.data() + pos, len, atEnd, st, false);
    if (used <= 0) { fprintf(stderr, "no progress at %d\n", pos); return 1; }
    pos += used;
  }
  printf("%zu bytes, %zu pages at size %d, %s\n", text.size(), pages.size(), size, gfxPortrait() ? "portrait" : "landscape");
  const char* out = argc > 3 ? argv[3] : "/tmp";
  int show[] = {0, 1, 2, (int)pages.size() / 2, (int)pages.size() - 1};
  for (int k = 0; k < 5; k++) {
    int i = show[k];
    if (i < 0 || i >= (int)pages.size()) continue;
    gfxClear();
    int p = pages[i];
    int len = std::min<int>(win, text.size() - p);
    int used = layoutPage(text.data() + p, len, p + len >= (int)text.size(), st, true);
    int expect = (i + 1 < (int)pages.size() ? pages[i + 1] : (int)text.size()) - p;
    if (used != expect) printf("MISMATCH page %d: %d vs %d\n", i, used, expect);
    char path[256];
    snprintf(path, sizeof path, "%s/page_r%d_s%d_%d.pbm", out, rot, size, i);
    savePbm(path);
  }
  return 0;
}
