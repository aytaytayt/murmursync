#pragma once
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>

inline uint32_t nowMs = 0;
inline uint32_t millis() { return nowMs; }
// Virtual time. Each millisecond the speaker plays, then the playback worker gets a turn.
inline void (*everyMs)() = nullptr;
inline void delay(uint32_t amount) {
  while (amount--) {
    ++nowMs;
    if (everyMs) everyMs();
  }
}
// The worker runs until it would block, then unwinds. It must keep no state on its stack.
struct Parked {};
inline void (*workerEntry)(void*) = nullptr;
inline void* workerArg = nullptr;
inline bool inWorker = false, failTask = false;
constexpr int pdPASS = 1;
constexpr int pdMS_TO_TICKS(int ms) { return ms; }
inline int xTaskCreatePinnedToCore(void (*entry)(void*), const char*, int stack, void* arg, int priority, void*,
                                   int core) {
  assert(!workerEntry && stack >= 2048 && priority == 10 && core == 0);
  if (failTask) return 0;
  workerEntry = entry;
  workerArg = arg;
  return pdPASS;
}
inline void vTaskDelay(int) {
  assert(inWorker);
  throw Parked{};
}
inline void vTaskDelete(void*) {
  assert(inWorker);
  workerEntry = nullptr;
}
inline void runWorker() {
  if (!workerEntry) return;
  inWorker = true;
  try {
    workerEntry(workerArg);
  } catch (const Parked&) {
  }
  inWorker = false;
}
constexpr int SERIAL_8N1 = 8;
struct SerialPort {
  std::string input, sent;
  bool open = false;
  void setRxBufferSize(int) {}
  void begin(int rate, int, int rx, int tx) {
    assert(rate == 115200 && rx == 38 && tx == 39);
    open = true;
  }
  operator bool() const { return open; }
  void print(const char* text) {
    assert(open);
    sent += text;
  }
  void printf(const char* fmt, const char* address) {
    char cmd[96];
    snprintf(cmd, sizeof(cmd), fmt, address);
    print(cmd);
  }
  int available() { return int(input.size()); }
  int read() {
    int c = input[0];
    input.erase(0, 1);
    return c;
  }
  void flush() {}
  void end() {
    open = false;
    input.clear();
  }
};
inline SerialPort Serial1;
