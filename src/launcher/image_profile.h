// Shared by Video, Image and the in-game quick menu. No writes on inspection.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dbz3::image {
struct Device {
  int tier, vram_mb, ram_mb, width, height, threads;
  bool integrated, can_scale;
};
struct Profile {
  int scale;
  bool msaa;
  int aniso;
  const char* effect;
};

inline constexpr Profile kLight{1, false, 0, "bilinear"};
inline constexpr bool LowCpu(int threads) { return threads > 0 && threads <= 2; }

// Stay conservative on unknown devices and shared memory. The CPU check uses
// the process affinity, not startup load (shader creation is a separate cost).
inline Profile Recommend(const Device& d) {
  if (LowCpu(d.threads) || d.integrated || d.tier < 1 || d.vram_mb < 3072 ||
      (d.ram_mb > 0 && d.ram_mb < 6144) || d.width < 1280 || d.height <= 800)
    return kLight;
  const int native = std::min(d.width / 1280, d.height / 720);
  const bool high = d.tier >= 2 && d.vram_mb >= 8192 && d.threads >= 4;
  const int scale = high ? std::min(native, d.vram_mb >= 12288 ? 3 : 2) : 1;
  const bool enlarge = d.width > 1280 * scale && d.height > 720 * scale;
  return {scale, high && scale == 1, high ? 5 : 3, enlarge && d.can_scale ? "fsr" : "bilinear"};
}

inline constexpr std::array<const char*, 4> kPresets{"auto", "performance", "quality", "manual"};
inline int PresetIndex(std::string_view saved) {
  if (saved == "auto" || saved == "unset") return 0;
  if (saved == "performance" || saved == "low") return 1;
  if (saved == "quality" || saved == "high" || saved == "ultra") return 2;
  return 3;  // Keep old balanced/medium and custom profiles verbatim.
}
inline constexpr bool IsAutomatic(std::string_view value) {
  return value == "auto" || value == "unset";
}

// Mirror TextureCache::GetUpscalerRenderScale, including its 10% tolerance.
// A saved alias remains selected until the player actually changes the size.
inline constexpr std::array<const char*, 5> kModes{
    "native", "quality", "balanced", "performance", "ultra_performance"};
inline int InputScale(int target, std::string_view mode) {
  const float ratio = mode == "quality" ? 1.5f : mode == "balanced" ? 1.7f :
      mode == "performance" ? 2.f : mode == "ultra_performance" ? 3.f : 1.f;
  int scale = std::clamp(target, 1, 6);
  while (scale > 1 && float(target) / float(scale - 1) <= ratio * 1.1f) --scale;
  return scale;
}
using Choices = std::vector<std::pair<std::string, std::string>>;
inline Choices RenderChoices(int target, std::string_view saved) {
  Choices result;
  int previous = 0;
  for (const char* mode : kModes) {
    const int scale = InputScale(target, mode);
    if (scale != previous) result.emplace_back(mode, std::to_string(scale * 720) + "p");
    if (saved == mode) result.back().first = mode;
    previous = scale;
  }
  return result;
}

struct Status {
  std::string draw, output, effect, reason, selected;
  bool measured = false, matches = false, reduced = false, awaiting_scene = false;
};
Status ReadStatus();
std::string Summary(bool in_game, const Status& info);
bool HasDetailSlider(const std::string& effect);
void ChangePreset(const std::string& value);
const char* PresetName(int index);
const char* PresetHelp(int index);
}  // namespace dbz3::image
