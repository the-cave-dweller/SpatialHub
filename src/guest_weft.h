// VirtualHub supplies a normalized stem, never a host process or a path.
// Use one key for the pill and the renderer, including on the first frame.
#pragma once

#include "guest_window.h"
#include "provider_depth.h"
#include "weft_profile.h"

namespace guestwin {
inline std::string weftKey(const std::string &stem, const std::string &steam,
                           const std::map<std::string, weftprofile::Game> &profiles) {
  // The slash keeps viewer-only choices distinct from real executable names.
  // Older whole-screen leases do not identify a title.
  const std::string fallback = "VirtualHub / " + (!steam.empty() ? "Steam " + steam : stem.empty() ? "Screen" : stem);
  if (stem.empty() || profiles.count(fallback)) return fallback;
  std::string match;
  for (const auto &[exe, profile] : profiles) {
    if (exe.size() <= 4 || lower(exe.substr(exe.size() - 4)) != ".exe" ||
        providerdepth::slug(exe.substr(0, exe.size() - 4)) != stem) continue;
    // Never overwrite another generator or guess between ambiguous names.
    if (!match.empty() || !profile.selected) return fallback;
    match = exe;
  }
  return match.empty() ? fallback : match;
}
}  // namespace guestwin
