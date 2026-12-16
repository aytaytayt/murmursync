#pragma once
#include <cassert>
namespace freeink::metalioplus {
constexpr int PIN_AMP_ENABLE = 4;
inline bool speaker = false;
inline bool setOutput(int pin, bool value) {
  assert(pin == PIN_AMP_ENABLE);
  speaker = value;
  return true;
}
}  // namespace freeink::metalioplus
