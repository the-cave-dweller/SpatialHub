#pragma once

#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

namespace padguide {

enum class Mode { Desktop, Video, Game };

// The input and window threads can observe a session handoff on different polls.
class VideoBackRequest {
public:
  bool setTarget(const std::string &source, int viewer) {
    const bool deliver = pending_ && viewer == viewer_ && source == source_;
    pending_ = false;
    source_ = source;
    viewer_ = viewer;
    return deliver;
  }

  bool press() {
    if (source_.empty() || viewer_ <= 0) return false;
    pending_ = true;
    return true;
  }

private:
  std::string source_;
  int viewer_ = -1;
  bool pending_ = false;
};

// A shell and its settings panel share only the folded choice. The pointer or
// controller can move between them without replaying the introduction.
inline std::string marker(Mode mode, std::string_view window = {}) {
  const char *runtime = std::getenv("XDG_RUNTIME_DIR");
  if (!runtime || *runtime != '/') return {};
  const std::string prefix = std::string(runtime) + "/spatialhub-pad-guide-";
  if (mode == Mode::Desktop) return prefix + "desktop";
  if (window.empty() || window == "-" || window.size() > 38 || window.find_first_not_of("0123456789abcdefABCDEF-{}") != window.npos)
    return {};
  return prefix + (mode == Mode::Video ? "video-" : "game-") + std::string(window);
}

inline bool folded(const std::string &path) {
  if (path.empty()) return false;
  if (auto *file = std::fopen(path.c_str(), "re")) {
    std::fclose(file);
    return true;
  }
  return false;
}

inline void remember(const std::string &path, bool hidden) {
  if (path.empty()) return;
  if (hidden) {
    if (auto *file = std::fopen(path.c_str(), "wxe")) std::fclose(file);
  } else {
    std::remove(path.c_str());
  }
}

class Passive {
public:
  bool expanded() const { return state_ == State::Timed || manuallyOpen(); }
  bool manuallyOpen() const { return state_ == State::Open; }

  // Only pointer ownership follows compositor seat activity. The manual guide
  // belongs to the controller until it closes or hands control to another mode.
  bool visible(bool available, bool recentControllerInput, bool pointerLeads) const {
    if (!available) return false;
    if (state_ == State::Ready) return pointerLeads;
    return manuallyOpen() || recentControllerInput;
  }

  void toggle() {
    if (expanded()) fold();
    else open();
  }

  // Returns true when the guide folded itself during this update.
  bool update(bool visible, double now) {
    if (state_ == State::Ready && visible) {
      state_ = State::Timed;
      until_ = now + 8.0;
    } else if (expanded() && (!visible || (state_ == State::Timed && now >= until_))) {
      fold();
      return true;
    }
    return false;
  }

  void fold() { state_ = State::Folded; }
  void open() { state_ = State::Open; }

private:
  enum class State { Ready, Timed, Open, Folded };
  State state_ = State::Ready;
  double until_ = 0.0;
};

}  // namespace padguide
