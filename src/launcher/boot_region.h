// Region selection for a folder containing more than one Xbox 360 release.
#pragma once
#include "settings.h"

namespace dbz3::settings {
enum class LaunchChange { kReady, kRestart, kMissingRegion };

// Prefer a matching neighbouring executable only when the corresponding data
// is present. The filename is a hint, never a substitute for classification.
template <class Classify>
GameExecutable RegionalSibling(const std::filesystem::path& root, XexStatus wanted,
                               XexStatus canonical, Classify classify) {
  if (root.empty() || canonical == wanted ||
      (wanted != XexStatus::kUs && wanted != XexStatus::kEu)) return {};
  const char* names[] = {"yae3_xenon.xex", "yae3_xenon_eu.xex"};
  const int first = wanted == XexStatus::kEu ? 1 : 0;
  for (int i : {first, 1 - first}) {
    auto file = root / names[i];
    if (classify(file) == wanted) return {file, root, wanted, names[i]};
  }
  return {};
}

// The translated code table belongs to the image loaded at Setup. Changing
// the mounted folder cannot change the table of a running process.
constexpr LaunchChange CheckLaunchRegion(XexStatus loaded, XexStatus requested,
                                         XexStatus available, bool disc_changed) {
  if (disc_changed) return LaunchChange::kRestart;
  if (requested != XexStatus::kUs && requested != XexStatus::kEu)
    return LaunchChange::kReady;
  if (available != requested) return LaunchChange::kMissingRegion;
  return loaded == requested ? LaunchChange::kReady : LaunchChange::kRestart;
}

#if defined(DBZ3_DUAL_REGION)
void RememberBootImage(XexStatus status);
LaunchChange CheckLaunchSource(const std::filesystem::path& root);
#endif
}  // namespace dbz3::settings
