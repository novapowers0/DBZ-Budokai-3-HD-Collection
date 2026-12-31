#include "../src/launcher/boot_region.h"
#include <iostream>

using namespace dbz3::settings;
using S = XexStatus;
using C = LaunchChange;
static_assert(CheckLaunchRegion(S::kUs, S::kUs, S::kUs, false) == C::kReady);
static_assert(CheckLaunchRegion(S::kEu, S::kEu, S::kEu, false) == C::kReady);
static_assert(CheckLaunchRegion(S::kUs, S::kEu, S::kEu, false) == C::kRestart);
static_assert(CheckLaunchRegion(S::kEu, S::kUs, S::kUs, false) == C::kRestart);
static_assert(CheckLaunchRegion(S::kEu, S::kUs, S::kEu, false) == C::kMissingRegion);
static_assert(CheckLaunchRegion(S::kUs, S::kEu, S::kMissing, false) == C::kMissingRegion);
static_assert(CheckLaunchRegion(S::kUs, S::kUs, S::kUs, true) == C::kRestart);
static_assert(CheckLaunchRegion(S::kEu, S::kMissing, S::kMissing, false) == C::kReady);

int main() {
  const std::filesystem::path root("game");
  int calls = 0;
  auto files = [&](const std::filesystem::path& path) {
    ++calls;
    if (path == root / "yae3_xenon_eu.xex") return S::kEu;
    if (path == root / "yae3_xenon.xex") return S::kUs;
    return S::kMissing;
  };
  if (!RegionalSibling(root, S::kUs, S::kUs, files).xex.empty() || calls) return 1;
  if (!RegionalSibling({}, S::kEu, S::kMissing, files).xex.empty() || calls) return 2;
  const auto eu = RegionalSibling(root, S::kEu, S::kUs, files);
  if (eu.xex != root / "yae3_xenon_eu.xex" || eu.data_root != root || eu.status != S::kEu) return 3;
  const auto us = RegionalSibling(root, S::kUs, S::kEu, files);
  if (us.xex != root / "yae3_xenon.xex" || us.status != S::kUs) return 4;
  if (RegionalSibling(root, S::kEu, S::kMissing, files).xex != eu.xex) return 5;
  auto wrong = [](const auto&) { return S::kUs; };
  if (!RegionalSibling(root, S::kEu, S::kUs, wrong).xex.empty()) return 6;
  auto renamed = [&](const auto& file) { return file == us.xex ? S::kEu : S::kHdMenu; };
  if (RegionalSibling(root, S::kEu, S::kMissing, renamed).xex != us.xex) return 7;
  std::cout << "Regional boot selection OK\n";
}
