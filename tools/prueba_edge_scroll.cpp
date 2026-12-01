/* prueba_edge_scroll.cpp — Juegos' scrolling by the mouse's nearness to the edge (src/edge_scroll.h)

     g++ -std=c++17 -O2 -Isrc tools/prueba_edge_scroll.cpp -o /tmp/prueba_edge_scroll && /tmp/prueba_edge_scroll */
#include "edge_scroll.h"

#include <cmath>
#include <cstdio>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  const float h = 700.0f, most = 900.0f;
  check(edge::speed(350, h, 300, most) == 0.0f && edge::speed(200, h, 300, most) == 0.0f && edge::speed(500, h, 300, most) == 0.0f, "in the middle it is still");
  check(edge::speed(0, h, 300, most) == -edge::kFastest && edge::speed(h, h, 300, most) == edge::kFastest, "at the edges, the fastest");
  bool faster = true, even = true;
  float last = 0.0f;
  for (float y = 0.5f * h; y <= h; y += 1.0f) {
    const float v = edge::speed(y, h, 300, most);
    faster = faster && v >= last, even = even && std::fabs(v + edge::speed(h - y, h, 300, most)) < 0.01f, last = v;
  }
  check(faster && even, "the nearer the faster, and the same up as down");
  check(edge::speed(0, h, 0, most) == 0.0f && edge::speed(h, h, most, most) == 0.0f, "at the end of the list it stops");
  check(edge::speed(h, h, 0, 0) == 0.0f && edge::speed(-1, h, 300, most) == 0.0f && edge::speed(h + 1, h, 300, most) == 0.0f && edge::speed(0, 0, 0, most) == 0.0f, "without more list, or with the mouse outside, nothing");
  check(edge::speed(80, h, 300, most) < 0.0f && edge::speed(80, h, 300, most, true) == 0.0f && edge::speed(0, h, 300, most, true) == -edge::kFastest && edge::speed(20, h, 300, most, true) < 0.0f,
        "in the other tabs, only close to the edge");
  check(edge::wait(true) > 0.0 && edge::wait(true) < 0.2 && edge::wait(false) > edge::wait(true), "it waits a moment, and in Juegos a very short one");
  float at = 0.0f;
  int frames = 0;
  for (; at < most && frames < 600; frames++) at = std::min(most, at + edge::speed(h - 20.0f, h, at, most) / 60.0f);
  char t[120];
  std::snprintf(t, sizeof t, "20 points from the bottom, %.0f points of list in %.1f s", most, frames / 60.0);
  check(frames > 30 && frames < 180, t);
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
