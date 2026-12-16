#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

struct HalFile {
  std::fstream data;
  operator bool() const { return data.is_open(); }
  bool close() {
    data.close();
    return !data.fail();
  }
  bool seekSet(size_t offset) { return bool(data.seekg(offset)); }
  uint64_t fileSize64() {
    data.seekg(0, std::ios::end);
    return data.tellg();
  }
  int read(void* out, size_t size) {
    data.read(static_cast<char*>(out), size);
    return int(data.gcount());
  }
  size_t write(const void* in, size_t size) { return data.write(static_cast<const char*>(in), size) ? size : 0; }
};
struct StorageMock {
  bool failReplace = false;
  bool replaceFile(const char* temp, const char* name) {
    if (failReplace) return false;
    std::error_code error;
    for (int retry = 0; retry < 5; ++retry) {
      std::filesystem::rename(temp, name, error);
      // A Windows scanner can briefly hold the destination without delete sharing.
      if (error != std::errc::permission_denied && error.value() != 32) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (error) std::fprintf(stderr, "Test rename failed (%d)\n", error.value());
    return !error;
  }
  bool exists(const char* name) {
    for (int i = 0; i < 20; ++i) {
      std::error_code error;
      bool found = std::filesystem::exists(name, error);
      if (!error) return found;
      if (error != std::errc::permission_denied && error.value() != 32) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return std::filesystem::exists(name);
  }
  bool openFileForRead(const char*, const std::string& path, HalFile& f) {
    f.data.open(path, std::ios::binary | std::ios::in);
    return f;
  }
  bool openFileForWrite(const char*, const std::string& path, HalFile& f) {
    f.data.open(path, std::ios::binary | std::ios::out);
    return f;
  }
  bool readFileToString(const char*, const std::string& path, size_t cap, std::string& out) {
    std::ifstream input(path, std::ios::binary);
    out.assign(std::istreambuf_iterator<char>(input), {});
    return !out.empty() && out.size() <= cap;
  }
};
inline StorageMock Storage;
