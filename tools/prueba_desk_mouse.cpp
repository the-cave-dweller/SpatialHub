/* prueba_desk_mouse.cpp — the controller as the desktop's mouse (src/desk_mouse.h), alone: the dead zone, slow near the middle and quick at
   the edge, the fractions kept, and the triggers' scroll.

     g++ -std=c++17 -O1 -Isrc tools/prueba_desk_mouse.cpp -o /tmp/prueba_desk_mouse && /tmp/prueba_desk_mouse */
#include "desk_mouse.h"

#include <cstdio>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

static void run(float rx, float ry, float lt, float rt, double secs, int *x, int *y, int *w, float sx = 0.0f, float sy = 0.0f, int *h = nullptr) {
  deskmouse::Driver d;
  *x = *y = *w = 0;
  if (h) *h = 0;
  for (double t = 0.0; t < secs - 1e-9; t += 0.004) {
    int dx, dy, dw, dh;
    d.step(rx, ry, sx, sy, lt, rt, 0.004, &dx, &dy, &dw, &dh);
    *x += dx, *y += dy, *w += dw;
    if (h) *h += dh;
  }
}

int main() {
  check(!deskmouse::otherInput(false, 1.2, 1.0), "elapsed time alone does not hand off the controller pointer");
  check(!deskmouse::otherInput(true, 1.02, 1.0), "KWin activity from a recent virtual mouse event keeps the controller pointer");
  check(deskmouse::otherInput(true, 1.06, 1.0), "a distinct seat activity hands the pointer back without a long idle period");
  int x, y, w;
  run(0.10f, 0.0f, 0.0f, 0.0f, 1.0, &x, &y, &w);
  check(x == 0 && y == 0, "stick at 10 %: still (dead zone)");
  run(0.15f, 0.0f, 0.0f, 0.0f, 1.0, &x, &y, &w);
  std::printf("     just past the dead zone: %d points in a second\n", x);
  check(x > 20 && x < 80, "just past it: slow, but it moves (the fractions are kept)");
  run(1.0f, 0.0f, 0.0f, 0.0f, 1.0, &x, &y, &w);
  std::printf("     full right: %d points in a second\n", x);
  check(x > 1300 && x < 1500 && y == 0, "full right: ~1400 points a second, and only to the right");
  run(0.0f, -1.0f, 0.0f, 0.0f, 0.5, &x, &y, &w);
  check(y < -600 && x == 0, "full up: y goes down (up the screen)");
  run(0.0f, 0.0f, 0.0f, 1.0f, 1.0, &x, &y, &w);
  std::printf("     right trigger pulled: %d 120ths in a second\n", w);
  check(w < -1600 && w > -1800, "right trigger all the way: ~14 notches a second down");
  run(0.0f, 0.0f, 0.4f, 0.0f, 1.0, &x, &y, &w);
  check(w > 0 && w < 300, "left trigger a little: slowly up");
  run(0.0f, 0.0f, 0.05f, 0.05f, 1.0, &x, &y, &w);
  check(w == 0, "triggers at rest: no scroll");
  /* (2.0) the right stick scrolls: up is up, sideways is sideways, and at rest nothing */
  int h = 0;
  run(0.0f, 0.0f, 0.0f, 0.0f, 1.0, &x, &y, &w, 0.0f, -1.0f, &h);
  std::printf("     right stick up: %d 120ths in a second\n", w);
  check(w > 1800 && w < 2000 && h == 0 && x == 0 && y == 0, "right stick up: ~16 notches a second up, and the pointer still");
  run(0.0f, 0.0f, 0.0f, 0.0f, 1.0, &x, &y, &w, 1.0f, 0.0f, &h);
  check(h > 1800 && h < 2000 && w == 0, "right stick to the right: ~16 notches a second to the right");
  run(0.0f, 0.0f, 0.0f, 0.0f, 1.0, &x, &y, &w, 0.10f, 0.10f, &h);
  check(w == 0 && h == 0, "right stick at 10 %: no scroll (dead zone)");
  deskmouse::MediaTriggers media;
  check(!media.step(0.0f, 1.0f, 0.0, true), "held trigger does not carry over from a menu");
  media.step(0.0f, 0.0f, 0.1, true);
  check(media.step(0.0f, 0.8f, 0.2, true) == 1, "right trigger seeks forward immediately");
  check(!media.step(0.0f, 0.6f, 0.5, true), "held trigger waits before repeating");
  check(media.step(0.0f, 0.6f, 0.7, true) == 1, "seek repeats even with a slight drop in trigger pressure");
  check(!media.step(1.0f, 1.0f, 0.8, true), "pulling both triggers stops seeking");
  check(!media.step(1.0f, 0.0f, 0.9, true), "release both triggers before restarting");
  media.step(0.0f, 0.0f, 1.0, false);
  check(media.step(1.0f, 0.0f, 1.1, false) == -1, "left trigger goes to the previous track");
  check(!media.step(1.0f, 0.0f, 2.0, false), "track skips do not repeat while held");
  std::printf("%s\n", bad ? "SOMETHING FAILED" : "all good");
  return bad ? 1 : 0;
}
