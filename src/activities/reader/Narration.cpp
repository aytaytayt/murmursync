#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include "Narration.h"

#include <Logging.h>

#include <algorithm>

#include "components/OptionPopup.h"

namespace {
constexpr int LEVELS[] = {10, 25, 50, 75, 100};
// Allow half a second to repaint, less the four blocks already in the driver.
constexpr uint32_t LEAD = NarrationClock::RATE / 2 - HalBookAudio::DMA_FRAMES;
constexpr uint32_t CHECKPOINT = 60 * NarrationClock::RATE;
}  // namespace

bool Narration::load(const std::string& book, const std::string& cache, int count) {
  const auto base = book.substr(0, book.rfind('.'));
  path = base + ".m4b";
  if (!Storage.exists(path.c_str())) path = base + ".mp3";
  if (!Storage.exists(path.c_str())) path = base + ".pcm";
  compressed = !path.ends_with(".pcm");
  std::string cues;
  HalFile source;
  if (!Storage.readFileToString("Audio", base + ".timings", 8192, cues) ||
      !Storage.openFileForRead("Audio", path, source) || !clock.load(cues, count, source.fileSize64(), compressed))
    return false;

  if (path.ends_with(".m4b")) words.load(base, book, source, clock, count, samples);
  bookmark = cache + "/narration.bin";
  temporary = bookmark + ".tmp";
  HalFile file;
  const auto backup = bookmark + ".bak";
  const auto& record = Storage.exists(bookmark.c_str()) ? bookmark : backup;
  if (Storage.exists(record.c_str()) && Storage.openFileForRead("Audio", record, file)) {
    positioned = file.read(&frame, sizeof(frame)) == sizeof(frame) && frame < clock.end();
    if (!positioned) frame = 0;
    if (path.ends_with(".mp3") && file.read(&decoder.resume, sizeof(decoder.resume)) != sizeof(decoder.resume))
      decoder.resume = {};
  }
  output.preconnect();
  return true;
}

// A display refresh can straddle a chapter change. The saved sample determines
// the chapter for indexed books until a deliberate page change supersedes it.
int Narration::resumeSpine(int displayed) const {
  return positioned && indexed() && !playing && clock.contains(displayed) ? clock.spineFor(frame) : displayed;
}

bool Narration::holdForPage(int spine) {
  if (!indexed() && (!playing || current == spine)) return false;
  reposition = false;
  nextCue.reset();
  if (playing) {
    frame -= output.discard();
    if (current != spine && clock.contains(spine)) frame = clock.start(spine);
  }
  return true;
}

void Narration::save() {
  HalFile file;
  const uint32_t heard = submitted();
  if (!Storage.openFileForWrite("Audio", temporary, file) || file.write(&heard, sizeof(heard)) != sizeof(heard) ||
      (path.ends_with(".mp3") && file.write(&decoder.resume, sizeof(decoder.resume)) != sizeof(decoder.resume)) ||
      !file.close() || !Storage.replaceFile(temporary.c_str(), bookmark.c_str())) {
    LOG_ERR("Audio", "Could not save audio position");
    retrySave = true;
    retryAt = millis() + 5000;
    return;
  }
  saved = heard;
  retrySave = false;
}

void Narration::pause() {
  controls = false;
  if (waiting != Wait::None || !useHeadphones)
    output.stop();
  else
    output.pause();
  frame -= output.discard();
  feed = Feed::More;
  decoder.close();
  if (audio) audio.close();
  if (playing) {
    // Chapter-only books still reopen on the displayed chapter. Keep a
    // boundary pause at its very end until the reader receives Step::Next.
    if (!indexed() && clock.contains(current + 1) && frame >= clock.start(current + 1))
      frame = clock.start(current + 1) - 1;
    save();
    reposition = indexed();
  }
  playing = false;
  waiting = Wait::None;
}

void Narration::stop() {
  pause();
  output.stop();
}

void Narration::error(StrId reason) {
  stop();
  const StrId ok[] = {StrId::STR_OK_BUTTON};
  popup.show(reason, ok, 1, 0, nullptr);
}

bool Narration::menuOpen() const { return controls && popup.isActive(); }

