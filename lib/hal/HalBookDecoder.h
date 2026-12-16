#pragma once

#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include <HalMemory.h>
#include <HalStorage.h>

// One compressed file, converted to the same 16 kHz mono timeline as raw PCM.
class HalBookDecoder {
 public:
  ~HalBookDecoder() { close(); }
  struct Mp3Position {
    uint32_t byte = 0, packet = 0, rate = 0, size = 0;
    uint64_t sample() const;
  };
  static constexpr int SEEKING = -2;
  Mp3Position resume;
  bool open(HalFile& file, bool m4b, uint32_t sample);
  void close();
  int prepare() { return offset < available ? 1 : decode(); }
  int read(int16_t* out, int count);

 private:
  int decode();
  HalFile* source = nullptr;
  uint32_t base = 0;
  uint32_t size = 0;
  uint32_t packetNumber = 0;
  Mp3Position previous;
  bool aac = false;
  bool registered = false;
  void* extractor = nullptr;
  void* codec = nullptr;
  HalMemory::PsramBuffer pcm;
  uint32_t rate = 0;
  uint32_t channels = 0;
  uint32_t available = 0;
  uint32_t offset = 0;
  uint32_t target = 0;
  uint64_t nextSample = 0;
  bool aligning = false;
  int weight = 0;
  int value = 0;
  int sum = 0;
  int filled = 0;
};
#endif
