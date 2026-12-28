/* gamepad.h — the controller drives the hub the way a console's overlay is driven (1.98).

   Rodolfo: «añade un modo gamepad que ejecute tambien el overlay con el boton central del control, y define tu la mejor forma
   de navegar (…) considera como referencia como lo suelen hacer las consolas». The scheme is the one of the Xbox guide, the
   Steam Deck's quick menu and Heronite's console mode (github.com/RafaelGoulartB/Heronite, GPL-3.0: its behaviour and timings
   are followed here, none of its code):

     Guide (the central button)  opens the hub over the game or the video, and closes it
     D-pad / left stick          moves the focus ring to the nearest control that way; on a slider, left/right moves it
     A                           what a click would do        B   back: the open menu closes, then the hub
     LB / RB                     the other part (pill ↔ frame generation menu) or, in the settings panel, the other tab
     LT / RT                     a page up / down in the settings panel's lists
     Menu (≡)                    the settings panel

   While the hub has the controller, the game does not get it (`Gamepads::grab`, EVIOCGRAB): a controller read through evdev
   (the game, SDL, Proton, Steam itself) sees nothing until the hub closes. What reads the raw HID device (hidraw) is not
   stopped by that. The Guide press acts on its RELEASE: the game and Steam see the whole press before the grab, and none of
   the one that closes it, so no button is left down for them.

   This header is the part without a system: the logical buttons, their presses and repeats (`Edges`) and the stick's
   direction. `Gamepads` (src/linux/gamepad.cpp) reads the devices. tools/prueba_gamepad.cpp tests the pure part. */
#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace pad {

enum class Family { Xbox, PlayStation, Nintendo, DualSense };

/* The buttons by their place, with the Xbox names: A is the bottom one of the four, B the right one (the physical X and Y are
   not told apart: xpad and hid-playstation give their codes the other way round, so nothing important hangs on them) */
enum Button { A, B, X, Y, LB, RB, LT, RT, View, Menu, Guide, L3, R3, Up, Down, Left, Right, Effects, kButtons };

struct Bindings {
  std::array<Button, kButtons> input{};

  Bindings() {
    for (int button = 0; button < kButtons; ++button) input[button] = static_cast<Button>(button);
  }

  static bool reserved(int button) { return button == Guide || button == Effects; }

  void bind(Button action, Button button) {
    if (reserved(action) || reserved(button)) return;
    for (Button &assigned : input) {
      if (assigned != button) continue;
      assigned = input[action];
      input[action] = button;
      return;
    }
  }
};

struct Snapshot {
  std::string name;
  std::array<float, kButtons> pressure{};
  float lx = 0.0f, ly = 0.0f, rx = 0.0f, ry = 0.0f;
  bool rumble = false, grabbed = false;

  bool operator==(const Snapshot &b) const {
    return name == b.name && pressure == b.pressure && lx == b.lx && ly == b.ly && rx == b.rx && ry == b.ry &&
        rumble == b.rumble && grabbed == b.grabbed;
  }
};

struct Event {
  Button button;
  enum Kind { Press, Repeat, Release } kind;
};

/* A held direction repeats after this long, then every kRepeatEvery (Heronite's console mode: 380 and 85 ms) */
constexpr double kRepeatAfter = 0.38, kRepeatEvery = 0.085;
/* The left stick past this much of its travel is a direction, and stops being one under kStickOff; the analog triggers, the same */
constexpr float kStickOn = 0.55f, kStickOff = 0.35f;
constexpr float kTriggerOn = 0.75f, kTriggerOff = 0.65f;

inline bool isDirection(int b) { return b == Up || b == Down || b == Left || b == Right; }

/* Where the stick points (x to the right, y down, -1..1): Up, Down, Left, Right or -1. The axis it leans on most wins; the one it
   already pointed to holds until under kStickOff */
inline int stickDirection(float x, float y, int current) {
  auto past = [&](int dir, float v) { return v >= (current == dir ? kStickOff : kStickOn); };
  const float ax = x < 0.0f ? -x : x, ay = y < 0.0f ? -y : y;
  if (ay >= ax) {
    if (past(Up, -y)) return Up;
    if (past(Down, y)) return Down;
  }
  if (past(Left, -x)) return Left;
  if (past(Right, x)) return Right;
  if (past(Up, -y)) return Up;
  if (past(Down, y)) return Down;
  return -1;
}

