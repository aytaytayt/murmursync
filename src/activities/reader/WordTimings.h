#pragma once
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include <HalMemory.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>

#include "NarrationClock.h"

// Little-endian MWI1. Only the directory and one chapter live in PSRAM.
class WordTimings {
  struct Header {
    char magic[4];
    uint32_t count, media, hash;
  };
  struct Chapter {
    uint32_t start, position, count, hash;
  };
  struct __attribute__((packed)) Cue {
    uint32_t frame;
    uint16_t offset;
  };
  static_assert(sizeof(Header) == 16 && sizeof(Chapter) == 16 && sizeof(Cue) == 6);

  HalMemory::PsramBuffer directory;
  HalMemory::PsramBuffer data;
  std::string fileName;
  int loaded = -1;
  uint32_t size = 0;
  static constexpr uint32_t BASIS = 2166136261u;
  static uint32_t hash(const void* bytes, size_t count, uint32_t value = BASIS) {
    const auto* p = static_cast<const uint8_t*>(bytes);
    while (count--) value = (value ^ *p++) * 16777619u;
    return value;
  }

  static bool identify(HalFile& file, uint32_t& value, void* block) {
    const uint64_t length = file.fileSize64();
    if (length < 512 || length > UINT32_MAX || !file.seekSet(0) || file.read(block, 512) != 512) return false;
    const uint32_t bytes = length;
    value = hash(block, 512, hash(&bytes, 4, value));
    if (!file.seekSet(bytes - 512) || file.read(block, 512) != 512) return false;
    value = hash(block, 512, value);
    return true;
  }

  const Cue* cues() const { return reinterpret_cast<const Cue*>(data.get()); }

 public:
  bool enabled() const { return data != nullptr; }
  void load(const std::string& base, const std::string& book, HalFile& audio, const NarrationClock& clock, int count,
            int16_t (&block)[256]) {
    fileName = base + ".words.idx";
    HalFile index, epub;
    Header h{};
    if (!Storage.exists(fileName.c_str()) || !Storage.openFileForRead("Audio", fileName, index)) return;
    const auto length = index.fileSize64();
    if (!index.seekSet(0) || index.read(&h, sizeof(h)) != sizeof(h) || std::memcmp(h.magic, "MWI1", 4) ||
        h.count != static_cast<uint32_t>(count))
      return;
    uint32_t media = BASIS;
    if (!Storage.openFileForRead("Audio", book, epub) || !identify(epub, media, block) ||
        !identify(audio, media, block) || h.media != media)
      return;

    const size_t bytes = h.count * sizeof(Chapter);
    auto table = HalMemory::allocatePsram(bytes);
    if (!table) {
      LOG_ERR("Audio", "Word directory allocation failed (%u)", unsigned(bytes));
      return;
    }
    if (index.read(table.get(), bytes) != static_cast<int>(bytes) || hash(table.get(), bytes) != h.hash) return;
    uint32_t pos = sizeof(h) + bytes;
    uint32_t largest = 0;
    for (int i = 0; i < count; ++i) {
      const auto& entry = reinterpret_cast<const Chapter*>(table.get())[i];
      if (entry.position != pos || entry.start != clock.start(i) || !entry.count || entry.count > 4096) return;
      pos += entry.count * sizeof(Cue);
      largest = std::max(largest, entry.count);
    }
    if (pos != length) return;
    data = HalMemory::allocatePsram(largest * sizeof(Cue));
    if (!data) {
      LOG_ERR("Audio", "Word cues allocation failed (%u)", unsigned(largest * sizeof(Cue)));
      return;
    }
    directory = std::move(table);
  }

  bool select(int spine, const NarrationClock& clock) {
    if (!data || !clock.contains(spine)) return false;
    if (loaded == spine) return true;
    const auto& entry = reinterpret_cast<const Chapter*>(directory.get())[spine];
    const uint32_t bytes = entry.count * sizeof(Cue);
    HalFile index;
    bool valid = Storage.openFileForRead("Audio", fileName, index) && index.seekSet(entry.position) &&
                 index.read(data.get(), bytes) == static_cast<int>(bytes) && hash(data.get(), bytes) == entry.hash;
    for (uint32_t i = 0; valid && i < entry.count; ++i) {
      const auto& cue = cues()[i];
      valid = cue.frame >= entry.start && cue.frame < clock.start(spine + 1) &&
              (!i || (cue.frame > cues()[i - 1].frame && cue.offset > cues()[i - 1].offset));
    }
    if (!valid) {
      data.reset();
      directory.reset();
      return false;
    }
    loaded = spine;
    size = entry.count;
    return true;
  }

  // Skip opening punctuation and fragments of words begun on the previous page.
  std::optional<uint32_t> first(uint32_t offset) const {
    const auto* it =
        std::lower_bound(cues(), cues() + size, offset, [](const Cue& c, uint32_t x) { return c.offset < x; });
    if (it == cues() + size) return std::nullopt;
    return static_cast<uint32_t>(it->frame);
  }

  uint32_t lastFrame() const { return cues()[size - 1].frame; }

  uint32_t offset(uint32_t frame) const {
    const auto* it =
        std::upper_bound(cues(), cues() + size, frame, [](uint32_t x, const Cue& c) { return x < c.frame; });
    return it == cues() ? 0u : static_cast<uint32_t>((it - 1)->offset);
  }
};
#endif
