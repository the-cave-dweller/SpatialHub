#pragma once

#include "gamepad.h"

namespace consoleinput {
// A desktop window is not a controller panel. Confirm or Menu hands it over
// to Console, and so does moving with the controller while the library is in
// sight. Ignore held repeats, releases and connection snapshots. Consume the
// opening key here.
inline bool enterFromDesktop(const pad::Event &e, bool library) {
  return e.kind == pad::Event::Press && (e.button == pad::Menu || e.button == pad::A || (library && pad::isDirection(e.button)));
}

// Pointer travel that hands a controller-driven Console back to the desktop.
// It counts from where the pointer rests once the controller has been quiet
// for a moment, so a Console opened with the mouse keeps its pointer targets
// until a controller is used, the pointer the stick was driving on the
// desktop can come to a stop, and a nudge of the desk never leaves it.
class PointerReturn {
public:
  static constexpr float travel = 48;
  static constexpr double quiet = .3;
  void controller(double now) { armed_ = true, placed_ = false, used_ = now; }
  bool moved(float x, float y, double now) {
    if (x < 0 || y < 0 || (armed_ && now - used_ < quiet)) return placed_ = false;
    if (!placed_ || !armed_) {
      x_ = x, y_ = y, placed_ = true;
      return false;
    }
    const float dx = x - x_, dy = y - y_;
    return dx * dx + dy * dy >= travel * travel;
  }

private:
  bool armed_ = false, placed_ = false;
  float x_ = 0, y_ = 0;
  double used_ = 0;
};

inline pad::Button key(const std::string &name) {
  if (name == "Escape" || name == "Backspace") return pad::B;
  if (name == "Return" || name == "Space") return pad::A;
  if (name == "Left") return pad::Left;
  if (name == "Right") return pad::Right;
  if (name == "Up") return pad::Up;
  if (name == "Down") return pad::Down;
  if (name == "Tab") return pad::RB;
  if (name == "Shift+Tab") return pad::LB;
  if (name == "PgUp") return pad::LT;
  if (name == "PgDown") return pad::RT;
  if (name == "F6") return pad::View;
  if (name == "F7") return pad::R3;
  if (name == "X") return pad::X;
  if (name == "Y") return pad::Y;
  return pad::kButtons;
}

inline void tap(std::vector<pad::Event> &events, pad::Button button) {
  if (button == pad::kButtons) return;
  events.push_back({button, pad::Event::Press});
  events.push_back({button, pad::Event::Release});
}
} // namespace consoleinput
