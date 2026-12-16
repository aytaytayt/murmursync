#pragma once
#include <Arduino.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

inline std::vector<int32_t> audioSlots;
inline bool live = false, enabled = false, failWrite = false;
inline bool failChannel = false;
// Frames held by the driver, and frames of silence sent because it ran dry.
inline int dmaFrames = 0;
inline int dmaCapacity = 0;
inline uint32_t silentFrames = 0;
inline void playMs() {
  if (enabled) {
    const int n = std::min(16, dmaFrames);
    dmaFrames -= n;
    silentFrames += 16 - n;
  }
  runWorker();
}
inline const bool clockStarted = (everyMs = playMs, true);
using i2s_chan_handle_t = void*;
struct i2s_chan_config_t {
  int dma_desc_num, dma_frame_num;
  bool auto_clear_after_cb;
};
struct i2s_std_config_t {
  int clk_cfg, slot_cfg;
  struct {
    int mclk, bclk, ws, dout, din;
  } gpio_cfg;
};
enum { ESP_OK = 0, I2S_GPIO_UNUSED = -1, GPIO_NUM_42 = 42, GPIO_NUM_43, GPIO_NUM_44 };
#define I2S_CHANNEL_DEFAULT_CONFIG(port, role) \
  {                                            \
  }
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) rate
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(width, mode) 32
inline int i2s_new_channel(i2s_chan_config_t* config, void** tx, void*) {
  dmaCapacity = config->dma_desc_num * config->dma_frame_num;
  assert(!live);
  if (failChannel) return 1;
  *tx = &live;
  live = true;
  return 0;
}
inline int i2s_channel_init_std_mode(void*, const i2s_std_config_t* c) {
  assert(c->clk_cfg == 16000 && c->gpio_cfg.bclk == 42 && c->gpio_cfg.ws == 43 && c->gpio_cfg.dout == 44);
  return 0;
}
inline int i2s_channel_enable(void*) {
  enabled = true;
  return 0;
}
inline int i2s_channel_disable(void*) {
  enabled = false;
  dmaFrames = 0;
  return 0;
}
inline int i2s_del_channel(void*) {
  assert(!enabled);
  live = false;
  return 0;
}
inline int i2s_channel_write(void*, const int32_t* data, size_t n, size_t* wrote, int) {
  assert(enabled && n <= 2048 && n % 8 == 0);
  if (failWrite) return 1;
  while (dmaFrames + int(n / 8) > dmaCapacity) {
    if (inWorker) throw Parked{};
    delay(1);
  }
  dmaFrames += n / 8;
  audioSlots.insert(audioSlots.end(), data, data + n / 4);
  *wrote = n;
  return 0;
}
