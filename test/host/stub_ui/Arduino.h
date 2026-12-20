// Host stand-in with a small String, for drawing screens on a computer.
#pragma once
#include "../stub/Arduino.h"
#include <string>
#include <cstdio>
class String : public std::string {
 public:
  String() {}
  String(const char* s) : std::string(s ? s : "") {}
  String(const std::string& s) : std::string(s) {}
  String(int v) : std::string(std::to_string(v)) {}
  bool isEmpty() const { return empty(); }
  int indexOf(const char* s, int from = 0) const {
    size_t i = find(s, from);
    return i == npos ? -1 : (int)i;
  }
  String substring(int a, int b = -1) const { return String(substr(a, b < 0 ? npos : b - a)); }
  void trim() {
    size_t a = find_first_not_of(" \t\r\n"), b = find_last_not_of(" \t\r\n");
    if (a == npos) { clear(); return; }
    *this = String(substr(a, b - a + 1));
  }
};
inline String operator+(const String& a, const char* b) { return String(std::string(a) + b); }
inline String operator+(const char* a, const String& b) { return String(a + std::string(b)); }
inline String operator+(const String& a, const String& b) { return String(std::string(a) + std::string(b)); }
