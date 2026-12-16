#include <Arduino.h>
#include <Logging.h>
#include <MetalioEInk4PlusBoard.h>
#include <Preferences.h>
#include <components/OptionPopup.h>

#include <iostream>

#include "Narration.h"
#include "layout.h"

static int allocations = 0;
static int failAt = -1;
void HalMemory::PsramDeleter::operator()(uint8_t* p) const {
  --allocations;
  delete[] p;
}
HalMemory::PsramBuffer HalMemory::allocatePsram(size_t bytes) {
  assert(bytes <= 67584);
  if (allocations == failAt) return {};
  ++allocations;
  return PsramBuffer(new uint8_t[bytes]);
}

int main() {
  {
    HalBookAudio audio;
    int16_t samples[256]{};
    audio.buffer = HalMemory::allocatePsram(67584);
    for (uint32_t sent : {0x7fffff80u, 0x80000100u, 0xffffff80u}) {
      audio.tail = audio.head = sent;
      audio.skip = 0;
      audio.write(samples, 256);
      assert(audio.queued() == 256 && audio.discard() == 256);
      audio.write(samples, 256);
      assert(audio.queued() == 256);
      audio.tail = sent + 256;
      assert(audio.queued() == 256);
    }
  }
  const std::string base = "fixtures/story";
  const std::string cache = "cache/word-test";
  std::filesystem::create_directories(cache);
  const std::string saved = cache + "/narration.bin";
  std::filesystem::remove(saved);
  auto bookmark = [&] {
    uint32_t f = 0;
    assert(std::ifstream(saved, std::ios::binary).read(reinterpret_cast<char*>(&f), 4));
    return f;
  };
  OptionPopup popup;
  auto speaker = [&](Narration& n, int spine) {
    n.menu(spine);
    popup.choose(0);
    nowMs += 700;
    n.poll(spine);
    Serial1.input = "SET MODE 1\r\n";
    n.poll(spine);
    assert(n.active());
  };

  using Step = Narration::Step;
  HalBookDecoder::length = 120000u * 16;
  {
    Narration n(popup);
    assert(n.load(base + ".epub", cache, 2));
    assert(!n.words.contains(-1) && !n.words.contains(2));
    assert(n.words.start(0) == 0 && n.words.start(1) == 100000 * 16);
    assert(n.words.spineFor(n.words.start(1) - 1) == 0 && n.words.spineFor(n.words.start(1)) == 1);
    assert(!n.spokenOffset(0));
    n.setPage(0, 0, 22, false);
    speaker(n, 0);
    assert(n.takeReposition() && !n.takeReposition());
    const int opens = HalBookDecoder::opens;
    assert(HalBookDecoder::position == 250 * 16);
    Step step = Step::Continue;
    for (int i = 0; i < 700 && step == Step::Continue; ++i) {
      step = n.stream(0);
      delay(10);
    }
    assert(step == Step::Page && n.spokenOffset(0) == 14);
    n.setPage(0, 22, 51, false);
    assert(HalBookDecoder::opens == opens);
    n.pause();
    const auto early = bookmark();
    assert(early >= 6000 * 16 && early < 6660 * 16);
    speaker(n, 0);
    assert(HalBookDecoder::position == early);
    assert(n.stream(0) == Step::Continue);
    n.setPage(0, 37, 51, true);
    n.pause();
    assert(bookmark() == 7500 * 16 && n.spokenOffset(0) == 38);
    n.setPage(0, 0, 57, false);
    assert(n.spokenOffset(0) == 38);
    n.setPage(0, 21, 38, true);
    assert(bookmark() == 6660 * 16 && n.spokenOffset(0) == 22);
    n.jump(0, 38);
    assert(bookmark() == 7500 * 16 && n.spokenOffset(0) == 38);
    n.jump(1, 24);
    assert(bookmark() == 118330u * 16);
    speaker(n, 1);
    for (int i = 0; i < 16; ++i) {
      assert(n.stream(1) == Step::Continue);
      delay(10);
    }
    n.setPage(0, 22, 51, true);
    assert(n.stream(0) == Step::Continue);
    n.pause();
    assert(bookmark() == 6660 * 16);
  }
  assert(allocations == 0);
  {
    Narration reopened(popup);
    assert(reopened.load(base + ".epub", cache, 2));
    assert(reopened.spokenOffset(0) == 22);
    reopened.setPage(0, 0, 29, false);
    speaker(reopened, 0);
    assert(HalBookDecoder::position == 6660 * 16);
    reopened.pause();
    reopened.setPage(0, 0, {}, false);
    speaker(reopened, 0);
    Storage.failReplace = true;
    for (int i = 0; i < 6100; ++i, delay(10)) assert(reopened.stream(0) == Step::Continue);
    assert(bookmark() == 6660 * 16 && logErrors == 1);
    Storage.failReplace = false;
    for (int i = 0; i < 600; ++i, delay(10)) assert(reopened.stream(0) == Step::Continue);
    assert(bookmark() > 71000 * 16 && logErrors == 1);
    reopened.pause();
  }
  {
    Narration n(popup);
    assert(n.load(base + ".epub", cache, 2));
    const uint32_t join = n.words.start(1);
    n.frame = join - 200 * 16;
    speaker(n, 0);
    // A repaint spans a chapter boundary. No stream() call updates the displayed chapter.
    for (int i = 0; i < 12; ++i) n.refill();
    delay(770);
    n.pause();
    const auto heard = bookmark();
    assert(heard > join && heard < join + 16000 && n.resumeSpine(0) == 1);
    speaker(n, 0);
    assert(HalBookDecoder::position == heard);
    n.pause();
  }
  {
    Narration n(popup);
    assert(n.load(base + ".epub", cache, 2));
    assert(n.resumeSpine(0) == 1 && n.spokenOffset(1));
    n.jump(1, 24);
    speaker(n, 1);
    for (int i = 0; i < 250 && n.active(); ++i) {
      n.stream(1);
      delay(10);
    }
    assert(!n.active() && n.spokenOffset(1) == 24 && bookmark() == 118330u * 16);
  }
  {
    Narration n(popup);
    assert(n.load(base + ".epub", cache, 2) && n.spokenOffset(1) == 24);
  }
  for (int i : {0, 1}) {
    failAt = i;
    Narration n(popup);
    assert(!n.load(base + ".epub", cache, 2));
    failAt = -1;
    assert(!allocations && logErrors == 2 + i);
  }
  assert(!allocations && !workerEntry);
  {
    Narration n(popup);
    assert(n.load(base + ".epub", cache, 2));
    for (int i = 0; i < 2; ++i) {
      n.setPage(i, 0, {}, true);
      assert(n.spokenOffset(i) == 0);
    }
  }
  assert(!allocations && !workerEntry);
  layout::verify(base + ".epub", cache);
  {
    // A failed chapter read must not resume the previous chapter or play overwritten cues.
    const auto index = base + ".words.idx";
    Narration paused(popup);
    assert(paused.load(base + ".epub", cache, 2));
    paused.jump(0, 0);
    Narration playing(popup);
    assert(playing.load(base + ".epub", cache, 2));
    playing.jump(0, 0);
    speaker(playing, 0);
    std::filesystem::resize_file(index, std::filesystem::file_size(index) - 1);
    assert(playing.stream(1) == Step::Stopped && !playing.active() && popup.isActive());
    assert(!playing.words.select(0));
    popup.dismiss();
    paused.holdForPage(1);
    paused.setPage(1, 0, {}, true);
    assert(paused.resumeSpine(1) == 1 && !paused.spokenWord());
    paused.menu(1);
    popup.choose(0);
    nowMs += 700;
    paused.poll(1);
    Serial1.input = "SET MODE 1\r\n";
    paused.poll(1);
    assert(!paused.active() && popup.isActive());
    Narration n(popup);
    assert(!n.load(base + ".epub", cache, 2));
    std::filesystem::remove(index);
    assert(!n.load(base + ".epub", cache, 2));
  }
  assert(!allocations && !workerEntry);
  std::cout << "Word page turn, early pause, manual jump, reflow, reopen, EOF seek, checkpoint retry and PSRAM "
               "failure checks passed.\n";
}
