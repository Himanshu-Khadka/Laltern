// The book library on the SD card, reading state, and per-book caches.
//
// Books live in /books (any depth up to 3 folders) and in the card's top
// folder. Laltern keeps its own files in /.laltern:
//   /.laltern/cache/<key>.txt   converted text
//   /.laltern/cache/<key>.toc   chapters
//   /.laltern/cache/<key>.p<n>  page index for text size n
//   /.laltern/state/<key>.json  title, author, place, bookmarks
#pragma once
#include <Arduino.h>
#include <vector>

#define BOOKS_DIR "/books"
#define LALTERN_DIR "/.laltern"
#define CACHE_DIR "/.laltern/cache"
#define STATE_DIR "/.laltern/state"

struct Bookmark {
  uint32_t offset;
  String excerpt;
};

struct Chapter {
  uint32_t offset;
  String title;
};

struct Book {
  String path;     // full path on the card
  String file;     // file name
  uint32_t size = 0;
  String key;      // cache key
  String title, author;
  uint32_t pos = 0;      // byte offset of the current page in the text
  uint32_t textLen = 0;  // 0 until converted
  uint32_t seq = 0;      // larger = read more recently
  bool epub = false;
  std::vector<Bookmark> bookmarks;
};

struct BookFile {
  String path, name;
  uint32_t size;
};

bool sdBegin();
bool sdReady();
void sdEnd();
uint64_t sdFreeBytes();
uint64_t sdTotalBytes();

// Finds book files (EPUB and TXT) on the card.
std::vector<BookFile> listBookFiles();
// Builds the library: newest-read first, then unread books by title.
void libraryScan(std::vector<Book>& books);

String bookTextPath(const Book& b);
String bookTocPath(const Book& b);
// Page index file for one layout: text size 0..3, plus 4 in portrait.
String bookPagesPath(const Book& b, int variant);

bool bookLoadState(Book& b);
bool bookSaveState(const Book& b);
// Removes a book file and everything Laltern stored about it.
bool bookDelete(const String& path);

bool loadChapters(const Book& b, std::vector<Chapter>& out);
