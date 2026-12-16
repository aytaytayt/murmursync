#include <Arduino.h>
#include <Logging.h>
#include <MetalioEInk4PlusBoard.h>
#include <Preferences.h>
#include <components/OptionPopup.h>
#include <detail/MetalioPcm.h>

#include <iostream>

#include "Narration.h"

static int allocated = 0;
void HalMemory::PsramDeleter::operator()(uint8_t* p) const {
  --allocated;
  delete[] p;
}
HalMemory::PsramBuffer HalMemory::allocatePsram(size_t bytes) {
  ++allocated;
  return PsramBuffer(new uint8_t[bytes]);
}

using namespace freeink::metalioplus;
using Step = Narration::Step;

int main() {
  OptionPopup ui;
  const std::string cache = "cache/test-book";
  std::filesystem::create_directories(cache);
  std::filesystem::remove(cache + "/narration.bin");
  auto play = [&](Narration& player, int spine, bool headphones) {
    player.menu(spine);
    Serial1.sent.clear();
    ui.choose(headphones ? 1 : 0);
    assert(!speaker);
    nowMs += 700;
    player.poll(spine);
    assert(Serial1.sent == (headphones ? "AT+TX=1\r\nAT+MODE=2\r\n" : "AT+RX=2\r\nAT+MODE=1\r\n"));
    Serial1.input = headphones ? "SET MODE 2\r\n" : "SET MODE 1\r\n";
    player.poll(spine);
    if (headphones) {
      nowMs += 3100;
      player.poll(spine);
      assert(Serial1.sent.ends_with("AT+INQUIRING\r\n"));
      Serial1.input = "AT+BT:Bad\r\nAT+BT:ZZZZZZZZZZZZInvalid\r\nAT+BT:12345";
      player.poll(spine);
      Serial1.input += "6789ABCAirPods\r\nAT+BT:123456789ABCDuplicate\r\nINQ COMPLETE\r\n";
      player.poll(spine);
      assert(ui.items.size() == 1 && ui.items[0].find("AirPods") != std::string::npos);
      Serial1.input += "CONNECT SUCCESS\r\n";
      ui.choose(0);
      player.poll(spine);
      assert(Serial1.input.empty() && !player.active());
      assert(Serial1.sent.ends_with("AT+CONNECT=123456789ABC\r\n"));
      Serial1.input = "SLC CONNECT SUCCESS\r\nRECONNECT SUCCESS\r\n";
      player.poll(spine);
      assert(!player.active() && !speaker);
      Serial1.input = "CONNECT SUCCESS\r\n";
      player.poll(spine);
      assert(Serial1.sent.ends_with("AT+CONNECT=123456789ABC\r\n"));
    }
    assert(player.active() && !ui.active && speaker == !headphones);
  };
  {
    Narration player(ui);
    assert(!player.load("fixtures/audio.epub", cache, 9));
    assert(player.load("fixtures/audio.epub", cache, 10));
    player.menu(0);
    ui.choose(2);
    assert(ui.items.size() == 5 && ui.items[1] == "25%" && ui.items[4] == "100%");
    ui.choose(1);
    play(player, 0, false);
    for (int i = 0; i < 150; ++i, delay(10)) assert(player.stream(0) == Step::Continue);
    player.pause();
    assert(!speaker && !live && !Serial1);
  }
  Narration player(ui);
  assert(player.load("fixtures/audio.epub", cache, 10));
  play(player, 0, true);
  for (int i = 0; i < 10; ++i) {
    Step step;
    do {
      step = player.stream(i);
      delay(10);
    } while (step == Step::Continue);
    assert(step == (i == 9 ? Step::Stopped : Step::Next));
  }
  assert(!speaker && !live && !player.busy());
  std::ifstream source("fixtures/audio.pcm", std::ios::binary);
  int16_t sample;
  size_t n = 0;
  while (source.read(reinterpret_cast<char*>(&sample), 2)) {
    const int32_t expected = freeink::metalio::outputSample(sample, 25);
    assert(audioSlots.at(n++) == expected && audioSlots.at(n++) == expected);
  }
  assert(n == audioSlots.size() && n > 0);
  assert(Preferences::saved == "123456789ABC" && Preferences::writes == 1);
  Serial1.sent.clear();
  player.menu(6);
  ui.choose(1);
  assert(player.active() && live && Serial1.sent.empty());
  assert(player.stream(2) == Step::Continue);
  assert(player.stream(7) == Step::Continue);
  Serial1.input = "REMOTE DISCON\r\n";
  assert(player.poll(7) && !player.active() && !speaker && !live);
  nowMs += 3100;
  player.poll(7);
  assert(Serial1.sent == "AT+CONNECT=123456789ABC\r\n");
  Serial1.input = "CONNECT SUCCESS\r\n";
  player.poll(7);
  assert(!player.active() && !speaker && !live);
  assert(player.poll(7, true) && player.active() && !ui.active);
  assert(Preferences::writes == 1);
  player.pause();
  player.stop();
  play(player, 1, false);
  assert(player.stream(1) == Step::Continue);
  failWrite = true;
  delay(80);
  assert(player.stream(1) == Step::Stopped && !speaker && !live);
  failWrite = false;
  player.menu(2);
  ui.choose(1);
  ui.dismiss();
  player.poll(2);
  assert(!player.busy() && !Serial1);
  {
    const auto base = cache + "/short";
    std::filesystem::remove(cache + "/narration.bin");
    std::ofstream(base + ".timings") << "0\n25\n";
    std::ofstream(base + ".mp3") << "mp3";
    std::ofstream(base + ".m4b") << "m4b";
    Narration aac(ui);
    assert(aac.load(base + ".epub", cache, 2));
    play(aac, 0, false);
    assert(HalBookDecoder::m4b);
    assert(aac.stream(0) == Step::Continue);
    delay(10);
    assert(aac.stream(0) == Step::Next);
    delay(60);
    assert(aac.stream(1) == Step::Stopped);
    assert(HalBookDecoder::position == 700 && HalBookDecoder::opens == 1);
    // A damaged packet is reported after the good sound before it has played.
    HalBookDecoder::damagedAt = 512;
    play(aac, 1, false);
    audioSlots.clear();
    assert(aac.stream(1) == Step::Continue);
    delay(60);
    assert(aac.stream(1) == Step::Stopped && ui.active && !live && audioSlots.size() == 2 * 256);
    HalBookDecoder::damagedAt = UINT32_MAX;
    ui.dismiss();
    std::filesystem::remove(cache + "/narration.bin");
    std::filesystem::remove(base + ".m4b");
    Narration mp3(ui);
    assert(mp3.load(base + ".epub", cache, 2));
    play(mp3, 1, false);
    assert(!HalBookDecoder::m4b && HalBookDecoder::position == 400);
    assert(mp3.stream(1) == Step::Loading && ui.active);
    ui.choose(0);
    assert(!mp3.busy() && !speaker);
    play(mp3, 1, false);
    assert(mp3.stream(1) == Step::Loading && mp3.poll(1) && !ui.active);
    assert(mp3.stream(1) == Step::Continue);
    delay(60);
    assert(mp3.stream(1) == Step::Stopped);
    assert(!speaker && !live);
  }
  player.menu(2);
  ui.choose(1);
  nowMs += 750;
  player.poll(2);
  nowMs += 30000;
  player.poll(2);
  assert(!player.busy() && !Serial1);
  {
    // A saved device can rejoin on book open. A name by itself is not a ready event.
    Serial1.sent.clear();
    Narration next(ui);
    assert(next.load("fixtures/audio.epub", cache, 10));
    assert(Serial1.sent == "AT+TX=1\r\n");
    nowMs += 710;
    next.poll(2);
    Serial1.input = "SET MODE 2\r\n RECONNECT DEVICE NAME: AirPods \r";
    next.poll(2);
    assert(!next.active() && !live && !speaker);
    Serial1.input = "\nCONNECT SUCCESS\r\n";
    next.poll(2);
    assert(!next.busy() && !live && !speaker);
    assert(Serial1.sent == "AT+TX=1\r\nAT+MODE=2\r\n");
    Serial1.sent.clear();
    ui.dismiss();
    assert(next.poll(2, true) && next.active() && !speaker);
    assert(next.stream(2) == Step::Continue);
    Serial1.input = " MPA";
    assert(!next.poll(2) && next.active());
    Serial1.input += "USE \r\nMPAUSE\r\n";
    assert(next.poll(2) && !next.active() && !live && Serial1);
    assert(!next.poll(2) && !next.active());
    Serial1.input = "MPLAY\r\nMPLAY\r\n";
    assert(next.poll(2) && next.active());
    assert(!next.poll(2) && next.active());
    assert(next.poll(2, true) && !next.active() && !speaker);
    next.menu(3);
    assert(next.poll(3, true) && next.active() && !ui.active);
    assert(Serial1.sent.empty() && Preferences::writes == 1);
    next.menu(3);
    Serial1.input = "DISCONNECTED\r\n";
    assert(next.poll(3) && next.menuOpen() && !live);
    nowMs += 3100;
    next.poll(3);
    assert(Serial1.sent.ends_with("AT+CONNECT=123456789ABC\r\n"));
    Serial1.input = "RECONNECT SUCCESS\r\n";
    assert(next.poll(3) && next.menuOpen() && !next.active());
    assert(next.poll(3, true) && next.active());
    next.pause();
    failChannel = true;
    next.poll(3, true);
    assert(!next.active() && !live && !Serial1 && allocated == 0);
    failChannel = false;
    ui.dismiss();
    next.stop();
    assert(!live && !Serial1 && !speaker);
  }
  {
    // Time out a background dial. A playback request retries the saved address.
    Narration retry(ui);
    Serial1.sent.clear();
    assert(retry.load("fixtures/audio.epub", cache, 10));
    nowMs += 705;
    retry.poll(3);
    Serial1.input = "SET MODE 2\r";
    retry.poll(3);
    nowMs += 3100;
    retry.poll(3);
    assert(Serial1.sent.ends_with("AT+CONNECT=123456789ABC\r\n"));
    Serial1.input = "CONNECT TIMEOUT\r\n";
    const auto failedAt = nowMs;
    retry.poll(3);
    assert(Serial1.sent.ends_with("AT+INQUIRING\r\n"));
    Serial1.input = "AT+BT:AAAAAAAAAAAAOther device\r\nINQ COMPLETE\r\n";
    retry.poll(3);
    assert(nowMs == failedAt && !live && !speaker);
    nowMs += 710;
    retry.poll(3);
    assert(!retry.busy() && !live && !Serial1 && !speaker && !ui.active);
    assert(retry.poll(3, true) && ui.active && retry.busy());
    nowMs += 705;
    retry.poll(3);
    Serial1.input = "SET MODE 2\r";
    retry.poll(3);
    nowMs += 3100;
    retry.poll(3);
    assert(Serial1.sent.ends_with("AT+CONNECT=123456789ABC\r\n"));
    Serial1.input = "CONNECTING\r\n";
    retry.poll(3);
    nowMs += 12010;
    retry.poll(3);
    assert(Serial1.sent.ends_with("AT+INQUIRING\r\n") && retry.busy());
    Serial1.input = "AT+BT:AAAAAAAAAAAAAirPods\r\nAT+BT:123456789ABCAirPods\r\nINQ COMPLETE\r\n";
    retry.poll(3);
    assert(Serial1.sent.ends_with("AT+CONNECT=123456789ABC\r\n") && !retry.active());
    Serial1.input = "CONNECT SUCCESS\r\n";
    retry.poll(3);
    assert(retry.active() && live && !speaker);
    retry.menu(3);
    Preferences::fail = true;
    ui.choose(5);
    assert(Preferences::saved == "123456789ABC" && !retry.menuOpen());
    Preferences::fail = false;
    retry.menu(3);
    ui.choose(4);
    nowMs += 705;
    retry.poll(3);
    Serial1.input = "SET MODE 2\r\nCONNECT SUCCESS\r\nAT+BT:555555555555Different headset\r\nINQ COMPLETE\r\n";
    retry.poll(3);
    retry.poll(3);
    assert(ui.items.size() == 1 && ui.items[0].starts_with("Different headset"));
    ui.dismiss();
    retry.poll(3);
    retry.menu(3);
    ui.choose(5);
    assert(Preferences::saved.empty() && !live && !Serial1);
    ui.choose(4);
    nowMs += 710;
    retry.poll(3);
    Serial1.input = "SET MODE 2\r\n";
    retry.poll(3);
    assert(Serial1.sent.ends_with("AT+INQUIRING\r\n"));
    Serial1.input = "AT+BT:ABCDEF987654New headset\r\nINQ COMPLETE\r\n";
    retry.poll(3);
    ui.choose(0);
    assert(Preferences::saved.empty());
    Serial1.input = "CONNECT SUCCESS\r\n";
    retry.poll(3);
    assert(Preferences::saved == "ABCDEF987654" && retry.menuOpen());
    assert(!live && !retry.active() && !speaker && !retry.hasSession());
    ui.dismiss();
    retry.pause();
    assert(Serial1 && !live);
    assert(retry.poll(3, true) && live && !speaker);
    retry.stop();
    retry.menu(3);
    ui.choose(4);
    nowMs += 710;
    retry.poll(3);
    Serial1.input = "SET MODE 2\r\n";
    retry.poll(3);
    Serial1.input = "AT+BT:123456789ABCDEMO\r\nINQ COMPLETE\r\n";
    retry.poll(3);
    ui.choose(0);
    Preferences::fail = true;
    Serial1.input = "CONNECT SUCCESS\r\n";
    retry.poll(3);
    assert(!live && !Serial1 && !retry.active() && Preferences::saved == "ABCDEF987654");
    Preferences::fail = false;
  }
  assert(!Serial1 && !live && !speaker);
  {
    // On the reader, the chip rejoined its own bond while discovery was still running.
    Preferences::saved.clear();
    Narration restored(ui);
    assert(restored.load("fixtures/audio.epub", cache, 10));
    restored.menu(2);
    ui.choose(4);
    nowMs += 720;
    restored.poll(2);
    Serial1.input = "SET MODE 2\r\nINQUIRING START\r\nCONNECT SUCCESS\r\nSLC CONNECT SUCCESS\r\n";
    restored.poll(2);
    restored.poll(2);
    restored.poll(2);
    assert(restored.menuOpen() && !restored.active() && !live && !speaker);
    assert(Preferences::saved == "auto");
    restored.stop();
    ui.dismiss();
    Serial1.sent.clear();
    Narration book(ui);
    assert(book.load("fixtures/audio.epub", cache, 10));
    nowMs += 710;
    book.poll(2);
    Serial1.input = "SET MODE 2\r\n";
    book.poll(2);
    nowMs += 4000;
    book.poll(2);
    assert(Serial1.sent == "AT+TX=1\r\nAT+MODE=2\r\nAT+INQUIRING\r\n");
    Serial1.input = "CONNECT SUCCESS\r\nSLC CONNECT SUCCESS\r\n";
    book.poll(2);
    assert(!book.active() && !speaker && !live);
    Serial1.sent.clear();
    Serial1.input += "AT+AVRC";
    assert(!book.poll(2));
    Serial1.input += "P=3\r\n";
    assert(book.poll(2) && book.active() && live);
    assert(book.stream(2) == Step::Continue);
    nowMs += 800;
    Serial1.input = "AT+AVRCP=3\r\nAT+AVRCP=3\r\n";
    assert(book.poll(2) && !book.active() && !live);
    assert(!book.poll(2) && !book.active());  // Repeated packet.
    nowMs += 900;
    Serial1.input = "AT+AVRCP=3\r\n";
    assert(book.poll(2) && book.active() && !speaker);
    assert(book.stream(2) == Step::Continue);
    assert(Serial1.sent.empty());
  }
  {
    // The queue holds two seconds. The bookmark must be what was heard, not what was decoded.
    std::filesystem::remove(cache + "/narration.bin");
    const auto bookmark = [&] {
      uint32_t at = 0;
      std::ifstream(cache + "/narration.bin", std::ios::binary).read(reinterpret_cast<char*>(&at), 4);
      return at;
    };
    Narration queue(ui);
    assert(queue.load("fixtures/audio.epub", cache, 10));
    queue.stop();
    play(queue, 2, false);
    audioSlots.clear();
    for (int i = 0; i < 60; ++i, delay(10)) assert(queue.stream(2) == Step::Continue);
    assert(!queue.hungry());
    queue.pause();
    const uint32_t start = 16570 * 16, heard = audioSlots.size() / 2;
    assert(heard > 9000 && heard < 12000 && bookmark() == start + heard);
    // A page is being drawn: audio continues without the reader's lock and without a gap.
    play(queue, 2, false);
    assert(queue.stream(2) == Step::Continue);
    delay(20);
    silentFrames = 0;
    for (int i = 0; i < 50; ++i, delay(20)) queue.fill(2);
    delay(1500);  // Nothing served at all.
    assert(silentFrames == 0 && queue.active());
    // Jump back a passage while the queue is full. It must start with that passage's first sample.
    assert(!queue.holdForPage(2));
    assert(queue.holdForPage(1));
    const auto held = audioSlots.size();
    delay(1000);
    assert(audioSlots.size() == held);
    queue.fill(1);
    const size_t jumped = audioSlots.size();
    delay(200);
    std::ifstream source("fixtures/audio.pcm", std::ios::binary);
    source.seekg(9055 * 32);
    int16_t first[1600];
    source.read(reinterpret_cast<char*>(first), sizeof(first));
    for (int i = 0; i < 1600; ++i)
      assert(audioSlots.at(jumped + i * 2) == freeink::metalio::outputSample(first[i], 25));
    // Crossing into a passage the queue has already reached still starts at its first sample.
    queue.pause();
    queue.stop();
    uint32_t near = 26240 * 16 - 16000;
    std::ofstream(cache + "/narration.bin", std::ios::binary).write(reinterpret_cast<char*>(&near), 4);
    Narration edge(ui);
    assert(edge.load("fixtures/audio.epub", cache, 10));
    edge.stop();
    play(edge, 2, false);
    for (int i = 0; i < 12; ++i, delay(10)) assert(edge.stream(2) == Step::Continue);
    edge.fill(3);
    edge.pause();
    assert(bookmark() >= 26240 * 16 && bookmark() < 26240 * 16 + 1100);
    // A checkpoint is written while playing, and it trails the decoder.
    edge.stop();
    play(edge, 0, false);
    std::filesystem::remove(cache + "/narration.bin");
    int spine = 0;
    while (!Storage.exists((cache + "/narration.bin").c_str())) {
      if (edge.stream(spine) == Step::Next) ++spine;
      delay(10);
    }
    assert(edge.active() && bookmark() >= 60 * 16000 && bookmark() < 61 * 16000 && spine == 6);
    edge.stop();
    // No worker, no playback: report it and release everything.
    failTask = true;
    edge.menu(3);
    ui.choose(0);
    nowMs += 700;
    edge.poll(3);
    Serial1.input = "SET MODE 1\r\n";
    edge.poll(3);
    assert(!edge.active() && !live && !speaker && !Serial1);
    failTask = false;
    ui.dismiss();
  }
  {
    // Losing the headphones with a full queue keeps the heard position.
    Preferences::saved = "123456789ABC";
    std::filesystem::remove(cache + "/narration.bin");
    Narration lost(ui);
    assert(lost.load("fixtures/audio.epub", cache, 10));
    nowMs += 710;
    lost.poll(4);
    Serial1.input = "SET MODE 2\r\nCONNECT SUCCESS\r\n";
    lost.poll(4);
    lost.poll(4);
    assert(lost.poll(4, true) && lost.active() && !speaker);
    audioSlots.clear();
    for (int i = 0; i < 100; ++i, delay(10)) assert(lost.stream(4) == Step::Continue);
    const uint32_t heard = audioSlots.size() / 2;
    Serial1.input = "REMOTE DISCON\r\n";
    assert(lost.poll(4) && !lost.active() && !live);
    uint32_t at = 0;
    std::ifstream(cache + "/narration.bin", std::ios::binary).read(reinterpret_cast<char*>(&at), 4);
    assert(at >= 35145 * 16 + heard && at <= 35145 * 16 + heard + 256);
    lost.stop();
  }
  assert(!Serial1 && !live && !speaker && !allocated && !workerEntry && logErrors == 0);
  std::cout << "Verified two-second queue: no gap while a page draws, heard position on pause and link loss, jumps, "
               "checkpoints.\n";
  std::cout << "Replayed live AVRCP=3 and early connect reports. Verified headset start, pause and resume without a "
               "rescan.\n";
  std::cout << "Verified saved rejoin, silent preconnect, media clicks, power toggles, no rescan on pause, loss, "
               "retry, forget and pair without starting.\n";
  std::cout << "Verified " << n / 2
            << " frames, 10 passages, resume after reopening, Bluetooth discovery, connection, seek, disconnect, "
               "cancel, timeouts and I2S failure.\n";
}
