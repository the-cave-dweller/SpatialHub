/* test_xinput_pad.cpp — an XInput controller's state as the hub's buttons (src/xinput_pad.h): every bit where gamepad.h
   expects it, the Guide bit of XInputGetStateEx, the stick's y turned to point down, the sticks and triggers as directions
   and buttons with gamepad.h's hysteresis, and the presses and repeats through pad::Edges as Linux's backend gives them.
   tools/test_xinput_pad.sh on Linux; the Windows CI runs it too. */
#include "../src/xinput_pad.h"

#include <cstdio>
#include <vector>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using namespace padxinput;

static bool only(uint16_t bits, pad::Button b) {
  bool key[pad::kButtons];
  keys(bits, key);
  for (int i = 0; i < pad::kButtons; i++)
    if (key[i] != (i == b)) return false;
  return true;
}

int main() {
  CHECK(only(kA, pad::A));
  CHECK(only(kB, pad::B));
  CHECK(only(kX, pad::X));
  CHECK(only(kY, pad::Y));
  CHECK(only(kLeftShoulder, pad::LB));
  CHECK(only(kRightShoulder, pad::RB));
  CHECK(only(kBack, pad::View));
  CHECK(only(kStart, pad::Menu));
  CHECK(only(kGuide, pad::Guide));
  CHECK(only(kLeftThumb, pad::L3));
  CHECK(only(kRightThumb, pad::R3));
  CHECK(only(kDpadUp, pad::Up));
  CHECK(only(kDpadDown, pad::Down));
  CHECK(only(kDpadLeft, pad::Left));
  CHECK(only(kDpadRight, pad::Right));
  CHECK(only(0, pad::kButtons));

  CHECK(axis(32767) == 1.0f && axis(-32768) == -1.0f && axis(0) == 0.0f);
  CHECK(axis(32767, true) == -1.0f);   /* XInput's up is gamepad.h's -y */
  CHECK(trigger(255) == 1.0f && trigger(0) == 0.0f);

  /* the left stick pushed up is Up; let back under kStickOff it stops being it */
  Slot s;
  s.connected = true;
  State st;
  st.ly = 30000;
  s.take(st, 0.0);
  bool down[pad::kButtons] = {};
  s.addTo(down, true);
  CHECK(down[pad::Up] && !down[pad::Down]);
  st.ly = 14000;   /* 0.43: past kStickOff (0.35), the held direction holds */
  s.take(st, 0.1);
  bool held[pad::kButtons] = {};
  s.addTo(held, true);
  CHECK(held[pad::Up]);
  st.ly = 9000;    /* 0.27: let go */
  s.take(st, 0.2);
  bool free[pad::kButtons] = {};
  s.addTo(free, true);
  CHECK(!free[pad::Up]);
  /* the stick as the pointer: no arrows */
  st.ly = 30000;
  s.take(st, 0.3);
  bool pointer[pad::kButtons] = {};
  s.addTo(pointer, false);
  CHECK(!pointer[pad::Up]);

  /* the triggers as buttons with their hysteresis, and their pressure */
  Slot t;
  t.connected = true;
  State tt;
  tt.rt = 200;   /* 0.78 */
  t.take(tt, 0.0);
  bool rt[pad::kButtons] = {};
  t.addTo(rt, true);
  CHECK(rt[pad::RT] && !rt[pad::LT]);
  CHECK(t.pressure(pad::RT) > 0.78f && t.pressure(pad::RT) < 0.79f);
  tt.rt = 170;   /* 0.67: still down (off under 0.65) */
  t.take(tt, 0.1);
  bool rt2[pad::kButtons] = {};
  t.addTo(rt2, true);
  CHECK(rt2[pad::RT]);
  CHECK(!t.atRest());

  /* presses, the held direction's repeats and releases, as Linux's backend gives them */
  pad::Edges e;
  std::vector<pad::Event> out;
  Slot p;
  p.connected = true;
  State ps;
  ps.buttons = kA | kDpadDown;
  p.take(ps, 0.0);
  bool d1[pad::kButtons] = {};
  p.addTo(d1, true);
  e.step(d1, 0.0, out);
  CHECK(out.size() == 2);
  out.clear();
  e.step(d1, pad::kRepeatAfter + 0.01, out);
  CHECK(out.size() == 1 && out[0].button == pad::Down && out[0].kind == pad::Event::Repeat);
  out.clear();
  ps.buttons = 0;
  p.take(ps, 1.0);
  bool d2[pad::kButtons] = {};
  p.addTo(d2, true);
  e.step(d2, 1.0, out);
  CHECK(out.size() == 2 && out[0].kind == pad::Event::Release && out[1].kind == pad::Event::Release);
  CHECK(p.atRest());

  /* a resting stick's small wander changes the state but is not the user's activity */
  Slot w;
  w.connected = true;
  w.activity = 5.0;
  State ws;
  ws.lx = 900;
  CHECK(w.take(ws, 6.0));
  CHECK(w.activity == 5.0);
  ws.buttons = kB;
  w.take(ws, 7.0);
  CHECK(w.activity == 7.0);

  std::printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "all ok", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
