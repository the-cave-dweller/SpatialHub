#pragma once

#include "neural_plugin_ctl.h"

namespace neuralfovea {

// The panel presents these in this order. Profiles store words, independent of their position.
enum Follow { Depth, Middle, Head };
inline Follow parseFollow(const std::string &word) {
  if (word == "depth") return Depth;
  if (word == "head") return Head;
  return word == "middle" ? Middle : Depth;
}
inline const char *followWord(int f) { return f == Head ? "head" : f == Middle ? "middle" : "depth"; }

inline bool ultrawide(double aspect) { return aspect > 2.1; }

inline neuralown::Lines screenDefaults(int follow) {
  if (follow < 0) return {{"foveated", "1"}, {"foveated_follow", "depth"}, {"foveated_faces", "1"}, {"pass1_coverage", "area"}};
  return {{"foveated", "1"}, {"foveated_follow", followWord(follow)}, {"foveated_scale", "1.25"}};
}

// Resolve one section before applying a more specific one. The prototype wrote
// near=1 alongside the previous follow choice. Its key order was not significant.
inline int sectionFollow(const neuralown::Lines &lines, int inherited) {
  int follow = inherited;
  int near = -1;
  for (const auto &[key, value] : lines) {
    if (key == "foveated_follow") follow = parseFollow(value);
    else if (key == "foveated_near") near = value == "1" ? 1 : 0;
  }
  if (near == 1) return Depth;
  return near == 0 && follow < 0 ? Depth : follow;
}

}  // namespace neuralfovea
