#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "NarrationClock.h"

int main() {
  std::ifstream cues("fixtures/audio.timings");
  std::ifstream audio("fixtures/audio.pcm", std::ios::binary | std::ios::ate);
  const std::string text{std::istreambuf_iterator<char>(cues), {}};
  NarrationClock clock;
  assert(clock.load(text, 10, audio.tellg()));
  assert(!clock.contains(-1) && !clock.contains(10));
  uint32_t position = 0;
  for (int i = 0; i < 10; ++i) {
    assert(clock.contains(i));
    assert(clock.start(i) == position);
    assert(clock.spineFor(position) == i && clock.spineFor(clock.start(i + 1) - 1) == i);
    assert(clock.resume(i, position + 123) == position + 123);
    assert(clock.resume(i, UINT32_MAX) == position);
    if (i > 0) {
      assert(clock.resume(i, position - 1) == position);
      assert(clock.resume(i - 1, position) == clock.start(i - 1));
    }
    while (const auto left = (i < 9 ? clock.start(i + 1) : clock.end()) - position) {
      position += std::min<uint32_t>(left, 256);
    }
  }
  assert(position * 2 == audio.tellg());
  assert(clock.load("0\r\n123", 2, 4000));
  assert(clock.start(1) == 1968);
  for (const auto* bad : {"", "1\n5", "0\n0", "0\n-1", "0\n1.1", "0\n1x", "0\n\n", "0\n1\n2", "0\n125",
                          "0\n9999999999999999999999999999"}) {
    assert(!clock.load(bad, 2, 4000));
  }
  assert(!clock.load("0\n4\n3", 3, 4000));
  assert(!clock.load("0", 1, 11));
  assert(!clock.load("0", 1, 0));
  assert(!clock.load("0", 1, 1ULL << 32));
  assert(clock.load("0\n268435455", 2, 5, true));
  assert(!clock.load("0\n268435456", 2, 5, true));
  assert(!clock.load("0", 1, 1ULL << 32, true));
  std::cout << "Passed all ten cue boundaries, pause, seek, EOF and malformed input tests.\n";
}
