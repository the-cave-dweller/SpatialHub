/* test_covered_depth.cpp — checks covered_depth.h without a game, and measures it on stored frames.
   g++ -std=c++17 -O2 -Isrc tools/test_covered_depth.cpp -o /tmp/covered_depth && /tmp/covered_depth
   /tmp/covered_depth MAP.pgm GUIDE.ppm [OUT.pgm]   (a stored map, 255 = near, and the same frame's colour, same side) */
#include "covered_depth.h"

#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>

static int failures = 0;
static void check(bool ok, const char *what) {
  if (!ok) ++failures;
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static bool readNetpbm(const char *path, int channels, std::vector<uint8_t> &out, int &w, int &h) {
  FILE *f = std::fopen(path, "rb");
  if (!f) return false;
  char magic[3] = {};
  int maxv = 0;
  const bool ok = std::fscanf(f, "%2s %d %d %d", magic, &w, &h, &maxv) == 4 && maxv == 255 &&
                  std::strcmp(magic, channels == 1 ? "P5" : "P6") == 0;
  std::fgetc(f);
  out.resize((size_t)w * h * channels);
  const bool full = ok && std::fread(out.data(), 1, out.size(), f) == out.size();
  std::fclose(f);
  return full;
}

/* a floor that rises toward the bottom, a near box on it, and a card over part of the picture */
struct Scene {
  int side = 256;
  std::vector<uint8_t> map, guide;
};
static Scene scene(bool boxSeen, bool cardOverBox) {
  Scene s;
  const int n = s.side;
  s.map.resize((size_t)n * n);
  s.guide.resize((size_t)n * n * 4);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      const size_t i = (size_t)y * n + x;
      const bool box = x >= 100 && x < 150 && y >= 120 && y < 200;
      const bool card = cardOverBox && x >= 60 && x < 200 && y >= 80 && y < 220;
      s.map[i] = (uint8_t)(40 + y * 120 / n + (box ? 80 : 0));
      /* the floor's colour is a soft gradient; the box is red if seen; the card is a parchment with fine grain */
      uint8_t r = (uint8_t)(150 + y / 8), g = (uint8_t)(110 + y / 10), b = 90;
      if (box && boxSeen && !card) r = 220, g = 40, b = 40;
      if (card) r = (uint8_t)(90 + ((x * 7 + y * 13) % 9)), g = 70, b = 50;
      if (card && (y == 200 || y == 201) && x > 150 && x < 190) r = g = b = 230;   /* a button prompt on the card */
      uint8_t *o = &s.guide[i * 4];
      o[0] = r, o[1] = g, o[2] = b, o[3] = 255;
    }
  return s;
}

/* for measuring: COVERED_EDGE, COVERED_SUPPORTED, COVERED_HIDDEN, COVERED_PARTLY, COVERED_REACH override the defaults */
static covered_depth::Settings settingsFromEnvironment() {
  covered_depth::Settings s;
  if (const char *e = std::getenv("COVERED_EDGE")) s.colourEdge = std::atoi(e);
  if (const char *e = std::getenv("COVERED_SUPPORTED")) s.supported = (float)std::atof(e);
  if (const char *e = std::getenv("COVERED_HIDDEN")) s.hidden = (float)std::atof(e);
  if (const char *e = std::getenv("COVERED_PARTLY")) s.partly = (float)std::atof(e);
  if (const char *e = std::getenv("COVERED_REACH")) s.reach = std::atoi(e);
  return s;
}

// Compare both vertical passes with an independent clipped window,
// including windows crossing the last full block into a shorter one.
static bool windows() {
  std::mt19937 random(918);
  for (int h = 1; h <= 85; ++h) {
    const int w = int(random() % 65) + 1;
    std::vector<uint8_t> input(size_t(h)*w), prefix(input.size()), suffix(input.size());
    for (auto &v : input) v = uint8_t(random());
    for (int r : {1, 2, 4, 9, h/3, h, h+1}) {
      auto lo = input, hi = input;
      covered_depth::detail::vertical<true>(lo, prefix, suffix, w, h, r);
      covered_depth::detail::vertical<false>(hi, prefix, suffix, w, h, r);
      for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
          uint8_t low = 255, high = 0;
          for (int k = std::max(0, y-r); k <= std::min(h-1, y+r); ++k) {
            low = std::min(low, input[size_t(k)*w+x]);
            high = std::max(high, input[size_t(k)*w+x]);
          }
          if (lo[size_t(y)*w+x] != low || hi[size_t(y)*w+x] != high) return false;
        }
      }
    }
  }
  return true;
}

