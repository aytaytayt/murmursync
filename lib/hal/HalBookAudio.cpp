#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include "HalBookAudio.h"

#include <Arduino.h>
#include <MetalioEInk4PlusBoard.h>
#include <Preferences.h>
#include <detail/MetalioPcm.h>

#include <algorithm>

namespace board = freeink::metalioplus;

namespace {
constexpr auto STORE = "book-audio";
constexpr auto PEER = "headphones";
// The module can restore an existing bond without reporting its address.
constexpr auto AUTO_PEER = "auto";
bool validAddress(const std::string& address) {
  return address.size() == 12 && address.find_first_not_of("0123456789ABCDEFabcdef") == std::string::npos;
}
}  // namespace

void HalBookAudio::preconnect() {
  Preferences prefs;
  char address[13]{};
  if (!prefs.begin(STORE, true)) return;
  prefs.getString(PEER, address, sizeof(address));
  prefs.end();
  saved = address;
  if (!validAddress(saved) && saved != AUTO_PEER) {
    saved.clear();
    return;
  }
  // Keep the headphone preference even if the radio cannot start.
  if (!start(true)) stop();
}

bool HalBookAudio::forget() {
  stop();
  Preferences prefs;
  if (!prefs.begin(STORE)) return false;
  const bool removed = prefs.remove(PEER);
  prefs.end();
  if (removed) saved.clear();
  return removed;
}

bool HalBookAudio::start(bool headphones, bool scan) {
  // Join an in-flight background connection instead of restarting the module.
  if (headphones && !scan && wireless && state != State::Off) return true;
  stop(headphones ? Stop::Local : Stop::Switch);  // Speaker setup already restores local mode.
  if (!board::setOutput(board::PIN_AMP_ENABLE, false)) return false;
  wireless = headphones;
  pairing = scan;
  selected.clear();
  Serial1.setRxBufferSize(2048);
  Serial1.begin(115200, SERIAL_8N1, 38, 39);
  if (!Serial1) {
    Serial1.end();
    return false;
  }
  line.clear();
  peers.clear();
  Serial1.print(wireless ? "AT+TX=1\r\n" : "AT+RX=2\r\n");
  state = State::Switching;
  since = millis();
  return true;
}

bool HalBookAudio::needsPoll() const {
  if (state == State::Off) return false;
  if (state == State::Playing || state == State::Ready) return wireless && Serial1.available();
  return true;
}

