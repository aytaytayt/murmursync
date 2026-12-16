// Plays the demo through simulated page refreshes and counts the silence a listener would hear.
// Build with -DOLD_READER to measure the version that waits for the panel.
#include <Arduino.h>
#include <MetalioEInk4PlusBoard.h>
#include <Preferences.h>
#include <components/OptionPopup.h>
#include <detail/MetalioPcm.h>

#include <iostream>

#include "Narration.h"

void HalMemory::PsramDeleter::operator()(uint8_t* p) const { delete[] p; }
HalMemory::PsramBuffer HalMemory::allocatePsram(size_t bytes) { return PsramBuffer(new uint8_t[bytes]); }
using Step = Narration::Step;

// The parts of EpubReaderActivity::loop() and main.cpp loop() that decide when audio is served.
struct Reader {
  Narration& player;
  int spine = 0, turns = 0;
  uint32_t drawMs, serveMs;  // Refresh length, and how often the loop gets the CPU meanwhile (0 = never).
  uint32_t drawnAt = 0, servedAt = 0;
  bool drawing() const { return nowMs < drawnAt; }
  void draw() {
    drawnAt = nowMs + drawMs;
    ++turns;
  }
  Step pass() {
    if (drawing()) {
#ifndef OLD_READER
      if (serveMs && nowMs - servedAt >= serveMs) {
        servedAt = nowMs;
        player.fill(spine);
      }
#endif
      delay(serveMs && serveMs < 10 ? serveMs : 10);
      return Step::Continue;
    }
    const auto step = player.stream(spine);
    if (step == Step::Next) {
      ++spine;
      draw();
    }
#ifndef OLD_READER
    delay(player.hungry() ? 3 : 10);  // Three milliseconds stands in for decoding eight blocks.
#endif
    return step;
  }
};

struct Result {
  double seconds;
  int turns;
  double silent;
  bool exact;
};
// manualMs: the reader also turns a page inside the passage this often, as in a long chapter.
Result run(uint32_t drawMs, uint32_t serveMs, uint32_t manualMs) {
  const std::string cache = "cache/refresh";
  std::filesystem::create_directories(cache);
  std::filesystem::remove(cache + "/narration.bin");
  audioSlots.clear();
  OptionPopup ui;
  Narration player(ui);
  assert(player.load("fixtures/audio.epub", cache, 10));
  player.menu(0);
  ui.choose(0);
  nowMs += 700;
  player.poll(0);
  Serial1.input = "SET MODE 1\r\n";
  player.poll(0);
  assert(player.active());
  Reader reader{player, 0, 0, drawMs, serveMs};
  while (audioSlots.empty()) reader.pass();
  silentFrames = 0;
  const uint32_t began = nowMs;
  uint32_t turnedAt = nowMs, ended = 0, silence = 0;
  for (;;) {
    // Count silence only until the last sample has been handed over.
    if (audioSlots.size() < 2 * 1439760) silence = silentFrames, ended = nowMs;
    if (manualMs && nowMs - turnedAt >= manualMs && !reader.drawing() && player.active()) {
      turnedAt = nowMs;
      reader.draw();
    }
    if (reader.pass() == Step::Stopped) break;
  }
  std::ifstream source("fixtures/audio.pcm", std::ios::binary);
  int16_t sample;
  size_t n = 0;
  bool exact = true;
  while (source.read(reinterpret_cast<char*>(&sample), 2)) {
    exact = exact && n < audioSlots.size() && audioSlots[n] == freeink::metalio::outputSample(sample, 25);
    n += 2;
  }
  return {(ended - began) / 1000.0, reader.turns, silence / 16000.0,
          exact && n == audioSlots.size() && reader.spine == 9};
}

int main() {
  struct {
    const char* name;
    uint32_t draw, serve, manual;
  } cases[] = {
      {"automatic turns, 0.9 s refresh", 900, 20, 0},
      {"plus a manual turn every 20 s", 900, 20, 20000},
      {"loop gets no CPU during a 1.9 s refresh", 1900, 0, 0},
      {"5 s chapter build, loop served every 40 ms", 5000, 40, 0},
  };
  bool ok = true;
  for (const auto& c : cases) {
    const auto r = run(c.draw, c.serve, c.manual);
    printf("%-44s %2d turns, %6.2f s of silence (%4.0f ms per turn), playback took %6.2f s, samples %s\n", c.name,
           r.turns, r.silent, 1000 * r.silent / r.turns, r.seconds, r.exact ? "exact" : "WRONG");
    ok = ok && r.exact;
#ifndef OLD_READER
    ok = ok && r.silent == 0;
#endif
  }
  return !ok;
}