/* A trigger's travel (0..1) as a button, with the same hysteresis */
inline bool triggerDown(float v, bool was) { return v >= (was ? kTriggerOff : kTriggerOn); }

/* The union of the controllers' buttons, step by step, as events: each press and release, and the repeats of the direction
   held last. Two controllers (the real one and Steam's virtual copy of it) pressing at once make one press */
class Edges {
public:
  void step(const bool down[kButtons], double now, std::vector<Event> &out) {
    for (int b = 0; b < kButtons; b++) {
      if (down[b] && !was_[b]) {
        out.push_back({(Button)b, Event::Press});
        if (isDirection(b)) held_ = b, next_ = now + kRepeatAfter;
      } else if (!down[b] && was_[b]) {
        out.push_back({(Button)b, Event::Release});
      }
      was_[b] = down[b];
    }
    if (held_ >= 0 && !was_[held_]) {   /* let go: another direction still held takes over, without repeating at once */
      held_ = -1;
      for (int b : {Up, Down, Left, Right})
        if (was_[b]) held_ = b, next_ = now + kRepeatAfter;
    }
    if (held_ >= 0 && now >= next_) {
      out.push_back({(Button)held_, Event::Repeat});
      next_ = now - next_ > kRepeatEvery ? now + kRepeatEvery : next_ + kRepeatEvery;   /* after a stall, no burst */
    }
  }
  /* what is held now counts as already held: no press for it (a controller just opened, or read again after another process had it) */
  void prime(const bool down[kButtons]) {
    for (int b = 0; b < kButtons; b++) was_[b] = down[b];
    held_ = -1;
  }
  /* everything up, without sending releases (a controller went away, or the hub let it go) */
  void reset() {
    for (bool &w : was_) w = false;
    held_ = -1;
  }
  bool anyDown() const {
    for (bool w : was_)
      if (w) return true;
    return false;
  }

private:
  bool was_[kButtons] = {};
  int held_ = -1;
  double next_ = 0.0;
};

/* The central button alone: true on letting it go when no other button went down while it was held. With another one it is a chord
   (Steam's Guide+RB screenshot, Guide+X keyboard...; Heronite does the same): the hub does not open or close for it. A release
   without its press (it was already held when the controller was opened) is not a tap either. The Steam overlay can
   also use a complete tap of B to dismiss it. */
class GuideTap {
public:
  bool step(const Event &e, bool acceptB = false) {
    if (e.kind == Event::Press) {
      if (held_ != kButtons) chord_ = true;
      else if (e.button == Guide || (acceptB && e.button == B)) {
        held_ = e.button;
        chord_ = false;
      }
    } else if (e.kind == Event::Release && e.button == held_) {
      held_ = kButtons;
      return !chord_;
    }
    return false;
  }

private:
  Button held_ = kButtons;
  bool chord_ = false;
};

// A View double tap takes the controller only after the second release.
class ViewDoubleTap {
public:
  bool step(const Event &event, double now) {
    if (event.button != View) {
      if (event.kind == Event::Press) reset();
      return false;
    }
    if (event.kind == Event::Press) {
      pressedAt_ = now;
    } else if (event.kind == Event::Release) {
      if (pressedAt_ < 0.0 || now - pressedAt_ > kInterval) {
        reset();
        return false;
      }
      const bool second = lastTapAt_ >= 0.0 && now - lastTapAt_ <= kInterval;
      lastTapAt_ = second ? -1.0 : now;
      pressedAt_ = -1.0;
      return second;
    }
    return false;
  }

  void reset() { pressedAt_ = lastTapAt_ = -1.0; }

private:
  static constexpr double kInterval = 0.45;
  double pressedAt_ = -1.0, lastTapAt_ = -1.0;
};

enum class GameGuideView { Hidden, Expanded, Folded };

class GameGuide {
public:
  GameGuideView view() const { return view_; }