int main(int argc, char **argv) {
  if (argc >= 3) {
    std::vector<uint8_t> map, rgb, guide;
    int w = 0, h = 0, gw = 0, gh = 0;
    if (!readNetpbm(argv[1], 1, map, w, h) || !readNetpbm(argv[2], 3, rgb, gw, gh) || w != h || gw != w || gh != h) {
      std::fprintf(stderr, "could not read %s and %s as square PGM and PPM of the same side\n", argv[1], argv[2]);
      return 2;
    }
    guide.resize((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++)
      for (int k = 0; k < 3; k++) guide[i * 4 + k] = rgb[i * 3 + k];
    std::vector<uint8_t> mask;
    std::vector<covered_depth::Blob> blobs;
    /* the time of a call, the best of ten (the first one also starts the threads) */
    const std::vector<uint8_t> original = map;
    double ms = 1e9;
    covered_depth::Result r;
    for (int k = 0; k < 10; k++) {
      map = original;
      blobs.clear();
      const auto t0 = std::chrono::steady_clock::now();
      r = covered_depth::flattenHidden(map, w, guide.data(), 4, settingsFromEnvironment(), nullptr, &mask, &blobs);
      ms = std::min(ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    std::printf("%s: %d blobs judged, %d hidden, %.1f %% of the map changed, lowest support %.2f, %.1f ms\n", argv[1],
                r.blobs, r.hidden, r.share * 100.0f, r.worstSupport, ms);
    for (const auto &b : blobs)
      std::printf("  blob %3d,%3d..%3d,%3d  %6d cells  %5d steps  support %.2f%s\n", b.x0, b.y0, b.x1, b.y1, b.area, b.steps,
                  b.support, b.hidden ? "  HIDDEN" : "");
    if (argc >= 4) {
      FILE *f = std::fopen(argv[3], "wb");
      if (f) {
        std::fprintf(f, "P5\n%d %d\n255\n", w, h);
        std::fwrite(map.data(), 1, map.size(), f);
        std::fclose(f);
      }
    }
    return 0;
  }
  check(windows(), "both extrema agree with clipped reference windows");
  {
    covered_depth::Memory memory;
    Scene s = scene(false, true);
    covered_depth::flattenHidden(s.map, s.side, s.guide.data(), 4, {}, &memory);
    const bool started = *std::max_element(memory.weight.begin(), memory.weight.end()) > 0.0f;
    std::fill(s.map.begin(), s.map.end(), 50);
    covered_depth::flattenHidden(s.map, s.side, s.guide.data(), 4, {}, &memory);
    check(started && *std::max_element(memory.weight.begin(), memory.weight.end()) == 0.0f,
          "a flat frame still decays the last card");
  }
  {
    Scene s = scene(true, false);
    const std::vector<uint8_t> before = s.map;
    const auto r = covered_depth::flattenHidden(s.map, s.side, s.guide.data(), 4);
    check(r.blobs == 1 && r.hidden == 0 && s.map == before, "a box the picture shows keeps its depth");
  }
  {
    Scene s = scene(false, true);
    const auto r = covered_depth::flattenHidden(s.map, s.side, s.guide.data(), 4);
    const int n = s.side;
    int worst = 0;
    for (int y = 120; y < 200; y++)
      for (int x = 100; x < 150; x++) {
        const int floor = 40 + y * 120 / n;
        worst = std::max(worst, std::abs((int)s.map[(size_t)y * n + x] - floor));
      }
    std::printf("      hidden box: %d hidden, worst %d levels off the floor\n", r.hidden, worst);
    check(r.hidden == 1 && worst <= 3, "a box under a card goes back to the floor around it");
  }
  {
    Scene s = scene(true, false);
    const int n = s.side;
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++) s.map[(size_t)y * n + x] = (uint8_t)(40 + y * 120 / n);
    const std::vector<uint8_t> before = s.map;
    const auto r = covered_depth::flattenHidden(s.map, s.side, s.guide.data(), 4);
    check(r.blobs == 0 && s.map == before, "a sloped floor alone is left as it is");
  }
  {
    /* with a memory, a box hidden for one map (a depth paired with the wrong picture) hardly moves, and a card that stays
       takes it all the way within a few maps */
    covered_depth::Memory memory;
    Scene hidden = scene(false, true), seen = scene(true, false);
    const auto boxAt = [](const Scene &s) { return (int)s.map[(size_t)160 * s.side + 125]; };
    Scene once = hidden;
    covered_depth::flattenHidden(once.map, once.side, once.guide.data(), 4, {}, &memory);
    const int afterOne = boxAt(once), floorThere = 40 + 160 * 120 / 256, boxThere = floorThere + 80;
    Scene back = seen;
    covered_depth::flattenHidden(back.map, back.side, back.guide.data(), 4, {}, &memory);
    std::printf("      one wrong map: box at %d (box %d, floor %d), the next good one at %d\n", afterOne, boxThere, floorThere,
                boxAt(back));
    check(boxThere - afterOne <= 80 * 0.2 && boxAt(back) == boxThere, "one hidden map hardly moves a box, and it comes back");
    memory = {};
    int maps = 0;
    for (; maps < 20; maps++) {
      Scene s = hidden;
      covered_depth::flattenHidden(s.map, s.side, s.guide.data(), 4, {}, &memory);
      if (boxAt(s) <= floorThere + 1) break;
    }
    std::printf("      a card that stays: the box is on the floor after %d maps\n", maps + 1);
    check(maps + 1 <= 8, "a card that stays flattens the box within a few maps");
  }
  {
    std::vector<uint8_t> map(64 * 64, 100);
    const auto r = covered_depth::flattenHidden(map, 64, nullptr, 4);
    check(r.blobs == 0, "without a picture nothing is judged");
  }
  std::printf(failures ? "%d failures\n" : "all good\n", failures);
  return failures ? 1 : 0;
}