void Narration::menu(int spine) {
  pause();
  spine = resumeSpine(spine);
  if (!clock.contains(spine)) return error(StrId::STR_AUDIO_FILES);
  frame = clock.resume(spine, frame);
  current = spine;
  const auto seconds = frame / NarrationClock::RATE;
  char title[80];
  snprintf(title, sizeof(title), "%s   %lu:%02lu", tr(STR_NARRATION), static_cast<unsigned long>(seconds / 60),
           static_cast<unsigned long>(seconds % 60));
  controls = true;
  const char* items[] = {tr(STR_SPEAKER_PLAY), output.connected() ? tr(STR_AUDIO_LINKED) : tr(STR_HEADPHONE_PLAY),
                         tr(STR_AUDIO_VOLUME), tr(STR_AUDIO_RESTART),
                         tr(STR_AUDIO_PAIR),   tr(STR_AUDIO_FORGET)};
  popup.show(title, items, output.remembered() ? 6 : 5, useHeadphones ? 1 : 0, [this](int choice) {
    controls = false;
    if (choice < 2) return begin(choice == 1);
    if (choice == 4) return begin(true, true);
    if (choice == 5) {
      if (!output.forget()) return error(StrId::STR_AUDIO_FAILED);
      session = false;
      return menu(current);
    }
    if (choice == 2) {
      std::vector<std::string> labels;
      labels.reserve(std::size(LEVELS));
      for (int level : LEVELS) {
        char label[16];
        snprintf(label, sizeof(label), tr(STR_AUDIO_PERCENT), level);
        labels.emplace_back(label);
      }
      popup.show(StrId::STR_AUDIO_VOLUME, std::move(labels), volume, [this](int level) {
        volume = level;
        menu(current);
      });
    } else {
      frame = clock.start(current);
      reposition = indexed();
      save();
      menu(current);
    }
  });
}

void Narration::progress(StrId message) {
  const StrId cancel[] = {StrId::STR_CANCEL};
  popup.show(message, cancel, 1, 0, [this](int) { pause(); });
}

void Narration::begin(bool headphones, bool pairOnly) {
  controls = false;
  useHeadphones = headphones;
  if (headphones && !pairOnly && output.connected()) return play();
  waiting = pairOnly ? Wait::Pair : Wait::Play;
  if (!output.start(headphones, pairOnly)) return error(StrId::STR_AUDIO_FAILED);
  progress(!headphones                        ? StrId::STR_CONNECTING
           : pairOnly || !output.remembered() ? StrId::STR_SCANNING
                                              : StrId::STR_BT_CONNECTING);
}

void Narration::play() {
  if (!Storage.openFileForRead("Audio", path, audio) || !seek(current)) return error(StrId::STR_AUDIO_FILES);
  if (!output.play(LEVELS[volume])) return error(StrId::STR_AUDIO_FAILED);
  saved = frame;
  positioned = true;
  waiting = Wait::None;
  playing = session = true;
  reposition = indexed();
  popup.dismiss();
}

bool Narration::poll(int spine, bool powerClick, bool allowControls) {
  using Event = HalBookAudio::Event;
  if (waiting != Wait::None && !popup.isActive()) pause();
  const auto event = output.poll();
  if (event == Event::Lost || event == Event::Failed) {
    const bool foreground = busy();
    if (event == Event::Lost && foreground) {
      // The module is retrying the connection. Keep the bookmark paused.
      pause();
      popup.dismiss();
    } else if (foreground) {
      error(StrId::STR_AUDIO_FAILED);
    } else if (event == Event::Failed) {
      output.stop(HalBookAudio::Stop::Background);
    }
    if (menuOpen()) menu(spine);
    return foreground || menuOpen();
  }
  const bool toggle = powerClick || event == Event::Click;
  if (playing && (event == Event::Pause || toggle)) {
    pause();
    popup.dismiss();
    return true;
  }
  if (!busy() && allowControls && clock.contains(spine) && (toggle || (event == Event::Play && session))) {
    current = resumeSpine(spine);
    begin(useHeadphones);
    return true;
  }
  if (playing && popup.isActive()) {
    // Advance a long MP3 seek in batches so Back and Cancel stay responsive.
    const int ready = decoder.prepare();
    if (ready == HalBookDecoder::SEEKING)
      return false;
    else if (ready <= 0)
      error(StrId::STR_AUDIO_FILES);
    else
      popup.dismiss();
    return true;
  }
  if (waiting == Wait::None) {
    if (event != Event::Ready || !menuOpen()) return false;
    menu(spine);
    return true;
  }
  switch (event) {
    case Event::Devices: {
      auto names = output.names();
      if (names.empty()) {
        error(StrId::STR_AUDIO_EMPTY);
        break;
      }
      popup.show(StrId::STR_HEADPHONE_PLAY, std::move(names), 0, [this](int index) {
        output.connect(index);
        progress(StrId::STR_BT_CONNECTING);
      });
      break;
    }
    case Event::Ready:
      if (waiting == Wait::Pair) {
        waiting = Wait::None;
        menu(spine);
      } else {
        play();
      }
      break;
    default:
      return false;
  }
  return true;
}