  bool step(const Event &event, double now) {
    if (view_ == GameGuideView::Expanded) {
      if (event.button == View && event.kind == Event::Press) closePressed_ = true;
      const bool back = event.button == B && event.kind == Event::Press;
      const bool view = event.button == View && event.kind == Event::Release && closePressed_;
      if (!back && !view) return false;
      view_ = GameGuideView::Folded;
      closePressed_ = false;
      return true;
    }
    if (!doubleTap_.step(event, now)) return false;
    view_ = GameGuideView::Expanded;
    return true;
  }

  void reset() { *this = {}; }

private:
  GameGuideView view_ = GameGuideView::Hidden;
  ViewDoubleTap doubleTap_;
  bool closePressed_ = false;
};

/* A name for the log: "A", "Guide", "Up"... */
inline const char *name(int b) {
  static const char *const k[kButtons] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "View", "Menu", "Guide", "L3", "R3", "Up", "Down", "Left", "Right", "Effects"};
  return b >= 0 && b < kButtons ? k[b] : "?";
}
inline const char *kindName(Event::Kind k) { return k == Event::Press ? "press" : k == Event::Repeat ? "repeat" : "release"; }
/* and from it, for the test hooks: -1 if it is none */
inline int fromName(const std::string &s) {
  for (int b = 0; b < kButtons; b++) {
    const std::string n = name(b);
    if (n.size() != s.size()) continue;
    bool same = true;
    for (size_t i = 0; i < n.size() && same; i++) same = (n[i] | 0x20) == (s[i] | 0x20);
    if (same) return b;
  }
  return -1;
}

}  // namespace pad

/* The controllers plugged in (evdev): every /dev/input/eventN with the gamepad's south button, found through sysfs without
   opening anything else (the monitor's camera is never opened), and looked for again every two seconds. Reading never blocks */
class Gamepads {
public:
  Gamepads();
  ~Gamepads();
  Gamepads(const Gamepads &) = delete;
  Gamepads &operator=(const Gamepads &) = delete;
  /* what came since the last call; `now` is the caller's clock in seconds (it only has to go forward) */
  // True when a controller sent a new button or axis value, even when it did not produce a mapped button event.
  bool poll(double now, std::vector<pad::Event> &out);
  /* exclusive: nobody else gets the controllers' events. Before taking them, what is held is let go and the sticks are centred
     for the others, so that the game is not left walking or accelerating */
  void grab(bool on);
  bool grabbed() const;
  bool ownsGrab() const;
  /* read again what each one holds, without presses for it: after another process (the settings panel) had them taken */
  void settle();
  /* (2.0) another process took them (EVIOCGRAB): what the kernel says each one holds is not what was read here. Nothing reaches this
     reader then, not even the stick going back to the middle; the desktop's mouse kept moving with the last tilt it saw (Rodolfo: «me
     movio el mouse solo», «yo no movi el puntero») */
  bool takenElsewhere();
  /* nothing held, on any of them */
  bool idle() const;
  bool guideDown() const;
  int count() const;
  // Detect an unplug and replacement even if the controller count stayed the same.
  unsigned deviceRevision() const;
  std::string names() const;
  pad::Family family(pad::Family previous = pad::Family::Xbox) const;
  pad::Snapshot snapshot() const;
  bool testRumble();
  void setBindings(const pad::Bindings &bindings);
  const pad::Bindings &bindings() const;
  /* the confirming button on the right one (B), the Nintendo way: A and B swap */
  void confirmEast(bool on);
  /* the right stick of the controller leaning it most, -1..1 (x to the right, y down) */
  void rightStick(float *x, float *y) const;
  /* (2.0) and the left one. Rodolfo: «que el stick derecho sea el scroll y el izquierdo el cursor, que seleccionar por elemento se quede en
     las flechas de direccion»: with leftStickArrows(false) the left stick no longer gives Up/Down/Left/Right (the d-pad alone does) and
     is read here as the pointer */
  void leftStick(float *x, float *y) const;
  void leftStickArrows(bool on);
  /* how far each trigger is pulled, 0..1 (the most pulled of them; a trigger that is only a button, 0 or 1): they scroll the lists */
  void triggers(float *lt, float *rt) const;

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
