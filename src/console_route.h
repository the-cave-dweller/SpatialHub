#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace consoleroute {

enum class Target { Game, Steam, Guesthouse };
enum class Result { Wait, Return, Leave };

struct Window {
  std::string id;  // KWin UUID, independent of the title and process name.
  bool active = false, mapped = false, minimized = false, matches = false, own = false;
  bool protectedFocus = false;  // Avoid covering Steam or a second VM app even when it had focus before launch.
};

// The KWin adapter sets matches only for the desired client surface.
inline bool steamFocused(const std::vector<Window> &windows) {
  return std::any_of(windows.begin(), windows.end(), [](const Window &w) {
    return !w.id.empty() && w.matches && w.mapped && w.active && !w.minimized && !w.own;
  });
}

// One handoff within the current desktop session. All times are monotonic seconds.
// The caller drops the watch on an explicit mode change or a lost compositor connection.
class Watch {
public:
  Watch(Target target, double now, const std::vector<Window> &initial)
      : target_(target), deadline_(now + (target == Target::Steam ? 45.0 : 120.0)) {
    // An already focused game or Big Picture can close before the first poll.
    for (const auto &w : initial) {
      if (!focused(w)) continue;
      if (w.matches) tracked_ = w.id;
      else previous_ = w.id;
    }
  }

  bool timedOut() const { return timedOut_; }

  Result step(double now, const std::vector<Window> &windows) {
    if (result_ != Result::Wait) return result_;
    if (tracked_.empty() && now >= deadline_) {
      timedOut_ = true;
      return result_ = Result::Leave;
    }

    const Window *tracked = nullptr;
    const Window *sibling = nullptr;
    const Window *other = nullptr;
    for (const auto &w : windows) {
      if (!w.mapped || w.own) continue;
      if (focused(w) && w.matches && !w.id.empty()) {
        // A launcher may be replaced by a new game window with a different UUID.
        tracked_ = w.id;
        yielded_ = false;
        returning_ = false;
        return Result::Wait;
      }
      if (!tracked_.empty() && w.id == tracked_) tracked = &w;
      else if (focused(w)) other = &w;
      if (target_ == Target::Guesthouse && w.matches && !w.id.empty() && (!sibling || sibling->minimized))
        sibling = &w;
    }
    if (tracked_.empty()) return Result::Wait;

    // A guest splash, main window and dialogs can share an app ID. An inactive
    // sibling may delay return only after a matching window took focus.
    if (!tracked) tracked = sibling;
    if (tracked && tracked->protectedFocus) return result_ = Result::Leave;
    // Keep following the game by UUID even if it becomes windowed or temporarily
    // loses its app id. For Steam, leaving fullscreen also ends Big Picture.
    if (tracked && (tracked->minimized || target_ != Target::Steam || tracked->matches)) {
      returning_ = false;
      if (tracked->minimized || other) yielded_ = true;
      else if (tracked->active) yielded_ = false;
      return Result::Wait;
    }

    // Never cover a checkout dialog or a task chosen while the game was running.
    // KWin may restore the previously focused window as the target disappears.
    if (yielded_ || (other && (other->protectedFocus || previous_.empty() || other->id != previous_)))
      return result_ = Result::Leave;

    // Give KWin time to deliver a replacement window and its focus/app id.
    if (!returning_) {
      returning_ = true;
      deadline_ = now + 1.0;
    }
    if (now >= deadline_) result_ = Result::Return;
    return result_;
  }

private:
  static bool focused(const Window &w) {
    return !w.own && w.mapped && w.active && !w.minimized;
  }

  Target target_;
  double deadline_;
  std::string tracked_, previous_;
  Result result_ = Result::Wait;
  bool timedOut_ = false, yielded_ = false, returning_ = false;
};

}  // namespace consoleroute
