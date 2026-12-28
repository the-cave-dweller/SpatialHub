#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace hudmask {

// Join touching horizontal spans before the screen-plane mask is expanded.
// Individual glyphs and small markers must be classified at their original size.
inline void excludeTextAndMarkers(std::vector<float> &mask, int width, int height) {
  struct Span { int left, right, row, parent; };
  struct Bounds { int left, right, top, bottom, pixels, longestRun; bool grouped = false; };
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
  // An icon and its adjacent digits can be separate alpha components. Filtering
  // one but not the other puts them at different depths as the head moves.
  // Only use substantial shapes in a corner as anchors. Do not grow the group
  // recursively through a line of text or into a world-space marker.
  struct Cluster { int left, right, top, bottom; };
  std::vector<Cluster> anchors;
  for (const auto &b : bounds) {
    if (!b.pixels || (b.left < width * 2 / 3 && b.right > width / 3) ||
        (b.top < height * 3 / 4 && b.bottom > height / 4)) continue;
    const int w = b.right - b.left + 1, h = b.bottom - b.top + 1;
    if (w <= std::max(3, width / 25) && h <= std::max(3, height / 20)) continue;
    if (w < std::max(8, width / 28) || h < std::max(4, height / 44) ||
        w > width / 5 || h > height / 6 || b.longestRun * 2 < w ||
        b.pixels * 6 < w * h) continue;
    const int reach = std::min(width / 16, 2 * h);
    anchors.push_back({b.left - reach, b.right + reach, b.top, b.bottom});
    if (anchors.size() == 32) break;
  }
  for (auto &b : bounds) {
    if (!b.pixels) continue;
    const int middle = (b.top + b.bottom) / 2;
    for (const auto &a : anchors) {
      if (middle >= a.top && middle <= a.bottom && b.left >= a.left && b.right <= a.right) {
        b.grouped = true;
        break;
      }
    }
  }
  for (const auto &s : spans) {
    const auto &b = bounds[s.parent];
    if (b.grouped) continue;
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
