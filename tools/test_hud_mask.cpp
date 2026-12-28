// CPU regression test for the game's HUD alpha mask. No monitor or game required.
#include "hud_mask.h"
#include <cstdio>
#include <cstdlib>

static void require(bool cond, const char *what) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    std::exit(1);
  }
}

static void checkMask(int width, int height, bool mirror) {
  const int scale = height / 540;
  auto index = [&](int x, int y) {
    return std::size_t(y) * width + (mirror ? width - 1 - x : x);
  };
  for (int change : {-1, 0, 1}) {
    std::vector<float> mask(std::size_t(width) * height, 0.0f);
    auto box = [&](int x, int y, int w, int h) {
      for (int row = y; row < y + h; ++row)
        for (int col = x; col < x + w; ++col) mask[index(col, row)] = 1.0f;
    };
    // A corner indicator with a thin stem. Its two counters are separate strokes.
    int x = width - 120 * scale, y = height - 51 * scale;
    box(x, y, 69 * scale + change, 6 * scale);
    box(x + 26 * scale, y + 5 * scale, 14 * scale, 18 * scale);
    for (int k : {74, 88}) box(x + k * scale, y, 9 * scale, 16 * scale);
    box(x + 74 * scale, y - 20 * scale, 6 * scale, 10 * scale);
    box(x - 105 * scale, y, 8 * scale, 16 * scale);
    // Independent markers, lettering and a large control.
    box(width / 2, height / 2, 9 * scale, 8 * scale);
    box(width / 2, height / 2 + 15 * scale, 13 * scale, 5 * scale);
    box(12 * scale, 18 * scale, 34 * scale, 22 * scale);
    box(25 * scale, height / 2, 105 * scale, 62 * scale);
    const auto original = mask;
    hudmask::excludeTextAndMarkers(mask, width, height);
    require(mask[index(x, y)] && mask[index(x + 74 * scale, y)] && mask[index(x + 88 * scale, y)], "corner group split");
    require(!mask[index(x + 74 * scale, y - 20 * scale)] && !mask[index(x - 105 * scale, y)], "unrelated indicators attached");
    require(!mask[index(width / 2, height / 2)] && !mask[index(width / 2, height / 2 + 15 * scale)], "world marker attached");
    require(!mask[index(12 * scale, 18 * scale)], "isolated small marker attached");
    require(mask[index(25 * scale, height / 2)], "large control dropped");
    for (std::size_t i = 0; i < mask.size(); ++i) require(mask[i] <= original[i], "new foreground outside original mask");
  }
}
int main() {
  for (bool flip : {false, true}) {
    checkMask(960, 540, flip);
    checkMask(1920, 1080, flip);
    checkMask(1280, 540, flip);
  }
  std::puts("HUD mask: 18 corner, aspect and silhouette cases passed.");
}