// The module owns pairing. Never fall back to the loudspeaker.
HalBookAudio::Event HalBookAudio::poll() {
  if (state == State::Off) return Event::None;
  const uint32_t elapsed = millis() - since;
  const bool savedDial = state == State::Connecting && selected.empty() && remembered();
  const auto scan = [this] {
    Serial1.print("AT+INQUIRING\r\n");
    state = State::Scanning;
    since = millis();
  };
  if (state == State::Selecting) return elapsed > 60000u ? Event::Failed : Event::None;
  if ((state == State::Switching || state == State::Restoring) && elapsed >= 700) {
    Serial1.print(wireless ? "AT+MODE=2\r\n" : "AT+MODE=1\r\n");
    if (state == State::Restoring) {
      Serial1.flush();
      stop(Stop::Switch);
      return Event::None;
    }
    state = State::Mode;
    since = millis();
    return Event::None;
  }
  if (state != State::Playing && state != State::Ready && elapsed > (state == State::Mode ? 3500u : 25000u))
    return Event::Failed;
  for (int i = 0; i < 256 && Serial1.available(); ++i) {
    int ch = Serial1.read();
    if (ch < 0) break;
    if (ch != '\n' && ch != '\r') {
      if (line.size() < 128 && ch >= 32) line += static_cast<char>(ch);
      continue;
    }
    if (line.empty()) continue;
    std::string reply;
    reply.swap(line);
    const auto first = reply.find_first_not_of(' ');
    if (first == std::string::npos) continue;
    reply.erase(0, first);
    reply.erase(reply.find_last_not_of(' ') + 1);
    if (state == State::Mode && reply.find(wireless ? "SET MODE 2" : "SET MODE 1") != std::string::npos) {
      if (!wireless) {
        state = State::Ready;
        return Event::Ready;
      }
      since = millis();
      state = State::Rejoining;
      if (pairing) break;
    } else if (state == State::Scanning && reply.starts_with("AT+BT:") && reply.size() >= 18) {
      const auto address = reply.substr(6, 12);
      if (!validAddress(address)) continue;
      if (!pairing && remembered()) {
        if (address == saved) selected = saved;
        continue;
      }
      if (peers.size() < 12 &&
          std::none_of(peers.begin(), peers.end(), [&](const Peer& p) { return p.address == address; }))
        peers.push_back({address, reply.substr(18, 63)});
    } else if (state == State::Scanning && reply == "INQ COMPLETE") {
      if (!pairing && remembered()) {
        if (selected.empty()) return Event::Failed;
        dial(selected);  // One retry, only for the saved address seen in this scan.
        return Event::None;
      }
      state = State::Selecting;
      since = millis();
      return Event::Devices;
    } else if ((state == State::Connecting || state == State::Rejoining ||
                (state == State::Scanning && (!pairing || !remembered()))) &&
               (reply == "CONNECT SUCCESS" || reply.starts_with("CONNECT SUCCESS ") ||
                ((selected.empty() || selected == saved) && reply == "RECONNECT SUCCESS"))) {
      // A2DP is the module's default. A name report alone does not confirm a link.
      if (selected.empty() && !remembered()) selected = AUTO_PEER;
      if (!selected.empty() && selected != saved) {
        Preferences prefs;
        if (!prefs.begin(STORE)) return Event::Failed;
        const auto stored = prefs.putString(PEER, selected.c_str());
        prefs.end();
        if (stored != selected.size()) return Event::Failed;
        saved = selected;
      }
      selected.clear();
      peers.clear();
      state = State::Ready;
      since = millis();
      lastClick = since - 300;
      return Event::Ready;
    } else if (state == State::Connecting && (reply.starts_with("CONNECT TIMEOUT") || reply.starts_with("DISCONNECT") ||
                                              reply.starts_with("REMOTE DISCON"))) {
      if (savedDial) {
        scan();
        return Event::None;
      }
      return Event::Failed;
    } else if (connected()) {
      if (reply.starts_with("DISCONNECT") || reply.starts_with("REMOTE DISCON")) {
        pause();
        if (!remembered()) return Event::Failed;
        state = State::Rejoining;
        pairing = false;
        since = millis();
        return Event::Lost;
      }
      // The Plus reports a single AirPods stem press as AVRCP=3.
      if (reply == "AT+AVRCP=3" && millis() - lastClick >= 300) {
        lastClick = millis();
        return Event::Click;
      }
      if (reply == "MPAUSE" || reply == "PAUSE") return Event::Pause;
      if (reply == "MPLAY" || reply == "PLAY") return Event::Play;
    }
  }
  // On the Plus a saved dial can stall at CONNECTING. Discovery can also restore
  // the module's bond without the user having to open the pairing picker.
  if (savedDial && elapsed >= 12000) {
    scan();
  } else if (state == State::Rejoining && (pairing || millis() - since >= 3000)) {
    if (!pairing && validAddress(saved))
      dial(saved);
    else
      scan();
  }
  return Event::None;
}

std::vector<std::string> HalBookAudio::names() const {
  std::vector<std::string> labels;
  labels.reserve(peers.size());
  for (const auto& peer : peers) {
    labels.push_back(peer.name.empty() ? peer.address : peer.name + "  " + peer.address.substr(8));
  }
  return labels;
}

void HalBookAudio::connect(int index) {
  // Ignore unsolicited connection reports received while the list was open.
  line.clear();
  for (int i = Serial1.available(); i > 0; --i) Serial1.read();
  selected = peers[index].address;
  dial(selected);
}

void HalBookAudio::dial(const std::string& address) {
  Serial1.printf("AT+CONNECT=%s\r\n", address.c_str());
  state = State::Connecting;
  since = millis();
}

