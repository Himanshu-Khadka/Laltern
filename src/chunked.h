// Takes the chunk marks out of an HTTP/1.1 answer. Nothing here touches the
// hardware, so it is tested on a computer.
#pragma once
#include <ctype.h>
#include <stddef.h>
#include <stdint.h>

class Unchunk {
 public:
  bool done = false;    // the last chunk was seen
  bool broken = false;  // this is not a chunked answer
  // Moves the content to the front of buf and returns how much there is.
  size_t feed(uint8_t* buf, size_t n) {
    size_t out = 0;
    for (size_t i = 0; i < n && !done && !broken;) {
      const char c = (char)buf[i];
      switch (at) {
        case SIZE:
          if (isxdigit((unsigned char)c)) {
            if (++digits > 7) broken = true;
            left = left * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
          } else if (c == ';' || c == '\r' || c == ' ') {
            at = REST;
          } else if (c == '\n') {
            endLine();
          } else {
            broken = true;
          }
          i++;
          break;
        case REST:
          if (c == '\n') endLine();
          i++;
          break;
        case DATA: {
          size_t k = n - i < left ? n - i : left;
          for (size_t j = 0; j < k; j++) buf[out++] = buf[i++];
          left -= k;
          if (!left) at = AFTER;
          break;
        }
        case AFTER:
          if (c == '\n') { at = SIZE; digits = 0; }
          else if (c != '\r') broken = true;
          i++;
          break;
      }
    }
    return out;
  }

 private:
  enum { SIZE, REST, DATA, AFTER } at = SIZE;
  size_t left = 0;
  int digits = 0;
  void endLine() {
    if (!digits) broken = true;
    else if (!left) done = true;
    else at = DATA;
  }
};