std::optional<Narration::Word> Narration::spokenWord() {
  if (!positioned || !indexed()) return std::nullopt;
  const uint32_t at = submitted();
  const int spine = clock.spineFor(at);
  if (!words.select(spine, clock)) return std::nullopt;
  return Word{spine, words.offset(at)};
}

std::optional<uint32_t> Narration::spokenOffset(int spine) {
  const auto word = spokenWord();
  if (!word || word->spine != spine) return std::nullopt;
  return word->offset;
}

void Narration::jump(int spine, uint32_t offset) {
  nextCue.reset();
  if (!words.select(spine, clock)) return;
  const auto target = words.first(offset);
  if (!target) return;
  const bool persist = (session || Storage.exists(bookmark.c_str())) && !playing;
  output.discard();
  frame = *target;
  current = spine;
  positioned = true;
  reposition = false;
  if (playing) {
    if (!openAtFrame())
      feed = Feed::Failed;
    else
      fill(spine);
  } else if (persist) {
    save();
  }
}

void Narration::setPage(int spine, uint32_t start, std::optional<uint32_t> next, bool manual) {
  nextCue.reset();
  if (!words.select(spine, clock)) return;
  if (manual || (!playing && (!positioned || clock.resume(spine, frame) != frame))) jump(spine, start);
  if (next && *next > start) nextCue = words.first(*next);
}

bool Narration::seek(int spine) {
  current = spine;
  frame = clock.resume(spine, frame - output.discard());
  return openAtFrame();
}

bool Narration::openAtFrame() {
  feed = Feed::More;
  return compressed ? decoder.open(audio, path.ends_with(".m4b"), frame) : audio.seekSet(frame * 2);
}

void Narration::fill(int spine) {
  if (!clock.contains(spine)) return;
  if (spine != current && !seek(spine)) {
    feed = Feed::Failed;
    return;
  }
  if (feed != Feed::More) return;
  // Add at most 128 ms of sound per loop pass so the buttons stay responsive.
  for (int i = 0; i < 8 && output.room() >= HalBookAudio::BLOCK && frame < clock.end(); ++i) {
    const int count = std::min<uint32_t>(clock.end() - frame, HalBookAudio::BLOCK);
    const int n =
        compressed ? decoder.read(samples, count) : (audio.read(samples, count * 2) == count * 2 ? count : -1);
    if (n > 0) {
      output.write(samples, n);
      frame += n;
    }
    if (n < count) {
      feed = n == HalBookDecoder::SEEKING ? Feed::Seeking : n < 0 ? Feed::Failed : Feed::Ended;
      return;
    }
  }
}

Narration::Step Narration::stream(int spine) {
  if (!clock.contains(spine)) {
    pause();
    return Step::Stopped;
  }
  fill(spine);
  if (output.failed()) {
    error(StrId::STR_AUDIO_FAILED);
    return Step::Stopped;
  }
  if (feed == Feed::Seeking) {
    feed = Feed::More;
    progress(StrId::STR_LOADING);
    return Step::Loading;
  }
  // Follow what has been heard. Decoding is already about two seconds further on.
  const uint32_t heard = submitted();
  const bool last = !clock.contains(spine + 1);
  if (!last && heard >= clock.start(spine + 1)) {
    nextCue.reset();
    current = spine + 1;
    return Step::Next;
  }
  if (nextCue && uint64_t(heard) + LEAD >= *nextCue) {
    nextCue.reset();
    return Step::Page;
  }
  if (heard == frame && (feed != Feed::More || frame == clock.end())) {
    if (feed == Feed::Failed || !last) {
      error(StrId::STR_AUDIO_FILES);
      return Step::Stopped;
    }
    frame = words.select(spine, clock) ? words.lastFrame() : clock.start(spine);
    pause();
    return Step::Stopped;
  }
  // A crash or flat battery should cost a minute, not the whole session.
  if (retrySave ? static_cast<int32_t>(millis() - retryAt) >= 0 : (heard < saved || heard - saved >= CHECKPOINT))
    save();
  return Step::Continue;
}
#endif
