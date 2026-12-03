#pragma once

#include <algorithm>
#include <cstdlib>
#include <string>

namespace media_volume {

inline constexpr int initial = 50;

inline int parse(const std::string &text) {
  char *end = nullptr;
  const long value = std::strtol(text.c_str(), &end, 10);
  if (end == text.c_str() || *end) return initial;
  return static_cast<int>(std::clamp(value, 0L, 100L));
}

}  // namespace media_volume
