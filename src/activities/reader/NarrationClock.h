#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <new>
#include <string_view>

// Each EPUB spine entry has one cue. Count mono frames, including during an
// e-paper refresh, so a slow page turn never advances the narration clock.
class NarrationClock {
 public:
  static constexpr uint32_t RATE = 16000;
  static constexpr int MAX_CUES = 512;

  bool load(std::string_view text, int count, uint64_t bytes, bool compressed = false) {
    if (count < 1 || count > MAX_CUES || !bytes || (!compressed && bytes % 2) || bytes > UINT32_MAX) return false;
    // Compressed byte counts do not represent time. The decoder signals the final end of stream.
    const uint32_t total = compressed ? UINT32_MAX : bytes / 2;
    auto table = std::unique_ptr<uint32_t[]>(new (std::nothrow) uint32_t[count + 1]);
    if (!table) return false;
    for (int i = 0; i < count; ++i) {
      if (text.empty() || text.front() < '0' || text.front() > '9') return false;
      uint64_t ms = 0;
      while (!text.empty() && text.front() >= '0' && text.front() <= '9') {
        ms = 10 * ms + (text.front() - '0');
        if (ms * (RATE / 1000) >= total) return false;
        text.remove_prefix(1);
      }
      table[i] = ms * (RATE / 1000);
      if (i == 0 ? table[i] != 0 : table[i] <= table[i - 1]) return false;
      if (!text.empty() && text.front() == '\r') text.remove_prefix(1);
      if (!text.empty()) {
        if (text.front() != '\n') return false;
        text.remove_prefix(1);
      }
    }
    if (!text.empty()) return false;
    table[count] = total;
    starts = std::move(table);
    size = count;
    return true;
  }

  bool contains(int spine) const { return spine >= 0 && spine < size; }
  uint32_t start(int spine) const { return starts[spine]; }
  int spineFor(uint32_t frame) const {
    return static_cast<int>(std::upper_bound(starts.get(), starts.get() + size, frame) - starts.get()) - 1;
  }
  uint32_t resume(int spine, uint32_t saved) const {
    return saved >= starts[spine] && saved < starts[spine + 1] ? saved : starts[spine];
  }
  uint32_t end() const { return starts[size]; }

 private:
  std::unique_ptr<uint32_t[]> starts;
  int size = 0;
};
