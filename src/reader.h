// The open book: preparing it, turning pages, chapters and bookmarks.
#pragma once
#include <Arduino.h>
#include <vector>
#include "library.h"
#include "ui.h"

// Prepares the book (converting and measuring pages the first time, with a
// progress screen) and shows the saved page. On failure returns false and
// fills err.
bool readerOpen(const Book& b, String& err);
void readerClose();
bool readerIsOpen();
Book& readerBook();

void readerShow(Refresh mode = REFRESH_AUTO);
bool readerNext();
bool readerPrev();
bool readerNextChapter();
bool readerPrevChapter();
void readerGoTo(uint32_t offset);

int readerPage();       // 0-based
int readerPageCount();
int readerPageOf(uint32_t offset);
int readerPercent();

const std::vector<Chapter>& readerChapters();
int readerChapterIndex(uint32_t offset);  // -1 when none

bool readerPageHasBookmark();
// Adds a bookmark on this page, or removes the one that is here. Returns
// true when a bookmark was added.
bool readerToggleBookmark();

// Changes the text size and re-measures pages, keeping the place.
void readerSetTextSize(int size);
// After the screen orientation changed: measure pages again, keep the place.
void readerRelayout();

// Saves the place if it changed (cheap to call often).
void readerSave(bool force = false);
