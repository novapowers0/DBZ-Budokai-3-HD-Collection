#pragma once

#include <array>
#include <cstdint>

namespace dbz3::stages {

// Only the guest thread touches this window. +30 is a byte; +340 receives its
// sign extension. Direct HUB requests, by contrast, are positive s16 records.
struct StageWindow {
  static constexpr int cells = 24, first = 255 - 2 * cells;
  std::array<int, 2 * cells> slots{};
  int total = 0, replay = -1;

  constexpr bool active() const { return total > 255; }
  constexpr int pack(unsigned cell, bool variant, int id) {
    if (!active() || id < first) return id;
    if (cell >= cells || id >= total) return 0;
    const unsigned slot = 2 * cell + unsigned(variant);
    slots[slot] = id;
    return first + int(slot);
  }
  constexpr int menu(int byte) const {
    if (!active() || byte < first || byte >= 255) return byte;
    return slots[byte - first];
  }
  constexpr int combat(int index) const {
    if (!active()) return index;
    if (index == INT16_MIN && replay >= 0) return replay;
    return index >= -128 && index < -1 ? menu(index + 256) : index;
  }
  constexpr int save(int id) {
    if (!active() || id <= INT16_MAX) return id;
    replay = id;
    return INT16_MIN;
  }
};

extern StageWindow stage_window;
bool WideStages();

}  // namespace dbz3::stages
