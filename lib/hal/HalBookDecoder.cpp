#if FREEINK_DEVICE_METALIO_EINK4_PLUS
#include "HalBookDecoder.h"

#include <esp_aac_dec.h>
#include <esp_audio_es_extractor.h>
#include <esp_mp3_dec.h>
#include <esp_mp4_extractor.h>

#include <algorithm>

namespace {
constexpr auto AUDIO = ESP_EXTRACTOR_STREAM_TYPE_AUDIO;
constexpr int RATE = 16000;
constexpr int PCM_BYTES = 1152 * 2 * sizeof(int16_t);
}  // namespace

uint64_t HalBookDecoder::Mp3Position::sample() const {
  // MPEG-1 Layer III has 1152 samples per packet, MPEG-2 and 2.5 have 576.
  return rate ? uint64_t(packet) * (rate >= 32000 ? 1152 : 576) * RATE / rate : 0;
}

bool HalBookDecoder::open(HalFile& file, bool m4b, uint32_t sample) {
  close();
  aac = m4b;
  source = &file;
  const uint64_t bytes = file.fileSize64();
  if (!bytes || bytes > UINT32_MAX) return false;
  size = bytes;
  if (aac || resume.size != size || resume.byte >= size || resume.rate < 8000 || resume.rate > 48000 ||
      resume.sample() + RATE / 4 > sample)
    resume = {};
  base = resume.byte;
  packetNumber = resume.packet;
  previous = resume;
  if (!file.seekSet(base)) return false;
  registered = (aac ? esp_mp4_extractor_register() : esp_audio_es_extractor_register()) == ESP_EXTRACTOR_ERR_OK;
  if (!registered) return false;
  esp_extractor_config_t cfg{};
  cfg.type = aac ? ESP_EXTRACTOR_TYPE_MP4 : ESP_EXTRACTOR_TYPE_MP3;
  cfg.extract_mask = ESP_EXTRACT_MASK_AUDIO;
  cfg.in_ctx = this;
  cfg.in_read_cb = [](void* data, uint32_t n, void* ctx) {
    return static_cast<HalBookDecoder*>(ctx)->source->read(data, n);
  };
  cfg.in_seek_cb = [](uint32_t pos, void* ctx) {
    auto* self = static_cast<HalBookDecoder*>(ctx);
    return pos <= self->size - self->base && self->source->seekSet(self->base + pos) ? 0 : -1;
  };
  cfg.in_size_cb = [](void* ctx) {
    auto* self = static_cast<HalBookDecoder*>(ctx);
    return self->size - self->base;
  };
  cfg.out_pool_size = 8192;
  cfg.out_align = 4;
  if (esp_extractor_open(&cfg, &extractor)) return false;
  bool enabled = true;
  // Avoid building a packet table proportional to the length of an M4B.
  if (aac && esp_extractor_ctrl(extractor, ESP_EXTRACTOR_CTRL_TYPE_SET_DYNAMIC_INDEXING, &enabled, sizeof(enabled)))
    return false;
  esp_extractor_stream_info_t stream{};
  if (esp_extractor_parse_stream(extractor) || esp_extractor_get_stream_info(extractor, AUDIO, 0, &stream) ||
      esp_extractor_enable_stream(extractor, AUDIO, 0, true))
    return false;
  const auto& audio = stream.audio_info;
  if (audio.format != (aac ? ESP_EXTRACTOR_AUDIO_FORMAT_AAC : ESP_EXTRACTOR_AUDIO_FORMAT_MP3)) return false;
  rate = audio.sample_rate;
  channels = audio.channel;
  if (rate < 8000 || rate > 48000 || channels < 1 || channels > 2) return false;
  if (base && rate != resume.rate) return false;
  const uint32_t ms = sample / (RATE / 1000);
  if (aac && ms > 250 && esp_extractor_seek(extractor, ms - 250)) return false;
  offset = available = 0;
  weight = filled = sum = 0;
  target = sample;
  nextSample = 0;
  aligning = true;
  pcm = HalMemory::allocatePsram(PCM_BYTES);
  return pcm != nullptr;
}

void HalBookDecoder::close() {
  if (codec) {
    if (aac)
      esp_aac_dec_close(codec);
    else
      esp_mp3_dec_close(codec);
    codec = nullptr;
  }
  if (extractor) {
    esp_extractor_close(extractor);
    extractor = nullptr;
  }
  if (registered) {
    if (aac)
      esp_mp4_extractor_unregister();
    else
      esp_audio_es_extractor_unregister();
    registered = false;
  }
  pcm.reset();
}

