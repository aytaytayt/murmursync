#pragma once

#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include <HalMemory.h>
#include <driver/i2s_std.h>

#include <atomic>
#include <string>
#include <vector>

class HalBookAudio {
 public:
  static constexpr int BLOCK = 256;
  static constexpr int DMA_BLOCKS = 4;
  static constexpr int DMA_FRAMES = DMA_BLOCKS * BLOCK;
  // Two seconds of decoded sound in PSRAM. A page refresh can hold the reader
  // for about a second, while the I2S driver keeps only 64 ms.
  static constexpr uint32_t QUEUE = 128 * BLOCK;
  enum class Event { None, Devices, Ready, Click, Play, Pause, Lost, Failed };
  void preconnect();
  bool start(bool headphones, bool scan = false);
  bool connected() const { return wireless && (state == State::Ready || state == State::Playing); }
  bool remembered() const { return !saved.empty(); }
  bool needsPoll() const;
  bool forget();
  Event poll();
  std::vector<std::string> names() const;
  void connect(int index);
  bool play(int volume);
  // Room for new sound. Never write more than this.
  uint32_t room() const { return QUEUE - (head - tail); }
  void write(const int16_t* samples, int count);
  // Sound written but not heard yet. Discard it after a pause or before a jump.
  uint32_t queued() const;
  uint32_t discard();
  bool failed() const { return fault; }
  void pause();
  enum class Stop { Local, Switch, Background };
  void stop(Stop mode = Stop::Local);

 private:
  enum class State { Off, Switching, Mode, Rejoining, Scanning, Selecting, Connecting, Ready, Playing, Restoring };
  void dial(const std::string& address);
  void feed();
  State state = State::Off;
  bool wireless = false;
  bool pairing = false;
  uint32_t lastClick = 0;
  std::string saved;
  std::string selected;
  uint32_t since = 0;
  std::string line;
  struct Peer {
    std::string address;
    std::string name;
  };
  std::vector<Peer> peers;
  i2s_chan_handle_t tx = nullptr;
  HalMemory::PsramBuffer buffer;
  int level = 0;
  // The reader owns head and skip, the worker owns tail. All three only count up.
  std::atomic<uint32_t> head{0}, skip{0}, tail{0};
  std::atomic<bool> running{false}, finished{true}, fault{false};
};
#endif
