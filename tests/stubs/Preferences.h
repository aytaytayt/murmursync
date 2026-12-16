#pragma once
#include <cassert>
#include <cstring>
#include <string>

struct Preferences {
  inline static std::string saved;
  inline static int writes = 0;
  inline static bool fail = false;
  bool begin(const char* name, bool readOnly = false) {
    assert(!std::strcmp(name, "book-audio"));
    return !readOnly || !saved.empty();
  }
  size_t getString(const char*, char* dst, size_t capacity) {
    if (saved.size() >= capacity) return 0;
    std::memcpy(dst, saved.c_str(), saved.size() + 1);
    return saved.size();
  }
  size_t putString(const char*, const char* src) {
    if (fail) return 0;
    ++writes;
    saved = src;
    return saved.size();
  }
  bool remove(const char*) {
    if (fail) return false;
    saved.clear();
    return true;
  }
  void end() {}
};