bool HalBookAudio::play(int volume) {
  if (state != State::Ready) return false;
  buffer = HalMemory::allocatePsram(QUEUE * sizeof(int16_t) + BLOCK * 2 * sizeof(int32_t));
  if (!buffer) return false;
  level = volume;
  head = skip = tail = 0;
  fault = false;
  i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
  channel.dma_desc_num = DMA_BLOCKS;
  channel.dma_frame_num = BLOCK;
  channel.auto_clear_after_cb = true;
  if (i2s_new_channel(&channel, &tx, nullptr) != ESP_OK) return false;
  i2s_std_config_t config = {};
  config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
  config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
  config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  config.gpio_cfg.bclk = GPIO_NUM_42;
  config.gpio_cfg.ws = GPIO_NUM_43;
  config.gpio_cfg.dout = GPIO_NUM_44;
  config.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(tx, &config) != ESP_OK || i2s_channel_enable(tx) != ESP_OK) return false;
  state = State::Playing;
  // Same core and priority as the vendor's music task. The panel's own tasks stay above it.
  running = true;
  finished = false;
  if (xTaskCreatePinnedToCore([](void* self) { static_cast<HalBookAudio*>(self)->feed(); }, "book_audio", 4096, this,
                              10, nullptr, 0) != pdPASS) {
    finished = true;
    return false;
  }
  return wireless || board::setOutput(board::PIN_AMP_ENABLE, true);
}

void HalBookAudio::write(const int16_t* samples, int count) {
  auto* queue = reinterpret_cast<int16_t*>(buffer.get());
  const uint32_t at = head;
  // Retire an old discard before head can wrap and pass it a second time.
  const uint32_t sent = tail;
  if (skip - sent > at - sent) skip = sent;
  for (int i = 0; i < count; ++i) queue[(at + i) % QUEUE] = samples[i];
  head = at + count;
}

uint32_t HalBookAudio::queued() const {
  const uint32_t sent = tail;
  const uint32_t waiting = head - sent;
  const uint32_t dropped = skip - sent;
  return dropped <= waiting ? waiting - dropped : waiting;
}

uint32_t HalBookAudio::discard() {
  const uint32_t unheard = queued();
  skip = head.load();
  return unheard;
}

// Keeps the I2S driver supplied while the reader is busy drawing.
void HalBookAudio::feed() {
  const auto* queue = reinterpret_cast<const int16_t*>(buffer.get());
  auto* slots = reinterpret_cast<int32_t*>(buffer.get() + QUEUE * sizeof(int16_t));
  while (running) {
    const uint32_t sent = tail;
    const uint32_t discardTo = skip;
    const uint32_t end = head;
    const uint32_t at = discardTo - sent <= end - sent ? discardTo : sent;
    const int count = std::min<uint32_t>(end - at, BLOCK);
    if (!count) {
      tail = at;
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    for (int i = 0; i < count; ++i) {
      slots[i * 2] = slots[i * 2 + 1] = freeink::metalio::outputSample(queue[(at + i) % QUEUE], level);
    }
    size_t written = 0;
    const size_t bytes = count * 2 * sizeof(int32_t);
    if (i2s_channel_write(tx, slots, bytes, &written, 250) != ESP_OK || written != bytes) {
      fault = true;
      break;
    }
    tail = at + count;
  }
  finished = true;  // Last use of this object.
  vTaskDelete(nullptr);
}

void HalBookAudio::pause() {
  if (!tx && !buffer) return;
  running = false;
  while (!finished) delay(1);
  if (state == State::Playing) delay(DMA_FRAMES / 16 + 6);  // Drain the driver at 16 kHz with a small margin.
  board::setOutput(board::PIN_AMP_ENABLE, false);
  if (tx) {
    if (state == State::Playing) i2s_channel_disable(tx);
    i2s_del_channel(tx);
    tx = nullptr;
  }
  buffer.reset();
  state = State::Ready;
}

void HalBookAudio::stop(Stop mode) {
  if (state == State::Off) return;
  pause();
  if (wireless && mode != Stop::Switch) {
    Serial1.print("AT+RX=2\r\n");
    if (mode == Stop::Background) {
      // Keep sampling buttons while an unattended connection times out.
      wireless = false;
      state = State::Restoring;
      since = millis();
      return;
    }
    delay(700);
    Serial1.print("AT+MODE=1\r\n");
    Serial1.flush();
  }
  Serial1.end();
  peers.clear();
  state = State::Off;
}
#endif
