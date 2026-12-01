/* prueba_edge_menu.cpp — when the frame generation menu comes out of the right edge of the screen and when it hides
   (src/edge_menu.h), alone: on the strip, off it, parked on it, crossing to another monitor, and with the veil on its way.

     g++ -std=c++17 -O1 -Isrc tools/prueba_edge_menu.cpp -o /tmp/prueba_edge_menu && /tmp/prueba_edge_menu */
#include "edge_menu.h"

#include <cstdio>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

using namespace edgemenu;

/* the viewer's side: `open` is the menu's */
struct Sim {
  Watch w;
  bool open = false;
  double t = 100.0, x = 0.0;
  int opened = 0, closed = 0;
  void step(bool strip, bool panel, bool allowed = true, bool onItsWay = false, bool moves = true, double dt = 1.0 / 165.0) {
    t += dt;
    if (moves) x += 1.0;
    const Act a = w.step(allowed, open, strip, panel, onItsWay, x, 5.0, t);
    if (a == Open) open = true, opened++;
    if (a == Close) open = false, closed++;
  }
  void during(double s, bool strip, bool panel, bool allowed = true, bool onItsWay = false, bool moves = true) {
    for (const double end = t + s; t < end;) step(strip, panel, allowed, onItsWay, moves);
  }
};

int main() {
  {
    Sim s;
    s.during(5.0, false, false);
    check(!s.open && s.opened == 0, "away from the edge it never comes out");
    s.during(kDwell * 0.5, true, false);
    s.during(1.0, false, false);
    check(s.opened == 0, "brushing the strip (crossing to the other monitor) does not bring it out");
    s.during(kDwell * 1.5, true, false);
    check(s.open && s.opened == 1, "resting on the strip brings it out");
    s.during(2.0, true, true);
    s.during(2.0, false, true);
    check(s.open && s.closed == 0, "it stays with the mouse on the panel");
    s.during(kGrace * 0.5, false, false);
    s.during(0.5, false, true);
    check(s.open, "a moment out of it does not hide it");
    s.during(kGrace * 1.5, false, false);
    check(!s.open && s.closed == 1, "it hides once the mouse has left it");
    s.during(1.0, true, false);
    check(s.open && s.opened == 2, "and comes out again on touching the edge again");
  }
  {
    Sim s;
    s.during(2.0, false, false);
    s.during(0.5, true, false);
    s.during(kIdle + 1.0, true, true, true, false, false);
    check(!s.open && s.closed == 1, "with the mouse parked on it, it hides");
    s.during(30.0, true, false, true, false, false);
    check(s.opened == 1, "and does not come out again until the strip is left");
    s.during(0.2, false, false);
    s.during(0.5, true, false);
    check(s.open && s.opened == 2, "left and touched again, it does");
    s.during(30.0, false, true);
    check(s.open, "with the mouse moving on it, it does not hide however long");
  }
  {
    Sim s;
    s.during(3.0, true, false, false);
    check(s.opened == 0, "with something on top (a card, a notice, the pill's menu) it does not come out");
    s.during(3.0, true, false);
    check(s.opened == 0, "nor by itself once that is gone, with the mouse still there");
    s.during(0.2, false, false);
    s.during(0.5, true, false);
    check(s.open, "touched again, it does");
    s.during(0.05, false, true, false);
    check(!s.open, "and with something coming on top it hides at once");
  }
  {
    Sim s;
    s.during(2.0, false, false);
    s.during(0.2, true, false);
    s.during(kOnItsWay * 0.6, false, false, true, true);
    check(s.open && s.opened == 1, "over a game, it waits for the mouse to reach the veil");
    s.during(1.0, false, true);
    check(s.open, "and stays once it is on it");
    s.during(0.5, false, false);
    check(!s.open && s.opened == 1 && s.closed == 1, "and hides on leaving it, once");
  }
  {
    Sim s;
    s.during(2.0, false, false);
    s.during(0.2, true, false);
    s.during(3.0, false, false, true, true);
    check(!s.open && s.opened == 1, "a veil the mouse never reaches does not leave it open");
  }
  {
    Sim s;
    s.during(0.1, false, false, false);
    s.during(0.2, false, false);   /* the strip has just started to count: the mouse that was parked there comes in without moving */
    s.during(20.0, true, false, true, false, false);
    check(s.opened == 0, "the mouse already parked on the edge when the 3D opens does not bring it out");
    s.during(0.2, false, false);
    s.during(kDwell * 2.0, true, false, true, false, false);
    check(s.open, "thrown against the edge and left there without another movement, it comes out");
  }
  {
    Sim s;
    s.w.dwell = kDwellNeighbour;
    s.during(2.0, false, false);
    s.during(0.21, true, false);   /* KWin's edge barrier, crossing to the monitor on that side at 500 px/s */
    s.during(1.0, false, false);
    check(s.opened == 0, "with a monitor on that side, crossing to it does not bring it out");
    s.during(kDwellNeighbour * 1.3, true, false);
    check(s.open, "and staying at the edge does");
  }
  {
    Sim s;
    s.during(2.0, false, false);
    s.t += 5.0;   /* nobody asked: minimised, or handed over */
    s.during(5.0, true, false, true, false, false);
    check(s.opened == 0, "the mouse parked on the edge while the viewer was away does not bring it out");
    s.during(0.2, false, false);
    s.during(0.5, true, false);
    check(s.open, "touched again, it does too");
  }
  {
    Sim s;
    s.during(2.0, false, false);
    s.during(0.5, true, false);
    for (int k = 0; k < 4; k++) s.during(kIdle * 0.8, true, true, true, false, false), s.w.moved = s.t;
    check(s.open, "clicked now and then without moving, it stays");
  }
  {   /* the menu closed from elsewhere (Esc) with the mouse still on the strip */
    Sim s;
    s.during(2.0, false, false);
    s.during(0.3, true, false);
    s.open = false;
    s.during(3.0, true, false);
    check(s.opened == 1, "closed with Esc at the edge, it does not come back until the strip is left");
  }
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
