#pragma once
#include <HalStorage.h>

#include <algorithm>
#include <array>

// The host playback test exercises the UI and file lifecycle. Actual decoder
// archives run separately in the RISC-V tests.
struct HalBookDecoder {
  static constexpr int SEEKING = -2;
  std::array<uint32_t, 4> resume{};
  inline static bool m4b;
  inline static uint32_t position;
  inline static int opens;
  inline static bool scanning;
  inline static uint32_t damagedAt = UINT32_MAX;
  inline static uint32_t length = 700;
  bool open(HalFile&, bool aac, uint32_t frame) {
    m4b = aac;
    position = frame;
    scanning = !aac && frame;
    ++opens;
    return true;
  }
  int prepare() {
    scanning = false;
    return 1;
  }
  int read(int16_t* out, int count) {
    if (scanning) return SEEKING;
    if (position >= damagedAt) return -1;
    if (position >= length) return 0;
    const int n = std::min<uint32_t>(count, length - position);
    std::fill_n(out, n, 0);
    position += n;
    return n;
  }
  void close() { scanning = false; }
};