int HalBookDecoder::decode() {
  // A decoder may consume a few packets before producing its first samples.
  int skipped = 0;
  for (int tries = 0; tries < 12;) {
    esp_extractor_frame_info_t packet{};
    const auto result = esp_extractor_read_frame(extractor, &packet);
    if (result == ESP_EXTRACTOR_ERR_EOS) return 0;
    if (result) return -1;
    const uint64_t pts = packet.pts;
    uint64_t first = pts * (RATE / 1000);
    if (!aac && packet.frame_size) {
      // Byte-rate estimates drift badly for VBR. Count packets and cache one
      // earlier offset so resuming also has enough data for the bit reservoir.
      const Mp3Position pos{base + packet.frame_pos, packetNumber++, rate, size};
      if (pos.packet % 128 == 0) {
        resume = previous;
        previous = pos;
      }
      first = pos.sample();
      if (aligning && first + RATE / 4 < target) {
        esp_extractor_release_frame(extractor, &packet);
        if (++skipped == 64) return SEEKING;
        continue;
      }
    }
    ++tries;
    esp_audio_dec_in_raw_t in{};
    in.buffer = packet.frame_buffer;
    in.len = packet.frame_size;
    esp_audio_dec_out_frame_t out{};
    out.buffer = pcm.get();
    out.len = PCM_BYTES;
    esp_audio_dec_info_t info{};
    const bool end = EXTRACTOR_IS_EOS(packet.frame_flag);
    auto rc = ESP_AUDIO_ERR_FAIL;
    if (in.buffer && in.len) {
      if (!codec) {
        const bool adts = in.len > 7 && in.buffer[0] == 0xff && (in.buffer[1] & 0xf6) == 0xf0;
        esp_aac_dec_cfg_t cfg{static_cast<int32_t>(rate), static_cast<uint8_t>(channels), 16, !adts, false};
        rc = aac ? esp_aac_dec_open(&cfg, sizeof(cfg), &codec) : esp_mp3_dec_open(nullptr, 0, &codec);
      } else {
        rc = ESP_AUDIO_ERR_OK;
      }
      if (rc == ESP_AUDIO_ERR_OK)
        rc = aac ? esp_aac_dec_decode(codec, &in, &out, &info) : esp_mp3_dec_decode(codec, &in, &out, &info);
    }
    esp_extractor_release_frame(extractor, &packet);
    if (end && !in.len) return 0;
    if (rc == ESP_AUDIO_ERR_DATA_LACK || rc == ESP_AUDIO_ERR_CONTINUE) continue;
    if (rc != ESP_AUDIO_ERR_OK || in.consumed != in.len) return -1;
    if (!out.decoded_size) continue;
    if (info.bits_per_sample != 16 || info.channel != channels || info.sample_rate != rate ||
        out.decoded_size > PCM_BYTES || out.decoded_size % (channels * 2))
      return -1;
    available = out.decoded_size / (channels * 2);
    offset = 0;
    if (aac) {
      // Joined AAC tracks can overlap by one or two packets of encoder padding.
      // Compare source samples to PTS, allowing for millisecond rounding.
      const uint64_t start = (pts * rate + 500) / 1000;
      if (!aligning && start < nextSample && nextSample - start > rate / 500 && nextSample - start <= 2048) {
        offset = std::min<uint64_t>(available, nextSample - start);
      } else if (aligning || start > nextSample + rate / 500 || nextSample > start + 2048) {
        nextSample = start;
      }
      nextSample += available - offset;
      if (offset == available) continue;
    }
    if (aligning) {
      if (first + RATE * 2 < target) return -1;
      target = first < target ? target - first : 0;
      aligning = false;
    }
    return 1;
  }
  return -1;
}

int HalBookDecoder::read(int16_t* out, int count) {
  const auto* samples = reinterpret_cast<const int16_t*>(pcm.get());
  int written = 0;
  while (written < count) {
    if (!weight) {
      if (offset == available) {
        const auto result = decode();
        if (result <= 0) return result < 0 ? result : written;
      }
      const auto* input = samples + offset++ * channels;
      value = channels == 2 ? (input[0] + input[1]) / 2 : input[0];
      weight = RATE;
    }
    // Average over one output sample. Carry fractional input across packets.
    const int part = std::min(weight, static_cast<int>(rate) - filled);
    weight -= part;
    filled += part;
    sum += value * part;
    if (filled == static_cast<int>(rate)) {
      if (target)
        --target;
      else
        out[written++] = sum / filled;
      sum = filled = 0;
    }
  }
  return written;
}
#endif
