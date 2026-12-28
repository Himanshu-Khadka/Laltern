// Screens shared by the whole firmware, and pushing frames to the panel.
#pragma once
#include <Arduino.h>
#include <vector>

enum Refresh { REFRESH_AUTO, REFRESH_FULL, REFRESH_PARTIAL };

bool uiBegin();
// Send the framebuffer to the panel. AUTO uses a quick partial refresh and
// a full one every settings.refreshEvery updates to clear ghosting.
void uiPresent(Refresh mode = REFRESH_AUTO);

// Top bar: title on the left, battery on the right, a rule below.
void uiHeader(const char* title, bool big = false);
// Bottom line of button hints.
void uiFooter(const char* left, const char* right = nullptr);

struct ListRow {
  String text;
  String detail;  // second line, may be empty
  String value;   // right-aligned value, may be empty
};
// A titled list with one selected row; shows the page of rows that holds it.
void uiList(const char* title, const std::vector<ListRow>& rows, int sel, const char* hintLeft,
            const char* hintRight = nullptr);
int uiListRowsPerPage(const std::vector<ListRow>& rows);

// A plain message screen.
void uiMessage(const char* title, const char* body, const char* hint = nullptr);
// Progress while a book is prepared.
void uiProgress(const char* title, const char* what, int percent);

void uiSleepScreen(const char* reading);
void uiOffScreen();

// Draws one page of a briefing, with hints in the footer.
struct BriefingView;
int uiBriefingBottom();
void uiBriefing(const BriefingView& v, int page, const char* hintLeft, const char* hintRight);
