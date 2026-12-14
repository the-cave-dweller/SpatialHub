/* xinput_pad.h — an XInput controller's state as gamepad.h's logical buttons (M8 of docs/PORT-WINDOWS.md).

   XInput reports four slots, each with a button mask, two analog triggers (0..255) and two sticks (-32768..32767, y up).
   The Guide button is not in the public XInputGetState: XInputGetStateEx (xinput1_4.dll's ordinal 100, the one Steam and SDL
   read) sets bit 0x0400 for it; without it the hub opens with Menu, as on Linux with a pad that has no Guide. The A/B/X/Y
   letters are the Xbox ones, where XInput puts them, so no order fix is needed (Linux's xpad needs one, gamepad.cpp).

   Pure: the bit values are XInput's own, written here so that tools/test_xinput_pad.cpp tests the mapping on Linux too.
   src/windows/gamepad.cpp reads the slots. */
#pragma once

#include <cstdint>

#include "gamepad.h"

namespace padxinput {

/* XINPUT_GAMEPAD's wButtons */
constexpr uint16_t kDpadUp = 0x0001, kDpadDown = 0x0002, kDpadLeft = 0x0004, kDpadRight = 0x0008;
constexpr uint16_t kStart = 0x0010, kBack = 0x0020, kLeftThumb = 0x0040, kRightThumb = 0x0080;
constexpr uint16_t kLeftShoulder = 0x0100, kRightShoulder = 0x0200, kGuide = 0x0400;
constexpr uint16_t kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;

struct State {
  uint16_t buttons = 0;
  uint8_t lt = 0, rt = 0;
  int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};

/* a stick's axis to -1..1; `flip` turns XInput's y (up) into gamepad.h's (down) */
inline float axis(int16_t v, bool flip = false) {
  float f = v < 0 ? (float)v / 32768.0f : (float)v / 32767.0f;
  if (flip) f = -f;
  return f < -1.0f ? -1.0f : (f > 1.0f ? 1.0f : f);
}
inline float trigger(uint8_t v) { return (float)v / 255.0f; }

/* the physical buttons that are only buttons */
inline void keys(uint16_t b, bool key[pad::kButtons]) {
  for (int i = 0; i < pad::kButtons; i++) key[i] = false;
  key[pad::A] = b & kA, key[pad::B] = b & kB, key[pad::X] = b & kX, key[pad::Y] = b & kY;
  key[pad::LB] = b & kLeftShoulder, key[pad::RB] = b & kRightShoulder;
  key[pad::View] = b & kBack, key[pad::Menu] = b & kStart, key[pad::Guide] = b & kGuide;
  key[pad::L3] = b & kLeftThumb, key[pad::R3] = b & kRightThumb;
  key[pad::Up] = b & kDpadUp, key[pad::Down] = b & kDpadDown, key[pad::Left] = b & kDpadLeft, key[pad::Right] = b & kDpadRight;
}

/* One slot, as Linux's Device keeps one evdev pad: what it holds and the hysteresis of the stick and the triggers */
struct Slot {
  bool connected = false;
  bool guideKnown = false;   /* read through XInputGetStateEx */
  uint32_t packet = 0;
  State s;
  int stick = -1;
  bool lt = false, rt = false;
  double activity = -1.0;

  float pressure(pad::Button button) const {
    if (button == pad::LT) return trigger(s.lt);
    if (button == pad::RT) return trigger(s.rt);
    bool key[pad::kButtons];
    keys(s.buttons, key);
    return key[button] || stick == button ? 1.0f : 0.0f;
  }
  /* the logical buttons from what was read (into the union of the slots) */
  void addTo(bool down[pad::kButtons], bool stickArrows) {
    bool key[pad::kButtons];
    keys(s.buttons, key);
    for (int b = 0; b < pad::kButtons; b++) down[b] = down[b] || key[b];
    stick = stickArrows ? pad::stickDirection(axis(s.lx), axis(s.ly, true), stick) : -1;
    if (stick >= 0) down[stick] = true;
    lt = pad::triggerDown(trigger(s.lt), lt);
    rt = pad::triggerDown(trigger(s.rt), rt);
    down[pad::LT] = down[pad::LT] || lt;
    down[pad::RT] = down[pad::RT] || rt;
  }
  bool atRest() const { return s.buttons == 0 && stick < 0 && !lt && !rt; }
  /* a new state; true when something moved enough to count as the user's (the sticks rest a little off their middle) */
  bool take(const State &n, double now) {
    const bool changed = n.buttons != s.buttons || n.lt != s.lt || n.rt != s.rt || n.lx != s.lx || n.ly != s.ly || n.rx != s.rx || n.ry != s.ry;
    auto far = [](int a, int b) { return (a > b ? a - b : b - a) > 2048; };
    if (n.buttons != s.buttons || far(n.lt * 128, s.lt * 128) || far(n.rt * 128, s.rt * 128) || far(n.lx, s.lx) || far(n.ly, s.ly) ||
        far(n.rx, s.rx) || far(n.ry, s.ry))
      activity = now;
    s = n;
    return changed;
  }
};

}  // namespace padxinput
