#pragma once
enum class StrId {
  STR_HEADPHONE_PLAY,
  STR_OK_BUTTON,
  STR_AUDIO_FILES,
  STR_AUDIO_FAILED,
  STR_AUDIO_EMPTY,
  STR_CANCEL,
  STR_SCANNING,
  STR_CONNECTING,
  STR_BT_CONNECTING,
  STR_AUDIO_VOLUME,
  STR_LOADING
};
#define tr(id) translated(#id)
#include <string_view>
inline const char* translated(const char* key) { return std::string_view(key) == "STR_AUDIO_PERCENT" ? "%d%%" : key; }
