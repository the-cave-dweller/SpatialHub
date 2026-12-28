#pragma once

#include "gamepad.h"

#include <bitset>
#include <vector>

namespace consoleinput {

// After another surface releases the controller its first real input
// may be Guide itself. A stale release must never open anything.
inline bool freshGuide(const std::vector<pad::Event> &events) {
  for (const auto &e : events)
    if (e.button == pad::Guide && e.kind == pad::Event::Press) return true;
  return false;
}

enum class GuideAction { None, Launcher, Console };

// Feed all edges first, then tick once per poll, including polls without input.
// Reset on loss of device or Guide ownership. Times are monotonic seconds.
class GuideGesture {
public:
  void reset() { *this = {}; }

  GuideAction step(const pad::Event &event, double now, bool canEnter) {
    if (!canEnter && state_ == State::Holding) state_ = State::TapOnly;
    if (event.kind == pad::Event::Repeat || event.button >= pad::kButtons) return GuideAction::None;
    if (event.button != pad::Guide) {
      const bool down = event.kind == pad::Event::Press;
      others_.set(event.button, down);
      if (down && state_ != State::Idle) state_ = State::Consumed;
      return GuideAction::None;
    }
    if (event.kind == pad::Event::Press) {
      if (state_ == State::Idle) {
        // A game may already be holding an accelerator when Guide opens its wheel.
        state_ = canEnter ? State::Holding : State::TapOnly;
        if (canEnter && others_.any()) state_ = State::Consumed;
        deadline_ = now + 1.5;
      }
      return GuideAction::None;
    }
    // A release can be the first event processed after the hold threshold.
    GuideAction result = tick(now, canEnter);
    if (state_ == State::Holding || state_ == State::TapOnly) result = GuideAction::Launcher;
    state_ = State::Idle;
    return result;
  }

  GuideAction tick(double now, bool canEnter) {
    if (state_ != State::Holding) return GuideAction::None;
    if (!canEnter) state_ = State::TapOnly;
    else if (now >= deadline_) {
      state_ = State::Consumed;
      return GuideAction::Console;
    }
    return GuideAction::None;
  }

private:
  enum class State { Idle, Holding, TapOnly, Consumed };
  State state_ = State::Idle;
  double deadline_ = 0.0;
  std::bitset<pad::kButtons> others_;
};

} // namespace consoleinput
