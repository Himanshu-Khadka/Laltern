// Turns EPUB and TXT books into Laltern's simple text form, once per book.
//
// Output text: UTF-8, one paragraph per line ('\n'), a paragraph starting
// with '\x01' is a heading, '\f' starts a new page (a new chapter).
// Output contents file: one line per chapter, "byte offset<TAB>title".
#pragma once
#include <stdint.h>
#include <string>

struct ConvertResult {
  std::string title;
  std::string author;
  uint32_t textLen = 0;
  int chapters = 0;
  std::string error;  // empty on success
};

typedef void (*ProgressFn)(int percent);

bool convertBook(const char* srcPath, const char* textPath, const char* tocPath,
                 ConvertResult& out, ProgressFn progress);

// Quick look at an EPUB's title and author without converting it.
bool epubMetadata(const char* srcPath, std::string& title, std::string& author);

// Helpers shared with the library code.
bool endsWithNoCase(const std::string& s, const char* suffix);
std::string titleFromFileName(const std::string& name);
