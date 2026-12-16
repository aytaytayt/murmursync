#pragma once
#include <I18n.h>

#include <cassert>
#include <functional>
#include <string>
#include <vector>

struct OptionPopup {
  using Handler = std::function<void(int)>;
  Handler handler;
  std::vector<std::string> items;
  bool active = false;
  bool isActive() const { return active; }
  void dismiss() {
    active = false;
    handler = nullptr;
  }
  void choose(int index) {
    assert(active && handler);
    active = false;
    auto select = std::move(handler);
    select(index);
  }
  void show(StrId, std::vector<std::string> labels, int, Handler select) {
    items = std::move(labels);
    handler = std::move(select);
    active = true;
  }
  template <typename Title, typename Item>
  void show(Title, const Item*, int, int, Handler select) {
    handler = std::move(select);
    active = true;
  }
};
