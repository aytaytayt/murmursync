#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include "Narration.h"

#include <Logging.h>

#include <algorithm>

#include "components/OptionPopup.h"

namespace {
constexpr int LEVELS[] = {10, 25, 50, 75, 100};
// Allow half a second to repaint, less the four blocks already in the driver.
constexpr uint32_t LEAD = WordTimings::RATE / 2 - HalBookAudio::DMA_FRAMES;
constexpr uint32_t CHECKPOINT = 60 * WordTimings::RATE;
}  // namespace

bool Narration::load(const std::string& book, const std::string& cache, int count) {
  const auto base = book.substr(0, book.rfind('.'));
  path = base + ".m4b";
  if (!Storage.exists(path.c_str())) path = base + ".mp3";
  if (!Storage.exists(path.c_str())) path = base + ".pcm";
  compressed = !path.ends_with(".pcm");
  HalFile source;
  if (!Storage.openFileForRead("Audio", path, source) || !words.load(base, book, source, count, compressed, samples))
    return false;

  bookmark = cache + "/narration.bin";
  temporary = bookmark + ".tmp";
  HalFile file;
  const auto backup = bookmark + ".bak";
  const auto& record = Storage.exists(bookmark.c_str()) ? bookmark : backup;
  if (Storage.exists(record.c_str()) && Storage.openFileForRead("Audio", record, file)) {
    positioned = file.read(&frame, sizeof(frame)) == sizeof(frame) && frame < words.end();
    if (!positioned) frame = 0;
    if (path.ends_with(".mp3") && file.read(&decoder.resume, sizeof(decoder.resume)) != sizeof(decoder.resume))
      decoder.resume = {};
  }
  output.preconnect();
  return true;
}

// A display refresh can straddle a chapter change. The saved sample determines
// the chapter until a deliberate page change supersedes it.
int Narration::resumeSpine(int displayed) const {
  return positioned && !playing && words.contains(displayed) ? words.spineFor(frame) : displayed;
}

void Narration::holdForPage(int spine) {
  reposition = false;
  nextCue.reset();
  if (playing) {
    frame -= output.discard();
    if (current != spine && words.contains(spine)) frame = words.start(spine);
  }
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
    save();
    reposition = true;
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
  if (!words.contains(spine)) return error(StrId::STR_AUDIO_FILES);
  frame = words.resume(spine, frame);
  current = spine;
  const auto seconds = frame / WordTimings::RATE;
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
      frame = words.start(current);
      reposition = true;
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
  if (!selectChapter(current) || !Storage.openFileForRead("Audio", path, audio) || !seek(current))
    return error(StrId::STR_AUDIO_FILES);
  if (!output.play(LEVELS[volume])) return error(StrId::STR_AUDIO_FAILED);
  saved = frame;
  positioned = true;
  waiting = Wait::None;
  playing = session = true;
  reposition = true;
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
  if (!busy() && allowControls && words.contains(spine) && (toggle || (event == Event::Play && session))) {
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

bool Narration::selectChapter(int spine) {
  if (words.select(spine)) return true;
  positioned = false;
  return false;
}

std::optional<Narration::Word> Narration::spokenWord() {
  if (!positioned) return std::nullopt;
  const uint32_t at = submitted();
  const int spine = words.spineFor(at);
  if (!selectChapter(spine)) return std::nullopt;
  return Word{spine, words.offset(at)};
}

std::optional<uint32_t> Narration::spokenOffset(int spine) {
  const auto word = spokenWord();
  if (!word || word->spine != spine) return std::nullopt;
  return word->offset;
}

void Narration::jump(int spine, uint32_t offset) {
  nextCue.reset();
  if (!selectChapter(spine)) return;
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
  if (!selectChapter(spine)) return;
  if (manual || (!playing && (!positioned || words.resume(spine, frame) != frame))) jump(spine, start);
  if (next && *next > start) nextCue = words.first(*next);
}

bool Narration::seek(int spine) {
  current = spine;
  frame = words.resume(spine, frame - output.discard());
  return openAtFrame();
}

bool Narration::openAtFrame() {
  feed = Feed::More;
  return compressed ? decoder.open(audio, path.ends_with(".m4b"), frame) : audio.seekSet(frame * 2);
}

void Narration::fill(int spine) {
  if (!words.contains(spine)) return;
  if (spine != current && !seek(spine)) {
    feed = Feed::Failed;
    return;
  }
  if (feed != Feed::More) return;
  // Add at most 128 ms of sound per loop pass so the buttons stay responsive.
  for (int i = 0; i < 8 && output.room() >= HalBookAudio::BLOCK && frame < words.end(); ++i) {
    const int count = std::min<uint32_t>(words.end() - frame, HalBookAudio::BLOCK);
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
  if (!selectChapter(spine)) {
    error(StrId::STR_AUDIO_FILES);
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
  const bool last = !words.contains(spine + 1);
  if (!last && heard >= words.start(spine + 1)) {
    nextCue.reset();
    current = spine + 1;
    return Step::Next;
  }
  if (nextCue && uint64_t(heard) + LEAD >= *nextCue) {
    nextCue.reset();
    return Step::Page;
  }
  if (heard == frame && (feed != Feed::More || frame == words.end())) {
    if (feed == Feed::Failed || !last) {
      error(StrId::STR_AUDIO_FILES);
      return Step::Stopped;
    }
    frame = words.lastFrame();
    pause();
    return Step::Stopped;
  }
  // A crash or flat battery should cost a minute, not the whole session.
  if (retrySave ? static_cast<int32_t>(millis() - retryAt) >= 0 : (heard < saved || heard - saved >= CHECKPOINT))
    save();
  return Step::Continue;
}
#endif
