/* prueba_desk3d.cpp — Full 3D mode (src/desk3d.h), without windows or card: where each window goes, how it travels and the map of depth.
   g++ -std=c++17 -O1 -Isrc tools/prueba_desk3d.cpp -o /tmp/desk3d && /tmp/desk3d   */
#include "desk3d.h"

#include <cstdio>

static int failures = 0;
#define CHECK(c, what)                                         \
  do {                                                         \
    const bool ok_ = (c);                                      \
    if (!ok_) ++failures;                                      \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what);    \
  } while (0)

using namespace desk3d;

int main() {
  const std::vector<Window> three = {{"a", 0, 0, 800, 600, false, false}, {"b", 400, 200, 800, 600, false, false}, {"c", 900, 100, 600, 500, true, false}};
  auto p = places(three);
  CHECK(p["c"] == kPlane && p["b"] == kFirstBehind && p["a"] < p["b"] && p["a"] > kWallpaper, "the focused one on the plane, the others behind in their order, the wallpaper last");
  std::vector<Window> other = three;
  other[0].active = true, other[2].active = false;
  p = places(other);
  CHECK(p["a"] == kPlane && p["c"] == kFirstBehind && p["b"] < p["c"], "the focus rules over the stacking: the raised one without it goes behind");
  std::vector<Window> none = three;
  none[2].active = false;
  CHECK(places(none)["c"] == kPlane, "with nothing focused, the top one stays on the plane");
  std::vector<Window> over = three;
  over.push_back({"tip", 0, 0, 100, 50, false, true});
  p = places(over);
  CHECK(p["tip"] == kPlane && p["c"] == kPlane && p["b"] == kFirstBehind, "what is always on top stays on the plane and pushes nobody");
  CHECK(places({}).empty(), "an empty desktop");
  bool falls = true;
  for (int k = 1; k < 30; k++) falls = falls && behind(k + 1) < behind(k) && behind(k) > kLast - 1e-9;
  CHECK(falls && behind(1) == kFirstBehind && behind(0) == kPlane, "thirty windows: each one behind the one before, all in front of the wallpaper");

  Depths d;
  d.step(places(three), 10.0);
  CHECK(std::fabs(d.now["c"] - kPlane) < 1e-9 && std::fabs(d.now["b"] - kFirstBehind) < 1e-9, "they arrive at their places");
  const auto to = places(other);
  double last = d.now["a"], most = 0.0, time = 0.0;
  bool moving = true, back = false;
  while (moving && time < 3.0) {
    moving = d.step(to, 1.0 / 165.0);
    time += 1.0 / 165.0;
    back = back || d.now["a"] < last - 1e-12, most = std::max(most, d.now["a"] - last), last = d.now["a"];
  }
  char t[160];
  std::snprintf(t, sizeof t, "a change of focus travels: %.2f s, %.3f at most in a frame at 165 Hz, without going back", time, most);
  CHECK(!moving && !back && time > 0.15 && time < 0.8 && most < 0.12 && d.now["a"] == kPlane, t);
  auto more = to;
  more["new"] = kPlane;
  d.step(more, 0.0);
  CHECK(d.now["new"] > 0.8 && d.now["new"] < kPlane, "a new one comes from just behind its place");
  more.erase("new"), more.erase("b");
  d.step(more, 0.01);
  CHECK(!d.now.count("new") && !d.now.count("b"), "those that were closed are forgotten");

  Depths at;
  at.step(places(three), 10.0);
  std::vector<uint8_t> m;
  paint(three, at, 0, 0, 1920, 1080, 192, 108, m);
  auto px = [&](int x, int y) { return (int)m[(size_t)(y / 10) * 192 + (size_t)(x / 10)]; };
  CHECK(m.size() == 192u * 108u && px(1000, 300) == 255 && px(700, 400) == (int)std::lround(255 * kFirstBehind) && px(100, 100) == (int)std::lround(255 * behind(2)) && px(1800, 1000) == 0,
        "the map: each one's depth where it is seen, the top one over the others, the wallpaper around");
  paint(three, at, 1920, 0, 1920, 1080, 192, 108, m);
  CHECK(std::all_of(m.begin(), m.end(), [](uint8_t v) { return v == 0; }), "those of another screen are not in this one's");
  const std::vector<Window> out = {{"x", -500, -300, 900, 600, true, false}};
  Depths o;
  o.step(places(out), 10.0);
  paint(out, o, 0, 0, 1920, 1080, 192, 108, m);
  CHECK(px(100, 100) == 255 && px(600, 100) == 0 && px(100, 400) == 0, "one that leaves the screen is cut");
  paint(out, o, 0, 0, 0, 0, 0, 0, m);
  CHECK(m.empty(), "without a screen, nothing");
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
