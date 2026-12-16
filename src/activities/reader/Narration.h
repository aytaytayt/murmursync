#pragma once

#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include <HalBookAudio.h>
#include <HalBookDecoder.h>
#include <HalStorage.h>
#include <I18n.h>

#include <utility>

#include "NarrationClock.h"
#include "WordTimings.h"

class OptionPopup;

class Narration {
 public:
  explicit Narration(OptionPopup& dialog) : popup(dialog) {}
  ~Narration() { stop(); }
  bool load(const std::string& book, const std::string& cache, int count);
  void menu(int spine);
  bool poll(int spine, bool powerClick = false, bool allowControls = true);
  bool needsPoll() const { return output.needsPoll(); }
  bool hasSession() const { return session; }
  bool menuOpen() const;
  bool busy() const { return playing || waiting != Wait::None; }
  bool active() const { return playing; }
  void pause();
  void stop();
  // Decodes ahead. Call this without the render lock while a page is being drawn.
  void fill(int spine);
  bool hungry() const { return playing && output.room() > HalBookAudio::QUEUE / 2; }
  // Reports what the listener has reached. Needs the render lock: it can open a dialog.
  enum class Step { Continue, Page, Next, Loading, Stopped };
  Step stream(int spine);
  bool indexed() const { return words.enabled(); }
  bool holdForPage(int spine);
  int resumeSpine(int displayed) const;
  bool takeReposition() { return std::exchange(reposition, false); }
  struct Word {
    int spine;
    uint32_t offset;
  };
  std::optional<Word> spokenWord();
  std::optional<uint32_t> spokenOffset(int spine);
  void setPage(int spine, uint32_t start, std::optional<uint32_t> next, bool manual);
  void jump(int spine, uint32_t offset);
  void refill() {
    if (playing) fill(current);
  }

 private:
  void error(StrId reason);
  enum class Wait { None, Play, Pair };
  void begin(bool headphones, bool pairOnly = false);
  void play();
  void progress(StrId message);
  bool seek(int spine);
  bool openAtFrame();
  uint32_t submitted() const { return frame - output.queued(); }
  void save();
  enum class Feed { More, Seeking, Ended, Failed };

  OptionPopup& popup;
  NarrationClock clock;
  WordTimings words;
  std::optional<uint32_t> nextCue;
  bool positioned = false;
  bool reposition = false;
  uint32_t retryAt = 0;
  bool retrySave = false;
  std::string path;
  std::string bookmark;
  std::string temporary;
  HalFile audio;
  HalBookDecoder decoder;
  bool compressed = false;
  HalBookAudio output;
  int16_t samples[HalBookAudio::BLOCK];
  uint32_t frame = 0;  // Next sample to decode. Up to one queue ahead of the listener.
  uint32_t saved = 0;
  Feed feed = Feed::More;
  int current = -1;
  int volume = 1;
  bool useHeadphones = true;
  bool session = false;
  bool controls = false;
  bool playing = false;
  Wait waiting = Wait::None;
};
#endif
