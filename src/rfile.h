// A tiny file wrapper so the book converters build both on the device (SD
// card through Arduino's FS) and on a computer for testing.
#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef HOST_TEST
#include <cstdio>
class RFile {
 public:
  bool open(const char* path, const char* mode) {
    close();
    f_ = fopen(path, mode[0] == 'w' ? "wb" : "rb");
    return f_ != nullptr;
  }
  void close() { if (f_) fclose(f_); f_ = nullptr; }
  bool ok() const { return f_ != nullptr; }
  size_t read(void* b, size_t n) { return fread(b, 1, n, f_); }
  size_t write(const void* b, size_t n) { return fwrite(b, 1, n, f_); }
  bool seek(uint32_t p) { return fseek(f_, p, SEEK_SET) == 0; }
  uint32_t size() { long c = ftell(f_); fseek(f_, 0, SEEK_END); long s = ftell(f_); fseek(f_, c, SEEK_SET); return s; }
  ~RFile() { close(); }
 private:
  FILE* f_ = nullptr;
};
#else
#include <FS.h>
#include <SD_MMC.h>
class RFile {
 public:
  bool open(const char* path, const char* mode) {
    close();
    f_ = SD_MMC.open(path, mode[0] == 'w' ? FILE_WRITE : FILE_READ);
    return (bool)f_;
  }
  void close() { if (f_) f_.close(); }
  bool ok() { return (bool)f_; }
  size_t read(void* b, size_t n) { return f_.read((uint8_t*)b, n); }
  size_t write(const void* b, size_t n) { return f_.write((const uint8_t*)b, n); }
  bool seek(uint32_t p) { return f_.seek(p); }
  uint32_t size() { return f_.size(); }
  ~RFile() { close(); }
 private:
  fs::File f_;
};
#endif
