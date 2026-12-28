#pragma once

#include <algorithm>
#include <cmath>
#include <string>

namespace weftneural {
// Row zero reserves 0 and 1 for generation power. Opening the options
// changes only the menu, never the stored profile.
constexpr int toggle = 2, expand = 3, first = 4, last = 6;
constexpr int targets[] = {720, 1080, 1440};

struct Profile {
  bool automatic = true;
  int target = 1080;

  bool operator!=(const Profile &other) const {
    return automatic != other.automatic || target != other.target;
  }
  bool select(int code) {
    if (code == toggle) automatic = !automatic;
    else if (automatic && code >= first && code <= last) target = targets[code - first];
    else return false;
    return true;
  }
  // A legacy entry keeps its spelling and gets the recommended target.
  bool read(const std::string &word) {
    if (word == "neural-manual") automatic = false;
    else if (word == "neural-720") target = 720;
    else if (word == "neural-1440") target = 1440;
    else if (word == "neural-1080") target = 1080;
    else return false;
    return true;
  }
  std::string token() const {
    std::string out = automatic ? "" : " neural-manual";
    if (target == 720 || target == 1440) out += " neural-" + std::to_string(target);
    return out;
  }
};

// Keep roughly one Full HD image worth of pixels at the source aspect ratio.
// The plugin accepts a linear scale from 1/4 to 1. Zero keeps the saved look.
inline float modelScale(int width, int height, int target = 1080) {
  if (width <= 0 || height <= 0) return 0.f;
  const double pixels = static_cast<double>(width) * height;
  const double rows = target == 720 || target == 1440 ? target : 1080;
  return static_cast<float>(std::clamp(std::sqrt((rows * rows * 16.0 / 9.0) / pixels), 0.25, 1.0));
}

// A handoff can combine global, monitor and game overrides. Apply one value
// to the normalized plugin input, leaving the saved profiles untouched.
inline bool applyModelScale(std::string &lines, float scale) {
  if (!(scale >= 0.25f && scale <= 1.f)) return false;
  constexpr char key[] = "model_resolution = ";
  for (size_t pos = 0; pos < lines.size();) {
    const size_t end = lines.find('\n', pos);
    const size_t next = end == std::string::npos ? lines.size() : end + 1;
    if (lines.compare(pos, sizeof(key) - 1, key) == 0) lines.erase(pos, next - pos);
    else pos = next;
  }
  if (!lines.empty() && lines.back() != '\n') lines += '\n';
  lines += key + std::to_string(scale) + "\n";
  return true;
}
}  // namespace weftneural
