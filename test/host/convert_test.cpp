// Host test: convert a book and print a summary.
#include <cstdio>
#include "convert.h"
int main(int argc, char** argv) {
  ConvertResult r;
  bool ok = convertBook(argv[1], argv[2], argv[3], r, nullptr);
  printf("ok=%d title='%s' author='%s' len=%u chapters=%d error='%s'\n", ok, r.title.c_str(), r.author.c_str(),
         r.textLen, r.chapters, r.error.c_str());
  return ok ? 0 : 1;
}
