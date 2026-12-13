#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace hudmask {

// Join touching horizontal spans before the screen-plane mask is expanded.
// Individual glyphs and small markers must be classified at their original size.
inline void excludeTextAndMarkers(std::vector<float> &mask, int width, int height) {
  struct Span { int left, right, row, parent; };
  struct Bounds { int left, right, top, bottom, pixels, longestRun; };
  std::vector<Span> spans;
  auto root = [&](int i) {
    while (spans[i].parent != i) {
      spans[i].parent = spans[spans[i].parent].parent;
      i = spans[i].parent;
    }
    return i;
  };
  int previous = 0;
  for (int y = 0; y < height; ++y) {
    const int first = int(spans.size());
    int above = previous;
    for (int x = 0; x < width;) {
      const auto offset = std::size_t(y) * width;
      if (!mask[offset + x]) { ++x; continue; }
      const int left = x++;
      while (x < width && mask[offset + x]) ++x;
      const int index = int(spans.size());
      spans.push_back({left, x - 1, y, index});
      while (above < first && spans[above].right < left - 1) ++above;
      for (int j = above; j < first && spans[j].left <= x; ++j)
        spans[root(j)].parent = root(index);
    }
    previous = first;
  }
  std::vector<Bounds> bounds(spans.size(), {width, 0, height, 0, 0, 0});
  for (int i = 0; i < int(spans.size()); ++i) {
    auto &s = spans[i];
    s.parent = root(i);
    auto &b = bounds[s.parent];
    b.left = std::min(b.left, s.left);
    b.right = std::max(b.right, s.right);
    b.top = std::min(b.top, s.row);
    b.bottom = std::max(b.bottom, s.row);
    const int run = s.right - s.left + 1;
    b.pixels += run;
    b.longestRun = std::max(b.longestRun, run);
  }
  for (const auto &s : spans) {
    const auto &b = bounds[s.parent];
    const int w = b.right - b.left + 1, h = b.bottom - b.top + 1;
    const bool small = w <= std::max(3, width / 25) && h <= std::max(3, height / 20);
    const bool lettering = h <= std::max(3, height / 10) &&
        b.pixels < 0.80 * w * h && b.longestRun < 0.85 * w;
    if (small || lettering) {
      auto row = mask.begin() + std::size_t(s.row) * width;
      std::fill(row + s.left, row + s.right + 1, 0.0f);
    }
  }
}

}  // namespace hudmask
